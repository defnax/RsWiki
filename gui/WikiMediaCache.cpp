/*******************************************************************************
 * plugins/RsWiki/gui/WikiMediaCache.cpp                                       *
 *                                                                             *
 * Copyright (C) 2026 RetroShare Team <retroshare.project@gmail.com>           *
 *                                                                             *
 * This program is free software: you can redistribute it and/or modify        *
 * it under the terms of the GNU Affero General Public License as              *
 * published by the Free Software Foundation, either version 3 of the          *
 * License, or (at your option) any later version.                             *
 *                                                                             *
 * This program is distributed in the hope that it will be useful,             *
 * but WITHOUT ANY WARRANTY; without even the implied warranty of              *
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the                *
 * GNU Affero General Public License for more details.                         *
 *                                                                             *
 * You should have received a copy of the GNU Affero General Public License    *
 * along with this program. If not, see <https://www.gnu.org/licenses/>.       *
 *                                                                             *
 *******************************************************************************/

#include "WikiMediaCache.h"

#include <QApplication>
#include <QBuffer>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QImageIOHandler>
#include <QImageReader>
#include <QPainter>
#include <QPointer>
#include <QRegularExpression>
#include <QSettings>
#include <QTimer>
#include <QUrl>

#include <algorithm>
#include <climits>
#include <list>

#include <retroshare/rsfiles.h>
#include <retroshare/rsinit.h>

#include "gui/RetroShareLink.h"
#include "util/HandleRichText.h"
#include "util/qtthreadsutils.h"

#include "interface/rsWiki.h"

namespace rswiki {

namespace {

/* the preview stored in the page (data: URI, about 15-25 KB) */
const int PREVIEW_MAX_WIDTH  = 320;
const int PREVIEW_MAX_HEIGHT = 240;
const int PREVIEW_MAX_BYTES  = 9000;

/* embedded images moved to the cache, and previews made smaller, when a page
 * is edited (sizes in base64 characters) */
const int CONVERT_MIN_BASE64 = 2000;
const int CONVERT_MAX_PREVIEW_CHARS = 16000;

/* the image file shared for a page: added images are made smaller to fit in
 * this box and size, the original file is never shared (big downloads, and
 * photos may tell where they were taken) */
const int SHARE_MAX_WIDTH  = 800;
const int SHARE_MAX_HEIGHT = 600;
const int SHARE_MAX_BYTES  = 200 * 1024;

/* the image shown in the page: bigger ones are made smaller to fit in
 * this box (keeping their proportions), smaller ones keep their size */
const int DISPLAY_MAX_WIDTH  = 640;
const int DISPLAY_MAX_HEIGHT = 480;
/* Qt handles the whole data: URI again each time it draws the image, so big
 * ones make scrolling slow: files above this are encoded again, and PNGs
 * without transparency which are still bigger become JPEG */
const qint64 DISPLAY_MAX_BYTES = 200 * 1024;

/* never download bigger "images" for a page */
const quint64 MAX_MEDIA_BYTES = 25ull * 1024 * 1024;

const int DOWNLOAD_CHECK_MS   = 3000;
const int CLEANUP_FIRST_MS    = 3 * 60 * 1000;
const int CLEANUP_INTERVAL_MS = 6 * 60 * 60 * 1000;
const int SOURCE_SEARCH_SECONDS = 60;
const int MAX_SOURCE_SEARCHES = 30;    /* per clean-up run */
const int MIN_OTHER_SOURCES = 2;       /* fewer: the image is kept */

const int DEFAULT_SIZE_LIMIT_MB = 1024;
const int DEFAULT_KEEP_DAYS = 90;

const char KEY_OWN[]        = "own";
const char KEY_WIKIS[]      = "wikis";
const char KEY_ADDED[]      = "added";
const char KEY_LAST_OPEN[]  = "lastOpened";
const char KEY_OPEN_COUNT[] = "openCount";

bool isHash(const QString &text)
{
	static const QRegularExpression re(QStringLiteral("^[0-9a-f]{40}$"));
	return re.match(text).hasMatch();
}

/* The file name an image is stored under: <hash>.<ext>. Names in links come
 * from other nodes, so only a safe extension is taken from them. */
QString mediaFileName(const QString &hash, const QString &name)
{
	static const QRegularExpression extRe(QStringLiteral("\\.([a-z0-9]{2,5})$"));
	const QRegularExpressionMatch match = extRe.match(name.toLower());
	return hash + QLatin1Char('.') + (match.hasMatch() ? match.captured(1) : QStringLiteral("img"));
}

/* A media link: the preview image (group 1) linked to the file (group 2) */
const QRegularExpression &mediaLinkRe()
{
	static const QRegularExpression re(QStringLiteral(
		"\\[!\\[[^\\]\\n]*\\]\\(<?(data:image/[A-Za-z0-9.+-]+;base64,[A-Za-z0-9+/=]*)>?\\)\\]"
		"\\(<?(retroshare://file\\?[^)>\\s]+)>?\\)"));
	return re;
}

bool parseMediaLink(const QString &url, WikiMediaCache::Media &media)
{
	const RetroShareLink link{QUrl(url)};
	if (!link.valid() || link.type() != RetroShareLink::TYPE_FILE)
		return false;

	media.hash = link.hash().toLower();
	media.size = link.size();
	media.name = link.name();
	return isHash(media.hash) && media.size > 0 && media.size <= MAX_MEDIA_BYTES;
}

/* Image alt text without Markdown syntax (see RsMarkdown::makeImage) */
QString plainAlt(const QString &alt)
{
	static const QString special = QStringLiteral("\\`*_[]<>!#|~&");
	QString result = alt;
	for (QChar &c : result) {
		if (special.contains(c))
			c = QLatin1Char(' ');
	}
	result = result.simplified();
	return result.isEmpty() ? QStringLiteral("image") : result;
}

QString groupKey(const RsGxsGroupId &groupId)
{
	return QString::fromStdString(groupId.toStdString());
}

/* Reads the image, turned upright and made smaller to fit in the box (keeping
 * its proportions); smaller images keep their size */
QImage readFitted(QImageReader &reader, int maxWidth, int maxHeight)
{
	reader.setAutoTransform(true);

	/* size() is the stored size: a photo may be turned by 90 degrees (EXIF) */
	QSize box(maxWidth, maxHeight);
	if (reader.transformation() & QImageIOHandler::TransformationRotate90)
		box.transpose();
	const QSize size = reader.size();
	if (size.isValid() && (size.width() > box.width() || size.height() > box.height()))
		reader.setScaledSize(size.scaled(box, Qt::KeepAspectRatio).expandedTo(QSize(1, 1)));

	QImage image = reader.read();
	/* formats which don't tell their size before reading */
	if (image.width() > maxWidth || image.height() > maxHeight)
		image = image.scaled(maxWidth, maxHeight, Qt::KeepAspectRatio, Qt::SmoothTransformation);
	return image;
}

/* Only the pixels: without texts (metadata) of the original file */
QImage plainPixels(const QImage &image, bool alpha)
{
	QImage plain(image.size(), alpha ? QImage::Format_ARGB32 : QImage::Format_RGB32);
	plain.fill(alpha ? Qt::transparent : Qt::white);
	QPainter painter(&plain);
	painter.drawImage(QRect(QPoint(0, 0), image.size()), image);
	return plain;
}

/* The file to share for an image (already fitted): PNG when wanted and small
 * enough (sharp text in screenshots), else JPEG of at most SHARE_MAX_BYTES */
QByteArray encodeShared(const QImage &image, bool preferPng, QString &ext)
{
	QByteArray bytes;
	if (preferPng)
	{
		QBuffer buffer(&bytes);
		buffer.open(QIODevice::WriteOnly);
		/* default compression: a quality of 90 is nearly uncompressed */
		if (plainPixels(image, image.hasAlphaChannel()).save(&buffer, "PNG") && bytes.size() <= SHARE_MAX_BYTES)
		{
			ext = QStringLiteral("png");
			return bytes;
		}
	}

	const QImage rgb = plainPixels(image, false);
	for (int quality = 90; quality >= 40; quality -= 10)
	{
		bytes.clear();
		QBuffer buffer(&bytes);
		buffer.open(QIODevice::WriteOnly);
		if (!rgb.save(&buffer, "JPG", quality))
			return QByteArray();
		if (bytes.size() <= SHARE_MAX_BYTES)
			break;
	}
	ext = QStringLiteral("jpg");
	return bytes;
}

} // namespace

/*********************************************************************************
 * Setup
 *********************************************************************************/

WikiMediaCache *WikiMediaCache::instance()
{
	static QPointer<WikiMediaCache> cache;
	if (!cache)
		cache = new WikiMediaCache(qApp);
	return cache;
}

WikiMediaCache::WikiMediaCache(QObject *parent)
	: QObject(parent)
	, mIndex(nullptr)
	, mDownloadTimer(new QTimer(this))
	, mCleanUpTimer(new QTimer(this))
	, mFollowedKnown(false)
	, mShared(false)
	, mCleaning(false)
{
	QDir().mkpath(cacheDir());
	mIndex = new QSettings(QFileInfo(cacheDir()).absolutePath() + "/mediacache.ini", QSettings::IniFormat, this);

	/* full images shown in pages, as data: URIs (cost in characters) */
	mDisplayCache.setMaxCost(64 * 1024 * 1024);

	mDownloadTimer->setInterval(DOWNLOAD_CHECK_MS);
	connect(mDownloadTimer, &QTimer::timeout, this, &WikiMediaCache::checkDownloads);

	mCleanUpTimer->setInterval(CLEANUP_INTERVAL_MS);
	connect(mCleanUpTimer, &QTimer::timeout, this, &WikiMediaCache::cleanUp);
	mCleanUpTimer->start();
	QTimer::singleShot(CLEANUP_FIRST_MS, this, &WikiMediaCache::cleanUp);

	ensureShared();
}

QString WikiMediaCache::cacheDir() const
{
	/* per node: the shared folder belongs to this location */
	return QDir::cleanPath(QString::fromUtf8(RsAccounts::AccountDirectory().c_str()) + "/RsWiki/mediacache");
}

void WikiMediaCache::ensureShared()
{
	if (mShared || !rsFiles)
		return;

	const QString dir = QDir::cleanPath(QDir::fromNativeSeparators(cacheDir()));
#ifdef Q_OS_WIN
	const Qt::CaseSensitivity cs = Qt::CaseInsensitive;
#else
	const Qt::CaseSensitivity cs = Qt::CaseSensitive;
#endif

	std::list<SharedDirInfo> dirs;
	rsFiles->getSharedDirectories(dirs);
	for (const SharedDirInfo &info : dirs)
	{
		const QString shared = QDir::cleanPath(QDir::fromNativeSeparators(QString::fromUtf8(info.filename.c_str())));
		if (shared.compare(dir, cs) == 0)
		{
			mShared = true;
			return;
		}
	}

	/* Anonymous download and search: readers fetch the images over turtle
	 * tunnels by hash, and the clean-up counts the sources with a search.
	 * Not browsable: the folder is not listed to friends. */
	SharedDirInfo info;
	info.filename = QDir::toNativeSeparators(dir).toUtf8().constData();
	info.virtualname = "RsWiki media";
	info.shareflags = DIR_FLAGS_ANONYMOUS_DOWNLOAD | DIR_FLAGS_ANONYMOUS_SEARCH;
	mShared = rsFiles->addSharedDirectory(info);
}

/*********************************************************************************
 * Adding images
 *********************************************************************************/

QString WikiMediaCache::addImage(const QImage &image, const QString &filePath, const QString &alt,
                                 const RsGxsGroupId &groupId)
{
	QByteArray bytes;
	QString ext;

	if (!filePath.isEmpty())
	{
		QImageReader reader(filePath);
		const QString format = QString::fromLatin1(reader.format()).toLower();
		QFile file(filePath);
		if (!format.isEmpty() && file.open(QIODevice::ReadOnly))
		{
			bytes = file.readAll();
			ext = format;
		}
	}

	return storeImage(bytes, ext, image, alt, groupId);
}

QString WikiMediaCache::storeImage(QByteArray bytes, QString ext, const QImage &image, const QString &alt,
                                   const RsGxsGroupId &groupId)
{
	QImage full = image;
	if (!bytes.isEmpty())
	{
		QBuffer buffer(&bytes);
		buffer.open(QIODevice::ReadOnly);
		QImageReader reader(&buffer);
		full = readFitted(reader, SHARE_MAX_WIDTH, SHARE_MAX_HEIGHT);
	}
	else if (full.width() > SHARE_MAX_WIDTH || full.height() > SHARE_MAX_HEIGHT)
		full = full.scaled(SHARE_MAX_WIDTH, SHARE_MAX_HEIGHT, Qt::KeepAspectRatio, Qt::SmoothTransformation);
	if (full.isNull())
		return QString();

	/* always encoded again: PNG for screenshots, JPEG for photos */
	const bool lossy = (ext == "jpg" || ext == "jpeg" || ext == "webp");
	bytes = encodeShared(full, !lossy, ext);
	if (bytes.isEmpty())
		return QString();

	/* RetroShare's file hash is the SHA1 of the content */
	const QString hash = QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha1).toHex());
	const QString name = hash + QLatin1Char('.') + ext;
	const QString path = cacheDir() + QLatin1Char('/') + name;

	if (!QFileInfo::exists(path))
	{
		QDir().mkpath(cacheDir());
		QFile out(path);
		if (!out.open(QIODevice::WriteOnly) || out.write(bytes) != bytes.size())
		{
			out.remove();
			return QString();
		}
	}

	const QString previewSrc = previewData(full, PREVIEW_MAX_WIDTH, PREVIEW_MAX_HEIGHT, PREVIEW_MAX_BYTES);
	if (previewSrc.isEmpty())
		return QString();

	/* ours: never removed by the clean-up */
	mIndex->beginGroup(hash);
	mIndex->setValue(KEY_OWN, true);
	mIndex->setValue(KEY_ADDED, QDateTime::currentSecsSinceEpoch());
	mIndex->endGroup();
	noteUse(hash, groupId, false);

	/* shared right away (the folder scan takes a while) */
	if (rsFiles)
	{
		ensureShared();
		rsFiles->ExtraFileHash(QDir::toNativeSeparators(path).toUtf8().constData(), 30 * 24 * 3600, RS_FILE_REQ_ANONYMOUS_ROUTING);
		rsFiles->ForceDirectoryCheck(true);
	}

	const QString link = RetroShareLink::createFile(name, quint64(bytes.size()), hash).toString();
	return QString("[![%1](<%2>)](<%3>)").arg(plainAlt(alt), previewSrc, link);
}

QString WikiMediaCache::previewData(const QImage &full, int maxWidth, int maxHeight, int maxBytes)
{
	/* A small JPEG, also for images with transparency (on white): previews
	 * are what fills the page (about 199 KB), so each stays below
	 * PREVIEW_MAX_BYTES (about 12 KB as base64) */
	QImage scaled = full;
	if (scaled.width() > maxWidth || scaled.height() > maxHeight)
		scaled = scaled.scaled(maxWidth, maxHeight, Qt::KeepAspectRatio, Qt::SmoothTransformation);

	QByteArray bytes;
	for (int attempt = 0; attempt < 4 && !scaled.isNull(); ++attempt)
	{
		QImage rgb(scaled.size(), QImage::Format_RGB32);
		rgb.fill(Qt::white);
		{
			QPainter painter(&rgb);
			painter.drawImage(0, 0, scaled);
		}

		for (int quality = 75; quality >= 25; quality -= 10)
		{
			bytes.clear();
			QBuffer buffer(&bytes);
			buffer.open(QIODevice::WriteOnly);
			if (rgb.save(&buffer, "JPG", quality) && bytes.size() <= maxBytes)
				return QStringLiteral("data:image/jpeg;base64,") + QString::fromLatin1(bytes.toBase64());
		}

		/* still too big: smaller */
		scaled = scaled.scaled(scaled.width() * 7 / 10, scaled.height() * 7 / 10, Qt::KeepAspectRatio, Qt::SmoothTransformation);
	}
	return bytes.isEmpty() ? QString() : QStringLiteral("data:image/jpeg;base64,") + QString::fromLatin1(bytes.toBase64());
}

QString WikiMediaCache::convertEmbeddedImages(const QString &markdown, const RsGxsGroupId &groupId, int *converted)
{
	int count = 0;

	/* 1. images embedded in the page (written before the media cache) */
	static const QRegularExpression embeddedRe(QStringLiteral(
		"!\\[([^\\]\\n]*)\\]\\(<?data:image/([A-Za-z0-9.+-]+);base64,([A-Za-z0-9+/=]{%1,})>?(?:[ \\t]+\"[^\"\\n]*\")?\\)")
		.arg(CONVERT_MIN_BASE64));

	QString result;
	int last = 0;
	QRegularExpressionMatchIterator it = embeddedRe.globalMatch(markdown);
	while (it.hasNext())
	{
		const QRegularExpressionMatch match = it.next();

		/* already the preview of a media link: "[![alt](data)](retroshare://file...)" */
		if (match.capturedStart() > 0 && markdown.at(match.capturedStart() - 1) == QLatin1Char('['))
			continue;

		const QByteArray bytes = QByteArray::fromBase64(match.captured(3).toLatin1());
		QString ext = match.captured(2).toLower();
		const QString media = storeImage(bytes, ext, QImage(), match.captured(1), groupId);
		if (media.isEmpty())
			continue;

		result += markdown.mid(last, match.capturedStart() - last);
		result += media;
		last = match.capturedEnd();
		++count;
	}
	QString text = (last == 0) ? markdown : result + markdown.mid(last);

	/* 2. media links with a big preview (made by an earlier version) */
	result.clear();
	last = 0;
	it = mediaLinkRe().globalMatch(text);
	while (it.hasNext())
	{
		const QRegularExpressionMatch match = it.next();
		if (match.capturedLength(1) <= CONVERT_MAX_PREVIEW_CHARS)
			continue;

		Media mediaInfo;
		if (!parseMediaLink(match.captured(2), mediaInfo))
			continue;

		const QImage image = previewSource(mediaInfo.hash, match.captured(1));
		const QString preview = previewData(image, PREVIEW_MAX_WIDTH, PREVIEW_MAX_HEIGHT, PREVIEW_MAX_BYTES);
		if (preview.isEmpty() || preview.size() >= match.capturedLength(1))
			continue;

		result += text.mid(last, match.capturedStart(1) - last);
		result += preview;
		last = match.capturedEnd(1);
		++count;
	}
	if (last != 0)
		text = result + text.mid(last);

	if (converted)
		*converted = count;
	return text;
}

QImage WikiMediaCache::previewSource(const QString &hash, const QString &previewUri) const
{
	QImage image;
	const QString path = localFile(hash);
	if (!path.isEmpty())
		image.load(path);
	if (image.isNull())
		image = QImage::fromData(QByteArray::fromBase64(previewUri.mid(previewUri.indexOf(QLatin1Char(',')) + 1).toLatin1()));
	return image;
}

QString WikiMediaCache::fitPreviews(const QString &markdown, int maxBytes)
{
	/* smaller and smaller previews: the page keeps every image link */
	struct Step { int width, height, bytes; };
	static const Step steps[] = { { 240, 180, 6000 }, { 160, 120, 3500 }, { 120, 90, 2000 }, { 80, 60, 1200 } };

	QString text = markdown;
	for (const Step &step : steps)
	{
		if (text.toUtf8().size() <= maxBytes)
			break;

		QString result;
		int last = 0;
		QRegularExpressionMatchIterator it = mediaLinkRe().globalMatch(text);
		while (it.hasNext())
		{
			const QRegularExpressionMatch match = it.next();
			Media media;
			if (!parseMediaLink(match.captured(2), media))
				continue;

			const QString preview = previewData(previewSource(media.hash, match.captured(1)),
			                                    step.width, step.height, step.bytes);
			if (preview.isEmpty() || preview.size() >= match.capturedLength(1))
				continue;

			result += text.mid(last, match.capturedStart(1) - last);
			result += preview;
			last = match.capturedEnd(1);
		}
		if (last != 0)
			text = result + text.mid(last);
	}
	return text;
}

/*********************************************************************************
 * Showing pages
 *********************************************************************************/

QList<WikiMediaCache::Media> WikiMediaCache::mediaLinks(const QString &markdown)
{
	QList<Media> result;
	QRegularExpressionMatchIterator it = mediaLinkRe().globalMatch(markdown);
	while (it.hasNext())
	{
		Media media;
		if (parseMediaLink(it.next().captured(2), media))
			result << media;
	}
	return result;
}

QString WikiMediaCache::resolve(const QString &markdown, const RsGxsGroupId &groupId, bool download)
{
	QString result;
	int last = 0;

	QRegularExpressionMatchIterator it = mediaLinkRe().globalMatch(markdown);
	while (it.hasNext())
	{
		const QRegularExpressionMatch match = it.next();
		Media media;
		if (!parseMediaLink(match.captured(2), media))
			continue;

		const QString path = localFile(media.hash);
		if (path.isEmpty())
		{
			if (download)
				requestDownload(media, groupId);
			continue;   /* the preview stays until the image is here */
		}

		const QString data = displayData(media.hash, path);
		if (data.isEmpty())
			continue;

		result += markdown.mid(last, match.capturedStart(1) - last);
		result += data;
		last = match.capturedEnd(1);
		noteUse(media.hash, groupId, true);
	}

	if (last == 0)
		return markdown;
	result += markdown.mid(last);
	return result;
}

QString WikiMediaCache::localFile(const QString &hash) const
{
	if (!isHash(hash))
		return QString();

	const QDir dir(cacheDir());
	const QStringList found = dir.entryList(QStringList(hash + ".*"), QDir::Files);
	if (!found.isEmpty())
		return dir.filePath(found.first());

	/* or anywhere else on this node, e.g. a shared or downloaded file */
	FileInfo info;
	if (rsFiles && rsFiles->alreadyHaveFile(RsFileHash(hash.toStdString()), info))
	{
		const QString path = QString::fromUtf8(info.path.c_str());
		if (QFileInfo(path).isFile())
			return path;
	}
	return QString();
}

QString WikiMediaCache::displayData(const QString &hash, const QString &path)
{
	if (const QString *cached = mDisplayCache.object(hash))
		return *cached;

	QImageReader reader(path);
	reader.setAutoTransform(true);
	const QSize size = reader.size();
	const QByteArray format = reader.format().toLower();

	/* a photo turned by 90 degrees (EXIF) is encoded again, upright */
	const bool fits = size.width() <= DISPLAY_MAX_WIDTH && size.height() <= DISPLAY_MAX_HEIGHT
	                  && reader.transformation() == QImageIOHandler::TransformationNone;

	/* Markdown keeps data: images of these types only */
	static const QList<QByteArray> kept = { "png", "jpeg", "jpg", "gif", "webp" };

	QByteArray bytes;
	QByteArray mime;
	if (size.isValid() && fits && kept.contains(format)
	        && QFileInfo(path).size() <= DISPLAY_MAX_BYTES)
	{
		QFile file(path);
		if (file.open(QIODevice::ReadOnly))
			bytes = file.readAll();
		mime = (format == "jpg") ? QByteArray("jpeg") : format;
	}

	if (bytes.isEmpty())
	{
		const QImage image = readFitted(reader, DISPLAY_MAX_WIDTH, DISPLAY_MAX_HEIGHT);
		if (image.isNull())
			return QString();

		/* screenshots (PNG) stay PNG, JPEG would blur their text. Default
		 * compression: a quality of 90 means nearly uncompressed for PNG */
		const bool alpha = image.hasAlphaChannel();
		bool png = alpha || format == "png";
		if (png)
		{
			QBuffer buffer(&bytes);
			buffer.open(QIODevice::WriteOnly);
			if (!image.save(&buffer, "PNG"))
				return QString();
			png = alpha || bytes.size() <= DISPLAY_MAX_BYTES;
		}
		if (!png)
		{
			bytes.clear();
			QBuffer buffer(&bytes);
			buffer.open(QIODevice::WriteOnly);
			if (!image.save(&buffer, "JPG", 90))
				return QString();
		}
		mime = png ? "png" : "jpeg";
	}

	const QString data = QStringLiteral("data:image/") + QString::fromLatin1(mime) + QStringLiteral(";base64,")
	                     + QString::fromLatin1(bytes.toBase64());
	mDisplayCache.insert(hash, new QString(data), int(qMin<qint64>(data.size(), INT_MAX)));
	return data;
}

void WikiMediaCache::noteUse(const QString &hash, const RsGxsGroupId &groupId, bool opened)
{
	mIndex->beginGroup(hash);

	if (!groupId.isNull())
	{
		QStringList wikis = mIndex->value(KEY_WIKIS).toStringList();
		if (!wikis.contains(groupKey(groupId)))
		{
			wikis << groupKey(groupId);
			mIndex->setValue(KEY_WIKIS, wikis);
		}
	}
	if (!mIndex->contains(KEY_ADDED))
		mIndex->setValue(KEY_ADDED, QDateTime::currentSecsSinceEpoch());
	if (opened)
	{
		mIndex->setValue(KEY_LAST_OPEN, QDateTime::currentSecsSinceEpoch());
		mIndex->setValue(KEY_OPEN_COUNT, mIndex->value(KEY_OPEN_COUNT, 0).toInt() + 1);
	}

	mIndex->endGroup();
}

/*********************************************************************************
 * Downloads
 *********************************************************************************/

void WikiMediaCache::requestDownload(const Media &media, const RsGxsGroupId &groupId)
{
	noteUse(media.hash, groupId, false);

	if (mPending.contains(media.hash) || !rsFiles)
		return;

	ensureShared();

	/* into the shared folder: readers become sources too */
	const std::list<RsPeerId> sources;
	rsFiles->FileRequest(mediaFileName(media.hash, media.name).toUtf8().constData(),
	                     RsFileHash(media.hash.toStdString()), media.size,
	                     QDir::toNativeSeparators(cacheDir()).toUtf8().constData(),
	                     RS_FILE_REQ_ANONYMOUS_ROUTING, sources);

	mPending.insert(media.hash);
	if (!mDownloadTimer->isActive())
		mDownloadTimer->start();
}

void WikiMediaCache::checkDownloads()
{
	const QSet<QString> pending = mPending;
	for (const QString &hash : pending)
	{
		if (localFile(hash).isEmpty())
			continue;

		mPending.remove(hash);
		emit mediaArrived(hash);
	}

	if (mPending.isEmpty())
		mDownloadTimer->stop();
}

void WikiMediaCache::setFollowedGroups(const std::set<RsGxsGroupId> &groups)
{
	mFollowed = groups;
	mFollowedKnown = true;
}

/*********************************************************************************
 * Mirror
 *********************************************************************************/

bool WikiMediaCache::isMirrored(const RsGxsGroupId &groupId) const
{
	return mIndex->value("settings/mirrored").toStringList().contains(groupKey(groupId));
}

void WikiMediaCache::setMirrored(const RsGxsGroupId &groupId, bool mirrored)
{
	QStringList list = mIndex->value("settings/mirrored").toStringList();
	list.removeAll(groupKey(groupId));
	if (mirrored)
		list << groupKey(groupId);
	mIndex->setValue("settings/mirrored", list);
}

void WikiMediaCache::mirror(const RsGxsGroupId &groupId, const std::vector<RsWikiSnapshot> &pages)
{
	if (!isMirrored(groupId))
		return;

	for (const RsWikiSnapshot &page : pages)
	{
		for (const Media &media : mediaLinks(QString::fromUtf8(page.mPage.c_str())))
		{
			if (localFile(media.hash).isEmpty())
				requestDownload(media, groupId);
			else
				noteUse(media.hash, groupId, false);
		}
	}
}

/*********************************************************************************
 * Clean-up
 *********************************************************************************/

int WikiMediaCache::sizeLimitMB() const
{
	return mIndex->value("settings/sizeLimitMB", DEFAULT_SIZE_LIMIT_MB).toInt();
}

void WikiMediaCache::setSizeLimitMB(int mb)
{
	mIndex->setValue("settings/sizeLimitMB", mb);
}

int WikiMediaCache::keepDays() const
{
	return mIndex->value("settings/keepDays", DEFAULT_KEEP_DAYS).toInt();
}

void WikiMediaCache::setKeepDays(int days)
{
	mIndex->setValue("settings/keepDays", days);
}

qint64 WikiMediaCache::usedBytes() const
{
	qint64 total = 0;
	for (const QFileInfo &fi : QDir(cacheDir()).entryInfoList(QDir::Files))
		total += fi.size();
	return total;
}

int WikiMediaCache::fileCount() const
{
	return QDir(cacheDir()).entryList(QDir::Files).size();
}

void WikiMediaCache::cleanUp()
{
	if (mCleaning)
		return;
	mCleaning = true;

	mUnneeded.clear();
	mCandidates.clear();
	mSources.clear();

	const qint64 now = QDateTime::currentSecsSinceEpoch();
	const qint64 maxAge = qint64(keepDays()) * 24 * 3600;
	const qint64 limit = qint64(sizeLimitMB()) * 1024 * 1024;
	const QStringList mirrored = mIndex->value("settings/mirrored").toStringList();

	struct Entry
	{
		QString path;
		qint64 size;
		qint64 lastUsed;
		int opened;
	};
	std::vector<Entry> others;
	qint64 total = 0;

	for (const QFileInfo &fi : QDir(cacheDir()).entryInfoList(QDir::Files))
	{
		const QString hash = fi.completeBaseName();
		if (!isHash(hash))
			continue;   /* not ours: left alone */

		total += fi.size();
		if (mPending.contains(hash))
			continue;

		mIndex->beginGroup(hash);
		const bool own = mIndex->value(KEY_OWN, false).toBool();
		const QStringList wikis = mIndex->value(KEY_WIKIS).toStringList();
		const qint64 added = mIndex->value(KEY_ADDED, fi.lastModified().toSecsSinceEpoch()).toLongLong();
		const qint64 lastOpened = mIndex->value(KEY_LAST_OPEN, 0).toLongLong();
		const int opened = mIndex->value(KEY_OPEN_COUNT, 0).toInt();
		mIndex->endGroup();

		if (own)
			continue;

		bool keepMirror = false;
		bool followed = false;
		for (const QString &wiki : wikis)
		{
			keepMirror = keepMirror || mirrored.contains(wiki);
			followed = followed || mFollowed.count(RsGxsGroupId(wiki.toStdString())) > 0;
		}
		if (keepMirror)
			continue;

		/* a wiki we left: nobody here needs it */
		if (mFollowedKnown && !wikis.isEmpty() && !followed)
		{
			mUnneeded << fi.filePath();
			total -= fi.size();
			continue;
		}

		const qint64 lastUsed = qMax(added, lastOpened);
		if (now - lastUsed > maxAge)
		{
			mCandidates << fi.filePath();
			total -= fi.size();
			continue;
		}

		others.push_back({ fi.filePath(), fi.size(), lastUsed, opened });
	}

	/* over the limit: the least used first */
	if (total > limit)
	{
		std::sort(others.begin(), others.end(), [](const Entry &a, const Entry &b)
		{
			if (a.opened != b.opened)
				return a.opened < b.opened;
			return a.lastUsed < b.lastUsed;
		});
		for (const Entry &entry : others)
		{
			if (total <= limit)
				break;
			mCandidates << entry.path;
			total -= entry.size;
		}
	}

	while (mCandidates.size() > MAX_SOURCE_SEARCHES)
		mCandidates.removeLast();   /* next run */

	if (mCandidates.isEmpty() || !rsFiles)
	{
		mCandidates.clear();
		finishCleanUp();
		return;
	}

	/* How many other nodes have each candidate: a file search for its name
	 * (the hash), answered from their shared folders */
	QPointer<WikiMediaCache> self(this);
	for (const QString &path : mCandidates)
	{
		const QString hash = QFileInfo(path).completeBaseName();
		mSources[hash] = 0;
		rsFiles->turtleSearchRequest(hash.toStdString(),
			[self, hash](const std::vector<TurtleFileInfoV2> &results)
			{
				int found = 0;
				for (const TurtleFileInfoV2 &info : results)
				{
					if (QString::fromStdString(info.fHash.toStdString()) == hash)
						++found;
				}
				if (found == 0)
					return;

				RsQThreadUtils::postToObject([self, hash, found]()
				{
					if (self && self->mSources.contains(hash))
						self->mSources[hash] += found;
				}, qApp);
			},
			SOURCE_SEARCH_SECONDS);
	}

	QTimer::singleShot((SOURCE_SEARCH_SECONDS + 15) * 1000, this, &WikiMediaCache::finishCleanUp);
}

void WikiMediaCache::finishCleanUp()
{
	QStringList remove = mUnneeded;
	for (const QString &path : mCandidates)
	{
		/* kept while few other nodes have it */
		if (mSources.value(QFileInfo(path).completeBaseName(), 0) >= MIN_OTHER_SOURCES)
			remove << path;
	}

	int removed = 0;
	for (const QString &path : remove)
	{
		const QString hash = QFileInfo(path).completeBaseName();
		if (mPending.contains(hash))
			continue;
		if (QFile::remove(path))
		{
			mIndex->remove(hash);
			mDisplayCache.remove(hash);
			++removed;
		}
	}

	mUnneeded.clear();
	mCandidates.clear();
	mSources.clear();
	mCleaning = false;

	if (removed > 0 && rsFiles)
		rsFiles->ForceDirectoryCheck(true);

	emit cleanUpFinished(removed);
}

} // namespace rswiki
