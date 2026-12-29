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

// FILE: Network.cpp ////////////////////////////////////////////////////
// Implementation of Network singleton
// Author: Matthew D. Campbell, July 2001
///////////////////////////////////////////////////////////////////////////////

// SYSTEM INCLUDES ////////////////////////////////////////////////////////////

// USER INCLUDES //////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/GameEngine.h"
#include "Common/MessageStream.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "GameNetwork/NetworkInterface.h"
#include "GameNetwork/udp.h"
#include "GameNetwork/Transport.h"
#include "WWLib/strtok_r.h"
#include "GameClient/Shell.h"
#include "Common/CRCDebug.h"
#include "GameLogic/GameLogic.h"

#include "Common/RandomValue.h"


#include "GameLogic/ScriptActions.h"
#include "GameLogic/ScriptEngine.h"
#include "Common/Recorder.h"
#include "GameClient/MessageBox.h"
#if defined(GENONLINE)
#include "../GenOnlineInclude.h"
#include "../GenOnlineInterfaces.h"
#endif
#if defined(GENONLINE)
#include "GameNetwork/GenOnline/WifiLowLatency.h"
#include "GameNetwork/GenOnline/GenOnlineMatchEvents.h"
#include "Common/AdaptiveQuality.h"
#endif

#include <Utility/algorithm_adapter.h>


#if defined(DEBUG_CRC) && !RETAIL_COMPATIBLE_NETWORKING
Int NET_CRC_INTERVAL = 1;
#else
Int NET_CRC_INTERVAL = 100;
#endif

// DEFINES ////////////////////////////////////////////////////////////////////

#define RESEND_INTERVAL 1

// PRIVATE TYPES //////////////////////////////////////////////////////////////

/**
 * Connection message - encapsulating info kept by the connection layer about each
 * packet.  These structs make up the in/out buffers at the connection layer.
 */
#pragma pack(push, 1)
struct ConnectionMessage
{
	Int id;
	NetMessageFlags flags;
#if defined(GENONLINE)
	UnsignedByte data[MAX_MESSAGE_LEN];
#else
	UnsignedByte data[MAX_NETWORK_MESSAGE_LEN];
#endif
	time_t lastSendTime;
	Int retries;
	Int length;
};
#pragma pack(pop)

static const int CmdMsgLen = 6; //< Minimum size of a command packet (Int + Unsigned Short)
#if defined(GENONLINE)
static const time_t START_RUNAHEAD_TIMEOUT_MS = 15000;	//< A router that stays connected has this long after the load to send the start run ahead.
#endif

// PRIVATE DATA ///////////////////////////////////////////////////////////////



// PUBLIC DATA ////////////////////////////////////////////////////////////////

/// The Network singleton instance
#if defined(GENONLINE)
NetworkInterface* TheNetwork = NULL;
#else
NetworkInterface *TheNetwork = nullptr;
#endif

// PRIVATE PROTOTYPES /////////////////////////////////////////////////////////

/**
 * The Network class is used to instantiate a singleton which
 * implements the interface to all Network operations such as message stream processing and network communications.
 */
class Network : public NetworkInterface
{
public:
	//---------------------------------------------------------------------------------------
	// Setup / Teardown functions
	Network();
	virtual ~Network() override;
	virtual void init() override;																				///< Initialize or re-initialize the instance
	virtual void reset() override;																				///< Reinitialize the network
	virtual void update() override;																			///< Process command list
	virtual void liteupdate() override;																	///< Do a lightweight update to send packets and pass messages.
	Bool deinit();																			///< Shutdown connections, release memory

#if defined(GENONLINE)
	virtual void SeedLatencyData(int latency);
	virtual void requireMatchKeys() override { m_matchKeysRequired = TRUE; }
	virtual Bool matchKeysRequired() const override { return m_matchKeysRequired; }
	virtual void setStartRunAheadRequired(Bool required) override { m_startRunAheadRequired = required; }
	virtual void applyStartRunAhead(Int runAhead, Int maxRttMs, Int pairs) override;
#endif
#if defined(GENONLINE)

	void setLocalAddress(UnsignedInt ip, UnsignedInt port);
	UnsignedInt getRunAhead(void) { return m_runAhead; }
	UnsignedInt getFrameRate(void) { return m_frameRate; }
	UnsignedInt getPacketArrivalCushion(void);								///< Returns the smallest packet arrival cushion since this was last called.
	Bool isFrameDataReady(void);
#if defined(GENONLINE)
	virtual Bool isGameExitPending() const override { return m_localStatus == NETLOCALSTATUS_POSTGAME; }
	virtual UnsignedInt getMeasuredLogicRate() override;
#endif
	virtual Bool isStalling();
	void parseUserList(const GameInfo* game);
	void startGame(void);																			///< Sets the network game frame counter to -1
#else
	virtual void setLocalAddress(UnsignedInt ip, UnsignedInt port) override;
	virtual UnsignedInt getRunAhead() override { return m_runAhead; }
	virtual UnsignedInt getFrameRate() override { return m_frameRate; }
	virtual UnsignedInt getPacketArrivalCushion() override;								///< Returns the smallest packet arrival cushion since this was last called.
	virtual Bool isFrameDataReady() override;
	virtual Bool isStalling() override;
	virtual void parseUserList( const GameInfo *game ) override;
	virtual void startGame() override;																			///< Sets the network game frame counter to -1
#endif

#if defined(GENONLINE)
	void sendChat(UnicodeString text, Int playerMask);
#else
	virtual void sendChat(UnicodeString text, Int playerMask) override;
#endif
	virtual void sendDisconnectChat(UnicodeString text) override;

	virtual void sendFile(AsciiString path, SlotMaskType playerMask, UnsignedShort commandID) override;
	virtual UnsignedShort sendFileAnnounce(AsciiString path, SlotMaskType playerMask) override;
	virtual Int getFileTransferProgress(Int playerID, AsciiString path) override;
	virtual Bool areAllQueuesEmpty() override;

	virtual void quitGame() override;
	virtual void selfDestructPlayer(Int index) override;


	virtual void voteForPlayerDisconnect(Int slot) override;
	virtual Bool isPacketRouter() override;

	// Bandwidth metrics
	virtual Real getIncomingBytesPerSecond() override;
	virtual Real getIncomingPacketsPerSecond() override;
	virtual Real getOutgoingBytesPerSecond() override;
	virtual Real getOutgoingPacketsPerSecond() override;
	virtual Real getUnknownBytesPerSecond() override;
	virtual Real getUnknownPacketsPerSecond() override;

	// Multiplayer Load Progress Functions
	virtual void updateLoadProgress( Int percent ) override;
	virtual void loadProgressComplete() override;
	virtual void sendTimeOutGameStart() override;

#if defined(RTS_DEBUG)
	// Disconnect screen testing
	virtual void toggleNetworkOn() override;
#endif

	// Exposing some info contained in the Connection Manager
	virtual UnsignedInt getLocalPlayerID() override;
	virtual UnicodeString getPlayerName(Int playerNum) override;
	virtual Int getNumPlayers() override;

	virtual Int getAverageFPS() override { return m_conMgr->getAverageFPS(); }
	virtual Int getSlotAverageFPS(Int slot) override;
#if defined(GENONLINE)
	virtual const ConnectionStats* getConnectionStats(Int slot) const override;
#endif
#if defined(GENONLINE)
	virtual Bool getOverlayInfo(Int slot, NetworkOverlayInfo &info) override;
#endif

	virtual void attachTransport(Transport *transport) override;
#if defined(GENONLINE)
	virtual void initTransport(const char *transportName) override;
#else
	virtual void initTransport() override;
#endif

#if defined(GENONLINE)
#if defined(GENONLINE)
	void setSawCRCMismatch(UnicodeString& strMismatchDetails);
	static void onCRCMismatchBoxClosed();
#else
	void setSawCRCMismatch(void);
#endif
	Bool sawCRCMismatch( void ) { return m_sawCRCMismatch; }
	Bool isPlayerConnected( Int playerID );

	virtual void notifyOthersOfCurrentFrame() override;														///< Tells all the other players what frame we are on.
#else
	virtual void setSawCRCMismatch() override;
	virtual Bool sawCRCMismatch() override { return m_sawCRCMismatch; }
	virtual Bool isPlayerConnected( Int playerID ) override;

	virtual void notifyOthersOfCurrentFrame() override;														///< Tells all the other players what frame we are on.
#endif
	virtual void notifyOthersOfNewFrame(UnsignedInt frame) override;								///< Tells all the other players that we are on a new frame.

	virtual Int  getExecutionFrame() override;																			///< Returns the next valid frame for simultaneous command execution.

	// For disconnect blame assignment
	virtual UnsignedInt getPingFrame() override;
	virtual Int getPingsSent() override;
	virtual Int getPingsReceived() override;
#if defined(GENONLINE)

#endif
#if defined(GENONLINE)
	ConnectionManager* GetConnectionManager() override { return m_conMgr; }

	bool IsSlugging() override { return m_didSelfSlug; }
	
#endif

protected:
	void GetCommandsFromCommandList();														///< Remove commands from TheCommandList and put them on the Network command list.
	void SendCommandsToConnectionManager();												///< Send the new commands to the ConnectionManager
	Bool AllCommandsReady(UnsignedInt frame);											///< Do we have all the commands for the given frame?
	void RelayCommandsToCommandList(UnsignedInt frame);						///< Put the commands for the given frame onto TheCommandList.
	static Bool isMessageTypeWithinNetworkRange(GameMessage::Type type);
	void updateLogicFrame();																			///< Send our frame info to the other players when the logic frame has changed.
	Bool processCommand(GameMessage *msg);												///< Whatever needs to be done as a result of this command, do it now.
	void processFrameSynchronizedNetCommand(NetCommandRef *msg);	///< If there is a network command that needs to be executed at the same frame number on all clients, it happens here.
	void processRunAheadCommand(NetRunAheadCommandMsg *msg);			///< Do what needs to be done when we get a new run ahead command.
	void processDestroyPlayerCommand(NetDestroyPlayerCommandMsg *msg);	///< Do what needs to be done when we need to destroy a player.
	void endOfGameCheck();																				///< Checks to see if its ok to leave this game.  If it is, send the apropriate command to the game logic.
	Bool timeForNewFrame();

	ConnectionManager *m_conMgr;																	///< The connection manager object

	UnsignedInt m_lastFrame;																			///< The last game logic frame that was processed.

	NetLocalStatus m_localStatus;															///< My local status as a player in this game.

	Int m_runAhead;																						///< The current run ahead of the game.
	Int m_frameRate;
	Int m_lastExecutionFrame;																	///< The highest frame number that a command could have been executed on.
	Int m_lastFrameCompleted;
	Bool m_didSelfSlug;
#if defined(GENONLINE)
	DWORD m_rateSampleMs;
	UnsignedInt m_rateSampleFrame;
	UnsignedInt m_measuredLogicRate;
#endif
	__int64 m_perfCountFreq;														///< The frequency of the performance counter.

	__int64 m_nextFrameTime;														///< When did we execute the last frame?  For slugging the GameLogic...

	Bool m_frameDataReady;																		///< Is the frame data for the next frame ready to be executed by TheGameLogic?
	Bool m_isStalling;

	// CRC info
	Bool m_checkCRCsThisFrame;
	Bool m_sawCRCMismatch;
	std::vector<UnsignedInt> m_CRC[MAX_SLOTS];
	std::list<Int> m_playersToDisconnect;
	GameWindow *m_messageWindow;

#if defined(RTS_DEBUG)
	Bool m_networkOn;
#endif
#if defined(GENONLINE)

#endif
#if defined(GENONLINE)
	Bool m_matchKeysRequired;
	Bool m_matchStartFailed;
	Bool startPrerequisitesReady() const;
	Bool m_startRunAheadRequired;	///< The router sends the start run ahead, the load is not complete until it arrived.
	Bool m_startRunAheadApplied;
	Bool m_loggedRejectedRunAhead;	///< A run ahead outside the floor and cap was ignored and logged.
	Bool m_loadCompletePending;	///< The load finished before all start prerequisites arrived.
	time_t m_loadCompletePendingSince;
	void failMatchStart();		///< Leaves rather than starting without authentication or the router decision.

	void updatePace();				///< Sets the speed of the next frame from how far ahead the remote commands are.
	Real m_paceSpeed;				///< Share of the full frame rate the next frame runs at, 1 = full.
#endif
};

UnsignedInt Network::getPingFrame()
{
	return (m_conMgr)?m_conMgr->getPingFrame():0;
}

Int Network::getPingsSent()
{
	return (m_conMgr)?m_conMgr->getPingsSent():0;
}

Int Network::getPingsReceived()
{
	return (m_conMgr)?m_conMgr->getPingsReceived():0;
}

Bool Network::isPlayerConnected( Int playerID ) {
	if (playerID == getLocalPlayerID()) {
		return m_localStatus == NETLOCALSTATUS_INGAME || m_localStatus == NETLOCALSTATUS_LEAVING;
	}
	return m_conMgr->isPlayerConnected(playerID);
}


// PRIVATE FUNCTIONS //////////////////////////////////////////////////////////

///////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS ///////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////

/**
 * This creates a network object and returns it.
 */
NetworkInterface *NetworkInterface::createNetwork()
{
	return NEW Network;
}

////////////////////////////////////////////////////////////////////////////////

/**
 * The constructor.
 */
Network::Network()
{
	m_checkCRCsThisFrame = FALSE;
	m_didSelfSlug = FALSE;
	m_frameDataReady = FALSE;
	m_isStalling = FALSE;
	m_sawCRCMismatch = FALSE;
#if defined(GENONLINE)
	m_conMgr = NULL;
	m_messageWindow = NULL;
#else
	m_conMgr = nullptr;
	m_messageWindow = nullptr;
#endif

#if defined(RTS_DEBUG)
	m_networkOn = TRUE;
#endif
}

/**
 * The destructor.
 */
Network::~Network()
{
	deinit();
#if defined(GENONLINE)
	WifiLowLatency::End();
#endif
}

/**
 * This basically releases all the memory.
 */
Bool Network::deinit()
{
#if defined(GENONLINE)
	if (m_matchKeysRequired) {
		NetworkMesh* mesh = GenOnlineServicesManager::GetNetworkMesh();
		if (mesh != nullptr) {
			mesh->EndMatchKeys();
		}
		m_matchKeysRequired = FALSE;
	}
#endif
	if (m_conMgr)
	{
		m_conMgr->destroyGameMessages();
		delete m_conMgr;
#if defined(GENONLINE)
		m_conMgr = NULL;
#else
		m_conMgr = nullptr;
#endif
	}
	if (m_messageWindow) {
		TheWindowManager->winDestroy(m_messageWindow);
#if defined(GENONLINE)
		m_messageWindow = NULL;
#else
		m_messageWindow = nullptr;
#endif
	}

	return true;
}

/**
 * Takes the network back to the initial state.
 */
void Network::reset() {
	init();
}

/**
 * Initializes all the network subsystems.
 */
void Network::init()
{
	if (!deinit())
	{
		DEBUG_LOG(("Could not deinit network prior to init!"));
		return;
	}

	m_conMgr = NEW ConnectionManager;
	m_conMgr->init();

	m_lastFrame = 0;
	m_runAhead = std::clamp(30, MIN_RUNAHEAD, MAX_FRAMES_AHEAD/2); ///< @todo: don't hard-code the run-ahead.
#if defined(GENONLINE)
	m_frameRate = LOGICFRAMES_PER_SECOND; // the logic rate update() sets once the match runs
#else
	m_frameRate = 30;
#endif
	m_lastExecutionFrame = m_runAhead - 1; // subtract 1 since we're starting on frame 0
	m_lastFrameCompleted = m_runAhead - 1; // subtract 1 since we're starting on frame 0
	m_frameDataReady = FALSE;
	m_isStalling = FALSE;
	m_didSelfSlug = FALSE;

	m_localStatus = NETLOCALSTATUS_PREGAME;

#if defined(GENONLINE)
	m_matchKeysRequired = FALSE;
	m_matchStartFailed = FALSE;
	m_rateSampleMs = 0;
	m_rateSampleFrame = 0;
	m_measuredLogicRate = 0;
	m_startRunAheadRequired = FALSE;
	m_startRunAheadApplied = FALSE;
	m_loggedRejectedRunAhead = FALSE;
	m_loadCompletePending = FALSE;
	m_loadCompletePendingSince = 0;
	m_paceSpeed = 1.0f;
#endif
#if defined(GENONLINE)

	QueryPerformanceFrequency((LARGE_INTEGER*)&m_perfCountFreq);
#else
	QueryPerformanceFrequency((LARGE_INTEGER *)&m_perfCountFreq);
#endif
	m_nextFrameTime = 0;
	m_sawCRCMismatch = FALSE;
	m_checkCRCsThisFrame = FALSE;

	DEBUG_LOG(("Network timing values:"));
	DEBUG_LOG(("NetworkFPSHistoryLength: %d", TheGlobalData->m_networkFPSHistoryLength));
	DEBUG_LOG(("NetworkLatencyHistoryLength: %d", TheGlobalData->m_networkLatencyHistoryLength));
	DEBUG_LOG(("NetworkRunAheadMetricsTime: %d", TheGlobalData->m_networkRunAheadMetricsTime));
	DEBUG_LOG(("NetworkCushionHistoryLength: %d", TheGlobalData->m_networkCushionHistoryLength));
	DEBUG_LOG(("NetworkRunAheadSlack: %d", TheGlobalData->m_networkRunAheadSlack));
	DEBUG_LOG(("NetworkKeepAliveDelay: %d", TheGlobalData->m_networkKeepAliveDelay));
	DEBUG_LOG(("NetworkDisconnectTime: %d", TheGlobalData->m_networkDisconnectTime));
	DEBUG_LOG(("NetworkPlayerTimeoutTime: %d", TheGlobalData->m_networkPlayerTimeoutTime));
	DEBUG_LOG(("NetworkDisconnectScreenNotifyTime: %d", TheGlobalData->m_networkDisconnectScreenNotifyTime));
	DEBUG_LOG(("Other network stuff:"));
	DEBUG_LOG(("FRAME_DATA_LENGTH = %d", FRAME_DATA_LENGTH));
	DEBUG_LOG(("FRAMES_TO_KEEP = %d", FRAMES_TO_KEEP));


#if defined(RTS_DEBUG)
	m_networkOn = TRUE;
#endif
}

#if defined(GENONLINE)
#if defined(GENONLINE)
void Network::SeedLatencyData(int highestLatency)
{
	NetworkLog(ELogVerbosity::LOG_RELEASE, "[PRESEED] Seeding with the lobby round trip %d ms (p75 of the probes)", highestLatency);

	m_conMgr->SeedLatencyData(highestLatency);
}

void Network::applyStartRunAhead(Int runAhead, Int maxRttMs, Int pairs)
{
	if (m_conMgr == nullptr || m_startRunAheadApplied || m_localStatus == NETLOCALSTATUS_POSTGAME)
	{
		return;
	}

	runAhead = clampLowFirst<Int>(runAhead, m_conMgr->getRunAheadFloor(), m_conMgr->getRunAheadCap());
	const Int previousRunAhead = m_runAhead;

	// no frame of the match has run and no peer sent commands for one, every peer waits for the local load complete first
	m_conMgr->applyStartRunAhead(previousRunAhead, runAhead);
	m_runAhead = runAhead;
	m_lastExecutionFrame = m_runAhead - 1;
	m_lastFrameCompleted = m_runAhead - 1;
	if (maxRttMs > 0)
	{
		m_conMgr->SeedLatencyData(maxRttMs);
	}
	m_startRunAheadApplied = TRUE;

	NetworkLog(ELogVerbosity::LOG_RELEASE, "[RUNAHEAD] start R=%d (pairs=%d, max rtt=%dms)", m_runAhead, pairs, maxRttMs);

	if (m_loadCompletePending)
	{
		loadProgressComplete();
	}
}
#endif

#if defined(GENONLINE)
// GenOnline @bugfix arcticdolphin 06/12/2026 The OK button destroys the mismatch box, so the network forgets it and does not destroy it again when the match ends.
void Network::onCRCMismatchBoxClosed()
{
	Network* network = static_cast<Network*>(TheNetwork);
	if (network != nullptr)
		network->m_messageWindow = nullptr;
}

void Network::setSawCRCMismatch(UnicodeString& strMismatchDetails)
#else
void Network::setSawCRCMismatch( void )
#endif
{
	m_sawCRCMismatch = TRUE;

	TheScriptActions->closeWindows( TRUE );
#if defined(GENONLINE)
	// GenOnline @feature arcticdolphin 14/12/2026 The service hears the frame of the mismatch, the result only says that one happened.
	GenOnlineNoteDesync();
	m_messageWindow = MessageBoxOk(UnicodeString(L"Mismatch Occurred"), strMismatchDetails, onCRCMismatchBoxClosed);
#else
	m_messageWindow = TheWindowManager->winCreateFromScript("Menus/CRCMismatch.wnd");
#endif

#if defined(GENONLINE)
	TheScriptEngine->startEndGameTimer(true);
#else
	TheScriptEngine->startEndGameTimer();
#endif
	
	TheRecorder->logCRCMismatch();

	// dump GameLogic random seed
	DEBUG_LOG(("Latest frame for mismatch = %d GameLogic frame = %d",
		TheGameLogic->getFrame()-m_runAhead-1, TheGameLogic->getFrame()));
	DEBUG_LOG(("GetGameLogicRandomSeedCRC() = %d", GetGameLogicRandomSeedCRC()));

	// dump CRCs
	{
		DEBUG_LOG(("--- GameState Dump ---"));
#ifdef DEBUG_CRC
		outputCRCDumpLines();
#endif
		DEBUG_LOG(("------ End Dump ------"));
	}
	{
		DEBUG_LOG(("--- DebugInfo Dump ---"));
#ifdef DEBUG_CRC
		outputCRCDebugLines();
#endif
#else
void Network::setSawCRCMismatch()
{
	m_sawCRCMismatch = TRUE;

	TheScriptActions->closeWindows( TRUE );
	m_messageWindow = TheWindowManager->winCreateFromScript("Menus/CRCMismatch.wnd");
	TheScriptEngine->startEndGameTimer();

	TheRecorder->logCRCMismatch();

	// dump GameLogic random seed
	DEBUG_LOG(("Latest frame for mismatch = %d GameLogic frame = %d",
		TheGameLogic->getFrame()-m_runAhead-1, TheGameLogic->getFrame()));
	DEBUG_LOG(("GetGameLogicRandomSeedCRC() = %d", GetGameLogicRandomSeedCRC()));

	// dump CRCs
	{
		DEBUG_LOG(("--- GameState Dump ---"));
#ifdef DEBUG_CRC
		outputCRCDumpLines();
#endif
		DEBUG_LOG(("------ End Dump ------"));
	}
	{
		DEBUG_LOG(("--- DebugInfo Dump ---"));
#ifdef DEBUG_CRC
		outputCRCDebugLines();
#endif
#endif
		DEBUG_LOG(("------ End Dump ------"));
	}
}

/**
 * Take a user list and build the connection queues and player lists and stuff like that.
 */
void Network::parseUserList( const GameInfo *game )
{
	if (!game)
	{
#if defined(GENONLINE)
		DEBUG_LOG(("FAILED parseUserList with a NULL game"));
#else
		DEBUG_LOG(("FAILED parseUserList with a null game"));
#endif
		return;
	}

	m_conMgr->parseUserList(game);

	// Now that we have the players in this game, we need to reset the FrameData stuff.
	m_conMgr->destroyGameMessages();
	m_conMgr->zeroFrames(1, m_runAhead-1); ///< we zero out m_runAhead frames +1 because the game actually starts at frame 1.
}

/**
 * Guess what, we're starting a game!
 */
void Network::startGame() {
}

/**
 * Tell the network which ip address the user has chosen to use.  Well ok, they probably didn't choose
 * it explicitly, but regardless, this is the one we're going to use.
 */
void Network::setLocalAddress(UnsignedInt ip, UnsignedInt port) {
#if defined(GENONLINE)
	DEBUG_ASSERTCRASH(m_conMgr != NULL, ("Connection manager does not exist."));
	if (m_conMgr != NULL) {
#else
	DEBUG_ASSERTCRASH(m_conMgr != nullptr, ("Connection manager does not exist."));
	if (m_conMgr != nullptr) {
#endif
		m_conMgr->setLocalAddress(ip, port);
	}
}

/**
 * Tell the network to initialize the transport object
 */
#if defined(GENONLINE)
void Network::initTransport(const char *transportName) {
	DEBUG_ASSERTCRASH(m_conMgr != NULL, ("Connection manager does not exist."));
	if (m_conMgr != NULL) {
		m_conMgr->initTransport(transportName);
#else
void Network::initTransport() {
	DEBUG_ASSERTCRASH(m_conMgr != nullptr, ("Connection manager does not exist."));
	if (m_conMgr != nullptr) {
		m_conMgr->initTransport();
#endif
	}
}

#if defined(GENONLINE)
void Network::attachTransport(Transport* transport) {
	DEBUG_ASSERTCRASH(m_conMgr != NULL, ("Connection manager does not exist."));
	if (m_conMgr != NULL) {
#else
void Network::attachTransport(Transport *transport) {
	DEBUG_ASSERTCRASH(m_conMgr != nullptr, ("Connection manager does not exist."));
	if (m_conMgr != nullptr) {
#endif
		m_conMgr->attachTransport(transport);
	}
}

Bool Network::isMessageTypeWithinNetworkRange(GameMessage::Type type) {
	return type > GameMessage::MSG_BEGIN_NETWORK_MESSAGES && type < GameMessage::MSG_END_NETWORK_MESSAGES;
}

/**
 * Take commands from TheCommandList and give them to the connection manager for transport.
 */
// TheSuperHackers @refactor The logic frame update no longer depends on a MSG_FRAME_TICK in TheCommandList.
// It now runs once before any message is sent, and on logic frame 1 it puts the local player in game.
void Network::GetCommandsFromCommandList() {
	updateLogicFrame();

	GameMessage *msg = TheCommandList->getFirstMessage();
	GameMessage *next = nullptr;
	while (msg != nullptr) {
		next = msg->next();
		if (isMessageTypeWithinNetworkRange(msg->getType())) {
			// Is this something we should be sending to the other players?
			if (m_localStatus == NETLOCALSTATUS_INGAME) {
				m_conMgr->sendLocalGameMessage(msg, getExecutionFrame());
			}
			TheCommandList->removeMessage(msg); // This does not destroy msg's prev and next pointers, so they should still be valid.
			deleteInstance(msg);
		} else {
			if (processCommand(msg)) {
				TheCommandList->removeMessage(msg);
				deleteInstance(msg);
			}
		}
		msg = next;
	}
}

Int Network::getExecutionFrame() {
	Int logicFrame = TheGameLogic->getFrame() + m_runAhead;
	if (logicFrame > m_lastExecutionFrame) {
		m_lastExecutionFrame = logicFrame;
		return (logicFrame);
	}
	return m_lastExecutionFrame;
}

#if defined(GENONLINE)
/**
 * Check to see if the logic frame number has changed to see if we need to
 * send our info for the last frame to the other players.
 */
void Network::updateLogicFrame()
{
	if ((m_lastFrame != TheGameLogic->getFrame()) || (m_localStatus == NETLOCALSTATUS_PREGAME)) {
		// If this is the start of a new game logic frame, then tell the connection manager that the last
		// frame is over and that it should now produce a frame info packet for the other players.

		if (m_localStatus == NETLOCALSTATUS_PREGAME) {
			// a sort-of-hack that prevents extraneous frames from being executed before the game actually starts.
			// Ideally this shouldn't be necessary, but I don't think its hurting anything by being here.
#if defined(GENONLINE_RUN_FAST)
			if (TheGameLogic->getFrame() == 1) {
#else
			if (TheGameLogic->getFrame() == 1) {
#endif
#if defined(GENONLINE)
				// Pregame updates drive loading and only entering gameplay requires completed setup.
				// A load that was forced on because the router went silent has no start run ahead, every player that got here starts at the retail one.
				if (m_startRunAheadRequired && !m_startRunAheadApplied) {
					NetworkLog(ELogVerbosity::LOG_RELEASE, "[RUNAHEAD] the load was forced on without the router's decision, start R=%d as in retail", (Int)m_runAhead);
					applyStartRunAhead(m_runAhead, 0, 0);
				}
				if (!startPrerequisitesReady()) {
					failMatchStart();
					return;
				}
#endif
#else
/**
 * Check to see if the logic frame number has changed to see if we need to
 * send our info for the last frame to the other players.
 */
void Network::updateLogicFrame()
{
	if ((m_lastFrame != TheGameLogic->getFrame()) || (m_localStatus == NETLOCALSTATUS_PREGAME)) {
		// If this is the start of a new game logic frame, then tell the connection manager that the last
		// frame is over and that it should now produce a frame info packet for the other players.

		if (m_localStatus == NETLOCALSTATUS_PREGAME) {
			// a sort-of-hack that prevents extraneous frames from being executed before the game actually starts.
			// Ideally this shouldn't be necessary, but I don't think its hurting anything by being here.
			if (TheGameLogic->getFrame() == 1) {
#endif
				m_localStatus = NETLOCALSTATUS_INGAME;
				NetCommandList *netcmdlist = m_conMgr->getFrameCommandList(0); // clear out frame 0 since we skipped it
				deleteInstance(netcmdlist);
			} else {
				return;
			}
		}

		// Only send frame info packets for frames where we are actually going to be in the game.
		// The reason is so we don't have to wait for frame info packets to be sent that aren't going to
		// matter anyways when we actually try to leave the game ourselves.
		if (m_localStatus == NETLOCALSTATUS_INGAME) {
			Int executionFrame = getExecutionFrame();

			// Send command counts for all the frames we can.
			for (Int i = m_lastFrameCompleted + 1; i < executionFrame; ++i) {
				m_conMgr->processFrameTick(i);
				//DEBUG_LOG(("Network::processCommand - calling processFrameTick for frame %d", i));
				m_lastFrameCompleted = i;
			}
		}

		//DEBUG_LOG(("Next Execution Frame - %d, last frame completed - %d", getExecutionFrame(), m_lastFrameCompleted));
		m_lastFrame = TheGameLogic->getFrame();
	}
}

/**
 * This is where any processing that needs to be done for specific game messages.
 * Return true if the message should be "eaten" by the network.
 */
Bool Network::processCommand(GameMessage *msg)
{
#if defined(GENONLINE)
	if (msg->getType() == GameMessage::MSG_CLEAR_GAME_DATA &&
		(m_localStatus == NETLOCALSTATUS_LEAVING || m_localStatus == NETLOCALSTATUS_LEFT)) {
		return TRUE; // the exit is already under way
	}
#endif
#if defined(GENONLINE)

#endif
	// Are we leaving the game?
	// This has to happen after the check to see if this is the start of a new logic frame.
	// The reason is that we have to send all the frame info packets necessary to get to the
	// frame where everyone else is going to see that we left.
	if ((msg->getType() == GameMessage::MSG_CLEAR_GAME_DATA) && (m_localStatus == NETLOCALSTATUS_INGAME)) {
		Int executionFrame = getExecutionFrame();
		DEBUG_LOG(("Network::processCommand - local player leaving, executionFrame = %d, player leaving on frame %d", executionFrame, executionFrame+1));

		m_conMgr->handleLocalPlayerLeaving(executionFrame+1);
		m_conMgr->processFrameTick(executionFrame); // This is the last command we will execute, so send the command count.
																								// Also, we are guaranteed not to send any more commands for this frame
																								// since the local status will change to "Leaving" so we don't have to
																								// worry about messing up the other players.
		m_conMgr->processFrameTick(executionFrame+1); // since we send it for executionFrame+1, we need to process both ticks
		m_lastFrameCompleted = executionFrame;
		DEBUG_LOG(("Network::processCommand - player leaving on frame %d", executionFrame));
		m_localStatus = NETLOCALSTATUS_LEAVING;
		return TRUE;
	}
	return FALSE;
}

/**
 * returns true if all the commands are ready for the given frame.
 */
Bool Network::AllCommandsReady(UnsignedInt frame) {
#if defined(GENONLINE)
	if (m_conMgr == NULL) {
#else
	if (m_conMgr == nullptr) {
#endif
		return TRUE;
	}

	if (m_localStatus == NETLOCALSTATUS_PREGAME) {
		return TRUE;
	}

	if (m_localStatus == NETLOCALSTATUS_POSTGAME) {
		return TRUE;
	}

	return m_conMgr->allCommandsReady(frame);// && m_conMgr->allCRCsReady(frame);
}

/**
 * Take commands from the connection manager and put them on TheCommandList.
 * The commands need to be put on in the same order across all clients.
 */
void Network::RelayCommandsToCommandList(UnsignedInt frame) {
#if defined(GENONLINE)
	if ((m_conMgr == NULL) || (m_localStatus == NETLOCALSTATUS_PREGAME)) {
#else
	if ((m_conMgr == nullptr) || (m_localStatus == NETLOCALSTATUS_PREGAME)) {
#endif
		return;
	}
	m_checkCRCsThisFrame = FALSE;
	NetCommandList *netcmdlist = m_conMgr->getFrameCommandList(frame);
	NetCommandRef *msg = netcmdlist->getFirstMessage();
	while (msg != nullptr) {
		NetCommandType cmdType = msg->getCommand()->getNetCommandType();
		if (cmdType == NETCOMMANDTYPE_GAMECOMMAND) {
			NetGameCommandMsg* gmsg = static_cast<NetGameCommandMsg*>(msg->getCommand());
#if RETAIL_COMPATIBLE_CRC
			TheCommandList->appendMessage(gmsg->constructGameMessage());
#else
			// TheSuperHackers @fix stephanmeesters 14/05/2026 Verify accepted type of incoming game messages
			if (isMessageTypeWithinNetworkRange(gmsg->getGameMessageType())) {
				//DEBUG_LOG(("Network::RelayCommandsToCommandList - appending command %d of type %s to command list on frame %d", msg->getCommand()->getID(), gmsg->getCommandAsString(), TheGameLogic->getFrame()));
				TheCommandList->appendMessage(gmsg->constructGameMessage());
			} else {
				DEBUG_LOG(("Network::RelayCommandsToCommandList - rejecting game message from player %d of type %s, which is not a network type.",
					gmsg->getPlayerID(), GameMessage::getCommandTypeAsString(gmsg->getGameMessageType())));
			}
#endif
		} else {
			processFrameSynchronizedNetCommand(msg);
		}
		msg = msg->getNext();
	}

	for (std::list<Int>::iterator selfDestructIt = m_playersToDisconnect.begin(); selfDestructIt != m_playersToDisconnect.end(); ++selfDestructIt)
	{
		//Int playerToDisconnect = *selfDestructIt;
		//GameMessage *msg = newInstance(GameMessage)( GameMessage::MSG_SELF_DESTRUCT );
		//msg->friend_setPlayerIndex(playerToDisconnect);
		//msg->appendBooleanArgument(TRUE);
		//TheCommandList->appendMessage(msg);
	}
	m_playersToDisconnect.clear();

	deleteInstance(netcmdlist);
}

/**
 * This is where network commands that need to be executed on the same frame should be executed.
 */
void Network::processFrameSynchronizedNetCommand(NetCommandRef *msg) {
	NetCommandMsg *cmdMsg = msg->getCommand();
	if (cmdMsg->getNetCommandType() == NETCOMMANDTYPE_PLAYERLEAVE) {
		PlayerLeaveCode retval = m_conMgr->processPlayerLeave((NetPlayerLeaveCommandMsg *)cmdMsg);
		if (retval == PLAYERLEAVECODE_LOCAL) {
			DEBUG_LOG(("Network::processFrameSynchronizedNetCommand - Local player left the game on frame %d.", TheGameLogic->getFrame()));
			m_localStatus = NETLOCALSTATUS_LEFT;
		} else if (retval == PLAYERLEAVECODE_PACKETROUTER) {
			DEBUG_LOG(("Network::processFrameSynchronizedNetCommand - Packet router left the game on frame %d", TheGameLogic->getFrame()));
		} else {
			DEBUG_LOG(("Network::processFrameSynchronizedNetCommand - Client left the game on frame %d", TheGameLogic->getFrame()));
		}
	}
	else if (cmdMsg->getNetCommandType() == NETCOMMANDTYPE_RUNAHEAD) {
		NetRunAheadCommandMsg *netmsg = (NetRunAheadCommandMsg *)cmdMsg;
		processRunAheadCommand(netmsg);
		DEBUG_LOG_LEVEL(DEBUG_LEVEL_NET, ("command to set run ahead to %d and frame rate to %d on frame %d actually executed on frame %d", netmsg->getRunAhead(), netmsg->getFrameRate(), netmsg->getExecutionFrame(), TheGameLogic->getFrame()));
	}
	else if (cmdMsg->getNetCommandType() == NETCOMMANDTYPE_DESTROYPLAYER) {
		NetDestroyPlayerCommandMsg *netmsg = (NetDestroyPlayerCommandMsg *)cmdMsg;
		processDestroyPlayerCommand(netmsg);
	}
}

#if defined(GENONLINE)
void Network::processRunAheadCommand(NetRunAheadCommandMsg* msg) {
#else
void Network::processRunAheadCommand(NetRunAheadCommandMsg *msg) {
#endif
	// GenOnline @bugfix arcticdolphin 24/11/2026 The frame rate comes from the packet and divides the frame timings.
	if (msg->getFrameRate() < MIN_LOGIC_FRAMES) {
		return;
	}

#if defined(GENONLINE)
	if (!m_conMgr->acceptsRunAhead(msg->getRunAhead())) {
		if (!m_loggedRejectedRunAhead) {
			m_loggedRejectedRunAhead = TRUE;
			NetworkLog(ELogVerbosity::LOG_RELEASE, "[SECURITY] ignored a run ahead of %d, outside %d..%d", (Int)msg->getRunAhead(), m_conMgr->getRunAheadFloor(), m_conMgr->getRunAheadCap());
		}
		return;
	}
	const Int previousRunAhead = m_runAhead;
#endif
	m_runAhead = msg->getRunAhead();
#if defined(GENONLINE)
	m_conMgr->noteRunAheadApplied(previousRunAhead, m_runAhead);
#endif
	m_frameRate = msg->getFrameRate();
	time_t frameGrouping = (1000 * m_runAhead) / m_frameRate; // number of miliseconds between packet sends
	frameGrouping = frameGrouping / 2; // since we only want the latency for one way to be a factor.
//	DEBUG_LOG(("Network::processRunAheadCommand - trying to set frame grouping to %d.  run ahead = %d, m_frameRate = %d", frameGrouping, m_runAhead, m_frameRate));
	if (frameGrouping < 1) {
		frameGrouping = 1; // Having a value less than 1 doesn't make sense.
	}
#if defined(GENONLINE)

#endif
#if defined(GENONLINE)
	if (frameGrouping > FRAME_GROUPING_CAP) {
		frameGrouping = FRAME_GROUPING_CAP; // Max of a half a second.
	}
#else
	if (frameGrouping > 500) {
		frameGrouping = 500; // Max of a half a second.
	}
#endif
#if defined(GENONLINE)

#endif
	m_conMgr->setFrameGrouping(frameGrouping);
}

void Network::processDestroyPlayerCommand(NetDestroyPlayerCommandMsg *msg)
{
	UnsignedInt slotIndex = msg->getPlayerIndex();
	DEBUG_ASSERTCRASH(slotIndex < MAX_SLOTS, ("Bad slot index"));
	if (slotIndex >= MAX_SLOTS)
		return;

	Player *pPlayer = ThePlayerList->getPlayerFromSlotIndex(slotIndex);
	if (pPlayer)
	{
		GameMessage *msg = newInstance(GameMessage)(GameMessage::MSG_SELF_DESTRUCT);
#if RETAIL_COMPATIBLE_CRC
		const Bool transferAssets = FALSE;
#else
		const Bool transferAssets = TRUE;
#endif
		msg->appendBooleanArgument(transferAssets);
		msg->friend_setPlayerIndex(pPlayer->getPlayerIndex());
		TheCommandList->appendMessage(msg);
	}

	DEBUG_LOG(("Saw DestroyPlayer from %d about %d for frame %d on frame %d", msg->getPlayerID(), msg->getPlayerIndex(),
		msg->getExecutionFrame(), TheGameLogic->getFrame()));
}

/**
 * Service queues, process message stream, etc
 */
void Network::update()
{
//
// 1. Take Commands off TheCommandList, hand them off to the ConnectionManager.
// 2. Call ConnectionManager->update;
// 3. Check to see if all the commands for the next frame are there.
// 4. If all commands are there, put that frame's commands on TheCommandList.
//
	m_frameDataReady = FALSE;
	m_isStalling = FALSE;

#if defined(RTS_DEBUG)
	if (m_networkOn == FALSE) {
		return;
	}
#endif

#if defined(GENONLINE)
	if (m_matchStartFailed) {
		// Discard gameplay input, but leave the queued exit command for normal teardown.
		GetCommandsFromCommandList();
		return;
	}
#endif
#if defined(GENONLINE)

#endif
	GetCommandsFromCommandList(); // Remove commands from TheCommandList and send them to the connection manager.
#if defined(GENONLINE)
	if (m_matchStartFailed) {
		return;
	}
#endif
#if defined(GENONLINE)
	if (m_conMgr != NULL) {
#else
	if (m_conMgr != nullptr) {
#endif
		if (m_localStatus == NETLOCALSTATUS_INGAME) {
#if defined(GENONLINE)
#if defined(GENONLINE_RUN_FAST)
			m_frameRate = 60;
#else
			m_frameRate = LOGICFRAMES_PER_SECOND;
#endif
#endif
			m_conMgr->updateRunAhead(m_runAhead, m_frameRate, m_didSelfSlug, getExecutionFrame());
			m_didSelfSlug = FALSE;
		}
		//m_conMgr->update(); // Do the priority thing, packetize thing. This also calls the Transport::update function.
									 // depacketizes the incoming packets and puts them on the Network command list.
	}

	liteupdate();
#if defined(GENONLINE)
	if (m_matchStartFailed) {
		return;
	}
#endif

	if (m_localStatus == NETLOCALSTATUS_LEFT) {
		// || (m_localStatus == NETLOCALSTATUS_LEAVING)) {
		endOfGameCheck();
#if defined(GENONLINE)
		return;
#endif
	}
#if defined(GENONLINE)
	if (m_localStatus == NETLOCALSTATUS_POSTGAME) {
		return;
	}
#endif

	if (AllCommandsReady(TheGameLogic->getFrame())) {
		// If all the commands are ready for the next frame...
		m_conMgr->handleAllCommandsReady();
//		DEBUG_LOG(("Network::update - frame %d is ready", TheGameLogic->getFrame()));
		if (timeForNewFrame()) {
			// This needs to come after any other pre-frame execution checks as this changes the timing variables.
			RelayCommandsToCommandList(TheGameLogic->getFrame());	// Put the commands for the next frame on TheCommandList.
			m_frameDataReady = TRUE; // Tell the GameEngine to run the commands for the new frame.
		}
	}
	else {
		__int64 curTime;
		QueryPerformanceCounter((LARGE_INTEGER *)&curTime);
		m_isStalling = curTime >= m_nextFrameTime;
	}
#if defined(GENONLINE)

#endif
#if defined(GENONLINE)
	if (m_conMgr != nullptr && m_localStatus == NETLOCALSTATUS_INGAME) {
		m_conMgr->noteStalling(m_isStalling, TheGameLogic->getFrame());
	}
#endif
}

void Network::liteupdate() {
#if defined(GENONLINE)
	if (m_matchStartFailed) {
		return;
	}
	if (m_loadCompletePending) {
		if (startPrerequisitesReady()) {
			loadProgressComplete();
		} else if ((timeGetTime() - m_loadCompletePendingSince) >= START_RUNAHEAD_TIMEOUT_MS) {
			failMatchStart();
			return;
		}
	}
#endif

#if defined(RTS_DEBUG)
	if (m_networkOn == FALSE) {
		return;
	}
#endif

#if defined(GENONLINE)
	if (m_conMgr != NULL) {
#else
	if (m_conMgr != nullptr) {
#endif
		if (m_localStatus == NETLOCALSTATUS_PREGAME) {
			m_conMgr->update(FALSE);
		} else {
			m_conMgr->update(TRUE);
		}
	}
}

void Network::endOfGameCheck() {
#if defined(GENONLINE)
	if (m_conMgr != NULL) {
#else
	if (m_conMgr != nullptr) {
#endif
		if (m_conMgr->canILeave()) {
			m_conMgr->disconnectLocalPlayer();
			TheGameLogic->exitGame();
			m_localStatus = NETLOCALSTATUS_POSTGAME;

			DEBUG_LOG(("Network::endOfGameCheck - about to show the shell"));
		}
#if defined(RTS_DEBUG)
		else {
			m_conMgr->debugPrintConnectionCommands();
		}
#endif
	}
}

Bool Network::timeForNewFrame() {
	__int64 curTime;
	QueryPerformanceCounter((LARGE_INTEGER *)&curTime);
	__int64 frameDelay = m_perfCountFreq / m_frameRate;

	/*
	 * If we're pushing up against the edge of our run ahead, we should slow the framerate down a bit
	 * to avoid being frozen by spikes in network lag.  This will happen if another user's computer is
	 * running too far behind us, so we need to slow down to let them catch up.
	 */
#if defined(GENONLINE)
	if (m_conMgr != NULL && curTime >= m_nextFrameTime) {
		updatePace();
		frameDelay = (__int64)((double)frameDelay / (double)m_paceSpeed);
	}
#else
	if (m_conMgr != nullptr) {
		Real cushion = m_conMgr->getMinimumCushion();
		Real runAheadPercentage = m_runAhead * (TheGlobalData->m_networkRunAheadSlack / (Real)100.0); // If we are at least 50% into our slack, we need to slow down.
		if (cushion < runAheadPercentage) {
			__int64 oldFrameDelay = frameDelay;
			frameDelay += oldFrameDelay / 10; // temporarily decrease the frame rate by 20%.
//			DEBUG_LOG(("Average cushion = %f, run ahead percentage = %f.  Adjusting frameDelay from %I64d to %I64d", cushion, runAheadPercentage, oldFrameDelay, frameDelay));
			m_didSelfSlug = TRUE;
//		} else {
//			DEBUG_LOG(("Average cushion = %f, run ahead percentage = %f", cushion, runAheadPercentage));
		}
	}
#endif

	// Check to see if we can run another frame.
	if (curTime >= m_nextFrameTime) {
#if defined(GENONLINE)
#if defined(GENONLINE)
		NetworkLog(ELogVerbosity::LOG_DEBUG, "Allowing a new frame, frameDelay = %I64d, curTime - m_nextFrameTime = %I64d", frameDelay, curTime - m_nextFrameTime);
#else
//		DEBUG_LOG(("Allowing a new frame, frameDelay = %I64d, curTime - m_nextFrameTime = %I64d", frameDelay, curTime - m_nextFrameTime));
#endif

		__int64 catchUpFrames = 1;
#if defined(GENONLINE)
		catchUpFrames = AdaptiveQuality::get().catchUpFrames();
#endif
		if (m_nextFrameTime + catchUpFrames * frameDelay < curTime) {
			// If we get too far behind on our framerate we need to reset the nextFrameTime thing.
#if defined(GENONLINE)
			// after a stall the lost time is not caught up
			m_nextFrameTime = curTime + frameDelay;
#else
		//if ((m_nextFrameTime + ((GENERALS_ONLINE_HIGH_FPS_FRAME_MULTIPLIER * 2) * frameDelay)) < curTime) {
			// If we get too far behind on our framerate we need to reset the nextFrameTime thing.
			m_nextFrameTime = curTime;
#endif
			NetworkLog(ELogVerbosity::LOG_DEBUG, "Initializing m_nextFrameTime to %I64d", m_nextFrameTime);
		} else {
#else
//		DEBUG_LOG(("Allowing a new frame, frameDelay = %I64d, curTime - m_nextFrameTime = %I64d", frameDelay, curTime - m_nextFrameTime));

//		if (m_nextFrameTime + frameDelay < curTime) {
		if ((m_nextFrameTime + (2 * frameDelay)) < curTime) {
			// If we get too far behind on our framerate we need to reset the nextFrameTime thing.
			m_nextFrameTime = curTime;
//			DEBUG_LOG(("Initializing m_nextFrameTime to %I64d", m_nextFrameTime));
		} else {
#endif
			// Set the soonest possible starting time for the next frame.
			m_nextFrameTime += frameDelay;
#if defined(GENONLINE)
			NetworkLog(ELogVerbosity::LOG_DEBUG, "m_nextFrameTime = %I64d", m_nextFrameTime);
#else
//			DEBUG_LOG(("m_nextFrameTime = %I64d", m_nextFrameTime));
#endif
		}

		return TRUE;
	}
#if defined(GENONLINE)
	NetworkLog(ELogVerbosity::LOG_DEBUG, "Slowing down frame rate. frame rate = %d, frame delay = %I64d, curTime - m_nextFrameTime = %I64d", m_frameRate, frameDelay, curTime - m_nextFrameTime);
#else
//	DEBUG_LOG(("Slowing down frame rate. frame rate = %d, frame delay = %I64d, curTime - m_nextFrameTime = %I64d", m_frameRate, frameDelay, curTime - m_nextFrameTime));
#endif
	return FALSE;
}
#if defined(GENONLINE)

#endif
#if defined(GENONLINE)
/** Slows the next frame while the commands of a remote player run short, with a 90% floor, ramping down over 4 frames and up over 10. */
void Network::updatePace() {
	static const Real PACE_FLOOR_SPEED = 0.9f;
	enum { PACE_SLOW_FRAMES = 4, PACE_RECOVER_FRAMES = 10 };

	const Int margin = m_conMgr->getNetworkSettings().input_delay.margin_frames;
	const Int lowFrames = margin + 1;

	Bool overdue = FALSE;
	const Int ahead = m_conMgr->getRemoteLookAhead(TheGameLogic->getFrame(), lowFrames, overdue);
	Int shortFrames = 0;
	if (ahead >= 0) {
		if (overdue) {
			shortFrames = lowFrames - ahead;
		} else if (ahead == 0) {
			shortFrames = 1;
		}
	}
	shortFrames = clampLowFirst<Int>(shortFrames, 0, lowFrames);

	const Real share = (1.0f - PACE_FLOOR_SPEED) / (Real)lowFrames;
	const Real target = 1.0f - share * (Real)shortFrames;
	if (target < m_paceSpeed) {
		m_paceSpeed = std::max(target, m_paceSpeed - (1.0f - PACE_FLOOR_SPEED) / (Real)PACE_SLOW_FRAMES);
	} else {
		m_paceSpeed = std::min(target, m_paceSpeed + (1.0f - PACE_FLOOR_SPEED) / (Real)PACE_RECOVER_FRAMES);
	}
}
#endif

/**
 * Returns true if the game commands for the next frame have been put on the command list.
 */
Bool Network::isFrameDataReady() {
#if defined(GENONLINE)
	return m_frameDataReady;
#else
	return (m_frameDataReady || (m_localStatus == NETLOCALSTATUS_LEFT));
#endif
}

Bool Network::isStalling()
{
	return m_isStalling;
}

/**
 * returns the number of incoming bytes per second averaged over the last 30 sec.
 */
Real Network::getIncomingBytesPerSecond()
{
	if (m_conMgr)
		return m_conMgr->getIncomingBytesPerSecond();
	else
	  return 0.0;
}

/**
 * returns the number of incoming packets per second averaged over the last 30 sec.
 */
Real Network::getIncomingPacketsPerSecond()
{
	if (m_conMgr)
		return m_conMgr->getIncomingPacketsPerSecond();
	else
	  return 0.0;
}

/**
 * returns the number of outgoing bytes per second averaged over the last 30 sec.
 */
Real Network::getOutgoingBytesPerSecond()
{
	if (m_conMgr)
		return m_conMgr->getOutgoingBytesPerSecond();
	else
	  return 0.0;
}

/**
 * returns the number of outgoing packets per second averaged over the last 30 sec.
 */
Real Network::getOutgoingPacketsPerSecond()
{
	if (m_conMgr)
		return m_conMgr->getOutgoingPacketsPerSecond();
	else
	  return 0.0;
}

/**
 * returns the number of bytes received per second that are not from a generals client averaged over 30 sec.
 */
Real Network::getUnknownBytesPerSecond()
{
	if (m_conMgr)
		return m_conMgr->getUnknownBytesPerSecond();
	else
	  return 0.0;
}

/**
 * returns the number of packets received per second that are not from a generals client averaged over 30 sec.
 */
Real Network::getUnknownPacketsPerSecond()
{
	if (m_conMgr)
		return m_conMgr->getUnknownPacketsPerSecond();
	else
	  return 0.0;
}

/**
 * returns the smallest packet arrival cushion since this was last called.
 */
UnsignedInt Network::getPacketArrivalCushion()
{
	if (m_conMgr)
		return m_conMgr->getPacketArrivalCushion();
	else
		return 0;
}

/**
 * Sends a line of chat to the other players
 */
void Network::sendChat(UnicodeString text, Int playerMask) {
	Int executionFrame = getExecutionFrame();
	m_conMgr->sendChat(text, playerMask, executionFrame);
}

/**
 * Sends a line of chat to the other players using the disconnect manager.
 */
void Network::sendDisconnectChat(UnicodeString text) {
	m_conMgr->sendDisconnectChat(text);
}

// send a file.  woohoo.
void Network::sendFile(AsciiString path, SlotMaskType playerMask, UnsignedShort commandID)
{
	m_conMgr->sendFile(path, playerMask, commandID);
}

// send a file.  woohoo.
UnsignedShort Network::sendFileAnnounce(AsciiString path, SlotMaskType playerMask)
{
	return m_conMgr->sendFileAnnounce(path, playerMask);
}

Int Network::getFileTransferProgress(Int playerID, AsciiString path)
{
	return m_conMgr->getFileTransferProgress(playerID, path);
}

Bool Network::areAllQueuesEmpty()
{
	return m_conMgr->canILeave();
}

/**
 * Quit the game now.  This should only be called from the disconnect screen.
 */
void Network::quitGame() {
#if defined(GENONLINE)
	if (m_conMgr != NULL) {
#else
	if (m_conMgr != nullptr) {
#endif
		m_conMgr->quitGame();
	}

#if !RTS_GENERALS || !RETAIL_COMPATIBLE_CRC
	// Blow up / Transfer your units when you quit.  Like a normal quit menu quit.
	GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_SELF_DESTRUCT);
	msg->appendBooleanArgument(TRUE);
#endif

	TheGameLogic->exitGame();
	m_localStatus = NETLOCALSTATUS_POSTGAME;
	DEBUG_LOG(("Network::quitGame - quitting game..."));
}

void Network::selfDestructPlayer(Int index)
{
	m_playersToDisconnect.push_back(index);
}


Bool Network::isPacketRouter()
{
	return m_conMgr && m_conMgr->isPacketRouter();
}

/**
 * Register a vote towards a player being disconnected.
 */
void Network::voteForPlayerDisconnect(Int slot) {
#if defined(GENONLINE)
	if (m_conMgr != NULL) {
#else
	if (m_conMgr != nullptr) {
#endif
		m_conMgr->voteForPlayerDisconnect(slot);
	}
}

#if defined(GENONLINE)
void Network::updateLoadProgress(Int percent)
#else
void Network::updateLoadProgress( Int percent )
#endif
{
#if defined(GENONLINE)
	if (m_conMgr != NULL) {
		m_conMgr->updateLoadProgress(percent);
#else
	if (m_conMgr != nullptr) {
		m_conMgr->updateLoadProgress( percent );
#endif
	}
}
#if defined(GENONLINE)

#endif
#if defined(GENONLINE)
Bool Network::startPrerequisitesReady() const
{
	if (m_matchStartFailed || (m_startRunAheadRequired && !m_startRunAheadApplied)) {
		return FALSE;
	}
	if (m_matchKeysRequired) {
		NetworkMesh* mesh = GenOnlineServicesManager::GetNetworkMesh();
		return mesh != nullptr && mesh->GetMatchKeys().IsReady();
	}
	return TRUE;
}

void Network::failMatchStart()
{
	if (m_matchStartFailed) {
		return;
	}
	NetworkMesh* mesh = GenOnlineServicesManager::GetNetworkMesh();
	NetworkLog(ELogVerbosity::LOG_RELEASE, "[START] Missing start run ahead of a connected router, leaving (router=%d, keys=%zu/%zu)",
		!m_startRunAheadRequired || m_startRunAheadApplied,
		mesh != nullptr ? mesh->GetMatchKeys().GetPeerKeyCount() : 0,
		mesh != nullptr ? mesh->GetMatchKeys().GetExpectedPeers() : 0);
	m_matchStartFailed = TRUE;
	quitGame();
	if (m_conMgr != nullptr) {
		TheGameLogic->processProgressComplete((Int)m_conMgr->getLocalPlayerID());
	}
}
#endif

void Network::loadProgressComplete()
{
#if defined(GENONLINE)
	if (m_matchStartFailed) {
		return;
	}
	// load complete waits for the peer keys and the start run ahead of the router
	if (!startPrerequisitesReady()) {
		if (!m_loadCompletePending) {
			NetworkLog(ELogVerbosity::LOG_RELEASE, "[START] Load complete, waiting for authenticated peers and router decision");
			m_loadCompletePendingSince = timeGetTime();
		}
		m_loadCompletePending = TRUE;
		return;
	}
	m_loadCompletePending = FALSE;
#endif
	if (m_conMgr != nullptr) {
		m_conMgr->loadProgressComplete();
	}
}

void Network::sendTimeOutGameStart()
{
#if defined(GENONLINE)
	if (m_conMgr != NULL) {
#else
	if (m_conMgr != nullptr) {
#endif
		m_conMgr->sendTimeOutGameStart();
	}
}


UnsignedInt Network::getLocalPlayerID()
{
#if defined(GENONLINE)
	if (m_conMgr != NULL) {
#else
if (m_conMgr != nullptr) {
#endif
		return m_conMgr->getLocalPlayerID();
	}
	return 49;
}
UnicodeString Network::getPlayerName(Int playerNum)
{
	if (playerNum == m_conMgr->getLocalPlayerID()) {
		if (m_localStatus != NETLOCALSTATUS_INGAME) {
			return UnicodeString::TheEmptyString;
		}
	}
#if defined(GENONLINE)
	if (m_conMgr != NULL) {
		return m_conMgr->getPlayerName(playerNum);
#else
	if (m_conMgr != nullptr) {
		return m_conMgr->getPlayerName( playerNum );
#endif
	}
	return UnicodeString::TheEmptyString;
}
Int Network::getNumPlayers()
{
#if defined(GENONLINE)
	if (m_conMgr != NULL) {
#else
	if (m_conMgr != nullptr) {
#endif
		return m_conMgr->getNumPlayers();
	}
	return -1;
}

Int Network::getSlotAverageFPS(Int slot) {
#if defined(GENONLINE)
	if (m_conMgr != NULL) {
#else
	if (m_conMgr != nullptr) {
#endif
		return m_conMgr->getSlotAverageFPS(slot);
	}
	return -1;
}

#if defined(GENONLINE)
UnsignedInt Network::getMeasuredLogicRate() {
	const DWORD now = timeGetTime();
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (m_rateSampleMs == 0 || frame < m_rateSampleFrame) {
		m_rateSampleMs = now;
		m_rateSampleFrame = frame;
	} else if (now - m_rateSampleMs >= 1000) {
		m_measuredLogicRate = (UnsignedInt)(((frame - m_rateSampleFrame) * 1000.0f) / (Real)(now - m_rateSampleMs) + 0.5f);
		m_rateSampleMs = now;
		m_rateSampleFrame = frame;
	}
	return m_measuredLogicRate;
}
#endif
#if defined(GENONLINE)

const ConnectionStats* Network::getConnectionStats(Int slot) const {
	if (m_conMgr != nullptr) {
		return m_conMgr->getConnectionStats(slot);
	}
	return nullptr;
}

#if defined(GENONLINE)
Bool Network::getOverlayInfo(Int slot, NetworkOverlayInfo &info) {
	if (m_conMgr != nullptr) {
		return m_conMgr->getOverlayInfo(slot, info);
	}
	return FALSE;
}
#endif

#endif
#if defined(RTS_DEBUG)
void Network::toggleNetworkOn() {
	if (m_networkOn == TRUE) {
		m_networkOn = FALSE;
	} else {
		m_networkOn = TRUE;
	}
}
#endif

void Network::notifyOthersOfCurrentFrame() {
#if defined(GENONLINE)
	if (m_conMgr != NULL) {
#else
	if (m_conMgr != nullptr) {
#endif
		m_conMgr->notifyOthersOfCurrentFrame(TheGameLogic->getFrame());
	}
}

void Network::notifyOthersOfNewFrame(UnsignedInt frame) {
#if defined(GENONLINE)
	if (m_conMgr != NULL) {
#else
	if (m_conMgr != nullptr) {
#endif
		m_conMgr->notifyOthersOfNewFrame(frame);
	}
}
