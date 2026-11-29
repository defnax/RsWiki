/*******************************************************************************
 * plugins/RsWiki/gui/WikiMediaDialog.cpp                                      *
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

#include "WikiMediaDialog.h"
#include "WikiMediaCache.h"

#include <QDesktopServices>
#include <QDir>
#include <QLocale>
#include <QUrl>

namespace rswiki {

WikiMediaDialog::WikiMediaDialog(QWidget *parent)
	: QDialog(parent)
{
	ui.setupUi(this);

	WikiMediaCache *cache = WikiMediaCache::instance();
	ui.folderLabel->setText(QDir::toNativeSeparators(cache->cacheDir()));
	ui.limitSpinBox->setValue(cache->sizeLimitMB());
	ui.keepSpinBox->setValue(cache->keepDays());
	updateUsage();

	connect(ui.limitSpinBox, QOverload<int>::of(&QSpinBox::valueChanged), cache, &WikiMediaCache::setSizeLimitMB);
	connect(ui.keepSpinBox, QOverload<int>::of(&QSpinBox::valueChanged), cache, &WikiMediaCache::setKeepDays);
	connect(ui.openFolderButton, &QPushButton::clicked, this, &WikiMediaDialog::openFolder);
	connect(ui.cleanUpButton, &QPushButton::clicked, this, &WikiMediaDialog::cleanUpNow);
	connect(cache, &WikiMediaCache::cleanUpFinished, this, &WikiMediaDialog::cleanUpFinished);
}

void WikiMediaDialog::updateUsage()
{
	WikiMediaCache *cache = WikiMediaCache::instance();
	ui.usedLabel->setText(tr("%1 in %n image(s)", "", cache->fileCount())
		.arg(QLocale().formattedDataSize(cache->usedBytes())));
}

void WikiMediaDialog::openFolder()
{
	QDesktopServices::openUrl(QUrl::fromLocalFile(WikiMediaCache::instance()->cacheDir()));
}

void WikiMediaDialog::cleanUpNow()
{
	ui.cleanUpButton->setEnabled(false);
	ui.statusLabel->setText(tr("Cleaning up: asking the network how many other nodes have the images (about a minute)…"));
	WikiMediaCache::instance()->cleanUp();
}

void WikiMediaDialog::cleanUpFinished(int removedFiles)
{
	ui.cleanUpButton->setEnabled(true);
	ui.statusLabel->setText(tr("%n image(s) removed.", "", removedFiles));
	updateUsage();
}

} // namespace rswiki
