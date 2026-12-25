/*******************************************************************************
 * plugins/RsWiki/gui/WikiMediaCache.h                                         *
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

#ifndef RSWIKI_MEDIA_CACHE_H
#define RSWIKI_MEDIA_CACHE_H

#include <QCache>
#include <QHash>
#include <QList>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>

#include <set>
#include <vector>

#include <retroshare/rsgxsifacetypes.h>

class QImage;
class QSettings;
class QTimer;

namespace rswiki {

class RsWikiSnapshot;

/*
 * Images of wiki pages, shared over RetroShare's file transfer.
 *
 * A wiki page is one GXS message (about 199 KB at most), too small for many
 * embedded images. So an image added to a page is made smaller (at most
 * 800x600 and about 200 KB) and stored in the media cache folder, which is
 * shared (anonymous download and search), and the page only gets a small
 * preview linking to the file:
 *
 *     [![alt](<data:image/jpeg;base64,PREVIEW>)](<retroshare://file?name=HASH.jpg&size=..&hash=HASH>)
 *
 * When a page is shown, missing images are downloaded into the same folder
 * (so readers share them too) and replace the previews once they are there.
 * A clean-up removes images nobody needs any more, see cleanUp().
 */
class WikiMediaCache : public QObject
{
	Q_OBJECT

public:
	static WikiMediaCache *instance();

	/* A media link found in a page */
	struct Media
	{
		QString name;
		quint64 size = 0;
		QString hash;    /* SHA1, as RetroShare's file hash */
	};

	QString cacheDir() const;

	/* Stores the image (from the file at filePath, else the given one) in the
	 * cache, resized for sharing, and returns the Markdown for the page: a
	 * preview linking to the file. Empty on error. */
	QString addImage(const QImage &image, const QString &filePath, const QString &alt,
	                 const RsGxsGroupId &groupId);

	/* Moves images embedded in the page into the cache (and makes old big
	 * previews small), so the page fits again. converted: how many. */
	QString convertEmbeddedImages(const QString &markdown, const RsGxsGroupId &groupId, int *converted = nullptr);

	/* Makes the previews of the page smaller, step by step, until the page
	 * fits in maxBytes (UTF-8); returns it unchanged when it already fits */
	QString fitPreviews(const QString &markdown, int maxBytes);

	/* The media links of a page */
	static QList<Media> mediaLinks(const QString &markdown);

	/* The page's Markdown with the previews replaced by the full images that
	 * are here; the missing ones are downloaded when download is true */
	QString resolve(const QString &markdown, const RsGxsGroupId &groupId, bool download = true);

	/* Full path of the image when it is here, else empty */
	QString localFile(const QString &hash) const;
	bool isDownloading(const QString &hash) const { return mPending.contains(hash); }

	/* Wikis we follow: images of other wikis are removed by the clean-up */
	void setFollowedGroups(const std::set<RsGxsGroupId> &groups);

	/* Mirror: keep every image of the wiki here */
	bool isMirrored(const RsGxsGroupId &groupId) const;
	void setMirrored(const RsGxsGroupId &groupId, bool mirrored);
	void mirror(const RsGxsGroupId &groupId, const std::vector<RsWikiSnapshot> &pages);

	/* Clean-up settings */
	int sizeLimitMB() const;
	void setSizeLimitMB(int mb);
	int keepDays() const;
	void setKeepDays(int days);
	qint64 usedBytes() const;
	int fileCount() const;

public slots:
	/*
	 * Removes images that are not needed any more:
	 *  - never our own images, nor those of mirrored wikis
	 *  - images of wikis we no longer follow
	 *  - images not opened for keepDays(), and the least used ones while the
	 *    cache is over sizeLimitMB()
	 * except when few other nodes have them (a file search counts the sources):
	 * those are kept, so the image does not get lost.
	 */
	void cleanUp();

signals:
	/* a downloaded image is here now */
	void mediaArrived(const QString &hash);
	void cleanUpFinished(int removedFiles);

private slots:
	void checkDownloads();

private:
	explicit WikiMediaCache(QObject *parent = nullptr);

	void ensureShared();
	/* stores the image (from bytes, else image) resized for sharing and returns
	 * the page Markdown: preview linked to the file */
	QString storeImage(QByteArray bytes, QString ext, const QImage &image, const QString &alt,
	                   const RsGxsGroupId &groupId);
	static QString previewData(const QImage &full, int maxWidth, int maxHeight, int maxBytes);
	/* the image behind a preview: the full image when it is here, else the
	 * preview itself (data: URI) */
	QImage previewSource(const QString &hash, const QString &previewUri) const;
	void requestDownload(const Media &media, const RsGxsGroupId &groupId);
	QString displayData(const QString &hash, const QString &path);
	void noteUse(const QString &hash, const RsGxsGroupId &groupId, bool opened);
	void finishCleanUp();

	QSettings *mIndex;   /* per image: own, wikis, added, last opened, opened count */
	QTimer *mDownloadTimer;
	QTimer *mCleanUpTimer;
	QSet<QString> mPending;                 /* hashes being downloaded */
	QCache<QString, QString> mDisplayCache; /* hash -> data: URI of the full image */
	std::set<RsGxsGroupId> mFollowed;
	bool mFollowedKnown;
	bool mShared;

	/* clean-up in progress: candidates waiting for their source count */
	QHash<QString, int> mSources;
	QStringList mCandidates;
	QStringList mUnneeded;   /* removed without asking for sources */
	bool mCleaning;
};

} // namespace rswiki

#endif // RSWIKI_MEDIA_CACHE_H
