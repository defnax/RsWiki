/*******************************************************************************
 * plugins/RsWiki/interface: rsWiki.h                                          *
 *                                                                             *
 * libretroshare: retroshare core library                                      *
 *                                                                             *
 * Copyright 2012-2012 by Robert Fernie <retroshare@lunamutt.com>              *
 *                                                                             *
 * This program is free software: you can redistribute it and/or modify        *
 * it under the terms of the GNU Lesser General Public License as              *
 * published by the Free Software Foundation, either version 3 of the          *
 * License, or (at your option) any later version.                             *
 *                                                                             *
 * This program is distributed in the hope that it will be useful,             *
 * but WITHOUT ANY WARRANTY; without even the implied warranty of              *
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the                *
 * GNU Lesser General Public License for more details.                         *
 *                                                                             *
 * You should have received a copy of the GNU Lesser General Public License    *
 * along with this program. If not, see <https://www.gnu.org/licenses/>.       *
 *                                                                             *
 *******************************************************************************/
#ifndef RSWIKI_PLUGIN_INTERFACE_H
#define RSWIKI_PLUGIN_INTERFACE_H

#include <inttypes.h>
#include <string>
#include <list>
#include <vector>
#include <map>
#include <iostream>

#include "retroshare/rstokenservice.h"
#include "retroshare/rsgxsifacehelper.h"
#include "retroshare/rsevents.h"

namespace rswiki {

/* The plugin runs its own GXS service, separate from the in-core WikiPoos
 * service (RsServiceType::WIKI, 0x0213), so both can be used side by side. */
const uint16_t RS_SERVICE_TYPE_RSWIKI_PLUGIN = 0xc6e5;

/* Name of the dynamic rsEvents type used for this plugin's wiki events
 * (the in-core service uses "GXS_WIKI"). */
#define RSWIKI_EVENT_TYPE_NAME "RSWIKI_PLUGIN"

/* The Main Interface Class - for information about your Peers */
class RsWiki;
extern RsWiki *rsWiki;


/* so the basic idea of Wiki is a set of Collections about subjects.
 *
 * Collection: RS
 *   - page: DHT
 *       - edit
 *           - edit
 *     - official revision. (new version of thread head).
 *
 * A collection will be moderated by it creator - important to prevent stupid changes.
 * We need a way to swap out / replace / fork collections if moderator is rubbish.
 *
 * This should probably be done that the collection level.
 * and enable all the references to be modified.
 *
 * Collection1 (RS DHT)
 *  : Turtle Link: Collection 0x54e4dafc34
 *    - Page 1
 *    - Page 2
 *       - Link to Self:Page 1
 *       - Link to Turtle:Page 1
 *
 *    
 */

#define FLAG_MSG_TYPE_WIKI_SNAPSHOT	0x0001
#define FLAG_MSG_TYPE_WIKI_COMMENT	0x0002

/** Wiki Event Codes */
enum class RsWikiEventCode : uint8_t
{
	UNKNOWN                   = 0x00,
	UPDATED_SNAPSHOT           = 0x01, // Existing page modified
	UPDATED_COLLECTION         = 0x02, // Existing wiki group modified
	NEW_SNAPSHOT               = 0x03, // First-time page creation
	NEW_COLLECTION             = 0x04, // New wiki group creation
	SUBSCRIBE_STATUS_CHANGED   = 0x05, // User subscribed/unsubscribed
	NEW_COMMENT                = 0x06, // New comment added
	READ_STATUS_CHANGED        = 0x07  // Read/unread status changed
};

/** Specific Wiki Event for UI updates */
struct RsGxsWikiEvent : public RsEvent
{
	/* Constructor accepts dynamic event type */
	RsGxsWikiEvent(RsEventType type) : RsEvent(type) {}
	virtual ~RsGxsWikiEvent() override = default;

	RsWikiEventCode mWikiEventCode;
	RsGxsGroupId mWikiGroupId;
	RsGxsMessageId mWikiMsgId;

	void serial_process(RsGenericSerializer::SerializeJob j, RsGenericSerializer::SerializeContext& ctx) override
	{
		RsEvent::serial_process(j, ctx);
		RS_SERIAL_PROCESS(mWikiEventCode);
		RS_SERIAL_PROCESS(mWikiGroupId);
		RS_SERIAL_PROCESS(mWikiMsgId);
	}
};

struct RsWikiCollection: RsGxsGenericGroupData
{
	std::string mDescription;
	std::string mCategory;
	std::string mHashTags;
	// Map of moderator IDs to their termination timestamps (0 means active).
	std::map<RsGxsId, rstime_t> mModeratorTerminationDates;
};

class RsWikiSnapshot
{
public:
	RsMsgMetaData mMeta;
	std::string mPage; 
	std::string mHashTags;
	/* Original message id of the parent page, null for a top level page.
	 * Kept in the page content, so every later version keeps its place. */
	RsGxsMessageId mParentPageId;
};

class RsWikiComment
{
public:
	RsMsgMetaData mMeta;
	std::string mComment; 
};

std::ostream &operator<<(std::ostream &out, const RsWikiCollection &group);
std::ostream &operator<<(std::ostream &out, const RsWikiSnapshot &shot);
std::ostream &operator<<(std::ostream &out, const RsWikiComment &comment);

class RsWiki: public RsGxsIfaceHelper
{
public:
	RsWiki(RsGxsIface& gxs): RsGxsIfaceHelper(gxs) {}
	virtual ~RsWiki() {}

	/* GXS Data Access */
	virtual bool getCollections(const uint32_t &token, std::vector<RsWikiCollection> &collections) = 0;
	virtual bool getSnapshots(const uint32_t &token, std::vector<RsWikiSnapshot> &snapshots) = 0;
	virtual bool getComments(const uint32_t &token, std::vector<RsWikiComment> &comments) = 0;
	virtual bool getRelatedSnapshots(const uint32_t &token, std::vector<RsWikiSnapshot> &snapshots) = 0;
	virtual bool submitCollection(uint32_t &token, RsWikiCollection &collection) = 0;
	virtual bool submitSnapshot(uint32_t &token, RsWikiSnapshot &snapshot) = 0;
	virtual bool submitComment(uint32_t &token, RsWikiComment &comment) = 0;
	virtual bool updateCollection(uint32_t &token, RsWikiCollection &collection) = 0;

	/* Blocking Interfaces */
	virtual bool createCollection(RsWikiCollection &collection) = 0;
	virtual bool updateCollection(const RsWikiCollection &collection) = 0;
	virtual bool getCollections(const std::list<RsGxsGroupId> groupIds, std::vector<RsWikiCollection> &groups) = 0;
	
	/**
	 * @brief Get a single wiki snapshot (page/edit). Blocking API.
	 * @param msgId Group/message identifier pair
	 * @param snapshot Output parameter for the snapshot
	 * @return true if snapshot was retrieved, false otherwise
	 */
	virtual bool getSnapshot(const RsGxsGrpMsgIdPair& msgId, RsWikiSnapshot& snapshot) = 0;
	
	/**
	 * @brief Get all snapshots (pages/edits) for a wiki group. Blocking API.
	 * @param groupId The wiki group ID
	 * @param snapshots Output vector for snapshots
	 * @return true if snapshots were retrieved, false otherwise
	 */
	virtual bool getSnapshots(const RsGxsGroupId& groupId, std::vector<RsWikiSnapshot>& snapshots) = 0;
	
	/**
	 * @brief Get related snapshots (edit history) for a wiki page. Blocking API.
	 * @param msgId Group/message identifier pair for the page
	 * @param snapshots Output vector for related snapshots
	 * @return true if related snapshots were retrieved, false otherwise
	 */
	virtual bool getRelatedSnapshots(const RsGxsGrpMsgIdPair& msgId, std::vector<RsWikiSnapshot>& snapshots) = 0;

	/**
	 * @brief Get the proposed edits of a page: the snapshots that are children
	 * of the page thread (getSnapshots() returns thread heads only). Blocking API.
	 * @param grpId The wiki group ID
	 * @param pageThreadId The page's original message id
	 * @param edits Output vector for the edits
	 */
	virtual bool getPageEdits(const RsGxsGroupId& grpId, const RsGxsMessageId& pageThreadId,
	                          std::vector<RsWikiSnapshot>& edits) = 0;

	/**
	 * @brief Publish times of all edit proposals of a wiki, per page (the
	 * page's original message id). Meta data only, so it is cheap. Blocking API.
	 */
	virtual bool getEditProposalTimes(const RsGxsGroupId& grpId,
	                                  std::map<RsGxsMessageId, std::vector<rstime_t>>& proposalTimes) = 0;
	
	/**
	 * @brief Set message read status. Blocking API.
	 * @param msgId Group/message identifier pair
	 * @param read True to mark as read, false to mark as unread
	 * @return true if status was updated, false otherwise
	 */
	virtual bool setMessageReadStatus(const RsGxsGrpMsgIdPair& msgId, bool read) = 0;

	/* Moderator Management */
	/**
	 * @brief Add a moderator to a wiki collection
	 * @param grpId The ID of the wiki collection/group
	 * @param moderatorId The ID of the user to add as moderator
	 * @return true if the moderator was successfully added, false otherwise
	 */
	virtual bool addModerator(const RsGxsGroupId& grpId, const RsGxsId& moderatorId) = 0;
	
	/**
	 * @brief Remove a moderator from a wiki collection
	 * @param grpId The ID of the wiki collection/group
	 * @param moderatorId The ID of the moderator to remove
	 * @return true if the moderator was successfully removed, false otherwise
	 */
	virtual bool removeModerator(const RsGxsGroupId& grpId, const RsGxsId& moderatorId) = 0;
	
	/**
	 * @brief Get the list of moderators for a wiki collection
	 * @param grpId The ID of the wiki collection/group
	 * @param moderators Output parameter that will contain the list of moderator IDs
	 * @return true if the list was successfully retrieved, false otherwise
	 */
	virtual bool getModerators(const RsGxsGroupId& grpId, std::list<RsGxsId>& moderators) = 0;
	
	/**
	 * @brief Check if a user is an active moderator at a given time
	 * @param grpId The ID of the wiki collection/group
	 * @param authorId The ID of the user to check
	 * @param editTime The time at which to check moderator status
	 * @return true if the user is an active moderator at the specified time, false otherwise
	 */
	virtual bool isActiveModerator(const RsGxsGroupId& grpId, const RsGxsId& authorId, rstime_t editTime) = 0;

	/* Content fetching for merge operations (Todo 3) */
	/**
	 * @brief Get the latest page content for a snapshot lineage.
	 * @param grpId The group ID of the wiki collection.
	 * @param snapshotId The message ID of the snapshot (any edit in the lineage).
	 * @param content Output parameter for page content
	 * @return true if snapshot found and content retrieved
	 */
	virtual bool getSnapshotContent(const RsGxsGroupId& grpId,
	                                const RsGxsMessageId& snapshotId,
	                                std::string& content) = 0;

	/**
	 * @brief Get page content from multiple snapshots efficiently (bulk fetch)
	 * @param grpId The group ID of the wiki collection.
	 * @param snapshotIds Vector of snapshot message IDs to fetch
	 * @param contents Output map of snapshotId -> content
	 * @return true if the operation completed successfully (contents may be empty)
	 */
	virtual bool getSnapshotsContent(const RsGxsGroupId& grpId,
	                                 const std::vector<RsGxsMessageId>& snapshotIds,
	                                 std::map<RsGxsMessageId, std::string>& contents) = 0;

	/* Notification support */
	/**
	 * @brief Get Wiki service statistics for notification counting
	 * @param stats Output parameter for service statistics including unread message counts
	 * @return true if statistics were successfully retrieved, false otherwise
	 * 
	 * This method is designed for GUI notification systems to efficiently count
	 * new/unread messages across all Wiki collections.
	 */
	virtual bool getWikiStatistics(GxsServiceStatistic& stats) = 0;

	/**
	 * @brief Count the unread messages the user can actually see: the newest
	 * version of each page, and its comments and edit proposals.
	 * Unlike getWikiStatistics(), comments and proposals whose page is not
	 * stored here (not received yet, or rejected) and superseded page versions
	 * are left out.
	 * @param count Output, over all followed wikis
	 * @return false if the data could not be read
	 */
	virtual bool getVisibleUnreadCount(uint32_t& count) = 0;

	/**
	 * @brief Update read status for a wiki snapshot/comment (async)
	 * @param token Output token for async processing
	 * @param msgId Group/message identifier pair to update
	 * @param read True to mark as read, false to mark as unread
	 */
	virtual void setMessageReadStatus(uint32_t& token, const RsGxsGrpMsgIdPair& msgId, bool read) = 0;

	/* Comments */
	/**
	 * @brief Get the comments posted on a page. Blocking API.
	 * @param grpId The wiki collection
	 * @param pageThreadId Original message id of the page (its thread id)
	 * @param comments Output, oldest first
	 */
	virtual bool getPageComments(const RsGxsGroupId& grpId, const RsGxsMessageId& pageThreadId,
	                             std::vector<RsWikiComment>& comments) = 0;

	/**
	 * @brief Publish a comment on a page. Blocking API.
	 * The caller sets mMeta.mGroupId, mAuthorId, mThreadId (page original id)
	 * and mParentId (the page version commented on).
	 */
	virtual bool createComment(RsWikiComment& comment) = 0;

	/* Read status of whole pages */
	/**
	 * @brief Count unread child messages (comments, edit proposals) per page.
	 * GXS counts these as unread too, so the UI has to show them on the page.
	 * @param grpId The wiki collection
	 * @param unreadChildren Output: page thread id (original message id) -> count
	 */
	virtual bool getUnreadChildCounts(const RsGxsGroupId& grpId,
	                                  std::map<RsGxsMessageId, uint32_t>& unreadChildren) = 0;

	/**
	 * @brief Mark a page read: every version, its comments and edit proposals.
	 * @param pageThreadId Original message id of the page
	 */
	virtual bool markPageThreadRead(const RsGxsGroupId& grpId, const RsGxsMessageId& pageThreadId) = 0;

	/** @brief Mark every message of a wiki read */
	virtual bool markWikiRead(const RsGxsGroupId& grpId) = 0;
};

} // namespace rswiki

#endif
