/*******************************************************************************
 * plugins/RsWiki/gui/WikiUserNotify.cpp                                       *
 *                                                                             *
 * Copyright 2014-2026 Retroshare Team <retroshare.project@gmail.com>          *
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

#include "retroshare/rsgxsifacehelper.h"
#include "retroshare/rsgxsifacetypes.h"
#include "interface/rsWiki.h"
#include "WikiUserNotify.h"
#include "gui/MainWindow.h"
#include "gui/common/FilesDefs.h"
#include "util/qtthreadsutils.h"
#include "util/rsthreads.h"

#include <QApplication>
#include <QPointer>

namespace rswiki {

WikiUserNotify::WikiUserNotify(RsGxsIfaceHelper *ifaceImpl, MainPage *page, QObject *parent) :
    UserNotify(parent), mInterface(ifaceImpl), mPage(page), mNewCount(0)
{
}

bool WikiUserNotify::hasSetting(QString *name, QString *group)
{
	if (name) *name = tr("RsWiki");
	if (group) *group = "RsWiki";

	return true;
}

void WikiUserNotify::startUpdate()
{
	mNewCount = 0;

	QPointer<WikiUserNotify> self(this);
	RsGxsIfaceHelper *iface = mInterface;
	RsWiki *wiki = rsWiki;   /* cleared at shutdown; the service object stays */

	RsThread::async([self, iface, wiki]()
	{
		unsigned int newCount = 0;
		if (iface)
		{
			GxsServiceStatistic stats;
			// Use the blocking getWikiStatistics method
			if (wiki && wiki->getWikiStatistics(stats))
			{
				// Count unread messages (both thread messages and child messages/comments)
				newCount = stats.mNumThreadMsgsUnread + stats.mNumChildMsgsUnread;
			}
		}

		RsQThreadUtils::postToObject([self, newCount]()
		{
			if (!self)
			{
				return;
			}

			self->mNewCount = newCount;
			self->update();
		}, qApp);   /* not self: it may be null by now, and postToObject() needs an object */
	});
}

unsigned int WikiUserNotify::getNewCount()
{
	return mNewCount;
}

QIcon WikiUserNotify::getIcon()
{
	return FilesDefs::getIconFromQtResourcePath(":/rswiki/images/rswiki.png");
}

QIcon WikiUserNotify::getMainIcon(bool hasNew)
{
	const QString basePath = ":/rswiki/images/rswiki";
	const QString iconPath = basePath + (hasNew ? "-notify" : "") + ".png";
	return FilesDefs::getIconFromQtResourcePath(iconPath);
}

void WikiUserNotify::iconClicked()
{
	/* A plugin page has no MainWindow::Page id: show it by its MainPage */
	if (mPage)
		MainWindow::showWindow(mPage);
}

} // namespace rswiki
