/*******************************************************************************
 * plugins/RsWiki/gui/WikiMediaDialog.h                                        *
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

#ifndef RSWIKI_MEDIA_DIALOG_H
#define RSWIKI_MEDIA_DIALOG_H

#include <QDialog>

#include "ui_RsWikiMediaDialog.h"

/* Settings and state of the wiki images folder (WikiMediaCache).
 * The layout lives in RsWikiMediaDialog.ui. */
namespace rswiki {

class WikiMediaDialog : public QDialog
{
	Q_OBJECT

public:
	explicit WikiMediaDialog(QWidget *parent = nullptr);

private slots:
	void openFolder();
	void cleanUpNow();
	void cleanUpFinished(int removedFiles);
	void updateUsage();

private:
	::Ui::RsWikiMediaDialog ui;
};

} // namespace rswiki

#endif
