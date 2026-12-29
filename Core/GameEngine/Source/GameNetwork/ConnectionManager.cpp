/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////


#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Compression.h"
#include "WWLib/strtok_r.h"
#include "Common/AudioEventRTS.h"
#include "Common/CRCDebug.h"
#include "Common/Debug.h"
#include "Common/file.h"
#include "Common/FileSystem.h"
#include "Common/GameAudio.h"
#include "Common/LocalFileSystem.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RandomValue.h"
#include "Common/Recorder.h"

#include "GameClient/Diplomacy.h"
#include "GameClient/GameText.h"
#include "GameClient/MessageBox.h"
#include "GameNetwork/ConnectionManager.h"
#include "GameNetwork/LANAPICallbacks.h"
#include "GameNetwork/NAT.h"
#include "GameNetwork/NetCommandWrapperList.h"
#include "GameNetwork/networkutil.h"
#if defined(GENONLINE)
#include "GameNetwork/TransportFactory.h"
#endif
#include "GameLogic/GameLogic.h"
#include "GameLogic/ScriptActions.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/VictoryConditions.h"
#include "GameClient/DisconnectMenu.h"
#include "GameClient/InGameUI.h"
#include "WWLib/TARGA.h"
#if defined(GENONLINE)

#include "../GenOnlineTransport.h"
#include "../NetworkMesh.h"
#if defined(GENONLINE)
#include "Common/LocalApiLive.h"
#endif
#include "../GenOnlineInterfaces.h"
#include "GameClient/GUI/ChatMentions.h"
#include "GameNetwork/GenOnline/GenOnlineModeration.h"
#include "GameNetwork/GenOnline/RunAheadCeiling.h"
#include "GameNetwork/GenOnline/GenOnlineMapArchive.h"
#include "GameNetwork/GenOnline/GenOnlineMatchEvents.h"
#include "GameClient/GenOnlineChatWrap.h"

#include <algorithm>

#if defined(GENONLINE)
Int MIN_RUNAHEAD = 4;
#endif

#endif
#if defined(GENONLINE)
static const Int FAST_DROP_DEAD_MS = 1000;	// dead time between steps of a fast drop
static const Int SLOW_PRODUCER_FPS = LOGICFRAMES_PER_SECOND * 3 / 4;	// a player that renders slower than this cannot keep the others fed
static const Int SLOW_PRODUCER_MIN_LAG_FRAMES = 2;	// its own cushion above the run ahead by this, or a quarter of it, means the others wait for it

static Int runAheadCap(const NetworkSettings &settings)
{
	return settings.input_delay.max_frames;
}
#endif

#include <Utility/algorithm_adapter.h>

static Bool hasValidTransferFileExtension(const AsciiString& filePath)
{
	static const char* const validExtensions[] = {
		"map",
		"ini",
		"str",
		"wak",
		"tga",
#if defined(GENONLINE)
		"big",
#endif
		"txt"
	};

	const char* fileExt = strrchr(filePath.str(), '.');

	if (fileExt == nullptr || fileExt[1] == '\0')
	{
		return false;
	}

	fileExt++;

	for (Int i = 0; i < ARRAY_SIZE(validExtensions); ++i)
	{
		if (stricmp(fileExt, validExtensions[i]) == 0)
		{
#if defined(GENONLINE)
			// GenOnline @bugfix arcticdolphin 15/12/2026 The game folder scan mounts any other archive as game data at the next start, so only the archive of the map may come in.
			if (stricmp(fileExt, "big") == 0)
			{
				return GenOnlineMapArchive::IsTransferableArchive(filePath.str());
			}
#endif
			return true;
		}
	}

	return false;
}

enum TransferFileType
{
	TransferFileType_Invalid = -1,
	TransferFileType_Map,
	TransferFileType_Ini,
	TransferFileType_Str,
	TransferFileType_Txt,
	TransferFileType_Tga,
	TransferFileType_Wak,
#if defined(GENONLINE)
	TransferFileType_Big,
#endif
	TransferFileType_Count
};

struct TransferFileRule
{
	const char* ext;
	UnsignedInt maxSize;
};

static const TransferFileRule transferFileRules[] =
{
	{ ".map", 5 * 1024 * 1024 },
	{ ".ini", 2 * 1024 * 1024 },
	{ ".str", 512 * 1024 },
	{ ".txt", 1 * 1024 * 1024 },
	{ ".tga", 2 * 1024 * 1024 },
	{ ".wak", 128 * 1024 },
#if defined(GENONLINE)
	// GenOnline @feature arcticdolphin 15/12/2026 A map sends its own archive of models, textures and sounds.
	{ ".big", 8 * 1024 * 1024 },
#endif
};
static_assert(ARRAY_SIZE(transferFileRules) == TransferFileType_Count, "Incorrect array size");

static TransferFileType getTransferFileType(const char* extension)
{
	for (Int i = 0; i < TransferFileType_Count; ++i)
	{
		if (stricmp(extension, transferFileRules[i].ext) == 0)
		{
			return static_cast<TransferFileType>(i);
		}
	}
	return TransferFileType_Invalid;
}

static Bool hasValidTransferFileContent(const AsciiString& filePath, const UnsignedByte* data, UnsignedInt dataSize)
{
	const char* fileExt = strrchr(filePath.str(), '.');
	if (fileExt == nullptr)
	{
		DEBUG_LOG(("File '%s' has no extension for content validation.", filePath.str()));
		return false;
	}

	const TransferFileType fileType = getTransferFileType(fileExt);
	if (fileType == TransferFileType_Invalid)
	{
		DEBUG_LOG(("File '%s' has unrecognized extension '%s' for content validation.", filePath.str(), fileExt));
		return false;
	}

	// Check size limit
	const TransferFileRule& rule = transferFileRules[fileType];
	if (dataSize > rule.maxSize)
	{
		DEBUG_LOG(("File '%s' exceeds maximum size (%u bytes, limit %u bytes).", filePath.str(), dataSize, rule.maxSize));
		return false;
	}

	// Extension-specific content validation
	switch (fileType)
	{
	case TransferFileType_Map:
		break;

	case TransferFileType_Ini:
	{
		for (UnsignedInt i = 0; i < dataSize; ++i)
		{
			if (data[i] == 0)
			{
				DEBUG_LOG(("INI file '%s' contains null bytes (likely binary).", filePath.str()));
				return false;
			}
		}
		break;
	}

	case TransferFileType_Tga:
	{
		if (dataSize < sizeof(TGAHeader) + sizeof(TGA2Footer))
		{
			DEBUG_LOG(("TGA file '%s' is too small to be valid.", filePath.str()));
			return false;
		}
		TGA2Footer footer;
		memcpy(&footer, data + dataSize - sizeof(footer), sizeof(footer));
		const Bool isTGA2 = memcmp(footer.Signature, TGA2_SIGNATURE, sizeof(footer.Signature)) == 0 &&
			footer.RsvdChar == '.' &&
			footer.BZST == '\0';
		if (!isTGA2)
		{
			DEBUG_LOG(("TGA file '%s' is missing TRUEVISION-XFILE footer signature.", filePath.str()));
			return false;
		}
		break;
	}

#if defined(GENONLINE)
	case TransferFileType_Big:
	{
		if (dataSize < 16 || memcmp(data, "BIGF", 4) != 0)
		{
			DEBUG_LOG(("BIG file '%s' is missing the BIGF signature.", filePath.str()));
			return false;
		}
		break;
	}

#endif
	default:
	{
		break;
	}
	}

	return true;
}

/**
 * Le destructor.
 */
ConnectionManager::~ConnectionManager()
{
#if defined(GENONLINE)
	clearSignatureState(TRUE);
	GenOnlineSetNetworkSlotCount(GENONLINE_RETAIL_SLOTS);
#endif
#if defined(GENONLINE)

#endif
	deleteInstance(m_localUser);
	m_localUser = nullptr;

	// Network will delete transports; we just forget them
	delete m_transport;
	m_transport = nullptr;

	Int i = 0;
	for (; i < MAX_SLOTS; ++i) {
		deleteInstance(m_frameData[i]);
		m_frameData[i] = nullptr;
	}

	for (i = 0; i < MAX_SLOTS; ++i) {
		deleteInstance(m_connections[i]);
		m_connections[i] = nullptr;
	}

	// This is done here since TheDisconnectMenu should only be there if we are in a network game.
	delete TheDisconnectMenu;
	TheDisconnectMenu = nullptr;

	delete m_disconnectManager;
	m_disconnectManager = nullptr;

	deleteInstance(m_pendingCommands);
	m_pendingCommands = nullptr;

	deleteInstance(m_relayedCommands);
	m_relayedCommands = nullptr;

	deleteInstance(m_netCommandWrapperList);
	m_netCommandWrapperList = nullptr;

	s_fileCommandMap.clear();
	s_fileRecipientMaskMap.clear();
	for (i = 0; i < MAX_SLOTS; ++i) {
		s_fileProgressMap[i].clear();
	}
}

/**
 * Le constructor
 */
ConnectionManager::ConnectionManager()
{
	for (Int i = 0; i < MAX_SLOTS; ++i) {
		m_frameData[i] = nullptr;
#if defined(GENONLINE)
		m_lastSeenCommandID[i] = 0;
		m_haveLastSeenCommandID[i] = FALSE;
#endif
	}
	m_transport = nullptr;
	m_disconnectManager = nullptr;
	m_pendingCommands = nullptr;
	m_relayedCommands = nullptr;
	m_localAddr = 0;
	m_localPort = 0;
	m_netCommandWrapperList = nullptr;
	m_localUser = nullptr;
	m_localUser = newInstance(User);
#if defined(GENONLINE)
	clearSignatureState(FALSE);
#endif
}

/**
 * Initialize the connection manager and any subsystems.
 */
void ConnectionManager::init()
{
#if defined(GENONLINE)
	m_networkSettings = NetworkSettings();
	GenOnlineServicesManager *services = GenOnlineServicesManager::GetInstance();
	// A launched online game takes the service values and a LAN game keeps the defaults.
	if (TheGenOnlineGame != nullptr && TheGenOnlineGame->isGameInProgress() && services != nullptr) {
		const ServiceConfig &overrides = services->GetServiceConfig();
		m_networkSettings.send = overrides.send;
		m_networkSettings.input_delay = overrides.input_delay;
		m_networkSettings.disconnect = overrides.disconnect;
	}
	const NetworkSettings::InputDelay &runAhead = m_networkSettings.input_delay;
	TheWritableGlobalData->m_networkFPSHistoryLength = (std::max)(1, runAhead.fps_history_samples);
	TheWritableGlobalData->m_networkLatencyHistoryLength = (std::max)(30, (runAhead.formula.latency_window_ms > 0 ? runAhead.formula.latency_window_ms : runAhead.decision_interval_ms) * LOGICFRAMES_PER_SECOND / 1000);
	TheWritableGlobalData->m_networkRunAheadSlack = runAhead.slack_percent;
	TheWritableGlobalData->m_networkRunAheadMetricsTime = runAhead.decision_interval_ms;
	MIN_RUNAHEAD = runAhead.min_frames;
	FRAME_GROUPING_CAP = (int)(m_networkSettings.send.frames_per_packet * ((float)MSEC_PER_SECOND / LOGICFRAMES_PER_SECOND));
	TheWritableGlobalData->m_networkDisconnectTime = m_networkSettings.disconnect.freeze_before_screen_ms;
	TheWritableGlobalData->m_networkPlayerTimeoutTime = m_networkSettings.disconnect.remove_after_ms;
#endif
#if defined(GENONLINE)

#endif
//	if (m_transport == nullptr) {
//		m_transport = new Transport;
//	}
//	m_transport->reset();

	UnsignedInt i = 0;
	for (; i < MAX_SLOTS; ++i) {
		m_connections[i] = nullptr;
	}

	if (m_pendingCommands == nullptr) {
		m_pendingCommands = newInstance(NetCommandList);
		m_pendingCommands->init();
	}
	m_pendingCommands->reset();

	if (m_relayedCommands == nullptr) {
		m_relayedCommands = newInstance(NetCommandList);
		m_relayedCommands->init();
	}
	m_relayedCommands->reset();

	m_localSlot = -1;
#ifdef MEMORYPOOL_DEBUG
	TheMemoryPoolFactory->debugSetInitFillerIndex(m_localSlot);
#endif
	m_packetRouterSlot = 0; /// @todo The LAN/WOL interface should be telling us who the packet router is based on machine specs passed around through game options.
	for (i = 0; i < MAX_SLOTS; ++i) {
		m_packetRouterFallback[i] = -1;
#if defined(GENONLINE)
		m_lastSeenCommandID[i] = 0;
		m_haveLastSeenCommandID[i] = FALSE;
#endif
	}
#if defined(GENONLINE)
	m_currentSenderSlot = -1;
#endif

	for (i = 0; i < MAX_SLOTS; ++i) {
		deleteInstance(m_frameData[i]);
		m_frameData[i] = nullptr;
	}

//	m_averageFps = 30;			// since 30 fps is the desired rate, we'll start off at that.
//	m_averageLatency = (Real)0.2; // 200ms seems like a good starting point.

	for (i = 0; i < MAX_SLOTS; ++i) {
		m_fpsAverages[i] = -1;
	}
	for (i = 0; i < MAX_SLOTS; ++i) {
		m_latencyAverages[i] = 0.0; // using zero since all floating point standards should be able to specify 0.0 accurately.
#if defined(GENONLINE)
		m_runAheadMetricsReceived[i] = FALSE;
#endif
	}
	m_smallestPacketArrivalCushion = -1;
#if defined(GENONLINE)
#if !RETAIL_COMPATIBLE_NETWORKING
	m_currentSenderSlot = -1;
	m_outFrameAskedSlot = -1;
	m_outFrameAskedFrame = 0;
	m_outFrameAskedTime = 0;
#endif
	m_lastRunAheadDecisionTime = 0;
#endif
#if defined(GENONLINE)
	m_fastDropStep = FALSE;
	m_stallActive = FALSE;
	m_stallStartTime = 0;
	m_stallMissingMask = 0;
	m_stallWaitedOnRemote = FALSE;
	m_lastKnownRunAhead = 0;
	m_runAheadLowerCount = 0;
	m_runAheadLowerPeak = 0;
	m_ctlStallMs = 0;
	m_ctlStallMark = 0;
	m_ctlScreenshotUntil = 0;
	m_screenshotStallUntil = 0;
	m_ctlScreenshotSeen = FALSE;
	m_ctlSeeded = FALSE;
	m_ctlSeedWait = 0;
	m_ctlStartRttMs = 0;
	m_ctlLastCeiling = 0;
	m_ctlIgnoreUntil = 0;
	m_ctlChangeTime = 0;
	m_ctlLastPairTime = 0;
	m_ctlLastWindowTime = 0;
	m_spikeController.reset();
	m_ctlOutageSince = 0;
	m_ctlSlowSlot = -1;
	m_runAheadStillInitial = TRUE;
	m_pendingRunAhead = 0;
	m_pendingExecFrame = 0;
	for (Int ctl = 0; ctl < MAX_SLOTS; ++ctl) {
		m_ctlValidFromExec[ctl] = 0;
		m_ctlWindowMin[ctl] = NetRunAheadMetricsCommandMsg::NO_CUSHION;
		m_ctlLateCount[ctl] = 0;
		m_ctlReportLate[ctl] = 0;
		m_ctlReportStall[ctl] = 0;
		m_ctlReportTime[ctl] = 0;
		m_lastHeardMs[ctl] = 0;
		m_leaveOrderFrame[ctl] = 0;
		m_paceLastFreshMs[ctl] = 0;
		m_paceGapAvgMs[ctl] = 0.0f;
		m_paceGapDevMs[ctl] = 0.0f;
		for (Int ctlSender = 0; ctlSender < MAX_SLOTS; ++ctlSender) {
			m_ctlMin[ctl][ctlSender] = NetRunAheadMetricsCommandMsg::NO_CUSHION;
		}
	}
	m_loggedSenderUnavailable = FALSE;
	m_securityDrops = 0;
	m_directSendActive = FALSE;
	m_frameAckedMasks.clear();
	m_formerRouterMask = 0;
	m_directSendCheckedAt = 0;
	clearSignatureState(TRUE);
	m_shortGrouping = FALSE;
	m_ctlLastReason = NetworkOverlayInfo::CTL_NONE;
	m_ctlLastMinSum = NetworkOverlayInfo::NO_PAIR_SUM;
	m_ctlLastPairA = -1;
	m_ctlLastPairB = -1;
	m_ctlLastBase = 0;
	m_ctlLastCover = 0;
	m_ctlLastSpikesPerMin10 = 0;
	m_ctlLastSpikeSizeMs = 0;
	m_ctlLastInSpike = FALSE;
	m_changeDir = 0;
	m_changeReason = NetworkOverlayInfo::CHANGE_NONE;
	m_changeAppliedTime = 0;
	m_frameGroupingMs = 0;
#endif

	m_frameMetrics.init();

	TheDisconnectMenu = NEW DisconnectMenu;
	TheDisconnectMenu->init();

	m_disconnectManager = NEW DisconnectManager;
	m_disconnectManager->init();

	TheDisconnectMenu->attachDisconnectManager(m_disconnectManager);
	TheDisconnectMenu->hideScreen();

	m_netCommandWrapperList = newInstance(NetCommandWrapperList);
	m_netCommandWrapperList->init();
#if defined(GENONLINE)
	resetRecentCommandIds();
#endif

	s_fileCommandMap.clear();
	s_fileRecipientMaskMap.clear();
	for (i = 0; i < MAX_SLOTS; ++i) {
		s_fileProgressMap[i].clear();
	}
}

/**
 * Reset the connection manager and any subsystems.
 */
void ConnectionManager::reset()
{
//	if (m_transport == nullptr) {
//		m_transport = new Transport;
//	}
//	m_transport->reset();

	delete m_transport;
	m_transport = nullptr;

	UnsignedInt i = 0;
	for (; i < (UnsignedInt)MAX_SLOTS; ++i) {
		deleteInstance(m_connections[i]);
		m_connections[i] = nullptr;
	}

	for (i=0; i<(UnsignedInt)MAX_SLOTS; ++i)
	{
		deleteInstance(m_frameData[i]);
		m_frameData[i] = nullptr;
	}

	if (m_pendingCommands == nullptr) {
		m_pendingCommands = newInstance(NetCommandList);
		m_pendingCommands->init();
	}
	m_pendingCommands->reset();

	if (m_relayedCommands == nullptr) {
		m_relayedCommands = newInstance(NetCommandList);
		m_relayedCommands->init();
	}
	m_relayedCommands->reset();

	if (m_netCommandWrapperList == nullptr) {
		m_netCommandWrapperList = newInstance(NetCommandWrapperList);
		m_netCommandWrapperList->init();
	}
	m_netCommandWrapperList->reset();
#if defined(GENONLINE)
	resetRecentCommandIds();
	clearSignatureState(TRUE);
#endif

	m_localSlot = -1;
#ifdef MEMORYPOOL_DEBUG
	TheMemoryPoolFactory->debugSetInitFillerIndex(m_localSlot);
#endif
	m_packetRouterSlot = -1;

#if defined(GENONLINE)
	for (i = 0; i < (UnsignedInt)MAX_SLOTS; ++i) {
#else
	for (i = 0; i < TheGlobalData->m_networkFPSHistoryLength; ++i) {
#endif
		m_fpsAverages[i] = -1;
	}
#if defined(GENONLINE)
	for (i = 0; i < (UnsignedInt)MAX_SLOTS; ++i) {
#else
	for (i = 0; i < TheGlobalData->m_networkLatencyHistoryLength; ++i) {
#endif
		m_latencyAverages[i] = 0.0;
	}
#if defined(GENONLINE)
	for (i = 0; i < (UnsignedInt)MAX_SLOTS; ++i) {
		m_runAheadMetricsReceived[i] = FALSE;
	}
#endif

	for (i = 0; i < (UnsignedInt)MAX_SLOTS; ++i) {
		m_packetRouterFallback[i] = -1;
	}

	m_frameMetrics.reset();
}

UnsignedInt ConnectionManager::getPingFrame()
{
	return (m_disconnectManager)?m_disconnectManager->getPingFrame():0;
}

Int ConnectionManager::getPingsSent()
{
	return (m_disconnectManager)?m_disconnectManager->getPingsSent():0;
}

Int ConnectionManager::getPingsReceived()
{
	return (m_disconnectManager)?m_disconnectManager->getPingsReceived():0;
}

Bool ConnectionManager::isPlayerConnected( Int playerID )
{
	DEBUG_ASSERTCRASH( playerID < MAX_SLOTS, ("ConnectionManager::isPlayerConnected - %d is an invalid player number", playerID) );
	return ( playerID == m_localSlot || (m_connections[playerID] && !m_connections[playerID]->isQuitting()) );
}

void ConnectionManager::attachTransport(Transport *transport) {
	delete m_transport;
	m_transport = transport;
}

/**
 * zero out the command counts for the given frames.  Presently this is used for
 * the start of a game since there won't be any commands for the first few frames due to runahead.
 */
void ConnectionManager::zeroFrames(UnsignedInt startingFrame, UnsignedInt numFrames) {
	for (Int i = 0; i < MAX_SLOTS; ++i) {
		if (m_frameData[i] != nullptr) {
//			DEBUG_LOG(("Calling zeroFrames on player %d, starting frame %d, numFrames %d", i, startingFrame, numFrames));
			m_frameData[i]->zeroFrames(startingFrame, numFrames);
		}
	}
}

/**
 * Destroy any game messages that are left over due to the run ahead.
 */
void ConnectionManager::destroyGameMessages() {
	for (Int i = 0; i < MAX_SLOTS; ++i) {
		// Need to destroy these game messages because when the game ends, there are
		// still some game messages left over because of the run ahead aspect of
		// network play.
		if (m_frameData[i] != nullptr) {
			m_frameData[i]->destroyGameMessages();
		}
	}
}

#if defined(GENONLINE)
// Returns TRUE if (sender, id) was among the last 256 ids. Synchronized commands are deduplicated by the frame data.
Bool ConnectionManager::isDuplicateCommand(NetCommandMsg *msg) {
	if (IsCommandSynchronized(msg->getNetCommandType())) {
		return FALSE;
	}

	const UnsignedInt playerID = msg->getPlayerID();
	if (playerID >= MAX_SLOTS) {
		return FALSE;
	}

	RecentCommandIds &recent = m_recentIds[playerID];
	const UnsignedShort id = msg->getID();

	if (!recent.valid) {
		recent.valid = TRUE;
		recent.highest = id;
		for (Int i = 0; i < RECENT_ID_COUNT; ++i) {
			recent.seen[i] = FALSE;
		}
		recent.seen[id % RECENT_ID_COUNT] = TRUE;
		return FALSE;
	}

	const Int diff = (Int)(Short)(id - recent.highest);
	if (diff > 0) {
		// the window moves forward, the slots it moves over belong to ids not seen yet
		for (Int step = 1; step <= diff && step <= RECENT_ID_COUNT; ++step) {
			recent.seen[(recent.highest + step) % RECENT_ID_COUNT] = FALSE;
		}
		recent.highest = id;
		recent.seen[id % RECENT_ID_COUNT] = TRUE;
		return FALSE;
	}

	if (-diff >= RECENT_ID_COUNT) {
		return FALSE;
	}

	if (recent.seen[id % RECENT_ID_COUNT]) {
		return TRUE;
	}
	recent.seen[id % RECENT_ID_COUNT] = TRUE;
	return FALSE;
}

enum { ACK_PRUNE_FRAMES = 256, DIRECT_RECHECK_MS = 250 };

Bool ConnectionManager::isPeerActive(Int slot) const {
	return m_connections[slot] != nullptr && !m_connections[slot]->isQuitting();
}

// Frame infos sent directly are acked by every peer, the latency of a frame is the round trip of the slowest peer.
void ConnectionManager::onDirectFrameAck(UnsignedInt frame, Int peerSlot) {
	if (peerSlot < 0 || peerSlot >= MAX_SLOTS || !m_frameMetrics.isPending(frame)) {
		return;
	}

	UnsignedInt &acked = m_frameAckedMasks[frame];
	acked |= (1u << peerSlot);

	UnsignedInt expected = 0;
	for (Int slot = 0; slot < MAX_SLOTS; ++slot) {
		if (slot != m_localSlot && isPeerActive(slot)) {
			expected |= (1u << slot);
		}
	}

	if ((acked & expected) == expected) {
		m_frameMetrics.processLatencyResponse(frame);
		m_frameAckedMasks.erase(frame);
	}

	// frames that never completed because an ack of a peer was lost for good
	while (!m_frameAckedMasks.empty() && m_frameAckedMasks.begin()->first + ACK_PRUNE_FRAMES < frame) {
		m_frameAckedMasks.erase(m_frameAckedMasks.begin());
	}
}

Bool ConnectionManager::usesOneWayRunAhead(Bool atStart) {
	return TheLAN == nullptr && TheGenOnlineGame != nullptr && m_networkSettings.input_delay.controller && isDirectSendActive(atStart);
}

Bool ConnectionManager::usesOneWayRunAheadForUser(Int64 userID) {
	const Int slot = slotForUserID(userID);
	return TheLAN == nullptr && TheGenOnlineGame != nullptr && m_networkSettings.input_delay.controller && m_networkSettings.send.direct && slot >= 0 && isLinkUp(slot);
}

// Through the router the delay is round trip x (1 + slack). Sent directly it is one way x (1 + slack) + send interval + margin.
Real ConnectionManager::estimateRunAheadMs(Real roundTripMs, const NetworkSettings::Send &sendSettings, const NetworkSettings::InputDelay &inputDelay, Bool oneWay) {
	const Real slackScale = 1.0f + (Real)inputDelay.slack_percent / 100.0f;
	if (!oneWay) {
		return roundTripMs * slackScale;
	}
	const Real frameMs = 1000.0f / (Real)LOGICFRAMES_PER_SECOND;
	return roundTripMs * 0.5f * slackScale + (Real)sendSettings.frames_per_packet * frameMs + (Real)inputDelay.margin_frames * frameMs;
}

Int ConnectionManager::getRunAheadCap() const {
	return runAheadCap(m_networkSettings);
}

// GenOnline @tweak arcticdolphin 13/12/2026 Stalls raised the input delay to the cap in matches whose latency needed half of it.
Int ConnectionManager::getRunAheadCeiling(Int floorRunAhead) {
	const NetworkSettings::InputDelay &config = m_networkSettings.input_delay;
	const Int cap = runAheadCap(m_networkSettings);
	// The probes cover the links of the router only, so the round trip of the start exchange stays the lower bound.
	const Real liveLatency = getLiveProbeLatency();
	const Real liveRttMs = ((liveLatency > 0.0f) ? liveLatency : getMaximumLatency()) * 1000.0f;
	const Real rttMs = std::max(liveRttMs, (Real)m_ctlStartRttMs);
	const Real frameMs = 1000.0f / (Real)LOGICFRAMES_PER_SECOND;
	const Real estimateMs = estimateRunAheadMs(rttMs, m_networkSettings.send, config, usesOneWayRunAhead());
	const Int ceiling = RunAheadLatencyCeiling(config.ceiling_percent, (rttMs > 0.0f) ? estimateMs : 0.0f, frameMs, floorRunAhead, cap);
	if (ceiling != m_ctlLastCeiling) {
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[CONTROLLER] ceiling %d->%d frames (rtt %dms, %d%% of %dms)", m_ctlLastCeiling, ceiling, (Int)rttMs, config.ceiling_percent, (Int)estimateMs);
		m_ctlLastCeiling = ceiling;
	}
	return ceiling;
}

Bool ConnectionManager::acceptsRunAhead(Int runAhead) const {
	if (TheLAN != nullptr || TheGenOnlineGame == nullptr) {
		return TRUE;
	}
	if (runAhead == 0) {
		// the router runs a match without remote players at no run ahead
		for (Int i = 0; i < MAX_SLOTS; ++i) {
			if (i != m_localSlot && m_connections[i] != nullptr) {
				return FALSE;
			}
		}
		return TRUE;
	}
	return runAhead >= getRunAheadFloor() && runAhead <= getRunAheadCap();
}

Int ConnectionManager::computeStartRunAhead(Real roundTripMs, Bool oneWay) const {
	const Int runAhead = (Int)ceilf(estimateRunAheadMs(roundTripMs, m_networkSettings.send, m_networkSettings.input_delay, oneWay) * (Real)LOGICFRAMES_PER_SECOND / 1000.0f);
	return clampLowFirst<Int>(runAhead, getRunAheadFloor(), getRunAheadCap());
}

void ConnectionManager::applyStartRunAhead(Int oldRunAhead, Int newRunAhead) {
	if (newRunAhead < oldRunAhead) {
		for (Int frame = newRunAhead; frame < oldRunAhead; ++frame) {
			for (Int i = 0; i < MAX_SLOTS; ++i) {
				if (m_frameData[i] != nullptr) {
					m_frameData[i]->resetFrame((UnsignedInt)frame, FALSE);
				}
			}
		}
	} else if (newRunAhead > oldRunAhead) {
		zeroFrames((UnsignedInt)oldRunAhead, (UnsignedInt)(newRunAhead - oldRunAhead));
	}
}

Int ConnectionManager::getRunAheadFloor() const {
	const NetworkSettings::InputDelay &runAhead = m_networkSettings.input_delay;
	if (runAhead.min_frames > 0) {
		return runAhead.min_frames;
	}
	// send interval + receive + execute + margin frame
	return (m_shortGrouping ? 1 : m_networkSettings.send.frames_per_packet) + 3;
}

time_t ConnectionManager::getEffectiveDecisionIntervalMs(Int runAhead) const {
	time_t interval = TheGlobalData->m_networkRunAheadMetricsTime; // the floor
	const time_t twiceRunAhead = (time_t)(2 * runAhead * 1000 / LOGICFRAMES_PER_SECOND);
	if (twiceRunAhead > interval) {
		interval = twiceRunAhead;
	}
	return interval;
}

// leaving the one frame sends needs 2 frames more than entering them
void ConnectionManager::updateShortGrouping() {
	if (TheNetwork == nullptr) {
		return;
	}

	const Int runAhead = (Int)TheNetwork->getRunAhead();
	const NetworkSettings::InputDelay &config = m_networkSettings.input_delay;
	const Int floorOneFrame = (config.min_frames > 0) ? config.min_frames : 4;
	if (!m_shortGrouping && runAhead <= floorOneFrame + 2) {
		m_shortGrouping = TRUE;
	} else if (m_shortGrouping && runAhead > floorOneFrame + 4) {
		m_shortGrouping = FALSE;
	}

	for (Int i = 0; i < MAX_SLOTS; ++i) {
		if (m_connections[i] != nullptr) {
			m_connections[i]->setShortGrouping(m_shortGrouping);
		}
	}
}

Int ConnectionManager::slotForUserID(Int64 userID) const {
	return (TheGenOnlineGame != nullptr) ? TheGenOnlineGame->getSlotOfUser(userID) : -1;
}

// Counts a dropped command and returns TRUE for the drops that are logged (the first 20, then every 100th).
Bool ConnectionManager::noteSecurityDrop() {
	++m_securityDrops;
	return m_securityDrops <= 20 || (m_securityDrops % 100) == 0;
}

// Sender trust of a command: 0 only from its author, 1 with the signature of the author, 2 only from the current packet router.
static Int relayClass(NetCommandType type) {
	switch (type) {
	case NETCOMMANDTYPE_FRAMEINFO:
	case NETCOMMANDTYPE_SIGNEDFRAMEINFO:
	case NETCOMMANDTYPE_GAMECOMMAND:
	case NETCOMMANDTYPE_PLAYERLEAVE:
	case NETCOMMANDTYPE_RUNAHEAD:
	case NETCOMMANDTYPE_DESTROYPLAYER:
	case NETCOMMANDTYPE_CHAT:
	case NETCOMMANDTYPE_SIGNATURES:
		return 1;
	case NETCOMMANDTYPE_WRAPPER:
	case NETCOMMANDTYPE_RUNAHEADMETRICS:
	case NETCOMMANDTYPE_PROGRESS:
	case NETCOMMANDTYPE_ACKBOTH:
	case NETCOMMANDTYPE_ACKSTAGE1:
	case NETCOMMANDTYPE_ACKSTAGE2:
		return 2;
	default:
		return 0; // votes, disconnect frames, keep alives, load complete, file transfer, ... are never passed on
	}
}

Bool ConnectionManager::isLinkUp(Int slot) {
	if (TheGenOnlineGame == nullptr || slot < 0 || slot >= MAX_SLOTS) {
		return FALSE;
	}
	NetworkMesh *mesh = GenOnlineServicesManager::GetNetworkMesh();
	const GenOnlineGameSlot *gameSlot = (const GenOnlineGameSlot *)TheGenOnlineGame->getConstSlot(slot);
	PlayerConnection *connection = (mesh != nullptr && gameSlot != nullptr) ? mesh->GetConnectionForUser(gameSlot->m_userID) : nullptr;
	return connection != nullptr && connection->GetState() == EConnectionState::CONNECTED_DIRECT;
}

Bool ConnectionManager::isDirectSendActive(Bool atStart) {
	if (TheGenOnlineGame == nullptr || !m_networkSettings.send.direct) {
		return FALSE;
	}

	const time_t now = timeGetTime();
	if (!atStart && m_directSendCheckedAt != 0 && (now - m_directSendCheckedAt) < DIRECT_RECHECK_MS) {
		return m_directSendActive;
	}
	m_directSendCheckedAt = now;

	Bool meshUp = TRUE;
	for (Int slot = 0; slot < MAX_SLOTS && meshUp; ++slot) {
		if (slot == m_localSlot || !isPeerActive(slot)) {
			continue;
		}
#if !RETAIL_COMPATIBLE_NETWORKING
		// a player that is out needs no commands, before the match runs nobody is out
		if (!atStart && m_disconnectManager != nullptr && m_disconnectManager->isPlayerOutOfGame(slot, this)) {
			continue;
		}
#endif
		if (!isLinkUp(slot)) {
			meshUp = FALSE;
		}
	}

	if (meshUp != m_directSendActive) {
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[DIRECT] commands are now sent %s", meshUp ? "directly to every peer" : "through the packet router, a peer connection is not up");
	}
	m_directSendActive = meshUp;
	return m_directSendActive;
}

// Checks that a command names its sender, or that a router, a former router or a peer holding the frames of a removed player passes it on.
Bool ConnectionManager::isCommandFromSender(NetCommandMsg *msg, Int senderSlot) {
	const Int claimedSlot = (Int)msg->getPlayerID();
	if (claimedSlot == senderSlot && claimedSlot >= 0 && claimedSlot < MAX_SLOTS) {
		return TRUE;
	}
	const Int cls = relayClass(msg->getNetCommandType());
	const Bool nameOk = claimedSlot >= 0 && claimedSlot < MAX_SLOTS && claimedSlot != (Int)m_localSlot;
	Bool maySendForOthers = FALSE;
	if (nameOk && cls == 1) {
		maySendForOthers = (senderSlot == m_packetRouterSlot) || (senderSlot >= 0 && (m_formerRouterMask & (1u << senderSlot)) != 0);
	} else if (nameOk && cls == 2) {
		maySendForOthers = (senderSlot == m_packetRouterSlot);
	}
#if !RETAIL_COMPATIBLE_NETWORKING
	// a player that is out sends nothing more, so its last signed frames may come from any peer that has them
	if (nameOk && cls == 1 && !maySendForOthers && m_disconnectManager != nullptr && m_disconnectManager->isPlayerOutOfGame(claimedSlot, this)) {
		maySendForOthers = TRUE;
	}
#endif
	// forwarded frames are checked in isPassedOnFrameAuthentic
	if (maySendForOthers) {
		return TRUE;
	}
	// late frames of a removed player: acked, then ignored
	if (nameOk && cls == 1 && m_connections[claimedSlot] == nullptr
		&& m_signerUserID[claimedSlot] >= 0 && IsCommandSynchronized(msg->getNetCommandType())) {
		return TRUE;
	}

	if (noteSecurityDrop()) {
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[SECURITY] dropped %s claiming slot %d from slot %d (%d dropped so far)",
			GetNetCommandTypeAsString(msg->getNetCommandType()), claimedSlot, (Int)senderSlot, m_securityDrops);
	}
	return FALSE;
}

void ConnectionManager::resetRecentCommandIds() {
	for (Int i = 0; i < MAX_SLOTS; ++i) {
		m_recentIds[i].valid = FALSE;
	}
}

static Int64 userIDOfSlot(Int slot) {
	return (TheGenOnlineGame != nullptr) ? TheGenOnlineGame->getUserOfSlot(slot) : -1;
}

static MatchKeys *activeMatchKeys() {
	NetworkMesh *mesh = GenOnlineServicesManager::GetNetworkMesh();
	if (mesh == nullptr || !mesh->GetMatchKeys().IsActive()) {
		return nullptr;
	}
	return &mesh->GetMatchKeys();
}

static void appendBytes(std::vector<UnsignedByte> &out, UnsignedInt64 value, Int count) {
	for (Int i = 0; i < count; ++i) {
		out.push_back((UnsignedByte)(value >> (8 * i)));
	}
}

static void appendSignedHeader(std::vector<UnsignedByte> &out, Char kind, UnsignedInt64 matchID, Int64 userID, Int slot) {
	out.push_back('G');
	out.push_back('O');
	out.push_back('S');
	out.push_back((UnsignedByte)kind);
	out.push_back(1); // version
	appendBytes(out, matchID, 8);
	appendBytes(out, (UnsignedInt64)userID, 8);
	out.push_back((UnsignedByte)slot);
}

// The command as the full packet format writes it, without the relay mask that differs per hop.
static void appendCommandBytes(std::vector<UnsignedByte> &out, NetCommandMsg *msg) {
	NetCommandRef *ref = NEW_NETCOMMANDREF(msg);
	ref->setRelay(0);
	const size_t start = out.size();
	const size_t size = msg->getSizeForNetPacket();
	appendBytes(out, 0, 4);
	out.resize(start + 4 + size);
	const size_t written = msg->copyBytesForNetPacket(&out[start + 4], *ref);
	out.resize(start + 4 + written);
	for (Int i = 0; i < 4; ++i) {
		out[start + i] = (UnsignedByte)(written >> (8 * i));
	}
	deleteInstance(ref);
}

static Bool commandSignOrder(const NetCommandMsg *a, const NetCommandMsg *b) {
	if (a->getNetCommandType() != b->getNetCommandType()) {
		return a->getNetCommandType() < b->getNetCommandType();
	}
	return a->getID() < b->getID();
}

void ConnectionManager::clearSignatureState(Bool releaseChats) {
	for (Int slot = 0; slot < MAX_SLOTS; ++slot) {
		m_frameSignatures[slot].assign(FRAME_DATA_LENGTH, FrameSignature());
		m_nextRelayedWrapper[slot] = 0;
		m_signerUserID[slot] = -1;
		for (Int wrapper = 0; wrapper < RELAYED_WRAPPER_COUNT; ++wrapper) {
			m_relayedWrappers[slot][wrapper].used = FALSE;
		}
	}
	for (Int held = 0; held < HELD_CHAT_COUNT; ++held) {
		if (releaseChats && m_heldChats[held].msg != nullptr) {
			m_heldChats[held].msg->detach();
		}
		m_heldChats[held].msg = nullptr;
		m_chatSignatures[held].used = FALSE;
	}
	m_currentSenderSlot = -1;
	m_lastFrameInfoSent = 0;
}

ConnectionManager::FrameSignature *ConnectionManager::findFrameSignature(Int slot, UnsignedInt frame) {
	if (slot < 0 || slot >= MAX_SLOTS) {
		return nullptr;
	}
	FrameSignature &entry = m_frameSignatures[slot][frame % FRAME_DATA_LENGTH];
	return (entry.used && entry.frame == frame) ? &entry : nullptr;
}

ConnectionManager::FrameSignature &ConnectionManager::frameSignatureFor(Int slot, UnsignedInt frame) {
	FrameSignature &entry = m_frameSignatures[slot][frame % FRAME_DATA_LENGTH];
	if (!entry.used || entry.frame != frame) {
		entry = FrameSignature();
		entry.used = TRUE;
		entry.frame = frame;
		entry.relayedBy = -1;
	}
	return entry;
}

// The user id of a slot, kept once seen so the last frames of a player that left can still be verified.
Int64 ConnectionManager::signerUserID(Int slot) {
	if (slot < 0 || slot >= MAX_SLOTS) {
		return -1;
	}
	const Int64 userID = userIDOfSlot(slot);
	if (userID >= 0) {
		m_signerUserID[slot] = userID;
	}
	return m_signerUserID[slot];
}

void ConnectionManager::noteFramePassedOn(Int author, UnsignedInt frame, Int relayedBy, Bool changesFrame) {
	if (author < 0 || author >= MAX_SLOTS || author == (Int)m_localSlot) {
		return;
	}
	if (TheGameLogic != nullptr && frame < TheGameLogic->getFrame()) {
		return;
	}
	FrameSignature &entry = frameSignatureFor(author, frame);
	entry.relayed = TRUE;
	entry.relayedBy = relayedBy;
	if (changesFrame) {
		entry.verified = FALSE;
	}
}

void ConnectionManager::noteWrapperPassedOn(NetCommandMsg *wrapper, Int relayedBy) {
	const Int author = (Int)wrapper->getPlayerID();
	if (author < 0 || author >= MAX_SLOTS) {
		return;
	}
	const UnsignedShort wrappedID = ((NetWrapperCommandMsg *)wrapper)->getWrappedCommandID();
	for (Int i = 0; i < RELAYED_WRAPPER_COUNT; ++i) {
		if (m_relayedWrappers[author][i].used && m_relayedWrappers[author][i].wrappedCommandID == wrappedID) {
			m_relayedWrappers[author][i].relayedBy = relayedBy;
			return;
		}
	}
	RelayedWrapper &entry = m_relayedWrappers[author][m_nextRelayedWrapper[author]];
	m_nextRelayedWrapper[author] = (m_nextRelayedWrapper[author] + 1) % RELAYED_WRAPPER_COUNT;
	entry.used = TRUE;
	entry.wrappedCommandID = wrappedID;
	entry.relayedBy = relayedBy;
}

Int ConnectionManager::wrapperPassedOnBy(NetCommandMsg *msg) {
	const Int author = (Int)msg->getPlayerID();
	if (author < 0 || author >= MAX_SLOTS) {
		return -2;
	}
	for (Int i = 0; i < RELAYED_WRAPPER_COUNT; ++i) {
		if (m_relayedWrappers[author][i].used && m_relayedWrappers[author][i].wrappedCommandID == msg->getID()) {
			m_relayedWrappers[author][i].used = FALSE;
			return m_relayedWrappers[author][i].relayedBy;
		}
	}
	return author;
}

/// Signed bytes: header (match, user id, slot), frame, command count, then the commands of the frame in full packet form (relay 0) sorted by type and id.
/// The frame info id is not signed, a peer that passes it on renumbers it.
Bool ConnectionManager::buildSignedFrame(Int slot, UnsignedInt frame, std::vector<UnsignedByte> &out) {
	MatchKeys *keys = activeMatchKeys();
	const Int64 userID = signerUserID(slot);
	if (keys == nullptr || userID < 0 || m_frameData[slot] == nullptr) {
		return FALSE;
	}

	std::vector<NetCommandMsg *> commands;
	NetCommandList *list = m_frameData[slot]->getFrameCommandList(frame);
	for (NetCommandRef *ref = (list != nullptr) ? list->getFirstMessage() : nullptr; ref != nullptr; ref = ref->getNext()) {
		commands.push_back(ref->getCommand());
	}
	std::sort(commands.begin(), commands.end(), commandSignOrder);

	out.clear();
	appendSignedHeader(out, 'F', keys->GetMatchID(), userID, slot);
	appendBytes(out, frame, 4);
	appendBytes(out, m_frameData[slot]->getFrameCommandCount(frame), 2);
	for (size_t i = 0; i < commands.size(); ++i) {
		appendCommandBytes(out, commands[i]);
	}
	return TRUE;
}

// What the author signs for its chat, the one command it sends through the packet router outside a frame.
Bool ConnectionManager::buildSignedCommand(Int slot, NetCommandMsg *msg, std::vector<UnsignedByte> &out) {
	MatchKeys *keys = activeMatchKeys();
	const Int64 userID = signerUserID(slot);
	if (keys == nullptr || userID < 0) {
		return FALSE;
	}
	out.clear();
	appendSignedHeader(out, 'C', keys->GetMatchID(), userID, slot);
	appendCommandBytes(out, msg);
	return TRUE;
}

void ConnectionManager::signLocalFrame(NetFrameCommandMsg *frameInfo) {
	MatchKeys *keys = activeMatchKeys();
	if (keys == nullptr || frameInfo->getCommandCount() == 0) {
		return;
	}

	std::vector<UnsignedByte> data;
	UnsignedByte signature[SIGNATURE_BYTES];
	if (!buildSignedFrame(m_localSlot, frameInfo->getExecutionFrame(), data) || !keys->Sign(&data[0], data.size(), signature)) {
		return;
	}
	frameInfo->setSignature(signature);
}

void ConnectionManager::signLocalChat(NetChatCommandMsg *chat) {
	MatchKeys *keys = activeMatchKeys();
	if (keys == nullptr || m_packetRouterSlot >= MAX_SLOTS || m_packetRouterSlot == m_localSlot || m_connections[m_packetRouterSlot] == nullptr
		|| isDirectSendActive()) {
		return;
	}

	std::vector<UnsignedByte> data;
	UnsignedByte signature[SIGNATURE_BYTES];
	if (!buildSignedCommand(m_localSlot, chat, data) || !keys->Sign(&data[0], data.size(), signature)) {
		return;
	}

	NetSignaturesCommandMsg *msg = newInstance(NetSignaturesCommandMsg);
	msg->addEntry(chat->getExecutionFrame(), chat->getID(), signature);
	msg->setPlayerID(m_localSlot);
	msg->setID(GenerateNextCommandID());
	sendLocalCommand(msg, (SlotMaskType)(AllSlotsMask() & ~(1 << m_localSlot)));
	msg->detach();
}

// What the leaver signs: the match, its user id and slot. A leave carries no frame, so a copy a peer passes on keeps its proof.
Bool ConnectionManager::buildSignedLeave(Int slot, std::vector<UnsignedByte> &out) {
	MatchKeys *keys = activeMatchKeys();
	const Int64 userID = signerUserID(slot);
	if (keys == nullptr || userID < 0) {
		return FALSE;
	}
	out.clear();
	appendSignedHeader(out, 'L', keys->GetMatchID(), userID, slot);
	return TRUE;
}

// The leaving player signs its own leave, and the notice goes out unsigned without a key yet.
Bool ConnectionManager::signLeaveNotice(NetDisconnectPlayerCommandMsg *msg) {
	MatchKeys *keys = activeMatchKeys();
	if (keys == nullptr || (Int)msg->getDisconnectSlot() != (Int)m_localSlot) {
		return FALSE;
	}
	std::vector<UnsignedByte> data;
	UnsignedByte signature[SIGNATURE_BYTES];
	if (!buildSignedLeave(m_localSlot, data) || !keys->Sign(&data[0], data.size(), signature)) {
		return FALSE;
	}
	msg->setSignature(signature);
	return TRUE;
}

Bool ConnectionManager::verifyLeaveNotice(NetDisconnectPlayerCommandMsg *msg) {
	const Int slot = (Int)msg->getDisconnectSlot();
	MatchKeys *keys = activeMatchKeys();
	if (!msg->hasSignature() || slot < 0 || slot >= MAX_SLOTS || keys == nullptr) {
		return FALSE;
	}
	std::vector<UnsignedByte> data;
	return buildSignedLeave(slot, data) && keys->Verify(signerUserID(slot), &data[0], data.size(), msg->getSignature());
}

void ConnectionManager::attachStoredSignature(Int author, NetFrameCommandMsg *frameInfo) {
	FrameSignature *entry = findFrameSignature(author, frameInfo->getExecutionFrame());
	if (entry != nullptr && entry->haveSignature) {
		frameInfo->setSignature(entry->signature);
	}
}

// the signature of the author replaces a passed on one, never the reverse
void ConnectionManager::storeFrameSignature(Int author, UnsignedInt frame, const UnsignedByte *signature, Bool fromAuthor) {
	if (author < 0 || author >= MAX_SLOTS || author == (Int)m_localSlot) {
		return;
	}
	if (TheGameLogic != nullptr && frame + FRAMES_TO_KEEP < TheGameLogic->getFrame()) {
		return;
	}
	FrameSignature &entry = frameSignatureFor(author, frame);
	if (entry.haveSignature && !fromAuthor) {
		return;
	}
	if (!entry.haveSignature || memcmp(entry.signature, signature, SIGNATURE_BYTES) != 0) {
		memcpy(entry.signature, signature, SIGNATURE_BYTES);
		entry.haveSignature = TRUE;
		entry.verified = FALSE;
	}
}

// Asks the author for the frame again when it is reached, and the peer that passed it on, which holds it in any case.
void ConnectionManager::requestPassedOnFrameAgain(Int slot, UnsignedInt frame, Int passedOnBy) {
	SlotMaskType targets = 0;
	if (isPlayerConnected(slot)) {
		targets |= (SlotMaskType)(1 << slot);
	}
	if (passedOnBy >= 0 && passedOnBy < MAX_SLOTS && passedOnBy != (Int)m_localSlot && isPlayerConnected(passedOnBy)) {
		targets |= (SlotMaskType)(1 << passedOnBy);
	}
	if (targets == 0) {
		requestFrameDataResend(slot, frame);
		return;
	}

	NetFrameResendRequestCommandMsg *msg = newInstance(NetFrameResendRequestCommandMsg);
	msg->setPlayerID(m_localSlot);
	msg->setFrameToResend(frame);
	msg->setID(GenerateNextCommandID());
	sendLocalCommandDirect(msg, targets);
	msg->detach();
}

/// A frame that a peer other than its author passed on runs only with a valid signature of the author, else it is cleared and asked for again.
Bool ConnectionManager::isPassedOnFrameAuthentic(Int slot, UnsignedInt frame) {
	FrameSignature *entry = findFrameSignature(slot, frame);
	if (entry == nullptr || !entry->relayed || entry->verified || !TheNetwork->matchKeysRequired()) {
		return TRUE;
	}
	if (m_frameData[slot]->getFrameCommandCount(frame) == 0) {
		return TRUE;
	}

	const char *problem = nullptr;
	if (!entry->haveSignature) {
		const time_t now = timeGetTime();
		if (entry->waitingSince == 0) {
			entry->waitingSince = now;
		}
		if ((now - entry->waitingSince) < SIGNATURE_WAIT_MS) {
			return FALSE;
		}
		problem = "unsigned";
	} else {
		MatchKeys *keys = activeMatchKeys();
		std::vector<UnsignedByte> data;
		if (keys != nullptr && buildSignedFrame(slot, frame, data) && keys->Verify(signerUserID(slot), &data[0], data.size(), entry->signature)) {
			entry->verified = TRUE;
			return TRUE;
		}
		problem = "forged";
	}

	if (noteSecurityDrop()) {
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[SECURITY] dropped %s commands for player %d relayed by %d (frame %u, %d dropped so far), asking for them again",
			problem, slot, entry->relayedBy, frame, m_securityDrops);
	}
	const Int passedOnBy = entry->relayedBy;
	m_frameData[slot]->resetFrame(frame, FALSE);
	*entry = FrameSignature();
	entry->used = TRUE;
	entry->frame = frame;
	entry->relayedBy = -1;
	requestPassedOnFrameAgain(slot, frame, passedOnBy);
	return FALSE;
}

void ConnectionManager::processSignatures(NetSignaturesCommandMsg *msg) {
	const Int author = (Int)msg->getPlayerID();
	if (author < 0 || author >= MAX_SLOTS || author == (Int)m_localSlot) {
		return;
	}

	const time_t now = timeGetTime();
	for (Int e = 0; e < msg->getEntryCount(); ++e) {
		const NetSignaturesCommandMsg::Entry &signedEntry = msg->getEntry(e);
		expireHeldChats(now);
		Bool released = FALSE;
		for (Int held = 0; held < HELD_CHAT_COUNT && !released; ++held) {
			NetChatCommandMsg *chat = m_heldChats[held].msg;
			if (chat != nullptr && (Int)chat->getPlayerID() == author && chat->getID() == signedEntry.commandId) {
				releaseHeldChat(held, signedEntry.signature);
				released = TRUE;
			}
		}
		if (released) {
			continue;
		}

		// the chat is not here yet, keep the signature for it, the oldest one gives way
		Int index = 0;
		for (Int i = 0; i < HELD_CHAT_COUNT; ++i) {
			if (!m_chatSignatures[i].used) {
				index = i;
				break;
			}
			if (m_chatSignatures[i].since < m_chatSignatures[index].since) {
				index = i;
			}
		}
		ChatSignature &stored = m_chatSignatures[index];
		stored.used = TRUE;
		stored.author = (UnsignedInt)author;
		stored.commandID = signedEntry.commandId;
		stored.since = now;
		memcpy(stored.signature, signedEntry.signature, SIGNATURE_BYTES);
	}
}

// Chat the packet router relays is held until the signature of its author checks out.
Bool ConnectionManager::holdPassedOnChat(NetChatCommandMsg *msg) {
	const Int author = (Int)msg->getPlayerID();
	const Int relayedBy = m_currentSenderSlot;
	if (relayedBy < 0 || author == relayedBy || author == (Int)m_localSlot || !TheNetwork->matchKeysRequired()) {
		return FALSE;
	}

	const time_t now = timeGetTime();
	expireHeldChats(now);

	Int index = 0;
	for (Int i = 0; i < HELD_CHAT_COUNT; ++i) {
		if (m_heldChats[i].msg == nullptr) {
			index = i;
			break;
		}
		if (m_heldChats[i].since < m_heldChats[index].since) {
			index = i;
		}
	}
	if (m_heldChats[index].msg != nullptr) {
		++m_securityDrops;
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[SECURITY] dropped unsigned chat for player %d relayed by %d, too many chats wait for a signature",
			(Int)m_heldChats[index].msg->getPlayerID(), m_heldChats[index].relayedBy);
		m_heldChats[index].msg->detach();
		m_heldChats[index].msg = nullptr;
	}
	msg->attach();
	m_heldChats[index].msg = msg;
	m_heldChats[index].relayedBy = relayedBy;
	m_heldChats[index].since = now;

	for (Int i = 0; i < HELD_CHAT_COUNT; ++i) {
		if (m_chatSignatures[i].used && m_chatSignatures[i].author == (UnsignedInt)author && m_chatSignatures[i].commandID == msg->getID()) {
			m_chatSignatures[i].used = FALSE;
			releaseHeldChat(index, m_chatSignatures[i].signature);
			break;
		}
	}
	return TRUE;
}

void ConnectionManager::releaseHeldChat(Int index, const UnsignedByte *signature) {
	NetChatCommandMsg *chat = m_heldChats[index].msg;
	const Int relayedBy = m_heldChats[index].relayedBy;
	m_heldChats[index].msg = nullptr;

	const Int author = (Int)chat->getPlayerID();
	MatchKeys *keys = activeMatchKeys();
	std::vector<UnsignedByte> data;
	if (keys != nullptr && buildSignedCommand(author, chat, data) && keys->Verify(signerUserID(author), &data[0], data.size(), signature)) {
		processChat(chat);
	} else {
		++m_securityDrops;
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[SECURITY] dropped forged chat for player %d relayed by %d", author, relayedBy);
	}
	chat->detach();
}

void ConnectionManager::expireHeldChats(time_t now) {
	for (Int i = 0; i < HELD_CHAT_COUNT; ++i) {
		if (m_heldChats[i].msg != nullptr && (now - m_heldChats[i].since) > SIGNATURE_WAIT_MS * 3) {
			++m_securityDrops;
			NetworkLog(ELogVerbosity::LOG_RELEASE, "[SECURITY] dropped unsigned chat for player %d relayed by %d",
				(Int)m_heldChats[i].msg->getPlayerID(), m_heldChats[i].relayedBy);
			m_heldChats[i].msg->detach();
			m_heldChats[i].msg = nullptr;
		}
		if (m_chatSignatures[i].used && (now - m_chatSignatures[i].since) > SIGNATURE_WAIT_MS * 3) {
			m_chatSignatures[i].used = FALSE;
		}
	}
}
#endif
#if defined(GENONLINE)

#endif
/**
 * ConnectionManager::doRelay()
 * Queries the transport for commands that need to be relayed to another client.
 * Get those commands and relay them to the appropriate Connection(s). We make the
 * assumption that a command will only be relayed once.
 */
void ConnectionManager::doRelay() {
	for (size_t i = 0; i < ARRAY_SIZE(m_transport->m_inBuffer); ++i) {
		if (m_transport->m_inBuffer[i].length > 0) {
			// This transport buffer has yet to be processed.

			// make a NetPacket out of this data so it can be broken up into individual commands.
			NetPacket packet(m_transport->m_inBuffer[i]);

			//DEBUG_LOG(("ConnectionManager::doRelay() - got a packet with %d commands", packet.getNumCommands()));
			//LOGBUFFER( packet.getData(), packet.getLength() );

			// Get the command list from the packet.
			NetCommandList *cmdList = packet.getCommandList();

#if defined(GENONLINE)
			// -2 when the transport cannot say who sent the packet
			Int senderSlot = -2;
			if (m_transport->m_inBuffer[i].senderKnown) {
				senderSlot = slotForUserID(m_transport->m_inBuffer[i].senderUserID);
				if (senderSlot >= 0) {
					m_lastHeardMs[senderSlot] = timeGetTime();
				}
				if (senderSlot < 0) {
					NetworkLog(ELogVerbosity::LOG_RELEASE, "[SECURITY] dropped a packet of %d commands from user %lld, who is not in this game", (Int)packet.getNumCommands(), (long long)m_transport->m_inBuffer[i].senderUserID);
				}
			} else if (!m_loggedSenderUnavailable) {
				m_loggedSenderUnavailable = TRUE;
				NetworkLog(ELogVerbosity::LOG_RELEASE, "[SECURITY] the transport does not say who sent a packet (anticheat plugin path), commands are not checked against their sender");
			}
#endif
#if defined(GENONLINE)

#if !RETAIL_COMPATIBLE_NETWORKING
#if defined(GENONLINE)
			m_currentSenderSlot = (senderSlot >= 0) ? senderSlot : -1;
#else
			m_currentSenderSlot = getSlotOfAddress(m_transport->m_inBuffer[i].addr, m_transport->m_inBuffer[i].port);
#endif
#endif

#endif
			// Iterate through the commands in this packet and send them to the proper connections.
			for (NetCommandRef* cmd = cmdList->getFirstMessage(); cmd; cmd = cmd->getNext()) {
				//DEBUG_LOG(("ConnectionManager::doRelay() - Looking at a command of type %s",
					//GetNetCommandTypeAsString(cmd->getCommand()->getNetCommandType())));
#if defined(GENONLINE)

#endif
#if defined(GENONLINE)
				if (senderSlot == -1 || (senderSlot >= 0 && !isCommandFromSender(cmd->getCommand(), senderSlot))) {
					continue; // not acked and not processed
				}
				if (senderSlot >= 0 && cmd->getCommand()->getNetCommandType() == NETCOMMANDTYPE_WRAPPER && (Int)cmd->getCommand()->getPlayerID() != senderSlot) {
					noteWrapperPassedOn(cmd->getCommand(), senderSlot);
				}
#endif

				if (CommandRequiresAck(cmd->getCommand())) {
					ackCommand(cmd, m_localSlot);
#if defined(GENONLINE)
					if (isDuplicateCommand(cmd->getCommand())) {
						continue; // a redundant copy, acked again in case the first ack was lost
					}
#endif
				}
				if (!processNetCommand(cmd)) {
					sendRemoteCommand(cmd);
				}
			}
#if defined(GENONLINE)
			m_currentSenderSlot = -1;
#endif

			deleteInstance(cmdList);
			cmdList = nullptr;

			// signal that this has been processed.
			m_transport->m_inBuffer[i].length = 0;
		} else {
			break;
		}
	}

#if defined(GENONLINE)
#if !RETAIL_COMPATIBLE_NETWORKING
	m_currentSenderSlot = -1;
#endif

#endif
	NetCommandList *cmdList = m_netCommandWrapperList->getReadyCommands();
	for (NetCommandRef* cmd = cmdList->getFirstMessage(); cmd; cmd = cmd->getNext()) {
#if defined(GENONLINE)
		// a command put together from pieces some other peer passed on counts as passed on by that peer
		m_currentSenderSlot = wrapperPassedOnBy(cmd->getCommand());
		if (m_currentSenderSlot < 0 || !isCommandFromSender(cmd->getCommand(), m_currentSenderSlot)) {
			m_currentSenderSlot = -1;
			continue; // the command inside the pieces is held to the same rule as one sent plain
		}
#endif
		if (CommandRequiresAck(cmd->getCommand())) {
			ackCommand(cmd, m_localSlot);
#if defined(GENONLINE)
			if (isDuplicateCommand(cmd->getCommand())) {
				continue;
			}
#endif
		}
		if (!processNetCommand(cmd)) {
			sendRemoteCommand(cmd);
		}
	}
#if defined(GENONLINE)
	m_currentSenderSlot = -1;
#endif

	deleteInstance(cmdList);
	cmdList = nullptr;
}

/**
 * This is where the non-synchronized network commands should be processed.
 * Return TRUE if the command should not be relayed. Return FALSE if it should be relayed.
 */
Bool ConnectionManager::processNetCommand(NetCommandRef *ref) {
	NetCommandMsg *msg = ref->getCommand();
	NetCommandType cmdType = msg->getNetCommandType();

#if defined(GENONLINE)
	// Track the command ids of each player, the ids far away from them are free for passed on frame infos.
	if (DoesCommandRequireACommandID(cmdType) && msg->getPlayerID() < MAX_SLOTS && msg->getPlayerID() != m_localSlot) {
		const UnsignedInt from = msg->getPlayerID();
		const UnsignedShort distance = (UnsignedShort)(msg->getID() - m_lastSeenCommandID[from]);
		if (m_haveLastSeenCommandID[from] == FALSE || distance < 0x4000 || distance > 0xC000) {
			m_lastSeenCommandID[from] = msg->getID();
			m_haveLastSeenCommandID[from] = TRUE;
		}
	}

#endif
	// Handle ACK commands first (before connection validation)
	if ((cmdType == NETCOMMANDTYPE_ACKSTAGE1) ||
			(cmdType == NETCOMMANDTYPE_ACKSTAGE2) ||
			(cmdType == NETCOMMANDTYPE_ACKBOTH)) {
		processAck(msg);
		return FALSE;
	}

	// Early validation checks
	if (msg->getPlayerID() >= MAX_SLOTS) {
		return TRUE;
	}

	if ((m_connections[msg->getPlayerID()] == nullptr) && (msg->getPlayerID() != m_localSlot)) {
		// if this is from a player that is no longer in the game, then ignore them.
		return TRUE;
	}

	// Handle WRAPPER commands (before second connection validation)
	if (cmdType == NETCOMMANDTYPE_WRAPPER) {
		processWrapper(ref); // need to send the NetCommandRef since we have to construct the relay for the wrapped command.
		return FALSE;
	}

	if (msg->getPlayerID() != m_localSlot) {
		if (m_connections[msg->getPlayerID()] == nullptr) {
			return TRUE;
		}
	}

	// Don't allow an out of date command to be sent through.
	// Its unnecessary traffic and it could cause problems.
	//
	// This was a fix for a command count bug where a command would be
	// executed, then a command for that old frame would be added to the
	// FrameData for that frame + 256, and would screw up the command count.
	if (IsCommandSynchronized(cmdType)) {
		if (ref->getCommand()->getExecutionFrame() < TheGameLogic->getFrame()) {
			return TRUE;
		}
	}

	// Handle disconnect commands as a range
	if ((cmdType > NETCOMMANDTYPE_DISCONNECTSTART) && (cmdType < NETCOMMANDTYPE_DISCONNECTEND)) {
		m_disconnectManager->processDisconnectCommand(ref, this);
		return TRUE;
	}

	// Process command by type
	switch (cmdType) {

		case NETCOMMANDTYPE_FRAMEINFO: {
			processFrameInfo((NetFrameCommandMsg *)msg);
			// need to set the relay so we don't send it to ourselves.
			SlotMaskType relay = ref->getRelay();
			relay = relay & (AllSlotsMask() ^ (1 << m_localSlot));
			ref->setRelay(relay);
			return FALSE;
		}

		case NETCOMMANDTYPE_PROGRESS: {
			//DEBUG_LOG(("ConnectionManager::processNetCommand - got a progress net command from player %d", msg->getPlayerID()));
			processProgress((NetProgressCommandMsg *) msg);
			// need to set the relay so we don't send it to ourselves.
			SlotMaskType relay = ref->getRelay();
			relay = relay & (AllSlotsMask() ^ (1 << m_localSlot));
			ref->setRelay(relay);
			return FALSE;
		}

		case NETCOMMANDTYPE_TIMEOUTSTART:
			DEBUG_LOG(("ConnectionManager::processNetCommand - got a TimeOut GameStart net command from player %d", msg->getPlayerID()));
			processTimeOutGameStart(msg);
			return FALSE;

		case NETCOMMANDTYPE_RUNAHEADMETRICS:
			processRunAheadMetrics((NetRunAheadMetricsCommandMsg *)msg);
			return TRUE;

		case NETCOMMANDTYPE_KEEPALIVE:
			return TRUE;

		case NETCOMMANDTYPE_DISCONNECTCHAT:
			processDisconnectChat((NetDisconnectChatCommandMsg *)msg);
			return FALSE;

		case NETCOMMANDTYPE_LOADCOMPLETE:
			DEBUG_LOG(("ConnectionManager::processNetCommand - got a Load Complete net command from player %d", msg->getPlayerID()));
			processLoadComplete(msg);
			return FALSE;

		case NETCOMMANDTYPE_CHAT:
#if defined(GENONLINE)
			if (holdPassedOnChat((NetChatCommandMsg *)msg)) {
				return FALSE; // shown once the author's signature checks out
			}
#endif
			processChat((NetChatCommandMsg *)msg);
			return FALSE;

#if defined(GENONLINE)
		case NETCOMMANDTYPE_SIGNATURES:
			processSignatures((NetSignaturesCommandMsg *)msg);
			return FALSE;
#endif
#if defined(GENONLINE)

#endif
		case NETCOMMANDTYPE_FILE:
			processFile((NetFileCommandMsg *)msg);
			return FALSE;

		case NETCOMMANDTYPE_FILEANNOUNCE:
			processFileAnnounce((NetFileAnnounceCommandMsg *)msg);
			return FALSE;

		case NETCOMMANDTYPE_FILEPROGRESS:
			processFileProgress((NetFileProgressCommandMsg *)msg);
			return FALSE;

		case NETCOMMANDTYPE_FRAMERESENDREQUEST:
			processFrameResendRequest((NetFrameResendRequestCommandMsg *)msg);
			return TRUE;

		default:
			return FALSE;
	}
}

void ConnectionManager::processFrameResendRequest(NetFrameResendRequestCommandMsg *msg) {
	// first make sure this is a valid slot
	const UnsignedInt playerID = msg->getPlayerID();
	if (playerID >= MAX_SLOTS) {
		return;
	}

	// make sure this player is still in our game.
	if ((m_connections[playerID] == nullptr) || (m_connections[playerID]->isQuitting() == TRUE)) {
		return;
	}

	sendFrameDataToPlayer(playerID, msg->getFrameToResend());
}

/**
 * We have received a wrapper for a command too big to fit in a packet.
 */
void ConnectionManager::processWrapper(NetCommandRef *ref)
{
	NetWrapperCommandMsg *wrapperMsg = (NetWrapperCommandMsg *)(ref->getCommand());
	UnsignedShort commandID = wrapperMsg->getWrappedCommandID();
	DEBUG_LOG_LEVEL(DEBUG_LEVEL_NET, ("ConnectionManager::processWrapper() - wrapped commandID is %d, commandID is %d",
		commandID, wrapperMsg->getID()));
	Int origProgress = 0;
	FileCommandMap::iterator fcIt = s_fileCommandMap.find(commandID);
	if (fcIt != s_fileCommandMap.end())
	{
		origProgress = s_fileProgressMap[m_localSlot][commandID];
	}
	DEBUG_LOG_LEVEL(DEBUG_LEVEL_NET, ("ConnectionManager::processWrapper() - origProgress[%d] == %d for command %d",
		m_localSlot, origProgress, commandID));

	m_netCommandWrapperList->processWrapper(ref);

	if (fcIt != s_fileCommandMap.end())
	{
		Int newProgress = m_netCommandWrapperList->getPercentComplete(commandID);
		DEBUG_LOG_LEVEL(DEBUG_LEVEL_NET, ("ConnectionManager::processWrapper() - newProgress[%d] == %d for command %d",
			m_localSlot, newProgress, commandID));
		if (newProgress > origProgress && newProgress < 100)
		{
			DEBUG_LOG_LEVEL(DEBUG_LEVEL_NET, ("ConnectionManager::processWrapper() - sending a NetFileProgressCommandMsg"));
			s_fileProgressMap[m_localSlot][commandID] = newProgress;

			Int progressMask = AllSlotsMask() ^ (1 << m_localSlot);
			NetFileProgressCommandMsg *msg = newInstance(NetFileProgressCommandMsg);
			msg->setPlayerID(m_localSlot);
			msg->setID(0);
			if (DoesCommandRequireACommandID(msg->getNetCommandType()))
			{
				msg->setID(GenerateNextCommandID());
			}
			msg->setFileID(commandID);
			msg->setProgress(newProgress);
			sendLocalCommand(msg, progressMask);
			processFileProgress(msg);
			msg->detach();
		}
	}
}

/**
 * A client has sent us their run ahead metrics, lets store them away for future calculations.
 */
void ConnectionManager::processRunAheadMetrics(NetRunAheadMetricsCommandMsg *msg)
{
	const UnsignedInt playerID = msg->getPlayerID();
	if (playerID >= MAX_SLOTS) {
		return;
	}
	if (isPlayerConnected(playerID)) {
		m_latencyAverages[playerID] = msg->getAverageLatency();
		m_fpsAverages[playerID] = msg->getAverageFps();
#if defined(GENONLINE)
		m_runAheadMetricsReceived[playerID] = TRUE;
#endif
#if defined(GENONLINE)
		if (timeGetTime() >= m_ctlIgnoreUntil) {
			for (Int sender = 0; sender < MAX_SLOTS; ++sender) {
				// NO_CUSHION is above any cushion, the lowest report of the window wins
				m_ctlMin[playerID][sender] = std::min(m_ctlMin[playerID][sender], msg->getCushionMin(sender));
				m_ctlReportLate[playerID] += msg->getLate(sender);
			}
			m_ctlReportStall[playerID] += msg->getStallMs();
			m_ctlReportTime[playerID] = timeGetTime();
			if (msg->getScreenshot()) {
				m_ctlScreenshotSeen = TRUE;
			}
		}
#endif
		//DEBUG_LOG(("ConnectionManager::processRunAheadMetrics - player %d, fps = %d, latency = %f", playerID, msg->getAverageFps(), msg->getAverageLatency()));
#if defined(GENONLINE)

		// GENONLINE_CHANGE: Modern machines render well above 100 fps even in the foreground.
#endif
#if defined(GENONLINE)
		if (m_fpsAverages[playerID] > 1000) {
			m_fpsAverages[playerID] = 1000;
		}
#else
		if (m_fpsAverages[playerID] > 100) {
			// limit the reported frame rate average to 100.  This is done because if a
			// user alt-tab's out of the game their frame rate climbs to in the neighborhood of
			// 300, that was deemed "ugly" by the powers that be.
			m_fpsAverages[playerID] = 100;
		}
#endif
	}
}

void ConnectionManager::processDisconnectChat(NetDisconnectChatCommandMsg *msg)
{
	UnicodeString unitext;
	UnicodeString name;
	const UnsignedInt playerID = msg->getPlayerID();
	if (playerID >= MAX_SLOTS) {
		return;
	}
#if defined(GENONLINE)
	// GenOnline @feature arcticdolphin 28/11/2026 An online game drops the disconnect window lines of a player the service lists as muted.
	if (DropsIncomingMatchChatFromSlot((Int)playerID, playerID == m_localSlot)) {
		return;
	}
#endif
	if (playerID == m_localSlot) {
		name = m_localUser->GetName();
	} else if (isPlayerConnected(playerID)) {
		name = m_connections[playerID]->getUser()->GetName();
	}
	unitext.format(L"[%ls] %ls", name.str(), msg->getText().str());
#if defined(GENONLINE)
	// GenOnline @feature arcticdolphin 28/11/2026 A line of another player follows the chat filter option.
	FilterInboundChat(unitext, playerID == m_localSlot);
#endif
//	DEBUG_LOG(("ConnectionManager::processDisconnectChat - got message from player %d, message is %ls", playerID, unitext.str()));
	TheDisconnectMenu->showChat(unitext); // <-- need to implement this
}

#if defined(GENONLINE)
// True when an active sender sent the line to no active player outside its allies.
static Bool IsAlliesOnlyChat(const Player *sender, Int playerMask)
{
	if (!sender->isPlayerActive())
	{
		return FALSE;
	}
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		const Player *other = ThePlayerList->getPlayerFromSlotIndex(i);
		if (other != nullptr && other != sender && other->isPlayerActive() && (playerMask & (1 << i)) != 0
			&& sender->getRelationship(other->getDefaultTeam()) != ALLIES)
		{
			return FALSE;
		}
	}
	return TRUE;
}
#endif

void ConnectionManager::processChat(NetChatCommandMsg *msg)
{
	UnicodeString unitext;
	UnicodeString name;
	const UnsignedInt playerID = msg->getPlayerID();
	if (playerID >= MAX_SLOTS) {
		return;
	}
#if defined(GENONLINE)
	// GenOnline @feature arcticdolphin 28/11/2026 An online game drops the lines of a player the service lists as muted.
	if (DropsIncomingMatchChatFromSlot((Int)playerID, playerID == m_localSlot)) {
		return;
	}
#endif
	//DEBUG_LOG(("processChat(): playerID = %d", playerID));
	if (playerID == m_localSlot) {
		name = m_localUser->GetName();
		//DEBUG_LOG(("connection is null, using %ls", name.str()));
	} else if ((m_connections[playerID] != nullptr) && (m_connections[playerID]->isQuitting() == FALSE)) {
		name = m_connections[playerID]->getUser()->GetName();
		//DEBUG_LOG(("connection is non-null, using %ls", name.str()));
	}
#if defined(GENONLINE)
	// GenOnline @feature arcticdolphin 28/11/2026 A line of another player follows the chat filter option.
	// GenOnline @feature arcticdolphin 01/12/2026 Only the message is filtered, so the name stays a span of its own.
	UnicodeString filteredText = GenOnlineStripSpans(msg->getText());
	FilterInboundChat(filteredText, playerID == m_localSlot);
	unitext.format(L"[%ls] %ls", name.str(), filteredText.str());
#else
	unitext.format(L"[%ls] %ls", name.str(), msg->getText().str());
#endif
//	DEBUG_LOG(("ConnectionManager::processChat - got message from player %d (mask %8.8X), message is %ls", playerID, msg->getPlayerMask(), unitext.str()));

	const Player *player = ThePlayerList->getPlayerFromSlotIndex(playerID);
	if (!player)
	{
		TheInGameUI->message(L"%ls", unitext.str());
#if defined(GENONLINE)
		LocalApiLiveChatInGame((Int)playerID, name, msg->getText(), msg->getPlayerMask(), playerID == m_localSlot);
#endif
		return;
	}

	Bool fromObserver = !player->isPlayerActive();
	Bool amIObserver = !ThePlayerList->getLocalPlayer()->isPlayerActive();
#if defined(GENONLINE)
	// GenOnline @feature arcticdolphin 02/12/2026 An observer whose slot the service marked for chat.observer_everyone also reaches the players.
	const Bool observerToPlayers = fromObserver && ShowsMatchChatLineFromSlot((Int)playerID, FALSE, TRUE);
	Bool canSeeChat = ShowsMatchChatLineFromSlot((Int)playerID, amIObserver, fromObserver) && !TheGameInfo->getConstSlot(playerID)->isMuted();
#else
	Bool canSeeChat = (amIObserver || !fromObserver) && !TheGameInfo->getConstSlot(playerID)->isMuted();
#endif

	if ( ((1<<m_localSlot) & msg->getPlayerMask() ) && canSeeChat  )
	{
		RGBColor rgb;
		rgb.setFromInt(player->getPlayerColor());
#if defined(GENONLINE)
		// Peer to peer chat has no service mentions, so @name of the local player is matched here.
		const Bool isMention = playerID != m_localSlot && ChatTextMentionsName(msg->getText().str(), m_localUser->GetName().str());
		// GenOnline @feature arcticdolphin 01/12/2026 The name takes the player colour and the message is white. A line to everyone or to observers starts with a tag, while an allies line has none.
		rgb.setFromInt(isMention ? DetermineMentionColor() : GOUIColor(GOUICOLOR_TEXT, GameMakeColor(255, 255, 255, 255)));
		GenOnlineChatLineParts parts;
		if (fromObserver && !observerToPlayers)
		{
			parts.scope = TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlineChatObservers", L"Observers");
			parts.scopeColor = GOUIColor(GOUICOLOR_MUTED, GameMakeColor(192, 192, 192, 255));
		}
		else if (!IsAlliesOnlyChat(player, msg->getPlayerMask()))
		{
			parts.scope = TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlineChatAll", L"All");
			parts.scopeColor = GOUIColor(GOUICOLOR_NOTICE, GameMakeColor(255, 194, 15, 255));
		}
		parts.name = name;
		parts.nameColor = fromObserver ? GOUIColor(GOUICOLOR_MUTED, GameMakeColor(192, 192, 192, 255)) : player->getPlayerColor();
		parts.dimColor = GOUIColor(GOUICOLOR_CHAT_TIME, GameMakeColor(106, 109, 150, 255));
		parts.message = filteredText;
		// GenOnline @feature arcticdolphin 02/12/2026 The message area does not wrap, so a line with right-to-left text is laid out as one line.
		const UnicodeString line = GenOnlineLayoutRtlText(GenOnlineChatLine(parts), 0, GenOnlineMeasureText());
		TheInGameUI->messageColor(true, &rgb, UnicodeString(L"%ls"), line.str());
		// GenOnline @feature arcticdolphin 09/12/2026 Staff hovering the line see its English text.
		NoteMatchChatLine(line, (Int)playerID, msg->getText());
		LocalApiLiveChatInGame((Int)playerID, name, msg->getText(), msg->getPlayerMask(), playerID == m_localSlot);
#else
		TheInGameUI->messageColor(&rgb, L"%ls", unitext.str());
#endif

		// feedback for received chat messages in-game
#if defined(GENONLINE)
		if (isMention)
		{
			GenOnlinePlayMentionSound();
		}
		else
#endif
#if defined(GENONLINE)
		{
			AudioEventRTS audioEvent("GUICommunicatorIncoming");
			TheAudio->addAudioEvent(&audioEvent);
		}
#else
		AudioEventRTS audioEvent("GUICommunicatorIncoming");
		TheAudio->addAudioEvent(&audioEvent);
#endif
	}
}

void ConnectionManager::processFile(NetFileCommandMsg *msg)
{
#ifdef DEBUG_LOGGING
	UnicodeString log;
#if defined(GENONLINE)
	UnicodeString uFilename;
	uFilename.translate(msg->getPortableFilename());
	log.format(L"Saw file transfer: '%s' of %d bytes from %d", uFilename.str(), msg->getFileLength(), msg->getPlayerID());
#else
	log.format(L"Saw file transfer: '%hs' of %d bytes from %d", msg->getPortableFilename().str(), msg->getFileLength(), msg->getPlayerID());
#endif
	DEBUG_LOG(("%ls", log.str()));
#endif

	AsciiString realFileName = msg->getRealFilename();
	if (realFileName.isEmpty())
	{
		// TheSuperHackers @security slurmlord 18/06/2025 As the file name/path from the NetFileCommandMsg failed to normalize,
		// in other words is bogus and points outside of the approved target directory, avoid an arbitrary file overwrite vulnerability
		// by simply returning and let the transfer time out.
		DEBUG_LOG(("Got a file name transferred that failed to normalize: '%s'!", msg->getPortableFilename().str()));
		return;
	}

	// TheSuperHackers @security bobtista 06/11/2025 Validate file extension to prevent arbitrary file types
	if (!hasValidTransferFileExtension(realFileName))
	{
		DEBUG_LOG(("File '%s' has invalid extension for transfer operations.", realFileName.str()));
		return;
	}

	if (TheFileSystem->doesFileExist(realFileName.str()))
	{
		DEBUG_LOG(("File exists already!"));
		//return;
	}

	UnsignedByte *buf = msg->getFileData();
	Int len = msg->getFileLength();

	// uncompress Targas
#ifdef COMPRESS_TARGAS
	Bool deleteBuf = FALSE;
	if (msg->getPortableFilename().endsWith(".tga") && CompressionManager::isDataCompressed(buf, len))
	{
		Int uncompLen = CompressionManager::getUncompressedSize(buf, len);
		UnsignedByte *uncompBuffer = NEW UnsignedByte[uncompLen];
		Int actualLen = CompressionManager::decompressData(buf, len, uncompBuffer, uncompLen);
		if (actualLen == uncompLen)
		{
			DEBUG_LOG(("Uncompressed Targa after map transfer"));
			deleteBuf = TRUE;
			buf = uncompBuffer;
			len = uncompLen;
		}
		else
		{
			DEBUG_LOG(("Failed to uncompress Targa after map transfer"));
			delete[] uncompBuffer; // failed to decompress, so just use the source
		}
	}
#endif // COMPRESS_TARGAS

	// TheSuperHackers @security bobtista 12/02/2026 Validate file content in memory before writing to disk
	if (!hasValidTransferFileContent(realFileName, buf, len))
	{
		DEBUG_LOG(("File '%s' failed content validation. Transfer aborted.", realFileName.str()));
#ifdef COMPRESS_TARGAS
		if (deleteBuf)
		{
			delete[] buf;
			buf = nullptr;
		}
#endif // COMPRESS_TARGAS
		return;
	}

	File *fp = TheFileSystem->openFile(realFileName.str(), File::CREATE | File::BINARY | File::WRITE);
	if (fp)
	{
		fp->write(buf, len);
		fp->close();
		fp = nullptr;
		DEBUG_LOG(("Wrote %d bytes to file %s!", len, realFileName.str()));

	}
	else
	{
		DEBUG_LOG(("Cannot open file!"));
	}

	DEBUG_LOG(("ConnectionManager::processFile() - sending a NetFileProgressCommandMsg"));

	Int commandID = msg->getID();
	Int newProgress = 100;

	s_fileProgressMap[m_localSlot][commandID] = newProgress;

	Int progressMask = AllSlotsMask() ^ (1 << m_localSlot);
	NetFileProgressCommandMsg *progressMsg = newInstance(NetFileProgressCommandMsg);
	progressMsg->setPlayerID(m_localSlot);
	progressMsg->setID(0);
	if (DoesCommandRequireACommandID(progressMsg->getNetCommandType()))
	{
		progressMsg->setID(GenerateNextCommandID());
	}
	progressMsg->setFileID(commandID);
	progressMsg->setProgress(newProgress);
	sendLocalCommand(progressMsg, progressMask);
	processFileProgress(progressMsg);
	progressMsg->detach();

#ifdef COMPRESS_TARGAS
	if (deleteBuf)
	{
		delete[] buf;
		buf = nullptr;
	}
#endif // COMPRESS_TARGAS
}

void ConnectionManager::processFileAnnounce(NetFileAnnounceCommandMsg *msg)
{
	DEBUG_LOG(("ConnectionManager::processFileAnnounce() - expecting '%s' (%s) in command %d", msg->getPortableFilename().str(), msg->getRealFilename().str(), msg->getFileID()));
	s_fileCommandMap[msg->getFileID()] = msg->getRealFilename();
	s_fileRecipientMaskMap[msg->getFileID()] = msg->getPlayerMask();
	for (Int i=0; i<MAX_SLOTS; ++i)
	{
		if ( (1<<i) & msg->getPlayerMask() )
		{
			s_fileProgressMap[i][msg->getFileID()] = 0;
		}
		else
		{
			s_fileProgressMap[i][msg->getFileID()] = 100; // they don't need to get it, so they're already done.
		}
	}
}

void ConnectionManager::processFileProgress(NetFileProgressCommandMsg *msg)
{
	DEBUG_LOG(("ConnectionManager::processFileProgress() - command %d is at %d%%",
		msg->getFileID(), msg->getProgress()));

	const UnsignedInt playerID = msg->getPlayerID();
	if (playerID >= MAX_SLOTS) {
		return;
	}
	const UnsignedShort fileID = msg->getFileID();
	const Int oldProgress = s_fileProgressMap[playerID][fileID];
	s_fileProgressMap[playerID][fileID] = std::max(msg->getProgress(), oldProgress);
}

void ConnectionManager::processProgress( NetProgressCommandMsg *msg )
{
	TheGameLogic->processProgress(msg->getPlayerID(), msg->getPercentage());
}

void ConnectionManager::processLoadComplete( NetCommandMsg *msg )
{
	TheGameLogic->processProgressComplete(msg->getPlayerID());
}

void ConnectionManager::processTimeOutGameStart( NetCommandMsg *msg )
{
	TheGameLogic->timeOutGameStart();
}

/**
 * Another client has sent us the command count for a new frame.
 */
void ConnectionManager::processFrameInfo(NetFrameCommandMsg *msg) {
	//stupid frame info, why don't you process yourself?

	const UnsignedInt playerID = msg->getPlayerID();

	if (playerID < MAX_SLOTS) {
		if (m_frameData[playerID] != nullptr) {
#if defined(GENONLINE)
			if (msg->hasSignature()) {
				storeFrameSignature((Int)playerID, msg->getExecutionFrame(), msg->getSignature(), m_currentSenderSlot == (Int)playerID);
			}
			if (m_currentSenderSlot >= 0 && (Int)playerID != m_currentSenderSlot) {
				noteFramePassedOn((Int)playerID, msg->getExecutionFrame(), m_currentSenderSlot, m_frameData[playerID]->getFrameCommandCount(msg->getExecutionFrame()) != msg->getCommandCount());
			}
#endif
//			DEBUG_LOG(("ConnectionManager::processFrameInfo - player %d, frame %d, command count %d, received on frame %d", playerID, msg->getExecutionFrame(), msg->getCommandCount(), TheGameLogic->getFrame()));
#if defined(GENONLINE)
			// a redundant copy of a frame that was already seen says nothing about how early frames arrive
			NetCommandList *frameCommands = m_frameData[playerID]->getFrameCommandList(msg->getExecutionFrame());
			const Bool isCopy = (frameCommands != nullptr) && (frameCommands->findMessage(msg) != nullptr);
#endif
			m_frameData[playerID]->setFrameCommandCount(msg->getExecutionFrame(), msg->getCommandCount());
#if defined(GENONLINE)
			if (!isCopy && (playerID != (UnsignedInt)m_localSlot) && (TheGameLogic != nullptr)) {
				const Int cushion = (Int)msg->getExecutionFrame() - (Int)TheGameLogic->getFrame();
				const time_t cushionTime = timeGetTime();
				m_cushionStats[playerID].note(cushion, cushionTime);
				// frame infos of one packet share the ms
				enum { PACE_SAME_BURST_MS = 2, PACE_GAP_SAMPLE_CAP_MS = 100 };	// caps the gap sample
				if (m_paceLastFreshMs[playerID] != 0 && (cushionTime - m_paceLastFreshMs[playerID]) >= PACE_SAME_BURST_MS) {
					const Real gap = (Real)std::min<time_t>(cushionTime - m_paceLastFreshMs[playerID], PACE_GAP_SAMPLE_CAP_MS);
					if (m_paceGapAvgMs[playerID] <= 0.0f) {
						m_paceGapAvgMs[playerID] = gap;
						m_paceGapDevMs[playerID] = gap * 0.5f;
					} else {
						const Real deviation = (gap > m_paceGapAvgMs[playerID]) ? (gap - m_paceGapAvgMs[playerID]) : (m_paceGapAvgMs[playerID] - gap);
						m_paceGapDevMs[playerID] += (deviation - m_paceGapDevMs[playerID]) * 0.25f;
						m_paceGapAvgMs[playerID] += (gap - m_paceGapAvgMs[playerID]) * 0.125f;
					}
				}
				m_paceLastFreshMs[playerID] = cushionTime;
				if (msg->getExecutionFrame() >= m_ctlValidFromExec[playerID]) {
					m_ctlWindowMin[playerID] = std::min(m_ctlWindowMin[playerID], cushion);
					if (cushion <= 0) {
						++m_ctlLateCount[playerID];
					}
				}
			}
#endif
		}
	}
}

/**
 * We just got a stage 1 ack from someone.  So we should remove it from the connection that sent it so
 * it doesn't keep resending it.
 */
void ConnectionManager::processAckStage1(NetCommandMsg *msg) {
#if defined(RTS_DEBUG)
	Bool doDebug = (msg->getNetCommandType() == NETCOMMANDTYPE_DISCONNECTFRAME) ? TRUE : FALSE;
#endif

	const UnsignedInt playerID = msg->getPlayerID();
	NetCommandRef *ref = nullptr;

#if defined(RTS_DEBUG)
	if (doDebug == TRUE) {
		DEBUG_LOG_LEVEL(DEBUG_LEVEL_NET, ("ConnectionManager::processAck - processing ack for command %d from player %d", ((NetAckStage1CommandMsg *)msg)->getCommandID(), playerID));
	}
#endif

	if (playerID < MAX_SLOTS) {
		if (m_connections[playerID] != nullptr) {
			ref = m_connections[playerID]->processAck(msg);
		}
	} else {
		DEBUG_CRASH(("ConnectionManager::processAck - %d is an invalid player number", playerID));
	}

	if (ref != nullptr) {
#if defined(GENONLINE)
		if (ref->getCommand()->getNetCommandType() == NETCOMMANDTYPE_FRAMEINFO || ref->getCommand()->getNetCommandType() == NETCOMMANDTYPE_SIGNEDFRAMEINFO) {
			const UnsignedInt ackedFrame = ref->getCommand()->getExecutionFrame();
#if defined(GENONLINE)
			if (isDirectSendActive()) {
				onDirectFrameAck(ackedFrame, (Int)playerID);
			} else
#endif
			{
				m_frameMetrics.processLatencyResponse(ackedFrame);
			}
#else
		if (ref->getCommand()->getNetCommandType() == NETCOMMANDTYPE_FRAMEINFO) {
			m_frameMetrics.processLatencyResponse(((NetFrameCommandMsg *)(ref->getCommand()))->getExecutionFrame());
#endif
		}

		deleteInstance(ref);
		ref = nullptr;
	}
}

/**
 * We just got a stage 2 ack from someone.  So remove it from the pending commands list so it doesn't
 * get sent in the case of a new packet router.
 */
void ConnectionManager::processAckStage2(NetCommandMsg *msg) {
	UnsignedShort commandID = 0;
	UnsignedByte playerID = 0;
	if (msg->getNetCommandType() == NETCOMMANDTYPE_ACKSTAGE2) {
		commandID = ((NetAckStage2CommandMsg *)msg)->getCommandID();
		playerID = ((NetAckStage2CommandMsg *)msg)->getOriginalPlayerID();
	} else if (msg->getNetCommandType() == NETCOMMANDTYPE_ACKBOTH) {
		commandID = ((NetAckBothCommandMsg *)msg)->getCommandID();
		playerID = ((NetAckBothCommandMsg *)msg)->getOriginalPlayerID();
	} else {
		return;
	}

	NetCommandRef *ref = m_pendingCommands->findMessage(commandID, playerID);
	if (ref != nullptr) {
		//DEBUG_LOG(("ConnectionManager::processAckStage2 - removing command %d from the pending commands list.", commandID));
		DEBUG_ASSERTCRASH((m_localSlot == playerID), ("Found a command in the pending commands list that wasn't originated by the local player"));
		m_pendingCommands->removeMessage(ref);
		deleteInstance(ref);
		ref = nullptr;
	} else {
		//DEBUG_LOG(("ConnectionManager::processAckStage2 - Couldn't find command %d from player %d in the pending commands list.", commandID, playerID));
	}

	ref = m_relayedCommands->findMessage(commandID, playerID);
	if (ref != nullptr) {
		//DEBUG_LOG(("ConnectionManager::processAckStage2 - found command ID %d from player %d in the relayed commands list.", commandID, playerID));
		SlotMaskType prevRelay = ref->getRelay();
		SlotMaskType relay = prevRelay & ~(1 << msg->getPlayerID());
		//DEBUG_LOG(("ConnectionManager::processAckStage2 - relay was %d and is now %d", relay, prevRelay));
		if (relay == 0) {
			//DEBUG_LOG(("ConnectionManager::processAckStage2 - relay is 0, removing command from the relayed commands list."));
			m_relayedCommands->removeMessage(ref);
			NetAckStage2CommandMsg *ackmsg = newInstance(NetAckStage2CommandMsg)(ref->getCommand());
			sendLocalCommand(ackmsg, 1 << ackmsg->getOriginalPlayerID());
			deleteInstance(ref);
			ref = nullptr;

			ackmsg->detach();
			ackmsg = nullptr;
		} else {
			ref->setRelay(relay);
		}
	}
}

/**
 * We just got a "both" ack from someone.  So process it as both a stage 1 and stage 2 ack.
 */
void ConnectionManager::processAck(NetCommandMsg *msg) {
	if ((msg->getNetCommandType() == NETCOMMANDTYPE_ACKSTAGE1) || (msg->getNetCommandType() == NETCOMMANDTYPE_ACKBOTH)) {
		processAckStage1(msg);
	}
	if ((msg->getNetCommandType() == NETCOMMANDTYPE_ACKSTAGE2) || (msg->getNetCommandType() == NETCOMMANDTYPE_ACKBOTH)) {
		processAckStage2(msg);
	}
}

/**
 * A player has just left our game. Delete their connection and frame data manager.
 * return codes are:
 * PLAYERLEAVECODE_UNKNOWN - player didn't have a valid slot number.
 * PLAYERLEAVECODE_CLIENT - someone in the game that wasn't us or the packet router.
 * PLAYERLEAVECODE_LOCAL - We are leaving the game, we could also be the packet router.
 * PLAYERLEAVECODE_PACKETROUTER - The packet router left the game.
 *
 * If we are leaving and are also the packet router, it will return the PLAYERLEAVECODE_LOCAL return code.
 */
PlayerLeaveCode ConnectionManager::processPlayerLeave(NetPlayerLeaveCommandMsg *msg) {
	UnsignedByte playerID = msg->getLeavingPlayerID();
	// GenOnline @bugfix arcticdolphin 24/11/2026 The leaving id comes from the packet and a player only ever sends its own leave.
	if (playerID >= MAX_SLOTS || playerID != msg->getPlayerID()) {
		return PLAYERLEAVECODE_UNKNOWN;
	}

#if defined(GENONLINE)
	// the network layer carries quit and disconnect as the same synchronized leave command
	LocalApiLivePlayerLeftSlot(playerID, "left");
	// GenOnline @feature arcticdolphin 14/12/2026 The service hears a leave from every client that processed it.
	GenOnlineNotePlayerRemoved(playerID, "left");
#endif
	if ((playerID != m_localSlot) && (m_connections[playerID] != nullptr)) {
		DEBUG_LOG(("ConnectionManager::processPlayerLeave() - setQuitting() on player %d on frame %d", playerID, TheGameLogic->getFrame()));
		m_connections[playerID]->setQuitting();
	}
	DEBUG_ASSERTCRASH(m_frameData[playerID] == nullptr || m_frameData[playerID]->getIsQuitting() == FALSE, ("Player %d is already quitting", playerID));
	if ((playerID != m_localSlot) && (m_frameData[playerID] != nullptr) && (m_frameData[playerID]->getIsQuitting() == FALSE)) {
		DEBUG_LOG(("ConnectionManager::processPlayerLeave - setQuitFrame on player %d for frame %d", playerID, TheGameLogic->getFrame()+1));
		m_frameData[playerID]->setQuitFrame(TheGameLogic->getFrame() + FRAMES_TO_KEEP + 1);
	}

	if (playerID == m_localSlot)
	{
		// we're leaving, so mark our connections and frame datas to go away.
		for (Int i=0; i<MAX_SLOTS; ++i)
		{
			if (m_connections[i])
			{
				m_connections[i]->clearCommandsExceptFrom(m_localSlot);
				m_connections[i]->setQuitting();
			}
		}
	}

	PlayerLeaveCode code = disconnectPlayer(playerID);
	DEBUG_LOG(("ConnectionManager::processPlayerLeave() - just disconnected player %d with ret code %d", playerID, code));
	if (code == PLAYERLEAVECODE_PACKETROUTER)
		resendPendingCommands();

	PopulateInGameDiplomacyPopup();
	return code;
}

UnsignedInt ConnectionManager::getPacketRouterFallbackSlot(Int packetRouterNumber) {
	if ((packetRouterNumber >= 0) && (packetRouterNumber < MAX_SLOTS)) {
		return m_packetRouterFallback[packetRouterNumber];
	}
	return MAX_SLOTS;
}

UnsignedInt ConnectionManager::getPacketRouterSlot() {
	return m_packetRouterSlot;
}

Bool ConnectionManager::areAllQueuesEmpty() {
	Bool retval = TRUE;
	for (Int i = 0; (i < MAX_SLOTS) && retval; ++i) {
		if (m_connections[i] != nullptr) {
			if (m_connections[i]->isQueueEmpty() == FALSE) {
				//DEBUG_LOG(("ConnectionManager::areAllQueuesEmpty() - m_connections[%d] is not empty", i));
				//m_connections[i]->debugPrintCommands();
				retval = FALSE;
			}
		}
	}

	return retval;
}

Bool ConnectionManager::canILeave() {
	return areAllQueuesEmpty();
}

/**
 * The local player is leaving. Tell the local player as well as the other players
 * to remove this player at the specified frame.
 */
void ConnectionManager::handleLocalPlayerLeaving(UnsignedInt frame) {
	NetPlayerLeaveCommandMsg *msg = newInstance(NetPlayerLeaveCommandMsg);

	msg->setLeavingPlayerID(m_localSlot);
	msg->setExecutionFrame(frame);
	if (DoesCommandRequireACommandID(msg->getNetCommandType())) {
		msg->setID(GenerateNextCommandID());
	}
	msg->setPlayerID(m_localSlot);

	DEBUG_LOG(("ConnectionManager::handleLocalPlayerLeaving - Local player leaving on frame %d", frame));
	DEBUG_ASSERTCRASH(m_packetRouterSlot >= 0, ("ConnectionManager::handleLocalPlayerLeaving, packet router is %d, illegal value.", m_packetRouterSlot));

	sendLocalCommand(msg);

	msg->detach();
}

/**
 * We just got a message that needs to be ack'd, so ack it!
 */
void ConnectionManager::ackCommand(NetCommandRef *ref, UnsignedInt localSlot) {
	NetCommandMsg *msg = ref->getCommand();
	NetCommandMsg *ackmsg;
	UnsignedShort commandID;
	UnsignedByte originalPlayerID;
	SlotMaskType sendRelay = 0;

	// Make send relay a bitmask for the connections that the relay will actually be sent to. This is
	// necessary to determine whether or not we have to wait to send a stage 2 ack.
	for (Int i = 0; i < MAX_SLOTS; ++i) {
		if (((m_connections[i] != nullptr) && (m_connections[i]->isQuitting() == FALSE))) {
			sendRelay = sendRelay | (1 << i);
		}
	}

#if defined(RTS_DEBUG)
	Bool doDebug = (msg->getNetCommandType() == NETCOMMANDTYPE_DISCONNECTFRAME) ? TRUE : FALSE;
#endif

	sendRelay = sendRelay & ref->getRelay();
	if (sendRelay == 0) {
		NetAckBothCommandMsg *bothmsg = newInstance(NetAckBothCommandMsg)(ref->getCommand());
		ackmsg = bothmsg;
		commandID = bothmsg->getCommandID();
		originalPlayerID = bothmsg->getOriginalPlayerID();
#if defined(RTS_DEBUG)
		if (doDebug) {
			DEBUG_LOG_LEVEL(DEBUG_LEVEL_NET, ("ConnectionManager::ackCommand - doing ack both for command %d from player %d", bothmsg->getCommandID(), bothmsg->getOriginalPlayerID()));
		}
#endif
	} else {
		NetAckStage1CommandMsg *stage1msg = newInstance(NetAckStage1CommandMsg)(ref->getCommand());
		ackmsg = stage1msg;
		commandID = stage1msg->getCommandID();
		originalPlayerID = stage1msg->getOriginalPlayerID();
#if defined(RTS_DEBUG)
		if (doDebug) {
			DEBUG_LOG_LEVEL(DEBUG_LEVEL_NET, ("ConnectionManager::ackCommand - doing ack stage 1 for command %d from player %d", stage1msg->getCommandID(), stage1msg->getOriginalPlayerID()));
		}
#endif
	}

	ackmsg->setPlayerID(localSlot); // Tell the player who this ack is coming from.

#if defined(GENONLINE)
#if !RETAIL_COMPATIBLE_NETWORKING
	// a peer other than the router that passed on a command of another player waits for the ack itself
	if ((m_currentSenderSlot >= 0) && (m_currentSenderSlot != (Int)msg->getPlayerID()) && (m_currentSenderSlot != (Int)m_packetRouterSlot) && (m_connections[m_currentSenderSlot] != nullptr)) {
		m_connections[m_currentSenderSlot]->sendNetCommandMsg(ackmsg, 1 << m_currentSenderSlot);
		ackmsg->detach();
		return;
	}
#endif

	// A command straight from its author is acked to it and a passed on one to the router. The arrival decides, not the own send mode, since peers can differ.
	Bool ackDirectly = CommandRequiresDirectSend(msg) && CommandRequiresAck(msg);
#if defined(GENONLINE) && !RETAIL_COMPATIBLE_NETWORKING
	if (!ackDirectly && sendRelay == 0 && msg->getPlayerID() < MAX_SLOTS && m_connections[msg->getPlayerID()] != nullptr) {
		// an unknown sender (anticheat transport) falls back to the own send mode
		ackDirectly = (m_currentSenderSlot >= 0) ? (m_currentSenderSlot == (Int)msg->getPlayerID()) : isDirectSendActive();
	}
#endif
	if (ackDirectly) {
#else
	if (CommandRequiresDirectSend(msg) && CommandRequiresAck(msg)) {
#endif
		// Send this ack directly back to the sending player, don't go through the packet router.
		if (msg->getPlayerID() < MAX_SLOTS) {
			if (m_connections[msg->getPlayerID()] != nullptr) {
				m_connections[msg->getPlayerID()]->sendNetCommandMsg(ackmsg, 1 << msg->getPlayerID());
			}
		}
	} else {
		// The local connection may be the packet router, in that case, the connection would be null.  So do something about it!
		if ((m_packetRouterSlot >= 0) && (m_packetRouterSlot < MAX_SLOTS)) {
			if (m_connections[m_packetRouterSlot] != nullptr) {
//				DEBUG_LOG(("ConnectionManager::ackCommand - acking command %d from player %d to packet router.", commandID, m_packetRouterSlot));
				m_connections[m_packetRouterSlot]->sendNetCommandMsg(ackmsg, 1 << m_packetRouterSlot);
			} else if (m_localSlot == m_packetRouterSlot) {
				// we are the packet router, send the ack to the player that sent the command.
				if (msg->getPlayerID() < MAX_SLOTS) {
					if (m_connections[msg->getPlayerID()] != nullptr) {
//						DEBUG_LOG(("ConnectionManager::ackCommand - acking command %d from player %d directly to player.", commandID, msg->getPlayerID()));
						m_connections[msg->getPlayerID()]->sendNetCommandMsg(ackmsg, 1 << msg->getPlayerID());
					} else {
	//					DEBUG_CRASH(("Connection to player is null"));
					}
				} else {
					DEBUG_CRASH(("Command sent by an invalid player ID."));
				}
			} else {
				DEBUG_CRASH(("Connection to packet router is null"));
			}
		} else {
			DEBUG_CRASH(("I don't know who the packet router is."));
		}
	}

	ackmsg->detach();
}

/**
 * This is where we relay a command from one client to others (including ourselves).
 * This should only be done by the current packet router.
 */
void ConnectionManager::sendRemoteCommand(NetCommandRef *msg) {
	SlotMaskType actualRelay = 0;
	if (msg->getCommand() == nullptr) {
		return;
	}

	DEBUG_LOG_LEVEL(DEBUG_LEVEL_NET, ("ConnectionManager::sendRemoteCommand - sending net command %d of type %s from player %d, relay is 0x%x",
		msg->getCommand()->getID(), GetNetCommandTypeAsString(msg->getCommand()->getNetCommandType()), msg->getCommand()->getPlayerID(), msg->getRelay()));

	const SlotMaskType relay = msg->getRelay();
	const UnsignedInt playerID = msg->getCommand()->getPlayerID();
	FrameDataManager *frameDataMgr = playerID < MAX_SLOTS ? m_frameData[playerID] : nullptr;
#if defined(GENONLINE)
	Bool isNew = TRUE;
#endif
	if ((relay & (1 << m_localSlot)) && (frameDataMgr != nullptr)) {
		if (IsCommandSynchronized(msg->getCommand()->getNetCommandType())) {
			DEBUG_LOG_LEVEL(DEBUG_LEVEL_NET, ("ConnectionManager::sendRemoteCommand - adding net command of type %s to player %d for frame %d", GetNetCommandTypeAsString(msg->getCommand()->getNetCommandType()), msg->getCommand()->getPlayerID(), msg->getCommand()->getExecutionFrame()));
#if defined(GENONLINE)
			isNew = frameDataMgr->addNetCommandMsg(msg->getCommand());
#else
			frameDataMgr->addNetCommandMsg(msg->getCommand());
#endif
#if defined(GENONLINE)
			if (isNew && m_currentSenderSlot >= 0 && (Int)playerID != m_currentSenderSlot) {
				noteFramePassedOn((Int)playerID, msg->getCommand()->getExecutionFrame(), m_currentSenderSlot, TRUE);
			}
			// GenOnline @bugfix arcticdolphin 15/12/2026 A player's own leave order says on which frame it leaves, which the disconnect handling waits for.
			if (msg->getCommand()->getNetCommandType() == NETCOMMANDTYPE_PLAYERLEAVE
				&& ((NetPlayerLeaveCommandMsg *)msg->getCommand())->getLeavingPlayerID() == playerID) {
				m_leaveOrderFrame[playerID] = msg->getCommand()->getExecutionFrame();
			}
#endif
		}
	}
#if defined(GENONLINE)

#endif
#if defined(GENONLINE)
	if (!isNew) {
		return; // a redundant copy, it was already relayed and counted
	}
#endif

	for (Int i = 0; i < MAX_SLOTS; ++i) {
		if ((relay & (1 << i)) && ((m_connections[i] != nullptr) && (m_connections[i]->isQuitting() == FALSE))) {
			DEBUG_LOG_LEVEL(DEBUG_LEVEL_NET, ("ConnectionManager::sendRemoteCommand - relaying command %d to player %d", msg->getCommand()->getID(), i));
			m_connections[i]->sendNetCommandMsg(msg->getCommand(), 1 << i);
			actualRelay = actualRelay | (1 << i);
		}
	}

	if ((actualRelay != 0) && (CommandRequiresAck(msg->getCommand()) == TRUE)) {
		NetCommandRef *ref = m_relayedCommands->addMessage(msg->getCommand());
		if (ref != nullptr) {
			ref->setRelay(actualRelay);
			//DEBUG_LOG(("ConnectionManager::sendRemoteCommand - command %d added to relayed commands with relay %d", msg->getCommand()->getID(), ref->getRelay()));
		}
	}

	// Do some metrics to find the minimum packet arrival cushion.
#if defined(GENONLINE)
	if (isNew && IsCommandSynchronized(msg->getCommand()->getNetCommandType())) {
#else
	if (IsCommandSynchronized(msg->getCommand()->getNetCommandType())) {
#endif
//		DEBUG_LOG(("ConnectionManager::sendRemoteCommand - about to call allCommandsReady"));
		if (allCommandsReady(msg->getCommand()->getExecutionFrame(), TRUE)) {
			UnsignedInt cushion = msg->getCommand()->getExecutionFrame() - TheGameLogic->getFrame();
			if ((cushion < m_smallestPacketArrivalCushion) || (m_smallestPacketArrivalCushion == -1)) {
				m_smallestPacketArrivalCushion = cushion;
			}
			m_frameMetrics.addCushion(cushion);
//			DEBUG_LOG(("Adding %d to cushion for frame %d", cushion, msg->getCommand()->getExecutionFrame()));
		}
	}
}

/**
 * ConnectionManager::update
 * Update the connections. Tell them to do the receive and send.  Also relay
 * commands to their final destinations as necessary.
 */
void ConnectionManager::update(Bool isInGame) {
//
// 1. do this
// 2. do that
// 3. do something else
// 4. blow something up
// 5. bust some cap
//

	if ((m_localAddr == 0) || (m_localPort == 0)) {
		// we don't have a local address or port yet, this is bad.
		DEBUG_ASSERTCRASH((m_localAddr != 0) && (m_localPort != 0), ("ConnectionManager doesn't have a local address."));
		return;
	}

	m_transport->doRecv();

	if (isInGame) {
		m_disconnectManager->update(this);
	}

	// take the packets from the transport, break them up into commands, and give them to the appropriate connections.
	doRelay();

	// send any necessary keep-alive packets.
	doKeepAlive();

#if defined(GENONLINE)
	// GenOnline @bugfix arcticdolphin 15/12/2026 The first connection filled the whole transport buffer each frame, so map transfers reached the players one after another.
	Int sendingConnections = 0;
	for (Int i = 0; i < MAX_SLOTS; ++i) {
		if ((m_connections[i] != nullptr) && (m_connections[i]->isQueueEmpty() == FALSE)) {
			++sendingConnections;
		}
	}
	const Int packetShare = (std::max)(1, MAX_MESSAGES / (std::max)(1, sendingConnections));
#endif

	for (Int i = 0; i < MAX_SLOTS; ++i) {
		if (m_connections[i] != nullptr) {
			/*
			if (m_connections[i]->isQueueEmpty() == FALSE) {
//				DEBUG_LOG(("ConnectionManager::update - calling doSend on connection %d", i));
			}
			*/

#if defined(GENONLINE)
			m_connections[i]->doSend(packetShare);
#else
			m_connections[i]->doSend();
#endif

			if (m_connections[i]->isQuitting() && m_connections[i]->isQueueEmpty())
			{
				DEBUG_LOG(("ConnectionManager::update - deleting connection for slot %d", i));
				deleteInstance(m_connections[i]);
				m_connections[i] = nullptr;
			}
		}

		if ((m_frameData[i] != nullptr) && (m_frameData[i]->getIsQuitting() == TRUE)) {
			if (m_frameData[i]->getQuitFrame() == TheGameLogic->getFrame()) {
				DEBUG_LOG(("ConnectionManager::update - deleting frame data for slot %d on quitting frame %d", i, m_frameData[i]->getQuitFrame()));
				deleteInstance(m_frameData[i]);
				m_frameData[i] = nullptr;
			}
		}
	}

#if defined(GENONLINE)
	updateShortGrouping();
#endif
	m_transport->doSend();
}

void ConnectionManager::updateRunAhead(Int oldRunAhead, Int frameRate, Bool didSelfSlug, Int nextExecutionFrame) {
#if !defined(GENONLINE)
	static time_t lasttimesent = 0;
#endif
	time_t curTime = timeGetTime();

#if defined(GENONLINE)
	m_lastKnownRunAhead = oldRunAhead;
	if (m_localSlot == m_packetRouterSlot) {
		updateControllerOutage(curTime);
	} else {
		m_fastDropStep = FALSE;
	}
#endif
#if defined(GENONLINE)

#if defined(GENONLINE)
	const time_t decisionInterval = getEffectiveDecisionIntervalMs(oldRunAhead);
#else
	const time_t decisionInterval = TheGlobalData->m_networkRunAheadMetricsTime;
#endif
#if defined(GENONLINE)
	const time_t gateInterval = (m_fastDropStep && FAST_DROP_DEAD_MS < decisionInterval) ? (time_t)FAST_DROP_DEAD_MS : decisionInterval;
#else
	const time_t gateInterval = decisionInterval;
#endif
	if ((m_lastRunAheadDecisionTime == 0) || ((curTime - m_lastRunAheadDecisionTime) > gateInterval)) {
#else
	if ((lasttimesent == 0) || ((curTime - lasttimesent) > TheGlobalData->m_networkRunAheadMetricsTime)) {
#endif
#if defined(GENONLINE)
		if (m_networkSettings.input_delay.formula.latency_window_ms <= 0) {
			// the in-band latency is averaged over the samples since the previous decision
			const UnsignedInt samples = (UnsignedInt)(decisionInterval * LOGICFRAMES_PER_SECOND / 1000);
			TheWritableGlobalData->m_networkLatencyHistoryLength = (samples > 30) ? samples : 30;
		}
#endif
		if (m_localSlot == m_packetRouterSlot) {
			// We are the packet router, time to compute a new run ahead for this game.
			m_latencyAverages[m_localSlot] = m_frameMetrics.getAverageLatency();

			// since we are now using the display frame rate rather than the logic frame rate to get our average FPS,
			// it doesn't make sense to send the desired logic frame rate if we "slugged" ourself.
//			if (didSelfSlug) {
//				m_fpsAverages[m_localSlot] = frameRate;
//			} else {
				m_fpsAverages[m_localSlot] = m_frameMetrics.getAverageFPS();
//			}
			if (didSelfSlug) {
				//DEBUG_LOG(("ConnectionManager::updateRunAhead - local player run ahead metrics, fps = %d, actual fps = %d, latency = %f, didSelfSlug = true", m_fpsAverages[m_localSlot], m_frameMetrics.getAverageFPS(), m_latencyAverages[m_localSlot]));
			} else {
				//DEBUG_LOG(("ConnectionManager::updateRunAhead - local player run ahead metrics, fps = %d, latency = %f, didSelfSlug = false", m_fpsAverages[m_localSlot], m_latencyAverages[m_localSlot]));
			}
			Int minFps;
			Int minFpsPlayer;
			getMinimumFps(minFps, minFpsPlayer);
			DEBUG_LOG_LEVEL(DEBUG_LEVEL_NET, ("ConnectionManager::updateRunAhead - max latency = %f, min fps = %d, min fps player = %d old FPS = %d", getMaximumLatency(), minFps, minFpsPlayer, frameRate));
			if ((minFps >= ((frameRate * 9) / 10)) && (minFps < frameRate)) {
				// if the minimum fps is within 10% of the desired framerate, then keep the current minimum fps.
				minFps = frameRate;
			}

			// TheSuperHackers @info this clamps the logic time scale fps in network games
#if defined(GENONLINE)
			minFps = clampLowFirst<Int>(minFps, MIN_LOGIC_FRAMES, TheNetwork->getFrameRate());
#else
			minFps = clampLowFirst<Int>(minFps, MIN_LOGIC_FRAMES, TheGlobalData->m_framesPerSecondLimit);
#endif
			DEBUG_LOG_LEVEL(DEBUG_LEVEL_NET, ("ConnectionManager::updateRunAhead - minFps after adjustment is %d", minFps));

			// TheSuperHackers @bugfix Mauller 21/08/2025 calculate the runahead so it always follows the latency
			// The runahead should always be rounded up to the next integer value to prevent variations in latency from causing stutter
			// The network slack pushes the runahead up to the next value when the latency is within the slack percentage of the current runahead
#if defined(GENONLINE)

			const Real runAheadSlackScale = 1.0f + (Real)TheGlobalData->m_networkRunAheadSlack / 100.0f;

			Int newRunAhead = ceilf(getMaximumLatency() * runAheadSlackScale * (Real)minFps);
#else
			const Real runAheadSlackScale = 1.0f + ( (Real)TheGlobalData->m_networkRunAheadSlack / 100.0f );
			Int newRunAhead = ceilf( getMaximumLatency() * runAheadSlackScale * (Real)minFps );
#endif

			// TheSuperHackers @info if the runahead goes below 3 logic frames it can start to introduce stutter
			// We also limit the upper range of the runahead to prevent it getting out of hand
#if defined(GENONLINE)
			Int minRunAheadForClamp = MIN_RUNAHEAD;
#else
			newRunAhead = std::clamp(newRunAhead, MIN_RUNAHEAD, MAX_FRAMES_AHEAD / 2);
#endif
#if defined(GENONLINE)
			minRunAheadForClamp = getRunAheadFloor();
#endif

#if defined(GENONLINE)
			// a lost packet is repaired by the copy in the next one, a send interval later: budget for it
			Int repairFrames = 0;
			if (m_networkSettings.input_delay.formula.repair_budget) {
				time_t repairInterval = 0;
				for (Int repairSlot = 0; repairSlot < MAX_SLOTS; ++repairSlot) {
					if (m_connections[repairSlot] != nullptr && m_connections[repairSlot]->getRedundancyDepth() > 0 && m_connections[repairSlot]->getFrameGrouping() > repairInterval) {
						repairInterval = m_connections[repairSlot]->getFrameGrouping();
					}
				}
				repairFrames = (Int)((repairInterval * LOGICFRAMES_PER_SECOND + 999) / 1000);
			}
			newRunAhead += repairFrames;
#endif
#if defined(GENONLINE)
#if defined(GENONLINE)
			newRunAhead = clampLowFirst<Int>(newRunAhead, minRunAheadForClamp, runAheadCap(m_networkSettings));
#else
			newRunAhead = clampLowFirst<Int>(newRunAhead, minRunAheadForClamp, MAX_FRAMES_AHEAD / 2);
#endif

#if defined(GENONLINE)
			const Bool controllerOn = m_networkSettings.input_delay.controller;
			const Int decreaseAfter = m_networkSettings.input_delay.formula.decrease_after_decisions;
			// a command that was issued but has not taken effect yet is the run ahead to decide from, not the one still running
			const Int baseRunAhead = (m_pendingExecFrame != 0 && oldRunAhead != m_pendingRunAhead && TheGameLogic->getFrame() <= m_pendingExecFrame + 2) ? m_pendingRunAhead : oldRunAhead;
			if (controllerOn)
			{
				newRunAhead = decideControllerRunAhead(baseRunAhead, newRunAhead, minRunAheadForClamp, curTime, decreaseAfter);
			}
			else
			{
				newRunAhead = applyDecreaseHold(baseRunAhead, newRunAhead, decreaseAfter);
			}
#endif

			NetRunAheadCommandMsg* msg = newInstance(NetRunAheadCommandMsg);
			msg->setPlayerID(m_localSlot);
			if (DoesCommandRequireACommandID(msg->getNetCommandType())) {
#else
			NetRunAheadCommandMsg *msg = newInstance(NetRunAheadCommandMsg);
			msg->setPlayerID(m_localSlot);
			if (DoesCommandRequireACommandID(msg->getNetCommandType())) {
#endif
				msg->setID(GenerateNextCommandID());
			}

			// needs to be set to the greater of getExecutionFrame and TheGameLogic->getFrame() + oldRunAhead
			// This prevents the case of...
			// run ahead starts at 30
			// run ahead changes to 10 at frame 31 (the command was created on frame 1)
			// run ahead changes to 10 at frame 56 (the command was created on frame 46)
			// notice that 56 is within the previous run ahead of 30 which has triggered
			// the frame command count being set for frames 1 through 60 since run ahead
			// didn't change for the first time till frame 31.  This creates an extra command
			// for frame 56 that isn't accounted for in the frame command count that is sent
			// out in the NetFrameCommandMsg.  sheesh.
			if (nextExecutionFrame > (TheGameLogic->getFrame() + oldRunAhead)) {
				msg->setExecutionFrame(nextExecutionFrame);
			} else {
				msg->setExecutionFrame(TheGameLogic->getFrame() + oldRunAhead);
			}

#if defined(GENONLINE) // provide instant responsiveness if there are no remote human players
			if (TheGenOnlineGame != nullptr)
			{
				NetworkMesh* pMesh = GenOnlineServicesManager::GetNetworkMesh();
				if (pMesh != nullptr)
				{
					if (pMesh->GetAllConnections().size() == 0)
					{
						newRunAhead = 0;
					}
				}
			}
#endif
#if defined(GENONLINE)

#endif
			msg->setRunAhead(newRunAhead);
			msg->setFrameRate(minFps);
#if defined(GENONLINE)
			m_pendingRunAhead = newRunAhead;
			m_pendingExecFrame = msg->getExecutionFrame();
#endif
#if defined(GENONLINE)

#endif
			//DEBUG_LOG(("ConnectionManager::updateRunAhead - new run ahead = %d, new frame rate = %d, execution frame %d", newRunAhead, minFps, msg->getExecutionFrame()));
			sendLocalCommand(msg, AllSlotsMask() ^ (1 << minFpsPlayer)); // Send the packet to everyone but the lowest FPS player.

			NetRunAheadCommandMsg *msg2 = newInstance(NetRunAheadCommandMsg);
			msg2->setPlayerID(m_localSlot);
			if (DoesCommandRequireACommandID(msg2->getNetCommandType())) {
				/*
				 * Ok there needs to be a big friggin comment about this change...
				 * What happens is that the two run ahead commands get sent to different players
				 * using different command ID's.  So player 1 has the run ahead command as command x
				 * and player 2 has the command as command x+1.  This is all good except when it comes
				 * to players being disconnected.  With the new disconnect scheme player 1 could potentially
				 * send his run ahead command to player 2 (or the other way around) to let player 2 catch
				 * up to him.  So if player 2 has his run ahead command as x+1 and now he gets player 1's
				 * command list with the run ahead command listed as command x, he won't see them as being
				 * the same command and will now think he has two different run ahead commands for that frame
				 * and thus his command list will have an extra command and he will never be able to recover.
				 * So to fix this we have to use the same command ID for both run ahead commands.  That way
				 * when the commands are copied places for the disconnect screen they will be seen as the
				 * same command, and all will be good.
				 */
//				msg2->setID(GenerateNextCommandID());
				msg2->setID(msg->getID());
			}
			if (nextExecutionFrame > (TheGameLogic->getFrame() + oldRunAhead)) {
				msg2->setExecutionFrame(nextExecutionFrame);
			} else {
				msg2->setExecutionFrame(TheGameLogic->getFrame() + oldRunAhead);
			}

			// Let the player with the slowest FPS run a little faster than the other computers...
			// just in case they are able to.  Then we might be able to run the game faster which would be good.
			Int newMinFps = (minFps * 11) / 10;
			if (newMinFps == minFps) {
				newMinFps = minFps + 1;
			}
#if defined(GENONLINE)


			if (newMinFps > TheNetwork->getFrameRate()) {
				newMinFps = TheNetwork->getFrameRate(); // Cap FPS to network frame rate.
#else
			if (newMinFps > 30) {
				newMinFps = 30; // Cap FPS to 30.
#endif
			}
			msg2->setRunAhead(newRunAhead);
			msg2->setFrameRate(newMinFps);

			sendLocalCommand(msg2, 1 << minFpsPlayer);

			msg->detach();
			msg2->detach();
#if defined(GENONLINE)
		}
		else if (m_packetRouterSlot != -1) {
#else
		} else {
#endif
			// We are not the packet router, send our metrics info to the packet router.
			NetRunAheadMetricsCommandMsg *msg = newInstance(NetRunAheadMetricsCommandMsg);
			msg->setPlayerID(m_localSlot);
			if (DoesCommandRequireACommandID(msg->getNetCommandType())) {
				msg->setID(GenerateNextCommandID());
			}
			msg->setAverageLatency(m_frameMetrics.getAverageLatency());
#if defined(GENONLINE)
			{
				Int lowest[MAX_SLOTS];
				Int late[MAX_SLOTS];
				Int stallMs;
				Bool screenshot;
				collectControllerReport(lowest, late, stallMs, screenshot);
				for (Int sender = 0; sender < MAX_SLOTS; ++sender) {
					msg->setCushionMin(sender, lowest[sender]);
					msg->setLate(sender, late[sender]);
				}
				msg->setStallMs(stallMs);
				msg->setScreenshot(screenshot);
			}
#endif

			// see above for explanation.
//			if (didSelfSlug) {
//				msg->setAverageFps(frameRate);
//			} else {
				msg->setAverageFps(m_frameMetrics.getAverageFPS());
//			}
			if (didSelfSlug) {
				//DEBUG_LOG(("ConnectionManager::updateRunAhead - average latency = %f, average fps = %d, actual fps = %d, didSelfSlug = true", m_frameMetrics.getAverageLatency(), m_frameMetrics.getAverageFPS(), m_frameMetrics.getAverageFPS()));
			} else {
				//DEBUG_LOG(("ConnectionManager::updateRunAhead - average latency = %f, average fps = %d, didSelfSlug = false", m_frameMetrics.getAverageLatency(), m_frameMetrics.getAverageFPS()));
			}
#if defined(GENONLINE)

			if (m_packetRouterSlot != -1)
			{
				Connection* connection = m_connections[m_packetRouterSlot];
				if (connection != nullptr)
				{
					connection->sendNetCommandMsg(msg, 1 << m_packetRouterSlot);
				}
			}
#else
			m_connections[m_packetRouterSlot]->sendNetCommandMsg(msg, 1 << m_packetRouterSlot);
#endif
			msg->detach();
		}
#if defined(GENONLINE)
		m_lastRunAheadDecisionTime = curTime;
#else
		lasttimesent = curTime;
#endif
	}
}

#if !defined(GENONLINE)
Real ConnectionManager::getMaximumLatency() {
#endif
#if defined(GENONLINE)
static Int framesToMs(Int frames) {
	return (frames * 1000 + LOGICFRAMES_PER_SECOND - 1) / LOGICFRAMES_PER_SECOND;
}

// The run ahead goes up at once and falls only after decreaseAfter asks for less in a row, then to the highest of them.
Int ConnectionManager::applyDecreaseHold(Int oldRunAhead, Int askedRunAhead, Int decreaseAfter) {
	if (m_runAheadStillInitial) {
		m_runAheadLowerCount = 0;
		return askedRunAhead;
	}
	if (decreaseAfter > 0 && askedRunAhead < oldRunAhead) {
		m_runAheadLowerPeak = (m_runAheadLowerCount == 0) ? askedRunAhead : std::max(m_runAheadLowerPeak, askedRunAhead);
		++m_runAheadLowerCount;
		if (m_runAheadLowerCount >= decreaseAfter) {
			m_runAheadLowerCount = 0;
			return m_runAheadLowerPeak;
		}
		return oldRunAhead;
	}
	m_runAheadLowerCount = 0;
	return askedRunAhead;
}

void ConnectionManager::resetControllerWindow(Bool sinceChange) {
	m_ctlScreenshotSeen = FALSE;
	for (Int i = 0; i < MAX_SLOTS; ++i) {
		m_ctlReportLate[i] = 0;
		m_ctlReportStall[i] = 0;
		if (sinceChange) {
			m_ctlReportTime[i] = 0;
		}
		for (Int sender = 0; sender < MAX_SLOTS; ++sender) {
			m_ctlMin[i][sender] = NetRunAheadMetricsCommandMsg::NO_CUSHION;
		}
	}
}

void ConnectionManager::noteRunAheadApplied(Int oldRunAhead, Int newRunAhead) {
	if (oldRunAhead == newRunAhead) {
		return;
	}
	// what the overlay says about this change: the router knows the reason of the controller, the others infer it from the direction and their own stalls
	{
		const time_t appliedNow = timeGetTime();
		Int changeReason = NetworkOverlayInfo::CHANGE_CLEAN;
		if (m_runAheadStillInitial) {
			changeReason = NetworkOverlayInfo::CHANGE_START;
		} else if (newRunAhead > oldRunAhead) {
			m_stallStats.update(appliedNow);
			const Bool router = (m_localSlot == m_packetRouterSlot);
			const Bool stalled = router ? (m_ctlLastReason == NetworkOverlayInfo::CTL_CONGESTION) : (m_stallStats.getCount(appliedNow, NETWORK_STATS_WINDOW_MS) > 0);
			changeReason = stalled ? NetworkOverlayInfo::CHANGE_STALL : NetworkOverlayInfo::CHANGE_LAG_SPIKE;
		}
		m_changeDir = (newRunAhead > oldRunAhead) ? 1 : -1;
		m_changeReason = changeReason;
		m_changeAppliedTime = appliedNow;
		static const char *const s_changeNames[] = { "none", "start", "lag spike", "stall", "clean" };
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[RUNAHEAD] input delay %d->%d ms (%s) reason=%s", framesToMs(oldRunAhead), framesToMs(newRunAhead), (m_changeDir > 0) ? "rising" : "lowering", s_changeNames[changeReason]);
	}
	m_runAheadStillInitial = FALSE;
	if (TheGameLogic == nullptr) {
		return;
	}
	// commands issued from this frame on carry an execution frame of at least this + the new run ahead
	const UnsignedInt validFrom = TheGameLogic->getFrame() + newRunAhead;
	for (Int sender = 0; sender < MAX_SLOTS; ++sender) {
		m_ctlValidFromExec[sender] = validFrom;
		m_ctlWindowMin[sender] = NetRunAheadMetricsCommandMsg::NO_CUSHION;
		m_ctlLateCount[sender] = 0;
	}
	m_ctlStallMs = 0;
	m_ctlStallMark = timeGetTime();
}

void ConnectionManager::noteScreenshotCapture(Bool uploadFollows) {
	// the capture blocks this frame, and the upload competes with the game traffic until it is done, a lost one times out
	const time_t holdMs = uploadFollows ? 15000 : 3000;
	m_ctlScreenshotUntil = timeGetTime() + holdMs;
	m_screenshotStallUntil = m_ctlScreenshotUntil;
}

void ConnectionManager::noteScreenshotDone() {
	// the waits the upload left can end after it
	m_ctlScreenshotUntil = timeGetTime() + 2000;
	m_screenshotStallUntil = m_ctlScreenshotUntil;
}

void ConnectionManager::collectControllerReport(Int *lowest, Int *late, Int &stallMs, Bool &screenshot) {
	const time_t now = timeGetTime();
	for (Int sender = 0; sender < MAX_SLOTS; ++sender) {
		lowest[sender] = m_ctlWindowMin[sender];
		m_ctlWindowMin[sender] = NetRunAheadMetricsCommandMsg::NO_CUSHION;
		late[sender] = m_ctlLateCount[sender];
		m_ctlLateCount[sender] = 0;
	}
	if (m_stallActive && m_stallWaitedOnRemote && (now - m_stallStartTime) >= framesToMs(1)) {
		m_ctlStallMs += (Int)(now - ((m_stallStartTime > m_ctlStallMark) ? m_stallStartTime : m_ctlStallMark));
	}
	stallMs = m_ctlStallMs;
	m_ctlStallMs = 0;
	m_ctlStallMark = now;
	// the report that ends the hold is still flagged
	screenshot = m_ctlScreenshotUntil != 0;
	if (screenshot && now >= m_ctlScreenshotUntil) {
		m_ctlScreenshotUntil = 0;
	}
}

/** Takes the own report of the window and drops it, returns its stall ms. */
Int ConnectionManager::discardControllerReport() {
	Int lowest[MAX_SLOTS];
	Int late[MAX_SLOTS];
	Int stallMs;
	Bool screenshot;
	collectControllerReport(lowest, late, stallMs, screenshot);
	return stallMs;
}

/** A player silent for 1 s is an outage: the controller holds, drops its stalls and the open episode. */
void ConnectionManager::updateControllerOutage(time_t now) {
	enum { OUTAGE_MS = 1000 };
	Int silentSlot = -1;
	time_t silentMs = 0;
	for (Int slot = 0; slot < MAX_SLOTS; ++slot) {
		if (slot != m_localSlot && isPlayerConnected(slot) && m_lastHeardMs[slot] != 0 && (now - m_lastHeardMs[slot]) >= OUTAGE_MS) {
			if ((now - m_lastHeardMs[slot]) > silentMs) {
				silentMs = now - m_lastHeardMs[slot];
				silentSlot = slot;
			}
		}
	}

	if (silentSlot >= 0) {
		if (m_ctlOutageSince == 0) {
			m_ctlOutageSince = now - silentMs;
			m_spikeController.dropEpisode();
			NetworkLog(ELogVerbosity::LOG_RELEASE, "[CONTROLLER] outage slot=%d silent for %dms, holding R %d", silentSlot, (Int)silentMs, m_lastKnownRunAhead);
		}
		return;
	}

	if (m_ctlOutageSince != 0) {
		const time_t outageMs = now - m_ctlOutageSince;
		m_ctlOutageSince = 0;
		const Int stallMs = discardControllerReport();
		resetControllerWindow(TRUE);
		m_spikeController.dropEpisode();
		// reports still on their way cover the outage
		const time_t ignoreUntil = now + getEffectiveDecisionIntervalMs(m_lastKnownRunAhead);
		if (ignoreUntil > m_ctlIgnoreUntil) {
			m_ctlIgnoreUntil = ignoreUntil;
		}
		m_ctlLastWindowTime = m_ctlIgnoreUntil;
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[CONTROLLER] outage over after %dms, dropped its stalls (own %dms), the controller resumes", (Int)outageMs, stallMs);
	}
}

/** Router: run ahead from the lowest cushion sum of the pairs (plus margin) and the stalls, via RunAheadSpikeController. */
Int ConnectionManager::decideControllerRunAhead(Int oldRunAhead, Int formulaRunAhead, Int floorRunAhead, time_t now, Int decreaseAfter) {
	const NetworkSettings::InputDelay &config = m_networkSettings.input_delay;
	const Int cap = getRunAheadCeiling(floorRunAhead);
	m_fastDropStep = FALSE;
	const Int margin = config.margin_frames;
	const Int noCushion = NetRunAheadMetricsCommandMsg::NO_CUSHION;
	const Real frameMs = 1000.0f / (Real)LOGICFRAMES_PER_SECOND;
	const time_t formulaAfterMs = 2 * NETWORK_STATS_WINDOW_MS;	// no complete pair for this long, the latency formula takes over

	if (!m_ctlSeeded) {
		if (getMaximumLatency() <= 0.0f && ++m_ctlSeedWait < 3) {
			return oldRunAhead;
		}
		m_ctlSeeded = TRUE;
		m_ctlLastPairTime = now;
		m_spikeController.reset();
		resetControllerWindow(TRUE);
		// sent directly the seed is the one way run ahead the controller settles at, the same estimate the start run ahead used
		const Bool oneWay = usesOneWayRunAhead();
		// the probes of the players still here: the averaged latencies still hold the samples of a player that just left
		const Real liveLatency = getLiveProbeLatency();
		const Real seedLatency = (liveLatency > 0.0f) ? liveLatency : getMaximumLatency();
		const Int seedRunAhead = oneWay ? computeStartRunAhead(seedLatency * 1000.0f, TRUE) : formulaRunAhead;
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[CONTROLLER] R %d->%d reason=seed rtt_used=%.0fms one_way=%d", oldRunAhead, seedRunAhead, seedLatency * 1000.0f, (Int)oneWay);
		m_ctlLastReason = NetworkOverlayInfo::CTL_SEED;
		m_ctlChangeTime = now;
		m_ctlIgnoreUntil = now + getEffectiveDecisionIntervalMs(seedRunAhead);
		m_ctlLastWindowTime = m_ctlIgnoreUntil;
		return seedRunAhead;
	}

	// dead time: reports of the last change are still arriving
	if (now < m_ctlIgnoreUntil) {
		return oldRunAhead;
	}

	// an outage is no reason to raise, the waits it causes are not the trend of the network
	if (m_ctlOutageSince != 0) {
		const Int stallMs = discardControllerReport();
		resetControllerWindow(FALSE);
		m_spikeController.dropEpisode();
		m_ctlLastWindowTime = now;
		m_ctlLastReason = NetworkOverlayInfo::CTL_OUTAGE;
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[CONTROLLER] R %d->%d reason=outage silent_for=%dms stallms_dropped=%d", oldRunAhead, oldRunAhead, (Int)(now - m_ctlOutageSince), stallMs);
		return oldRunAhead;
	}

	{
		Int ownLowest[MAX_SLOTS];
		Int ownLate[MAX_SLOTS];
		Int ownStallMs;
		Bool ownScreenshot;
		collectControllerReport(ownLowest, ownLate, ownStallMs, ownScreenshot);
		if (ownScreenshot) {
			m_ctlScreenshotSeen = TRUE;
		}
		for (Int sender = 0; sender < MAX_SLOTS; ++sender) {
			m_ctlMin[m_localSlot][sender] = std::min(m_ctlMin[m_localSlot][sender], ownLowest[sender]);
			m_ctlReportLate[m_localSlot] += ownLate[sender];
		}
		m_ctlReportStall[m_localSlot] += ownStallMs;
	}

	// wait for the first report of every player since the change, 2 D at most
	{
		Bool allReported = TRUE;
		for (Int a = 0; a < MAX_SLOTS; ++a) {
			if (a != m_localSlot && isPlayerConnected(a) && m_ctlReportTime[a] == 0) {
				allReported = FALSE;
			}
		}
		if (!allReported && (now - m_ctlChangeTime) < 2 * getEffectiveDecisionIntervalMs(oldRunAhead)) {
			return oldRunAhead;
		}
	}

	// the need of the window: the pair with the lowest sum of its two directions sets it
	Int minSum = noCushion;
	Int pairA = -1;
	Int pairB = -1;
	Int pairCount = 0;
	Int late = 0;
	Int stallMs = 0;
	for (Int a = 0; a < MAX_SLOTS; ++a) {
		if (a != m_localSlot && !isPlayerConnected(a)) {
			continue;
		}
		late += m_ctlReportLate[a];
		stallMs = std::max(stallMs, m_ctlReportStall[a]);
		for (Int b = a + 1; b < MAX_SLOTS; ++b) {
			if (b != m_localSlot && !isPlayerConnected(b)) {
				continue;
			}
			if (m_ctlMin[a][b] == noCushion || m_ctlMin[b][a] == noCushion) {
				continue;
			}
			++pairCount;
			const Int sum = m_ctlMin[a][b] + m_ctlMin[b][a];
			if (sum < minSum) {
				minSum = sum;
				pairA = a;
				pairB = b;
			}
		}
	}
	// a slow producer feeds every other player late at any run ahead, its own cushion piles up while the others wait for it
	Int slowSlot = -1;
	Int slowFps = 0;
	Int slowCushion = noCushion;
	{
		const Int lagFrames = std::max<Int>(SLOW_PRODUCER_MIN_LAG_FRAMES, oldRunAhead / 4);
		for (Int p = 0; p < MAX_SLOTS && slowSlot < 0; ++p) {
			if (p != m_localSlot && !isPlayerConnected(p)) {
				continue;
			}
			Int ownCushion = noCushion;
			for (Int sender = 0; sender < MAX_SLOTS; ++sender) {
				if (sender != p) {
					ownCushion = std::min(ownCushion, m_ctlMin[p][sender]);
				}
			}
			const Bool lowFps = m_fpsAverages[p] > 0 && m_fpsAverages[p] < SLOW_PRODUCER_FPS;
			const Bool piledUp = ownCushion != noCushion && ownCushion > oldRunAhead + lagFrames;
			if (lowFps || piledUp) {
				slowSlot = p;
				slowFps = m_fpsAverages[p];
				slowCushion = ownCushion;
			}
		}
	}
	const Bool screenshotInterval = m_ctlScreenshotSeen;
	const Int windowMs = (Int)(now - m_ctlLastWindowTime);
	m_ctlLastWindowTime = now;
	resetControllerWindow(FALSE);

	if (slowSlot != m_ctlSlowSlot) {
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[CONTROLLER] slow producer slot=%d (was %d) fps=%d own_cushion=%d R=%d, the stalls waiting for it (%dms) do not raise R", slowSlot, m_ctlSlowSlot, slowFps, (slowCushion == noCushion) ? -1 : slowCushion, oldRunAhead, stallMs);
		m_ctlSlowSlot = slowSlot;
	}
	// no run ahead can buy back the wait for a player that is slower than the game
	if (slowSlot >= 0) {
		stallMs = 0;
	}

	const Bool havePair = pairCount > 0;
	const Int stallGateMs = framesToMs(3);	// a wait of less than 3 F is not seen and one more frame of run ahead would not fix it
	const Bool stalled = !screenshotInterval && stallMs >= stallGateMs;
	// 2 R minus the sum of frames are missing over the pair, half of it per direction, plus the margin each direction keeps
	const Int twiceShort = 2 * oldRunAhead - minSum;
	Int need = havePair ? (((twiceShort >= 0) ? ((twiceShort + 1) / 2) : -((-twiceShort) / 2)) + margin) : 0;
	const Int cushionNeed = need;
	if (stalled) {
		need = std::max(need, oldRunAhead + (Int)ceil(stallMs / frameMs) + margin);
	}
	if (havePair) {
		m_ctlLastPairTime = now;
	}
	m_ctlLastMinSum = havePair ? minSum : NetworkOverlayInfo::NO_PAIR_SUM;
	m_ctlLastPairA = pairA;
	m_ctlLastPairB = pairB;

	Int newRunAhead = oldRunAhead;
	const char *reason = "hold";
	Int reasonCode = NetworkOverlayInfo::CTL_HOLD;
	Bool fastDrop = FALSE;
	if (screenshotInterval) {
		// every client captures at the same second, the window says nothing about the network
	} else if (!havePair && !stalled) {
		if ((now - m_ctlLastPairTime) >= formulaAfterMs) {
			newRunAhead = applyDecreaseHold(oldRunAhead, formulaRunAhead, decreaseAfter);
			reason = "formula";
			reasonCode = NetworkOverlayInfo::CTL_FORMULA;
		}
	} else {
		// the largest round trip jitter of the mesh probes widens what counts as a spike
		Real jitterMs = 0.0f;
		NetworkMesh *pMesh = GenOnlineServicesManager::GetNetworkMesh();
		if (pMesh != nullptr) {
			for (auto &kvPair : pMesh->GetAllConnections()) {
				jitterMs = std::max(jitterMs, kvPair.second.m_probeStats.getJitter());
			}
		}
		const RunAheadSpikeController::Decision d = m_spikeController.onWindow(now, windowMs, need, cushionNeed, stalled, stalled ? stallMs : 0, jitterMs, oldRunAhead, margin, frameMs, floorRunAhead, cap, config.fast_recovery, slowSlot >= 0);
		static const char *const s_reasonNames[] = { "hold", "baseline", "cover", "uncover", "congestion" };
		static const Int s_reasonCodes[] = { NetworkOverlayInfo::CTL_HOLD, NetworkOverlayInfo::CTL_BASELINE, NetworkOverlayInfo::CTL_COVER, NetworkOverlayInfo::CTL_UNCOVER, NetworkOverlayInfo::CTL_CONGESTION };
		newRunAhead = d.runAhead;
		fastDrop = d.fastDrop;
		reason = s_reasonNames[d.reason];
		reasonCode = s_reasonCodes[d.reason];
		m_ctlLastBase = d.base;
		m_ctlLastCover = d.cover;
		m_ctlLastSpikesPerMin10 = d.spikesPerMin10;
		m_ctlLastSpikeSizeMs = d.spikeSizeMs;
		m_ctlLastInSpike = d.inSpike;
	}
	newRunAhead = clampLowFirst<Int>(newRunAhead, floorRunAhead, runAheadCap(m_networkSettings));
	newRunAhead = std::max<Int>(floorRunAhead, RunAheadStepToCeiling(oldRunAhead, newRunAhead, cap));
	m_ctlLastReason = reasonCode;
	NetworkLog(ELogVerbosity::LOG_RELEASE, "[CONTROLLER] R %d->%d reason=%s need=%d minS=%d pair=%d-%d late=%d stallms=%d",
		oldRunAhead, newRunAhead, reason, need, havePair ? minSum : (Int)NetworkOverlayInfo::NO_PAIR_SUM, pairA, pairB, late, stallMs);

	if (newRunAhead != oldRunAhead) {
		resetControllerWindow(TRUE);
		m_ctlChangeTime = now;
		m_fastDropStep = fastDrop && newRunAhead < oldRunAhead;
		m_ctlIgnoreUntil = now + (m_fastDropStep ? FAST_DROP_DEAD_MS : getEffectiveDecisionIntervalMs(newRunAhead));
		m_ctlLastWindowTime = m_ctlIgnoreUntil;
	}
	return newRunAhead;
}
#endif

#if defined(GENONLINE)
Real ConnectionManager::getLiveProbeLatency()
{
	NetworkMesh *pMesh = GenOnlineServicesManager::GetNetworkMesh();
	if (pMesh == nullptr) {
		return 0.0f;
	}
	Int highestMs = 0;
	for (auto &kvPair : pMesh->GetAllConnections()) {
		const Int slot = slotForUserID(kvPair.first);
		if (slot < 0 || slot == m_localSlot || !isPlayerConnected(slot)) {
			continue;
#else
	Real lat1 = 0.0f;
	Real lat2 = 0.0f;

	for (Int i = 0; i < MAX_SLOTS; ++i) {
		if (isPlayerConnected(i)) {
			if (m_latencyAverages[i] != 0.0f) {
				if (m_latencyAverages[i] > lat1) {
					lat2 = lat1;
					lat1 = m_latencyAverages[i];
				}
				else if (m_latencyAverages[i] > lat2) {
					lat2 = m_latencyAverages[i];
				}
			}
#endif
		}
#if defined(GENONLINE)
		highestMs = std::max(highestMs, kvPair.second.GetSeedLatency());
#endif
	}
#if defined(GENONLINE)
	return (Real)highestMs / 1000.0f;
}
#endif

#if defined(GENONLINE)
// The average of the two highest in-band round trips, the own slot carries the one to the slowest peer.
Real ConnectionManager::getMaximumLatency()
{
	Real lat1 = 0.0f;
	Real lat2 = 0.0f;
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		if (!isPlayerConnected(i))
		{
			continue;
		}
		if (m_latencyAverages[i] > lat1)
		{
			lat2 = lat1;
			lat1 = m_latencyAverages[i];
		}
		else if (m_latencyAverages[i] > lat2)
		{
			lat2 = m_latencyAverages[i];
		}
	}
#endif
	return (lat1 + lat2) / 2.0f;
}

void ConnectionManager::getMinimumFps(Int &minFps, Int &minFpsPlayer) {
	minFps = -1;
	minFpsPlayer = -1;
//	DEBUG_LOG_RAW(("ConnectionManager::getMinimumFps -"));
	for (Int i = 0; i < MAX_SLOTS; ++i) {
		if ((m_connections[i] != nullptr) || (i == m_localSlot)) {
//			DEBUG_LOG_RAW((" %d: %d,", i, m_fpsAverages[i]));
			if (m_fpsAverages[i] != -1) {
				if ((minFps == -1) || (m_fpsAverages[i] < minFps)) {
					minFps = m_fpsAverages[i];
					minFpsPlayer = i;
				}
			}
		}
	}
//	DEBUG_LOG_RAW(("\n"));
}

UnsignedInt ConnectionManager::getMinimumCushion() {
	return m_frameMetrics.getMinimumCushion();
}

/**
 * The commands for the given frame are all ready, time to send out our command count for that frame.
 */
void ConnectionManager::processFrameTick(UnsignedInt frame) {
	if ((m_frameData[m_localSlot] == nullptr) || (m_frameData[m_localSlot]->getIsQuitting() == TRUE)) {
		// if the local frame data stuff is null, we must be leaving the game.
		return;
	}
	UnsignedShort commandCount = m_frameData[m_localSlot]->getCommandCount(frame);
	NetFrameCommandMsg *msg = newInstance(NetFrameCommandMsg);
	msg->setExecutionFrame(frame);
	msg->setCommandCount(commandCount);
	if (DoesCommandRequireACommandID(msg->getNetCommandType())) {
		msg->setID(GenerateNextCommandID());
	}
	msg->setPlayerID(m_localSlot);

	m_frameMetrics.doPerFrameMetrics(frame);

	DEBUG_LOG_LEVEL(DEBUG_LEVEL_NET, ("ConnectionManager::processFrameTick - sending frame info for frame %d, ID %d, command count %d", frame, msg->getID(), commandCount));
#if defined(GENONLINE)

#endif
#if defined(GENONLINE)
	signLocalFrame(msg);
#endif

	sendLocalCommand(msg, AllSlotsMask() & ~(1 << m_localSlot));
#if defined(GENONLINE)
	m_lastFrameInfoSent = frame;
#endif

	msg->detach();
}

/**
 * Set the local address.
 */
void ConnectionManager::setLocalAddress(UnsignedInt ip, UnsignedInt port) {
	DEBUG_LOG(("ConnectionManager::setLocalAddress() - local address is %X:%d", ip, port));
	m_localAddr = ip;
	m_localPort = port;
}

/**
 * Initialize the transport object
 */
#if defined(GENONLINE)
void ConnectionManager::initTransport(const char *transportName) {
#else
void ConnectionManager::initTransport() {
#endif
	DEBUG_ASSERTCRASH((m_transport == nullptr), ("m_transport already exists when trying to init it."));
	DEBUG_LOG(("ConnectionManager::initTransport - Initializing Transport"));

	delete m_transport;
#if defined(GENONLINE)
	m_transport = TransportFactory::createTransport(transportName);
#else
	m_transport = new Transport;
#endif
	m_transport->reset();
	m_transport->init(m_localAddr, m_localPort);
}

/**
 * This is where the commands from the local client are sent to the other clients in
 * the game.  This is also where the local commands are put into the frame data for
 * future execution.
 */
void ConnectionManager::sendLocalGameMessage(GameMessage *msg, UnsignedInt frame) {
	UnsignedShort currentID = 0;
	if (DoesCommandRequireACommandID(NETCOMMANDTYPE_GAMECOMMAND)) {
		currentID = GenerateNextCommandID();
	}

	NetCommandMsg *netmsg = newInstance(NetGameCommandMsg)(msg);
	netmsg->setExecutionFrame(frame);
	netmsg->setPlayerID(m_localSlot);
	netmsg->setID(currentID);

	sendLocalCommand(netmsg);

	netmsg->detach();
}

/**
 * This is a NetCommandMsg that originated on the local computer. Send this to everyone specified
 * in the relay field.  Commands sent in this way go through the packet router.
 */
void ConnectionManager::sendLocalCommand(NetCommandMsg *msg, SlotMaskType relay /* = AllSlotsMask() by default*/) {
	if (CommandRequiresDirectSend(msg) || (m_packetRouterSlot < 0) || (m_packetRouterSlot >= MAX_SLOTS) || (m_connections[m_packetRouterSlot] == nullptr)) {
		sendLocalCommandDirect(msg, relay);
		return;
	}
	msg->attach();

	DEBUG_LOG_LEVEL(DEBUG_LEVEL_NET, ("ConnectionManager::sendLocalCommand - sending net command %d of type %s", msg->getID(),
		GetNetCommandTypeAsString(msg->getNetCommandType())));

	if (relay & (1 << m_localSlot)) {
		DEBUG_LOG_LEVEL(DEBUG_LEVEL_NET, ("ConnectionManager::sendLocalCommand - adding net command of type %s to player %d for frame %d", GetNetCommandTypeAsString(msg->getNetCommandType()), msg->getPlayerID(), msg->getExecutionFrame()));
		m_frameData[m_localSlot]->addNetCommandMsg(msg);
	}

	// Send the packet to everyone else
#if defined(GENONLINE)
#if defined(GENONLINE)
	const Bool sendToAll = isDirectSendActive() || (m_localSlot == m_packetRouterSlot);
#else
	const Bool sendToAll = (m_localSlot == m_packetRouterSlot);
#endif
	if (sendToAll) {
		for (Int i = 0; i < MAX_SLOTS; ++i) {
			// Send it to all open connections.
#else
	if (m_localSlot == m_packetRouterSlot) {
		// I am the packet router, I need to send this packet to everyone individually.
		for (Int i = 0; i < MAX_SLOTS; ++i) {
			// Send it to all open connections.
#endif
			if (((m_connections[i] != nullptr) && (m_connections[i]->isQuitting() == FALSE)) && (relay & (1 << i))) {
				// Set the relay mask to only go to this player so he knows not to relay it to anyone else.
				SlotMaskType temprelay = 1 << i;
				m_connections[i]->sendNetCommandMsg(msg, temprelay); // This will create a new copy of netmsg for this connection.
			}
		}
	} else {
		// Send the command to everyone else via the packet router.
		SlotMaskType temprelay = relay & ~(1 << m_localSlot);	// Tell the packet router to relay the message to everyone but myself.
														// Hopefully the packet router is smart enough to not send it
														// to slots that are not in the game.

		m_connections[m_packetRouterSlot]->sendNetCommandMsg(msg, temprelay); // This will create a new copy of netmsg for this connection.

		if (CommandRequiresAck(msg)) {
			NetCommandRef *ref = m_pendingCommands->addMessage(msg);
			//DEBUG_LOG(("ConnectionManager::sendLocalCommand - added command %d to pending commands list.", msg->getID()));
			if (ref != nullptr) {
				ref->setRelay(temprelay);
			}
		}
	}

	msg->detach(); // detach from the command msg.
}

/**
 * This is a NetCommandMsg that originated on the local computer.  Send this to everyone specified
 * in the relay field.  Commands sent in this way do not go through the packet router.
 */
void ConnectionManager::sendLocalCommandDirect(NetCommandMsg *msg, SlotMaskType relay) {
	msg->attach();

	if (((relay & (1 << m_localSlot)) != 0) && (m_frameData[m_localSlot] != nullptr)) {
		if (IsCommandSynchronized(msg->getNetCommandType()) == TRUE) {
			DEBUG_LOG_LEVEL(DEBUG_LEVEL_NET, ("ConnectionManager::sendLocalCommandDirect - adding net command of type %s to player %d for frame %d", GetNetCommandTypeAsString(msg->getNetCommandType()), msg->getPlayerID(), msg->getExecutionFrame()));
			m_frameData[m_localSlot]->addNetCommandMsg(msg);
		}
	}

	for (Int i = 0; i < MAX_SLOTS; ++i) {
		if ((relay & (1 << i)) != 0) {
			if ((m_connections[i] != nullptr) && (m_connections[i]->isQuitting() == FALSE)) {
				SlotMaskType temprelay = 1 << i;
				m_connections[i]->sendNetCommandMsg(msg, temprelay);
				DEBUG_LOG_LEVEL(DEBUG_LEVEL_NET, ("ConnectionManager::sendLocalCommandDirect - Sending direct command %d of type %s to player %d", msg->getID(), GetNetCommandTypeAsString(msg->getNetCommandType()), i));
			}
		}
	}

	msg->detach();
}

Int commandsReadyDebugSpewage = 0;

/**
 * Returns true if all the commands for the given frame are ready to be executed.
 */
Bool ConnectionManager::allCommandsReady(UnsignedInt frame, Bool justTesting /* = FALSE */) {
	Bool retval = TRUE;
	FrameDataReturnType frameRetVal = FRAMEDATA_NOTREADY;
//	retval = FALSE;  // ****for testing purposes only!!!!!!****
	Int i = 0;
	for (; (i < MAX_SLOTS) && retval; ++i) {
		if ((m_frameData[i] != nullptr) && (m_frameData[i]->getIsQuitting() == FALSE)) {
/*
			if (!(m_frameData[i]->allCommandsReady(frame, (frame != commandsReadyDebugSpewage) && (justTesting == FALSE)))) {
				if ((frame != commandsReadyDebugSpewage) && (justTesting == FALSE)) {
					DEBUG_LOG(("ConnectionManager::allCommandsReady, frame %d player %d not ready.", frame, i));
					commandsReadyDebugSpewage = frame;
				}
				retval = FALSE;
			} else {
//				DEBUG_LOG(("ConnectionManager::allCommandsReady, frame %d player %d is ready.", frame, i));
			}
*/

			frameRetVal = m_frameData[i]->allCommandsReady(frame, (frame != commandsReadyDebugSpewage) && (justTesting == FALSE));
			if (frameRetVal == FRAMEDATA_NOTREADY) {
				retval = FALSE;
#if defined(GENONLINE)
#if !RETAIL_COMPATIBLE_NETWORKING
				if ((justTesting == FALSE) && (i != (Int)m_localSlot)) {
					askForOutPlayerFrame(i, frame);
				}
#endif
#endif
			} else if (frameRetVal == FRAMEDATA_RESEND) {
				requestFrameDataResend(i, frame);
				retval = FALSE;
			}
#if defined(GENONLINE)
			else if (i != (Int)m_localSlot && !isPassedOnFrameAuthentic(i, frame)) {
				retval = FALSE;
			}
#endif
		}
	}

	if (frameRetVal == FRAMEDATA_RESEND) {
		// this frame's data is really screwed up, we need to clean it out so it can be resent to us.
		for (i = 0; i < MAX_SLOTS; ++i) {
			if ((m_frameData[i] != nullptr) && (i != m_localSlot)) {
				m_frameData[i]->resetFrame(frame, FALSE);
#if defined(GENONLINE)
				// the resent copy is judged by where it comes from, a signature that came already stays
				FrameSignature *entry = findFrameSignature(i, frame);
				if (entry != nullptr) {
					entry->relayed = FALSE;
					entry->verified = FALSE;
					entry->waitingSince = 0;
				}
#endif
			}
		}
	}

	if ((retval == TRUE) && (justTesting == FALSE)) {
		m_disconnectManager->allCommandsReady(TheGameLogic->getFrame(), this);
		retval = m_disconnectManager->allowedToContinue(); // allow the disconnect manager to keep us on this frame
																											// in case we are waiting for a new packet router or something.
	}

	return retval;
}

void ConnectionManager::handleAllCommandsReady()
{
	m_disconnectManager->allCommandsReady(TheGameLogic->getFrame(), this, FALSE);
}


/**
 * Only call this after making sure that all the commands are there for this frame.
 * After calling this the commands for this frame will be removed from the connection.
 *
 * BGC - To account for the case where the host disconnects without sending the
 *       same commands to all players, we now have to keep around the last 'run ahead'
 *       frames so we can potentially send those commands to the other players in the
 *       game so they can catch up.
 */
NetCommandList *ConnectionManager::getFrameCommandList(UnsignedInt frame)
{
	NetCommandList *retlist = newInstance(NetCommandList);
	retlist->init();

	for (Int i = 0; i < MAX_SLOTS; ++i) {
		if (m_frameData[i] != nullptr) {
			retlist->appendList(m_frameData[i]->getFrameCommandList(frame));
			if (frame > FRAMES_TO_KEEP) {
				m_frameData[i]->resetFrame(frame - FRAMES_TO_KEEP);	// After getting the commands for that frame from this
													// FrameDataManager object, we need to tell it that we're
													// done with the messages for that frame.
				DEBUG_LOG_LEVEL(DEBUG_LEVEL_NET, ("getFrameCommandList - called reset frame on player %d for frame %d", i, frame - FRAMES_TO_KEEP));
			}
		}
	}

	return retlist; // retlist deallocated by calling function.
}

void ConnectionManager::setFrameGrouping(time_t frameGrouping) {
	// Since we are the packet router, we should send more packets per second since we
	// may become the latency bottleneck for sending packets from one player to the next.
	// This is probably ok since the packet router should have the fastest connection of all
	// the players in the game.
#if defined(GENONLINE)

	NetworkLog(ELogVerbosity::LOG_DEBUG, "ConnectionManager::setFrameGrouping Frame grouping is %I64d, is packet router %d", (Int64)frameGrouping, m_localSlot == m_packetRouterSlot);

#endif
	if (m_localSlot == m_packetRouterSlot) {
		frameGrouping = frameGrouping / 2;
	}
#if defined(GENONLINE)
	m_frameGroupingMs = (Int)frameGrouping;
#endif
	for (Int i = 0; i < MAX_SLOTS; ++i) {
		if (m_connections[i] != nullptr) {
			m_connections[i]->setFrameGrouping(frameGrouping);
		}
	}
}

/*
void ConnectionManager::determineRouterFallbackPlan() {
	memset(m_packetRouterFallback, 0, sizeof(m_packetRouterFallback));
	Int curnum = 1;
	for (Int i = 0; i < MAX_SLOTS; ++i) {
		if (m_connections[i] != nullptr) {
			m_packetRouterFallback[i] = curnum;
			if (curnum == 1) {
				m_packetRouterSlot = i;
			}
			++curnum;
		}
	}
}
*/

void ConnectionManager::doKeepAlive() {
	static Int nextIndex = 0;
	static time_t startTime = 0;

	time_t curTime = timeGetTime();

	if (startTime == 0) {
		startTime = curTime;
		return;
	}

	time_t numSeconds = (curTime - startTime) / 1000;

	while ((nextIndex <= numSeconds) && (nextIndex < MAX_SLOTS)) {
//		DEBUG_LOG(("ConnectionManager::doKeepAlive - trying to send keep alive message to player %d", nextIndex));
		if (m_connections[nextIndex] != nullptr) {
			NetKeepAliveCommandMsg *msg = newInstance(NetKeepAliveCommandMsg);
			msg->setPlayerID(m_localSlot);
			if (DoesCommandRequireACommandID(msg->getNetCommandType()) == TRUE) {
				msg->setID(GenerateNextCommandID());
			}
//			DEBUG_LOG(("ConnectionManager::doKeepAlive - sending keep alive message to player %d", nextIndex));
			sendLocalCommandDirect(msg, 1 << nextIndex);
			msg->detach();
		}
		++nextIndex;
	}
	if (nextIndex == MAX_SLOTS) {
		nextIndex = 0;
		startTime = curTime;
	}
}

PlayerLeaveCode ConnectionManager::disconnectPlayer(Int slot) {
	// Need to do the deletion of the slot's connection and frame data here.
	PlayerLeaveCode retval = PLAYERLEAVECODE_CLIENT;
	DEBUG_LOG(("ConnectionManager::disconnectPlayer - disconnecting slot %d on frame %d", slot, TheGameLogic->getFrame()));

	if ((slot < 0) || (slot >= MAX_SLOTS)) {
		return PLAYERLEAVECODE_UNKNOWN;
	}

	if (TheGameInfo)
	{
		GameSlot *gSlot = TheGameInfo->getSlot( slot );
		if (gSlot && !gSlot->lastFrameInGame())
		{
			DEBUG_LOG(("ConnectionManager::disconnectPlayer(%d) - slot is last in the game on frame %d",
				slot, TheGameLogic->getFrame()));
			gSlot->setLastFrameInGame(TheGameLogic->getFrame());
		}
	}

	UnicodeString unicodeName;
	unicodeName = getPlayerName(slot);
	if (!unicodeName.isEmpty() && m_connections[slot]) {
		TheInGameUI->message("Network:PlayerLeftGame", unicodeName.str());

		// People are boneheads. Also play a sound
		static AudioEventRTS leftGameSound("GUIMessageReceived");
		TheAudio->addAudioEvent(&leftGameSound);
	}

	if ((m_frameData[slot] != nullptr) && (m_frameData[slot]->getIsQuitting() == FALSE)) {
		DEBUG_LOG(("ConnectionManager::disconnectPlayer - deleting player %d frame data", slot));
		deleteInstance(m_frameData[slot]);
		m_frameData[slot] = nullptr;
	}

	if (m_connections[slot] != nullptr && !m_connections[slot]->isQuitting()) {
		DEBUG_LOG(("ConnectionManager::disconnectPlayer - deleting player %d connection", slot));
		deleteInstance(m_connections[slot]);
		m_connections[slot] = nullptr;
	}

//	if (playerID == m_localSlot) {
//		TheMessageStream->appendMessage(GameMessage::MSG_CLEAR_GAME_DATA);
//	}

	if (slot == m_packetRouterSlot) {
#if defined(GENONLINE)
		m_formerRouterMask |= (1u << m_packetRouterSlot);
#endif
#if defined(GENONLINE)
		const UnsignedInt nextRouter = getNextPacketRouterSlot(m_packetRouterSlot);
		if (nextRouter < (UnsignedInt)MAX_SLOTS) {
			m_packetRouterSlot = nextRouter;
		} else {
			DEBUG_LOG(("ConnectionManager::disconnectPlayer - packet router had no valid fallback, defaulting to local slot %d", m_localSlot));
			m_packetRouterSlot = m_localSlot;
#else
		Int index = 0;
		while ((index < (MAX_SLOTS-1)) && (m_packetRouterFallback[index] != m_packetRouterSlot)) {
			++index;
#endif
		}
#if !defined(GENONLINE)
		++index;
		m_packetRouterSlot = m_packetRouterFallback[index];
#endif
		DEBUG_LOG(("Packet router left.  New packet router is slot %d", m_packetRouterSlot));
		retval = PLAYERLEAVECODE_PACKETROUTER;
	}
	if (m_localSlot == slot) {
		DEBUG_LOG(("Disconnecting self"));
		retval = PLAYERLEAVECODE_LOCAL;
	}

	// Take the player out of the fallback plan
	Int fallbackindex = 0;
	while ((fallbackindex < MAX_SLOTS) && (m_packetRouterFallback[fallbackindex] != slot)) {
		++fallbackindex;
	}

	for (Int i = fallbackindex; i < MAX_SLOTS-1; ++i) {
		m_packetRouterFallback[i] = m_packetRouterFallback[i+1];
	}
	m_packetRouterFallback[MAX_SLOTS-1] = -1;

	return retval;
}
#if defined(GENONLINE)

#endif
#if defined(GENONLINE)
UnsignedInt ConnectionManager::getLeaveOrderFrame(Int playerID) const
{
	return (playerID >= 0 && playerID < MAX_SLOTS) ? m_leaveOrderFrame[playerID] : 0;
}

void ConnectionManager::playerClosedGracefully(Int64 userID)
{
	Int slot = slotForUserID(userID);
	if (slot >= 0 && slot < MAX_SLOTS && m_disconnectManager != nullptr)
	{
		m_disconnectManager->playerClosedGracefully(slot, this);
	}
}

PlayerLeaveCode ConnectionManager::disconnectPlayer(int64_t userID)
{
	// a player whose connection ended before the load finished must not hold the others at the load screen, the disconnect handling removes it once the match runs
	const Int slot = slotForUserID(userID);
	if (slot >= 0 && slot != (Int)m_localSlot && TheGameLogic != nullptr && TheGameLogic->isInInternetGame() && !TheGameLogic->isProgressComplete()) {
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[LOAD] slot %d is gone before the load finished, not waiting for it", (Int)slot);
		TheGameLogic->processProgressComplete(slot);
	}
	return PLAYERLEAVECODE_UNKNOWN;
}
#endif

void ConnectionManager::quitGame() {
	// Need to do the NetDisconnectPlayerCommandMsg creation and sending here.
	NetDisconnectPlayerCommandMsg *disconnectMsg = newInstance(NetDisconnectPlayerCommandMsg);
	disconnectMsg->setDisconnectSlot(m_localSlot);
	disconnectMsg->setDisconnectFrame(TheGameLogic->getFrame());
	disconnectMsg->setPlayerID(m_localSlot);
	if (DoesCommandRequireACommandID(disconnectMsg->getNetCommandType())) {
		disconnectMsg->setID(GenerateNextCommandID());
	}
#if defined(GENONLINE)
	signLeaveNotice(disconnectMsg); // lets the peers pass the notice on
#endif
	//DEBUG_LOG(("ConnectionManager::disconnectLocalPlayer - about to send disconnect command"));
	sendLocalCommandDirect(disconnectMsg, AllSlotsMask() ^ (1 << m_localSlot));

	//DEBUG_LOG(("ConnectionManager::disconnectLocalPlayer - about to flush connections"));
	flushConnections(); // need to do this so our packet actually gets sent before the connections are deleted.
	//DEBUG_LOG(("ConnectionManager::disconnectLocalPlayer - done flushing connections"));

	disconnectMsg->detach();

#if RTS_GENERALS
	// if we get here, we hit Quit on the disconnect screen.  Mark everyone as having disconnected from us
	// so the online stats can give us appropriate feedback.
	if (TheGameInfo)
	{
		for (Int i = 0; i < MAX_SLOTS; ++i)
		{
			GameSlot *gSlot = TheGameInfo->getSlot( i );
			if (gSlot && !gSlot->lastFrameInGame())
			{
				gSlot->markAsDisconnected();
			}
		}
	}
#endif

	disconnectLocalPlayer();
}

void ConnectionManager::disconnectLocalPlayer() {
	// kill the frame data and the connections for all the other players.
	DEBUG_LOG(("ConnectionManager::disconnectLocalPlayer()"));
	for (Int i = 0; i < MAX_SLOTS; ++i) {
		if (i != m_localSlot) {
			disconnectPlayer(i);
		}
	}
}

/**
 * Takes all the commands that are ready to send and sends them right now.
 */
void ConnectionManager::flushConnections() {
	// TheSuperHackers @bugfix arcticdolphin 12/10/2026 Send now, the connections are deleted right after and must not wait for their frame grouping.
	setFrameGrouping(0);

	for (Int i = 0; i < MAX_SLOTS; ++i) {
		if (m_connections[i] != nullptr) {
//			DEBUG_LOG(("ConnectionManager::flushConnections - flushing connection to player %d", i));
			/*
			if (m_connections[i]->isQueueEmpty()) {
//				DEBUG_LOG(("ConnectionManager::flushConnections - connection queue empty"));
			}
			*/
			m_connections[i]->doSend();
		}
	}

	if (m_transport != nullptr) {
		m_transport->doSend();
	}
}

void ConnectionManager::resendPendingCommands() {
	//DEBUG_LOG(("ConnectionManager::resendPendingCommands()"));
	if (m_pendingCommands == nullptr) {
		return;
	}

	NetCommandRef *ref = m_pendingCommands->getFirstMessage();
	while (ref != nullptr) {
		//DEBUG_LOG(("ConnectionManager::resendPendingCommands - resending command %d", ref->getCommand()->getID()));
		sendLocalCommand(ref->getCommand(), ref->getRelay());
		ref = ref->getNext();
	}
}

UnsignedInt ConnectionManager::getLocalPlayerID() {
	return m_localSlot;
}

UnicodeString ConnectionManager::getPlayerName(Int playerNum) {
	UnicodeString retval;
	if( playerNum == m_localSlot ) {
		retval = m_localUser->GetName();
	}	else if (((m_connections[playerNum] != nullptr) && (m_connections[playerNum]->isQuitting() == FALSE))) {
		retval = m_connections[playerNum]->getUser()->GetName();
	}
	return retval;
}

/**
 * Take a user list and make connections and frame data manager objects for each of the players.
 * For now, this is also how we'll determine the packet router fallback plan.
 */
void ConnectionManager::parseUserList(const GameInfo *game)
{
	if (!game)
		return;

	Int i;
	Int numUsers = 0;
	m_localSlot = -1;
#if defined(GENONLINE)
	// GenOnline @feature arcticdolphin 28/11/2026 The wire format, masks and packet magic follow the slot count of the game.
	GenOnlineSetNetworkSlotCount(game->getSlotCount());
#endif
	DEBUG_LOG(("Local slot is %d", game->getLocalSlotNum()));
	for (i=0; i<MAX_SLOTS; ++i)
	{
		const GameSlot *slot = game->getConstSlot(i);	// badness, but since we cast right back to const, we should be ok
		if (slot->isHuman())
		{
			if (game->getLocalSlotNum() == i)
			{
				m_localSlot = i;
   			m_localUser->setName(slot->getName());
			}

			if (m_localSlot != i)
			{
				m_connections[i] = newInstance(Connection)();
				m_connections[i]->init();
#if defined(GENONLINE)
				m_connections[i]->setNetworkSettings(m_networkSettings, TheLAN != nullptr || m_networkSettings.send.IsDatagram());
#endif
#if defined(GENONLINE)
				m_connections[i]->setSlot(i);
#endif
				m_connections[i]->attachTransport(m_transport);
//				UnsignedShort port = (TheNAT)?TheNAT->getSlotPort(i):8088;
				UnsignedShort port = slot->getPort();
				m_connections[i]->setUser(newInstance(User)(slot->getName(), slot->getIP(), port));
				m_frameData[i] = newInstance(FrameDataManager)(FALSE);
				DEBUG_LOG(("Remote user is at %X:%d", slot->getIP(), slot->getPort()));
			}
			else
			{
				DEBUG_LOG(("Local user is %d (%X:%d)", m_localSlot, slot->getIP(), slot->getPort()));
				m_frameData[i] = newInstance(FrameDataManager)(TRUE);
			}
			m_frameData[i]->init();
			m_frameData[i]->reset();

			m_packetRouterFallback[numUsers] = i;

			++numUsers;

		}
	}
#ifdef MEMORYPOOL_DEBUG
	TheMemoryPoolFactory->debugSetInitFillerIndex(m_localSlot);
#endif

#if defined(GENONLINE)
	// Set the packet router slot to the first player (packet router fallback[0])
	// This fixes the issue where m_packetRouterSlot was hardcoded to 0 and never updated
	if (numUsers > 0) {
		m_packetRouterSlot = m_packetRouterFallback[0];
		DEBUG_LOG(("Packet router slot set to %d", m_packetRouterSlot));
	}

#endif
	/*
	if ( numUsers < 2 || m_localSlot == -1 )
	{
		DEBUG_CRASH(("FAILED parseUserList - network game won't work as expected"));
		return;
	}

	char * list = strdup(buf);
	char *listPtr = list;
	if (!list)
		return;

	User users[MAX_SLOTS];
	int localUser = -1;
	int i;

	for (i=0; i<MAX_SLOTS; i++)
	{
		users[i].setName("");
	}

	char *userStr, *nameStr, *addrStr, *portStr;
	AsciiString addrAsciiStr;

	char *listPos;

	DEBUG_LOG(("ConnectionManager::parseUserList - looking for local user at %d.%d.%d.%d:%d",
		PRINTF_IP_AS_4_INTS(m_localAddr),
		m_localPort));

	int numUsers = 0;
	while ( (userStr=strtok_r(listPtr, ",", &listPos)) != nullptr )
	{
		listPtr = nullptr;
		char *pos = nullptr;

		nameStr = strtok_r(userStr, "@", &pos);
		addrStr = strtok_r(nullptr, "@:", &pos);
		portStr = strtok_r(nullptr, ": ", &pos);

		if (!portStr || numUsers >= MAX_SLOTS)
		{
			DEBUG_LOG(("ConnectionManager::parseUserList - (numUsers = %d) FAILED parseUserList with list [%s]", numUsers, buf));
			return;
		}

		addrAsciiStr = addrStr;
		UnsignedInt addr = ResolveIP(addrAsciiStr);
		UnsignedInt port = atoi(portStr);

//		if ((m_localAddr != addr) || (m_localPort != port)) {
		if (loginName.compare(nameStr) != 0) {
			m_connections[numUsers] = newInstance(Connection)();
			m_connections[numUsers]->init();
			m_connections[numUsers]->attachTransport(m_transport);
			m_connections[numUsers]->setUser(newInstance(User)(nameStr, addr, port));

			m_frameData[numUsers] = newInstance(FrameDataManager)(FALSE);

			DEBUG_LOG(("ConnectionManager::parseUserList - User %d is %s", numUsers, nameStr));
		} else {
			m_localSlot = numUsers;
			m_localUser.setName(nameStr);

			DEBUG_LOG(("ConnectionManager::parseUserList - User %d is %s", numUsers, nameStr));
			DEBUG_LOG(("Local user is %d", m_localSlot));

			m_frameData[numUsers] = newInstance(FrameDataManager)(TRUE);
		}
		m_frameData[numUsers]->init();
		m_frameData[numUsers]->reset();

		m_packetRouterFallback[numUsers] = numUsers;

		numUsers++;
	}

	if (numUsers < 2 || m_localSlot == -1)
	{
		DEBUG_LOG(("ConnectionManager::parseUserList - FAILED (local user = %d, num players = %d) with list [%s]", m_localSlot, numUsers, buf));
		return;
	}

	free(list); // from the strdup above.
	list = nullptr;
	*/
}

/**
 * Return the number of incoming bytes per second averaged over 30 sec.
 */
Real ConnectionManager::getIncomingBytesPerSecond()
{
	if (m_transport)
		return m_transport->getIncomingBytesPerSecond();
	else
	  return 0.0;
}

/**
 * Return the number of incoming packets per second averaged over the last 30 sec.
 */
Real ConnectionManager::getIncomingPacketsPerSecond()
{
	if (m_transport)
		return m_transport->getIncomingPacketsPerSecond();
	else
	  return 0.0;
}

/**
 * Return the number of outgoing bytes per second averaged over the last 30 sec.
 */
Real ConnectionManager::getOutgoingBytesPerSecond()
{
	if (m_transport)
		return m_transport->getOutgoingBytesPerSecond();
	else
	  return 0.0;
}

/**
 * Return the number of outgoing packets per second averaged over the last 30 sec.
 */
Real ConnectionManager::getOutgoingPacketsPerSecond()
{
	if (m_transport) {
		return m_transport->getOutgoingPacketsPerSecond();
	} else {
	  return 0.0;
	}
}

/**
 * Return the number of bytes not from generals clients received per second averaged over the last 30 sec.
 */
Real ConnectionManager::getUnknownBytesPerSecond()
{
	if (m_transport)
		return m_transport->getUnknownBytesPerSecond();
	else
	  return 0.0;
}

/**
 * Return the number ov packets not from generals clients received per second averaged over the last 30 sec.
 */
Real ConnectionManager::getUnknownPacketsPerSecond()
{
	if (m_transport)
		return m_transport->getUnknownPacketsPerSecond();
	else
	  return 0.0;
}

/**
 * Return the smallest packet arrival cushion since this was last called.
 */
UnsignedInt ConnectionManager::getPacketArrivalCushion() {
	UnsignedInt retval = m_smallestPacketArrivalCushion;
	m_smallestPacketArrivalCushion = -1;
	return retval;
}

void ConnectionManager::sendChat(UnicodeString text, Int playerMask, UnsignedInt executionFrame)
{
	NetChatCommandMsg *msg = newInstance(NetChatCommandMsg);
	msg->setText(text);
	msg->setPlayerMask(playerMask);
	msg->setPlayerID(m_localSlot);
	msg->setID(0);
	msg->setExecutionFrame(executionFrame);
	if (DoesCommandRequireACommandID(msg->getNetCommandType()))
	{
		msg->setID(GenerateNextCommandID());
	}
	DEBUG_LOG_LEVEL(DEBUG_LEVEL_NET, ("Chat message has ID of %d, mask of %8.8X, text of %ls", msg->getID(), msg->getPlayerMask(), msg->getText().str()));

	sendLocalCommand(msg, AllSlotsMask() ^ (1 << m_localSlot));
#if defined(GENONLINE)
	signLocalChat(msg);
#endif
	processChat(msg);

	msg->detach();
}

void ConnectionManager::sendDisconnectChat(UnicodeString text) {
#if defined(GENONLINE)
	// GenOnline @feature arcticdolphin 28/11/2026 A moderator mute holds back the disconnect window lines of an online game.
	const std::wstring blockedText = OwnMatchChatBlockedText();
	if (!blockedText.empty()) {
		TheDisconnectMenu->showChat(UnicodeString(blockedText.c_str()));
		return;
	}
#endif
	NetDisconnectChatCommandMsg *msg = newInstance(NetDisconnectChatCommandMsg);
	msg->setPlayerID(m_localSlot);
	if (DoesCommandRequireACommandID(msg->getNetCommandType())) {
		msg->setID(GenerateNextCommandID());
	}
	msg->setText(text);

	sendLocalCommandDirect(msg, AllSlotsMask() ^ (1 << m_localSlot));
	processDisconnectChat(msg);

	msg->detach();
#if defined(GENONLINE)
	// GenOnline @feature arcticdolphin 28/11/2026 The service gets a copy of each disconnect window line, which goes to every other player.
	MirrorMatchChatLine(text.str(), GenOnlineRealtime::MatchChatScope::Everyone, AllSlotsMask() ^ (1 << m_localSlot));
#endif
}

UnsignedShort ConnectionManager::sendFileAnnounce(AsciiString path, SlotMaskType playerMask)
{
	File *theFile = TheLocalFileSystem->openFile(path.str());
	if (!theFile || !theFile->size())
	{
		UnicodeString log;
#if defined(GENONLINE)
		UnicodeString uPath;
		uPath.translate(path);
		log.format(L"Not sending file '%s' to %X", uPath.str(), playerMask);
#else
		log.format(L"Not sending file '%hs' to %X", path.str(), playerMask);
#endif
		DEBUG_LOG_LEVEL(DEBUG_LEVEL_NET, ("%ls", log.str()));
		if (TheLAN)
			TheLAN->OnChat(L"sendFile", 0, log, LANAPI::LANCHAT_SYSTEM);
		return 0;
	}

	theFile->close();

	Int announceMask = AllSlotsMask() ^ (1 << m_localSlot);
	NetFileAnnounceCommandMsg *announceMsg = newInstance(NetFileAnnounceCommandMsg);
	announceMsg->setPlayerID(m_localSlot);
	if (DoesCommandRequireACommandID(announceMsg->getNetCommandType()) == TRUE) {
		announceMsg->setID(GenerateNextCommandID());
	}
	announceMsg->setRealFilename(path);
	announceMsg->setPlayerMask(playerMask);
	UnsignedShort fileID = GenerateNextCommandID();
	announceMsg->setFileID(fileID);
	DEBUG_LOG_LEVEL(DEBUG_LEVEL_NET, ("ConnectionManager::sendFileAnnounce() - creating announce message with ID of %d from %d to mask %X for '%s' going to %X as command %d",
		announceMsg->getID(), announceMsg->getPlayerID(), announceMask, announceMsg->getRealFilename().str(),
		announceMsg->getPlayerMask(), announceMsg->getFileID()));

	processFileAnnounce(announceMsg); // set up things for the host

	DEBUG_LOG_LEVEL(DEBUG_LEVEL_NET, ("Sending file announce to %X", announceMask));
	sendLocalCommand(announceMsg, announceMask);
	announceMsg->detach();

	return fileID;
}

void ConnectionManager::sendFile(AsciiString path, SlotMaskType playerMask, UnsignedShort commandID)
{
	File *theFile = TheLocalFileSystem->openFile(path.str());
	if (!theFile || !theFile->size())
	{
		UnicodeString log;
#if defined(GENONLINE)
		UnicodeString uPath;
		uPath.translate(path);
		log.format(L"Not sending file '%s' to %X", uPath.str(), playerMask);
#else
		log.format(L"Not sending file '%hs' to %X", path.str(), playerMask);
#endif
		DEBUG_LOG_LEVEL(DEBUG_LEVEL_NET, ("%ls", log.str()));
		if (TheLAN)
			TheLAN->OnChat(L"sendFile", 0, log, LANAPI::LANCHAT_SYSTEM);
		return;
	}

	Int len = theFile->size();
	char *buf = theFile->readEntireAndClose();
#if defined(GENONLINE)
	if (buf == nullptr)
	{
		DEBUG_LOG_LEVEL(DEBUG_LEVEL_NET, ("Not sending file '%s' to %X, it could not be read", path.str(), playerMask));
		return;
	}
#endif
	NetCommandDataChunk rawDataChunk(buf, len);

	// compress Targas
#ifdef COMPRESS_TARGAS
	char *compressedBuf = nullptr;
	Int compressedLen = path.endsWith(".tga")?CompressionManager::getMaxCompressedSize(len, CompressionManager::getPreferredCompression()):0;
	Int compressedSize = 0;
	if (compressedLen)
		compressedSize = CompressionManager::compressData(CompressionManager::getPreferredCompression(),
		buf, len, compressedBuf, compressedLen);

	if (!compressedSize)
	{
		delete[] compressedBuf;
		compressedBuf = nullptr;
	}

	NetCommandDataChunk compressedDataChunk(compressedBuf, compressedSize);
#endif // COMPRESS_TARGAS

	NetFileCommandMsg *fileMsg = newInstance(NetFileCommandMsg);
	fileMsg->setPlayerID(m_localSlot);
	fileMsg->setID(commandID);
	fileMsg->setRealFilename(path);

#ifdef COMPRESS_TARGAS
	if (compressedBuf)
	{
		DEBUG_LOG_LEVEL(DEBUG_LEVEL_NET, ("Compressed '%s' from %d to %d (%g%%) before transfer", path.str(), len, compressedSize,
			(Real)compressedSize/(Real)len*100.0f));
		fileMsg->setFileData(compressedDataChunk);
	}
	else
#endif // COMPRESS_TARGAS
	{
		fileMsg->setFileData(rawDataChunk);
	}

	DEBUG_LOG_LEVEL(DEBUG_LEVEL_NET, ("ConnectionManager::sendFile() - creating file message with ID of %d for '%s' going to %X from %d, size of %d",
		fileMsg->getID(), fileMsg->getRealFilename().str(), playerMask, fileMsg->getPlayerID(), fileMsg->getFileLength()));

	DEBUG_LOG_LEVEL(DEBUG_LEVEL_NET, ("Sending file: '%s', len %d, to %X", path.str(), len, playerMask));

	sendLocalCommand(fileMsg, playerMask);

	fileMsg->detach();
}

Int ConnectionManager::getFileTransferProgress(Int playerID, AsciiString path)
{
	FileCommandMap::iterator commandIt = s_fileCommandMap.begin();
	while (commandIt != s_fileCommandMap.end())
	{
		//DEBUG_LOG(("ConnectionManager::getFileTransferProgress(%s): looking at existing transfer of '%s'",
		//	path.str(), commandIt->second.str()));
		if (commandIt->second == path)
		{
			return s_fileProgressMap[playerID][commandIt->first];
		}
		++commandIt;
	}
	//DEBUG_LOG(("Falling back to 0, since we couldn't find the map"));
	DEBUG_LOG_LEVEL(DEBUG_LEVEL_NET, ("ConnectionManager::getFileTransferProgress: path %s not found",path.str()));
	return 0;
}


void ConnectionManager::voteForPlayerDisconnect(Int slot) {
	if (m_disconnectManager != nullptr) {
		m_disconnectManager->voteForPlayerDisconnect(slot, this);
	}
}

Int ConnectionManager::getNumPlayers()
{
	Int retval = 0;
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		if (isPlayerConnected(i)) {
			++retval;
		}
	}

	return retval;
}

void ConnectionManager::updateLoadProgress( Int progress )
{
	NetProgressCommandMsg *msg = newInstance(NetProgressCommandMsg);
	msg->setPercentage( progress );
	msg->setPlayerID( m_localSlot );
	if (DoesCommandRequireACommandID(msg->getNetCommandType()) == TRUE) {
		msg->setID(GenerateNextCommandID());
	}
	processProgress(msg);
	sendLocalCommand(msg, AllSlotsMask() ^ (1 << m_localSlot));

	msg->detach();
}

void ConnectionManager::loadProgressComplete()
{
	NetLoadCompleteCommandMsg *msg = newInstance(NetLoadCompleteCommandMsg);
	msg->setPlayerID( m_localSlot );
	if (DoesCommandRequireACommandID(msg->getNetCommandType()) == TRUE) {
		msg->setID(GenerateNextCommandID());
	}
	processLoadComplete(msg);
	sendLocalCommand(msg, AllSlotsMask() ^ (1 << m_localSlot));

	msg->detach();
}

void ConnectionManager::sendTimeOutGameStart()
{
	NetTimeOutGameStartCommandMsg *msg = newInstance(NetTimeOutGameStartCommandMsg);
	msg->setPlayerID( m_localSlot );
	if (DoesCommandRequireACommandID(msg->getNetCommandType()) == TRUE) {
		msg->setID(GenerateNextCommandID());
	}
	processTimeOutGameStart(msg);
	sendLocalCommand(msg, AllSlotsMask() ^ (1 << m_localSlot));

	msg->detach();
}

Bool ConnectionManager::isPacketRouter()
{
	return m_localSlot == m_packetRouterSlot;
}

Int ConnectionManager::getAverageFPS()
{
	return m_frameMetrics.getAverageFPS();
}

#if defined(GENONLINE)
Real ConnectionManager::getSlotAverageLatency(Int slot) {
	if ((slot < 0) || (slot >= MAX_SLOTS)) {
		return -1.0f;
	}
	if (slot == m_localSlot) {
		return m_frameMetrics.getAverageLatency();
	}
	if (m_packetRouterSlot != m_localSlot) {
		// run ahead metrics are only sent to the packet router, so other clients never learn them
		return -1.0f;
	}
	return m_latencyAverages[slot];
}

Real ConnectionManager::getLocalAverageLatency() {
	return m_frameMetrics.getAverageLatency();
}

Bool ConnectionManager::hasRunAheadMetrics(Int slot) const {
	return (slot >= 0) && (slot < MAX_SLOTS) && m_runAheadMetricsReceived[slot];
}

#endif
Int ConnectionManager::getSlotAverageFPS(Int slot) {
	if ((slot < 0) || (slot >= MAX_SLOTS)) {
		return -1;
	}
	if ((m_packetRouterSlot != m_localSlot) && (slot == m_localSlot)) {
		// our framerate data isn't valid for other players unless we are the
		// packet router, so don't fake someone out.
		return -1;
	}
	return m_fpsAverages[slot];
}

#if defined(GENONLINE)
const ConnectionStats* ConnectionManager::getConnectionStats(Int slot) const {
	if ((slot < 0) || (slot >= MAX_SLOTS) || (m_connections[slot] == nullptr)) {
		return nullptr;
	}
	return &m_connections[slot]->getStats();
}

#endif
#if defined(RTS_DEBUG)
void ConnectionManager::debugPrintConnectionCommands() {
	DEBUG_LOG_LEVEL(DEBUG_LEVEL_NET, ("ConnectionManager::debugPrintConnectionCommands - begin commands"));
	for (Int i = 0; i < MAX_SLOTS; ++i) {
		if (m_connections[i] != nullptr) {
			DEBUG_LOG_LEVEL(DEBUG_LEVEL_NET, ("ConnectionManager::debugPrintConnectionCommands - commands for connection %d", i));
			m_connections[i]->debugPrintCommands();
		}
	}
	DEBUG_LOG_LEVEL(DEBUG_LEVEL_NET, ("ConnectionManager::debugPrintConnectionCommands - end commands"));
}
#endif

void ConnectionManager::notifyOthersOfCurrentFrame(Int frame) {
	NetDisconnectFrameCommandMsg *msg = newInstance(NetDisconnectFrameCommandMsg);

	msg->setPlayerID(m_localSlot);
	msg->setDisconnectFrame(frame);
	if (DoesCommandRequireACommandID(msg->getNetCommandType())) {
		msg->setID(GenerateNextCommandID());
	}

	DEBUG_LOG_LEVEL(DEBUG_LEVEL_NET, ("ConnectionManager::notifyOthersOfCurrentFrame - sending disconnect frame of %d, command ID = %d", frame, msg->getID()));
	sendLocalCommandDirect(msg, AllSlotsMask() ^ (1 << m_localSlot));
	NetCommandRef *ref = NEW_NETCOMMANDREF(msg);
	ref->setRelay(1 << m_localSlot);
	m_disconnectManager->processDisconnectCommand(ref, this);
	deleteInstance(ref);

	msg->detach();

	DEBUG_LOG_LEVEL(DEBUG_LEVEL_NET, ("ConnectionManager::notifyOthersOfCurrentFrame - start screen on debug stuff"));
#if defined(RTS_DEBUG)
	debugPrintConnectionCommands();
#endif
}

void ConnectionManager::notifyOthersOfNewFrame(UnsignedInt frame) {
	NetDisconnectScreenOffCommandMsg *msg = newInstance(NetDisconnectScreenOffCommandMsg);

	msg->setPlayerID(m_localSlot);
	msg->setNewFrame(frame);
	if (DoesCommandRequireACommandID(msg->getNetCommandType())) {
		msg->setID(GenerateNextCommandID());
	}

	sendLocalCommandDirect(msg, AllSlotsMask() ^ (1 << m_localSlot));
	NetCommandRef *ref = NEW_NETCOMMANDREF(msg);
	ref->setRelay(1 << m_localSlot);
	m_disconnectManager->processDisconnectCommand(ref, this);
	deleteInstance(ref);

	msg->detach();
}

#if defined(GENONLINE)
// An id half the counter away from the id of the player, so a passed on frame info never collides with its commands.
UnsignedShort ConnectionManager::generateImpersonatedCommandID(Int playerID, UnsignedInt frame) {
	return (UnsignedShort)(((m_lastSeenCommandID[playerID] + 0x8000) & 0xF000) | (frame & 0x0FFF));
}

#endif
void ConnectionManager::sendFrameDataToPlayer(UnsignedInt playerID, UnsignedInt startingFrame) {
	DEBUG_LOG_LEVEL(DEBUG_LEVEL_NET, ("ConnectionManager::sendFrameDataToPlayer - sending frame data to player %d starting with frame %d", playerID, startingFrame));
	for (UnsignedInt frame = startingFrame; frame < TheGameLogic->getFrame(); ++frame) {
		sendSingleFrameToPlayer(playerID, frame);
	}
#if defined(GENONLINE)
	// a peer that dropped a passed on frame asks for it before the frame has run here, so the own data for it is final
	if (startingFrame >= TheGameLogic->getFrame() && startingFrame <= m_lastFrameInfoSent) {
		sendSingleFrameToPlayer(playerID, startingFrame, TRUE);
	}
#endif
	DEBUG_LOG_LEVEL(DEBUG_LEVEL_NET, ("ConnectionManager::sendFrameDataToPlayer - done sending commands to player %d", playerID));
}

#if defined(GENONLINE)
void ConnectionManager::sendSingleFrameToPlayer(UnsignedInt playerID, UnsignedInt frame, Bool ownOnly) {
	if (frame + FRAMES_TO_KEEP < TheGameLogic->getFrame()) {
#else
void ConnectionManager::sendSingleFrameToPlayer(UnsignedInt playerID, UnsignedInt frame) {
	if ((TheGameLogic->getFrame() - FRAMES_TO_KEEP) > frame) {
#endif
		DEBUG_LOG_LEVEL(DEBUG_LEVEL_NET, ("ConnectionManager::sendSingleFrameToPlayer - player %d requested frame %d when we are on frame %d, this is too far in the past.", playerID, frame, TheGameLogic->getFrame()));
		return;
	}

	SlotMaskType relay = 1 << playerID;

#if defined(GENONLINE)
#if !RETAIL_COMPATIBLE_NETWORKING
	const Bool isActingRouter = m_disconnectManager->isLocalPlayerNextPacketRouter(this);
#endif

#endif
	DEBUG_LOG_LEVEL(DEBUG_LEVEL_NET, ("ConnectionManager::sendFrameDataToPlayer - sending data for frame %d", frame));
	for (Int i = 0; i < MAX_SLOTS; ++i) {
#if defined(GENONLINE)
#if !RETAIL_COMPATIBLE_NETWORKING
		// Own data and that of a player that is out go from everyone, the rest only from the acting packet router.
		if ((isActingRouter == FALSE) && (i != (Int)m_localSlot) && (m_disconnectManager->isPlayerOutOfGame(i, this) == FALSE)) {
			continue;
		}
#endif
#if defined(GENONLINE)
		// For a frame not run yet only the own data is final, and that of a player that is out once all of it is held.
		if (ownOnly && (i != (Int)m_localSlot)) {
			Bool finalOfOutPlayer = FALSE;
#if !RETAIL_COMPATIBLE_NETWORKING
			finalOfOutPlayer = (m_frameData[i] != nullptr) && m_disconnectManager->isPlayerOutOfGame(i, this)
				&& (m_frameData[i]->getFrameCommandCount(frame) == m_frameData[i]->getCommandCount(frame));
#endif
			if (!finalOfOutPlayer) {
				continue;
			}
		}
#endif
		if ((m_frameData[i] != nullptr) && (i != playerID)) { // no need to send his own commands to him.
#else
		if ((m_frameData[i] != nullptr) && (i != playerID)) {
#endif
			// no need to send his own commands to him.
			NetCommandList *list = m_frameData[i]->getFrameCommandList(frame);
			if (list != nullptr) {
				NetCommandRef *ref = list->getFirstMessage();
				while (ref != nullptr) {
					DEBUG_LOG_LEVEL(DEBUG_LEVEL_NET, ("ConnectionManager::sendFrameDataToPlayer - sending command %d from player %d to player %d using relay 0x%x", ref->getCommand()->getID(), i, playerID, relay));
					sendLocalCommandDirect(ref->getCommand(), relay);
					ref = ref->getNext();
				}
			}
			UnsignedInt frameCommandCount = m_frameData[i]->getFrameCommandCount(frame);
			NetFrameCommandMsg *msg = newInstance(NetFrameCommandMsg);
			msg->setExecutionFrame(frame);
			msg->setCommandCount(frameCommandCount);
			if (DoesCommandRequireACommandID(msg->getNetCommandType())) {
#if defined(GENONLINE)
				msg->setID(i == (Int)m_localSlot ? GenerateNextCommandID() : generateImpersonatedCommandID(i, frame));
#else
				msg->setID(GenerateNextCommandID());
#endif
			}
			msg->setPlayerID(i);
			DEBUG_LOG_LEVEL(DEBUG_LEVEL_NET, ("ConnectionManager::sendFrameDataToPlayer - sending frame info from player %d to player %d for frame %d with command count %d and ID %d and relay %d", i, playerID, msg->getExecutionFrame(), msg->getCommandCount(), msg->getID(), relay));
#if defined(GENONLINE)
			if (i != (Int)m_localSlot) {
				attachStoredSignature(i, msg);
			}
#endif
			sendLocalCommandDirect(msg, relay);
			msg->detach();
		}
	}
}

UnsignedInt ConnectionManager::getNextPacketRouterSlot(UnsignedInt playerID) {
	Int index = 0;
#if defined(GENONLINE)
	while ((index < MAX_SLOTS) && (m_packetRouterFallback[index] != playerID)) {
#else
	while ((index < (MAX_SLOTS-1)) && (m_packetRouterFallback[index] != playerID)) {
#endif
		++index;
	}
	++index;
#if defined(GENONLINE)
	if (index < MAX_SLOTS) {
		return m_packetRouterFallback[index];
	}
	return MAX_SLOTS; // No valid next packet router; caller checks for >= MAX_SLOTS
#else
	return m_packetRouterFallback[index];
#endif
}

void ConnectionManager::requestFrameDataResend(Int playerID, UnsignedInt frame) {
	NetFrameResendRequestCommandMsg *msg = newInstance(NetFrameResendRequestCommandMsg);
	msg->setPlayerID(m_localSlot);
	msg->setFrameToResend(frame);
	if (DoesCommandRequireACommandID(msg->getNetCommandType())) {
		msg->setID(GenerateNextCommandID());
	}

#if defined(GENONLINE)
#if !RETAIL_COMPATIBLE_NETWORKING
	// A player that is out answers no more, so the others that may hold its frames are asked instead.
	if (m_disconnectManager->isPlayerOutOfGame(playerID, this) == TRUE) {
		sendLocalCommandDirect(msg, (SlotMaskType)(AllSlotsMask() & ~(1 << m_localSlot) & ~(1 << playerID)));
		msg->detach();
		return;
	}
#endif

#endif
	if (isPlayerConnected(playerID) == FALSE) {
		playerID = 0;
		while ((playerID < MAX_SLOTS) && (isPlayerConnected(playerID) == FALSE)) {
			++playerID;
		}
	}

	if (playerID < MAX_SLOTS) {
		sendLocalCommandDirect(msg, 1 << playerID);
	}

	msg->detach();
}

#if defined(GENONLINE)
#if !RETAIL_COMPATIBLE_NETWORKING
void ConnectionManager::askForOutPlayerFrame(Int slot, UnsignedInt frame) {
	if (m_disconnectManager->isPlayerOutOfGame(slot, this) == FALSE) {
		return;
	}
	const UnsignedInt now = timeGetTime();
	if ((slot == m_outFrameAskedSlot) && (frame == m_outFrameAskedFrame) && ((now - m_outFrameAskedTime) < 1000)) {
		return;
	}
	m_outFrameAskedSlot = slot;
	m_outFrameAskedFrame = frame;
	m_outFrameAskedTime = now;
	requestFrameDataResend(slot, frame);
}
#endif

#if defined(GENONLINE)
void ConnectionManager::noteStalling(Bool stalling, UnsignedInt frame) {
	time_t now = timeGetTime();

	if (stalling && !m_stallActive) {
		m_stallMissingMask = 0;
		for (Int i = 0; i < MAX_SLOTS; ++i) {
			if ((m_frameData[i] != nullptr) && (m_frameData[i]->getIsQuitting() == FALSE)
				&& (m_frameData[i]->getFrameCommandCount(frame) != m_frameData[i]->getCommandCount(frame))) {
				m_stallMissingMask |= (1u << i);
			}
		}
		m_stallActive = TRUE;
		m_stallStartTime = now;
		m_stallWaitedOnRemote = FALSE;
	}
	if (stalling) {
		// only missing commands of a remote player are a network stall, a missing local slot or the disconnect manager holding the frame is not
		for (Int i = 0; i < MAX_SLOTS && !m_stallWaitedOnRemote; ++i) {
			if ((i != m_localSlot) && (m_frameData[i] != nullptr) && (m_frameData[i]->getIsQuitting() == FALSE)
				&& (m_frameData[i]->getFrameCommandCount(frame) != m_frameData[i]->getCommandCount(frame))) {
				m_stallWaitedOnRemote = TRUE;
			}
		}
	} else if (m_stallActive) {
		m_stallActive = FALSE;
		// a wait shorter than a frame is scheduler jitter, a frame is the least a larger run ahead could buy back
		if (m_stallWaitedOnRemote && (now - m_stallStartTime) >= framesToMs(1)) {
			m_ctlStallMs += (Int)(now - ((m_stallStartTime > m_ctlStallMark) ? m_stallStartTime : m_ctlStallMark));
		}
		// the overlay, the rating and the logs count the stalls the controller counts: a wait of a frame or more for a
		// commands of a remote player, not one a local screenshot capture caused
		const Bool screenshotStall = (m_screenshotStallUntil != 0 && m_stallStartTime < m_screenshotStallUntil);
		if (m_stallWaitedOnRemote && (now - m_stallStartTime) >= framesToMs(1) && !screenshotStall) {
			m_stallStats.note((Int)(now - m_stallStartTime), m_stallMissingMask, now);
		}
	}
}

/** Frames after this one that the commands of every remote player are complete for (lowest, up to maxFrames), where overdue means its next frame info is later than its usual gap. */
Int ConnectionManager::getRemoteLookAhead(UnsignedInt frame, Int maxFrames, Bool &overdue) {
	const time_t now = timeGetTime();
	Int lowest = -1;
	overdue = FALSE;
	for (Int i = 0; i < MAX_SLOTS; ++i) {
		if ((i == m_localSlot) || (m_frameData[i] == nullptr) || m_frameData[i]->getIsQuitting()) {
			continue;
		}
		Int ahead = 0;
		while ((ahead < maxFrames) && (m_frameData[i]->getFrameCommandCount(frame + 1 + ahead) == m_frameData[i]->getCommandCount(frame + 1 + ahead))) {
			++ahead;
		}
		// a usual gap plus twice its deviation, never less than a frame
		Bool late = FALSE;
		if (m_paceLastFreshMs[i] != 0 && m_paceGapAvgMs[i] > 0.0f) {
			Real limitMs = m_paceGapAvgMs[i] + 2.0f * m_paceGapDevMs[i];
			if (limitMs < (Real)framesToMs(1)) {
				limitMs = (Real)framesToMs(1);
			}
			late = (Real)(now - m_paceLastFreshMs[i]) > limitMs;
		}
		if ((lowest < 0) || (ahead < lowest) || ((ahead == lowest) && late && !overdue)) {
			lowest = ahead;
			overdue = late;
		}
	}
	return lowest;
}

Bool ConnectionManager::getOverlayInfo(Int slot, NetworkOverlayInfo &info) {
	time_t now = timeGetTime();
	m_stallStats.update(now);

	info = NetworkOverlayInfo();
	info.stalledNow = m_stallActive;
	info.runAhead = m_lastKnownRunAhead;
	info.frameGroupingMs = m_frameGroupingMs;
	const NetworkSettings::InputDelay &runAheadConfig = m_networkSettings.input_delay;
	info.controllerOn = runAheadConfig.controller;
	info.marginFrames = runAheadConfig.margin_frames;
	info.isRouter = (m_localSlot == m_packetRouterSlot);
	info.changeDir = m_changeDir;
	info.changeReason = m_changeReason;
	info.changeAgoMs = (m_changeAppliedTime != 0) ? (Int)(now - m_changeAppliedTime) : -1;
	info.ctlReason = m_ctlLastReason;
	info.ctlMinSum = m_ctlLastMinSum;
	info.ctlPairA = m_ctlLastPairA;
	info.ctlPairB = m_ctlLastPairB;
	info.ctlBase = m_ctlLastBase;
	info.ctlCover = m_ctlLastCover;
	info.ctlSpikesPerMin10 = m_ctlLastSpikesPerMin10;
	info.ctlSpikeSizeMs = m_ctlLastSpikeSizeMs;
	info.ctlInSpike = m_ctlLastInSpike;
	info.ctlSinceChangeMs = (m_ctlChangeTime != 0) ? (Int)(now - m_ctlChangeTime) : 0;

	if (slot >= 0 && slot < MAX_SLOTS) {
		info.stallsWindow = m_stallStats.getCountForSlot(slot, now, NETWORK_STATS_WINDOW_MS);
		info.stallsMinute = m_stallStats.getCountForSlot(slot, now, 60000);
		info.waitingOnSlot = m_stallActive && ((m_stallMissingMask & (1u << slot)) != 0);
		m_cushionStats[slot].update(now);
		info.cushionSamples = m_cushionStats[slot].getSampleCount();
		info.cushionP5 = m_cushionStats[slot].getPercentile(5);
		info.cushionP50 = m_cushionStats[slot].getPercentile(50);
	}
	return TRUE;
}
#endif

Int ConnectionManager::getSlotOfAddress(UnsignedInt addr, UnsignedShort port) {
	for (Int i = 0; i < MAX_SLOTS; ++i) {
		if ((m_connections[i] != nullptr) && (m_connections[i]->getUser()->GetIPAddr() == addr) && (m_connections[i]->getUser()->GetPort() == port)) {
			return i;
		}
	}
	return -1;
}

#endif