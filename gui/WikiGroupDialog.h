/*******************************************************************************
 * plugins/RsWiki/gui/WikiGroupDialog.h                                        *
 *                                                                             *
 * Copyright 2012-2013 by Robert Fernie     <retroshare.project@gmail.com>     *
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

#ifndef _WIKI_GROUP_DIALOG_H
#define _WIKI_GROUP_DIALOG_H

#include <QGroupBox>
#include <QTreeWidget>
#include <QPushButton>

#include "gui/gxs/GxsGroupDialog.h"
#include "interface/rsWiki.h"

#include "ui_RsWikiModeratorsWidget.h"

namespace rswiki {

class WikiGroupDialog : public GxsGroupDialog
{
	Q_OBJECT

public:
	WikiGroupDialog(QWidget *parent);
	WikiGroupDialog(Mode mode, const RsGxsGroupId& groupId, QWidget *parent = NULL);
	~WikiGroupDialog();

protected:
	virtual void initUi() override;
	virtual QPixmap serviceImage() override;
	virtual bool service_createGroup(RsGroupMetaData &meta) override;
	virtual bool service_updateGroup(const RsGroupMetaData &editedMeta) override;
	virtual bool service_loadGroup(const RsGxsGenericGroupData *data, Mode mode, QString &description) override;

	/* Loading the group data. Older RetroShare calls service_getGroupData(),
	 * newer RetroShare asks service_groupDataLoader() for a function it runs
	 * in a worker thread. Both are declared without "override", so the plugin
	 * builds against either version: each one overrides where it exists. */
	virtual bool service_getGroupData(const RsGxsGroupId &groupId, RsGxsGenericGroupData *&data);
	virtual bool (*service_groupDataLoader() const)(const RsGxsGroupId &groupId, RsGxsGenericGroupData *&data);
	static bool loadGroupData(const RsGxsGroupId &groupId, RsGxsGenericGroupData *&data);

private:
	void loadModerators(const RsGxsGroupId &groupId);
	void addModeratorToList(const RsGxsId &gxsId);
	void updateModeratorControls();
	void updateModeratorsLabel(const std::list<RsGxsId> &moderators);
	void handleEvent_main_thread(std::shared_ptr<const RsEvent> event);

private slots:
	void addModerator();
	void removeModerator();

private:
    RsWikiCollection mGrp;
	RsGxsGroupId mCurrentGroupId;
	RsGroupMetaData mGroupMeta;

	/* Moderators box injected into GxsGroupDialog, from WikiModeratorsWidget.ui */
	::Ui::RsWikiModeratorsWidget mModeratorsUi;
	QWidget *mModeratorsWidget = nullptr;
	QTreeWidget *mModeratorsList = nullptr;
	QPushButton *mAddModeratorButton = nullptr;
	QPushButton *mRemoveModeratorButton = nullptr;

	RsEventsHandlerId_t mEventHandlerId;
};

} // namespace rswiki

#endif
