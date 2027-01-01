#pragma once

#include "GenOnlineInclude.h"
#if defined(_WIN32)
#include <ws2ipdef.h>
#endif
#include <chrono>
#include <mutex>
#include "GameNetwork/GenOnline/Provider/GenOnlinePluginHost.h"
#include "GameNetwork/GenOnline/MeshConnectionTimeoutPolicy.h"
#include "GameNetwork/GenOnline/MeshReconnectPolicy.h"
#include "Lib/BaseType.h"
#include "GameNetwork/ConnectionStats.h"
#include "GameNetwork/GenOnline/ConnectionRating.h"
#include "GameNetwork/GenOnline/PacketFeedback.h"
#include "GameNetwork/GenOnline/MatchKeys.h"
#include "GameNetwork/GenOnline/Realtime/RealtimeConnectionTimeline.h"
#include "GameNetwork/PeerTransport/GnsPeerTransport.h"
#include "GameNetwork/PeerTransport/PluginPeerTransport.h"
#include "GameNetwork/PeerTransport/GnsPeerNetwork.h"
#include "GameNetwork/PeerTransport/PeerRouteLabel.h"
#include "GameNetwork/GenOnline/LinkHealth.h"

class NetRoom_ChatMessagePacket;

class NetworkMesh;
class PlayerConnection
{
public:
	// A connection without an attempt behaves as a GameNetworkingSockets connection without a handle.
 	PlayerConnection()
		: m_transport(std::make_unique<GnsPeerTransport>(-1, k_HSteamNetConnection_Invalid))
 	{
 	}

	explicit PlayerConnection(int64_t userID);	///< A connection to the user without an attempt.
	PlayerConnection(int64_t userID, HSteamNetConnection hSteamConnection);
	PlayerConnection(int64_t userID, const PluginPeerTransportApi& pluginApi, const char* szMiddlewareID);

	EConnectionState GetState() const { return m_State; }

	int SendGamePacket(void* pBuffer, uint32_t totalDataSize);
	bool LogInvalidDue();	///< true about every 5 s while the connection stays invalid, the rest of its lines stay out of the log
	int64_t m_nextInvalidLogMs = 0;

	void SendACPacket(const void* pData, uint32_t dataLen);

	void TickProbe(int64_t nowMs);
	void HandleProbe(const uint8_t* payload, size_t len, int64_t arrivalMs);
	void ResetProbe();
	ConnectionStats m_probeStats;

	void Close();
	void CloseTransport(const char* szReason);	///< Closes the connection of the transport when it can send.
	void ForgetTransport();	///< Drops the connection of the transport without closing it.

	bool IsIPV4();
	bool IsDirect()
	{
		std::string strConnectionType = GetConnectionType();
		return strConnectionType.find("Relayed") == std::string::npos;
	}

	bool IsValid() const
	{
		return m_State != EConnectionState::NOT_CONNECTED && 
		       m_State != EConnectionState::CONNECTION_FAILED && 
		       m_State != EConnectionState::CONNECTION_DISCONNECTED;
	}


	/// False when the packets of the transport arrive through the shared plugin queue, see NetworkMesh::ReceivePluginPackets.
	bool ReceivesPerConnection() const { return m_transport->ReceivesPerConnection(); }
	/// Hands up to maxFrames received packets to handler, returns the number taken or -1 without a connection.
	int ReceiveFrames(int maxFrames, const PeerFrameHandler& handler) { return m_transport->Receive(maxFrames, handler); }
	void FlushTransport() { m_transport->Flush(); }

	// the p75 probe round trip of the stats window, -1 with too few samples: a spike or a lossy spell must not set the start run ahead
	int GetSeedLatency(int minSamples = k_seedMinSamples) const
	{
		if (m_probeStats.getSampleCount() < minSamples)
		{
			return -1;
		}
		return static_cast<int>(m_probeStats.getLatencyPercentile(k_seedPercentile) + 0.5f);
	}
	static constexpr int k_seedMinSamples = 10;	// the probes a lobby round trip, a jitter or a rating needs, 2.5 s at the lobby interval
	int GetMatchRatingMinSamples() const;	///< Half the probes the stats window holds at the match interval, one lost probe must not drop the probe p75.
	static constexpr int k_seedPercentile = 75;
	float GetSustainedLossPercent(int windowMs);	///< The worse direction of the packet feedback loss from at least 3 reports, -1 if unknown.

	std::string GetStats();

	std::string GetConnectionType();

	bool UsesPluginTransport() const;
	std::string GetTransportLabel() const { return m_transport->GetLabel(); }
	/// The transport and route for the user interface, such as "GNS direct" or "EOS relay", see PeerRouteLabel.
	std::string GetRouteLabel() const;
	/// The link as the lobby health report tells it, false while the link has nothing to report yet.
	bool MakeLinkReport(GenOnlineRealtime::LinkReport& report);
	/// The route label with the IP version of a GNS connection for the dev view, see PeerPathLabel.
	std::string GetPathLabel() const;

	// The GameNetworkingSockets handle of the connection, invalid on another transport.
	HSteamNetConnection GetSteamConnection() const;
	void SetSteamConnection(HSteamNetConnection hSteamConnection);	///< Has no effect on another transport.

	void UpdateState(EConnectionState newState, NetworkMesh* pOwningMesh);
	void SetDisconnected(bool bWasError, NetworkMesh* pOwningMesh, bool bIsRetrying);
	
	int64_t m_userID = -1;

	EConnectionState m_State = EConnectionState::NOT_CONNECTED;
	
	int m_SignallingAttempts = 0;
	bool m_retryTimeout = false; // keeps the extended timeouts when signalling restarts

	// when signalling for this connection started, for connect-time logging
	int64_t m_connectStartedMs = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();

	// The step of the connection order that the hub named for this attempt, invalid when signalling did not create this connection.
	// Its attempt and transport go into the connection report.
	GenOnlineRealtime::ConnectionStep m_step;
	GenOnlineRealtime::StepAttemptWatch m_stepWatch;
	// The state changes of this attempt for the connection report.
	GenOnlineRealtime::ConnectionTimeline m_timeline;
	// The IP version of the route when this attempt connected, 0 before that.
	int m_connectedIpVersion = 0;
	
	int GetLatency();
	PacketFeedback m_feedback;
	size_t ConsumeEnvelope(const uint8_t* data, size_t len);	///< envelope size, 0 if malformed
	int64_t m_lastPacketMs = 0;	///< steady_clock ms of the last enveloped packet, 0 before the first
	int64_t m_connectedMs = 0;	///< steady_clock ms of the last change to connected
	bool m_receivedGamePackets = false;	///< A game packet of the peer arrived on this link.
	MeshReconnectPolicy::MatchSilenceTrigger m_silenceTrigger;
	bool m_isCandidate = false;	///< The link waits beside the link of the pair that sends, see NetworkMesh::m_mapCandidates.
	bool m_raceFailed = false;	///< The link lost its connection or its step during a race of the pair.
	MeshReconnectPolicy::SentAnticheatLog m_sentAC;
	MeshReconnectPolicy::LinkKind GetLinkKind() const { return UsesPluginTransport() ? MeshReconnectPolicy::LinkKind::Plugin : MeshReconnectPolicy::LinkKind::Gns; }
	MeshReconnectPolicy::CandidateView GetRaceView() const;
	void SendSelect(MeshReconnectPolicy::LinkKind kind, int attempt);	///< Tells the peer which link of the race wins.
	int SendEnveloped(ENetworkChannel channel, const uint8_t* payload, size_t len, int sendFlags);	///< returns an EResult
	int SendFramed(const uint8_t* data, size_t len, int sendFlags);	///< Sends a packet that starts with its channel byte over the transport of this connection, returns an EResult.
	bool CanSend() const;	///< True when the transport of this connection can take a packet.
	int GetPendingReliableBytes() const;	///< Negative when the transport cannot count them.
	bool DispatchControlFrame(ENetworkChannel channel, const uint8_t* payload, size_t len, int64_t arrivalMs);	///< Handles the anticheat, keys, start and ping channels, false for the others.
	void DispatchLiteFrame(const uint8_t* data, size_t len, int64_t arrivalMs);	///< Handles a packet that arrives before the game transport exists, game packets are dropped.
	bool GetOutgoingLoss(int windowMs, PacketFeedback::Summary& summary);	///< the local packets to the peer, false without feedback
	bool GetIncomingLoss(int windowMs, PacketFeedback::Summary& summary);	///< the packets of the peer to this client

	void HandleKeyMessage(const uint8_t* data, size_t len);	///< A match key announcement arrived on this connection.

	int GetJitter();
	int ComputeConnectionRating();	///< 1..5 bars, -1 while it is not known yet, cached for 250 ms.
	int UpdateConnectionRating();
	int64_t m_nextRatingMs = 0;
	int m_ratingResult = -1;

	std::chrono::steady_clock::time_point m_connectedSinceTime = (std::chrono::steady_clock::time_point::min)();
	ConnectionRating::State m_rating;

	void LiteUpdateForAC();

private:
	PeerTransportSlot m_transport;	///< Never empty.

	static constexpr size_t k_probeRingSize = 64;
	static constexpr uint16_t k_noProbeSeq = 0xFFFF;

	struct OutstandingProbe
	{
		uint16_t seq = k_noProbeSeq;	// k_noProbeSeq marks a free slot
		int64_t sendTimeMs = 0;
	};

	OutstandingProbe m_probeRing[k_probeRingSize];	// indexed by seq % k_probeRingSize
	uint16_t m_nextProbeSeq = 0;
	uint16_t m_lastPeerSeq = k_noProbeSeq;	// last probe received from the peer
	int64_t m_lastPeerSeqRecvMs = 0;
	int64_t m_nextProbeMs = 0;
};

struct LobbyMemberEntry;

struct QueuedGamePacket
{
	int64_t m_userID = -1;
};

// Runs the process-wide GameNetworkingSockets library with the Generals Online settings and listener.
class NetworkMeshLibrary
{
public:
	// Inits once with userID's identity; stays up until Shutdown (a new login always follows a full teardown).
	// Returns false on failure; caller must not create a listen socket/connection in that case.
	static bool EnsureInitialized(int64_t userID);

	// Tears the library down. Safe to call when not initialized.
	static void Shutdown();

	static bool IsInitialized() { return GnsPeerLibrary::IsInitialized(); }

	// Drives SteamNetworkingSockets()->RunCallbacks(), independent of NetworkMesh lifetime.
	static void Tick();
};

class NetworkMesh
{
public:
	NetworkMesh();

	~NetworkMesh()
	{
		Disconnect();
	}

	void Flush();

	void UpdateConnectivity(PlayerConnection* connection);

	MatchKeys m_matchKeys;

	std::function<void(int64_t, std::wstring, PlayerConnection*)> m_cbOnConnected = nullptr;
	void RegisterForConnectionEvents(std::function<void(int64_t, std::wstring, PlayerConnection*)> cb)
	{
		m_cbOnConnected = cb;
	}

	void DeregisterForConnectionEvents()
	{
		m_cbOnConnected = nullptr;
	}

	bool BeginLobbyKeys();	///< Makes this client's key, call when it joins or creates a lobby.
	void TickLobbyKeys(int64_t nowMs);	///< Announces the key to the peers that lack it and tells them which keys this client holds.
	bool BeginMatchKeys();	///< Binds the keys to the match that is starting, false when a key of the roster is missing.
	void EndMatchKeys();	///< Unbinds from the match, the lobby keys stay.
	void OnKeyAnnouncement(int64_t connectionUserID, const uint8_t* data, size_t len);

	struct LobbyStartBlocker
	{
		int64_t userID;
		bool notConnected;	///< Else the connection is up but the keys are not exchanged with everyone yet.
	};
	void GetLobbyStartBlockers(std::vector<LobbyStartBlocker>& blockers);
	bool HasMatchKeysOf(const std::vector<int64_t>& userIDs);	///< True when a key of every listed user came in.
	const MatchKeys& GetMatchKeys() const { return m_matchKeys; }
	MatchKeys& GetMatchKeys() { return m_matchKeys; }
	std::vector<int64_t> GetKeyedPeers() const;

	// the highest p75 probe round trip of any connection over the probe stats window, 0 if none has enough samples
	int getSeedProbeLatency()
	{
		int highestLatency = 0;

		for (auto& kvPair : m_mapConnections)
		{
			const int seed = kvPair.second.GetSeedLatency();
			if (seed > highestLatency)
			{
				highestLatency = seed;
			}
		}

		return highestLatency;
	}

	// Start run ahead: players send lobby round trips to the router, which sends the run ahead of frame 1 to all.
	void BeginStartRunAhead(int routerSlot);	///< Call after the network parsed the user list.
	void OnStartRunAheadMessage(int64_t connectionUserID, const uint8_t* data, size_t len);
	bool BeginSyncedStart(int stage);	///< Call when the local part of the stage is done, false if there is nobody to start with.
	bool HasCompletedSyncedStart();
	bool SyncedStartDone(int stage);	///< Polled while waiting: true once every player is ready and the common leave time came, or on timeout.

	int SendGamePacket(void* pBuffer, uint32_t totalDataSize, int64_t userID);

	// Sends the anti-cheat message over the pair connection, or holds it until the pair connects.
	void SendACPacket(int64_t userID, const void* pData, uint32_t dataLen);
	// Sends the held anti-cheat messages of the connection in order, call when the pair connects.
	void SendHeldACMessages(PlayerConnection& connection);
	void ClearHeldACMessages(int64_t userID);

	// Takes up to maxPackets pending plugin packets and hands each to handler with the connection of its sender and its receive time.
	// A packet whose sender has no plugin connection is dropped. Returns the number of packets handed to handler.
	using PluginPacketHandler = std::function<void(PlayerConnection& connection, const uint8_t* data, uint32_t len, int64_t arrivalMs)>;
	int ReceivePluginPackets(int maxPackets, const PluginPacketHandler& handler);
	bool HasPluginPackets() const;	///< True when the shared plugin queue holds a packet.

	// The timeouts and the ICE settings of the step of the pair for an incoming connection before it is accepted.
	GnsIncomingSetup GetIncomingSetup(int64_t userID);
	void StartConnectionSignalling(const char* szMiddlewareID, int64_t remoteUserID, uint16_t preferredPort, const GenOnlineRealtime::ConnectionStep& step);

	// Ends the open attempt of a timed step, reports it failed when bReport is set and asks the hub for the next step then.
	void EndStepAttempt(PlayerConnection& connection, const char* szReason, bool bReport);

	// A joiner gets its TURN credentials after its mesh exists; signalling waits for them
	void AwaitTurnCredentials();
	void SetTurnCredentials(const std::string& strUsername, const std::string& strToken);

	void DisconnectUser(int64_t remoteUserID);
	void Disconnect();

	void Tick();

	// false if construction failed; callers must not use a mesh that failed to initialize.
	bool IsInitialized() const { return m_bInitialized; }

	GnsPeerNetwork& GetGnsNetwork() { return m_gns; }

	std::map<int64_t, PlayerConnection>& GetAllConnections()
	{
		return m_mapConnections;
	}

	// Thread-safe: may be invoked from anticheat plugin threads; applied on the main thread in Tick
	void UpdateConnectionStateForUser(int64_t userID, EConnectionState newState)
	{
		std::lock_guard<std::mutex> lock(m_pendingStateUpdatesMutex);
		m_vecPendingStateUpdates.emplace_back(userID, newState);
	}

	// drops a peer that left for good so nothing keeps polling it
	void RemoveConnection(int64_t userID);

	// Resets the connection to the user for a manual retry and creates it when missing.
	void PrepareManualRetry(int64_t userID, int64_t nowMs);

	/// The links that wait beside the link of their pair during a race or a repair, at most one per user.
	std::map<int64_t, PlayerConnection>& GetAllCandidates()
	{
		return m_mapCandidates;
	}
	/// The key the GameNetworkingSockets listener files a waiting link under, it never equals a user id.
	static int64_t CandidateKey(int64_t userID) { return -userID - 1; }
	PlayerConnection& ConnectionForKey(int64_t key);
	/// Takes a link that ended while its pair races, false when the normal disconnect handling applies.
	bool HandleLinkEndedDuringRace(PlayerConnection& link, bool bClosedOnPurpose);
	void OnSelectFrame(int64_t userID, const uint8_t* data, size_t len);

	/// While the links of a pair race, the pair sends over whichever link came up first, so its measurements say nothing about the settled link.
	bool IsRacing(int64_t user_id) const
	{
		return m_pairRaces.contains(user_id);
	}

	PlayerConnection* GetConnectionForUser(int64_t user_id)
	{
		if (m_mapConnections.contains(user_id))
		{
			return &m_mapConnections[user_id];
		}

		return nullptr;
	}


private:
	bool m_bInitialized = false;

	std::map<int64_t, PlayerConnection> m_mapConnections;	///< The link of each pair that sends, the race winner once it is known.
	std::map<int64_t, PlayerConnection> m_mapCandidates;	///< Per pair, the other link of a race or of a repair, and later its loser until it drained.

	struct PairRace
	{
		bool repair = false;	///< A make before break repair beside the old link, else a race of the links of a step.
		bool decider = false;
		int64_t beginMs = 0;
		MeshReconnectPolicy::LoserDrain drain;
		MeshReconnectPolicy::FollowerWait followerWait;
	};
	std::map<int64_t, PairRace> m_pairRaces;
	std::map<int64_t, MeshReconnectPolicy::LinkAgreement> m_agreements;	///< Kept per peer, a SELECT can arrive before its attempt.
	int64_t m_matchStartDoneMs = 0;	///< When the synced match start finished, 0 before.
	uint64_t m_matchStartMatchID = 0;	///< The match whose synced start set m_matchStartDoneMs.

	void StartLink(const char* szMiddlewareID, int64_t remoteUserID, uint16_t preferredPort, const GenOnlineRealtime::ConnectionStep& step);
	bool StartCandidate(const char* szMiddlewareID, int64_t remoteUserID, uint16_t preferredPort, const GenOnlineRealtime::ConnectionStep& step);
	void BeginRace(int64_t remoteUserID, bool bRepair, int attempt);
	void DropCandidate(int64_t remoteUserID);
	void PromoteCandidate(int64_t remoteUserID);
	void TickRaces(int64_t nowMs);
	void TickMatchSilence(int64_t nowMs);
	void TickLinkHealth(int64_t nowMs);
	GenOnlineLinkHealth::Reporter m_linkHealthReporter;
	int64_t m_nextLinkHealthMs = 0;
	void MarkMatchStartDone(int64_t nowMs);
	void EndMatchSilence();
	void HoldUndeliveredAC(PlayerConnection& oldLink);
	bool IsRaceOpen(int64_t userID) const;
	void ReportStepFailed(PlayerConnection& connection);
	void ReportConnectivity(PlayerConnection* connection);
	PlayerConnection* FindLink(int64_t userID, MeshReconnectPolicy::LinkKind kind);
	int64_t GetLocalUserID() const;
	mutable std::recursive_mutex m_mapConnectionsMutex;  // Synchronizes access to m_mapConnections
	GenOnlineRealtime::AnticheatHoldQueue m_heldACMessages;	///< Per peer, the anti-cheat messages that wait for the pair to connect. Guarded by m_mapConnectionsMutex, it outlives connection restarts.

	std::mutex m_pendingStateUpdatesMutex;
	std::vector<std::pair<int64_t, EConnectionState>> m_vecPendingStateUpdates;

	GnsPeerNetwork m_gns;	///< The listen socket, the custom signalling and the GameNetworkingSockets settings of this lobby.

	bool m_bDisconnected = false;

	bool m_bUsedPluginTransport = false;	///< A pair of this mesh used the plugin transport.
	// Closes the connection of a pair that restarts, on any transport. A single-direction connection breaks signalling.
	void CloseForRestart(int64_t remoteUserID, PlayerConnection& existing, bool bNextIsPlugin);
	void DropParkedSignalling(int64_t remoteUserID);
	void DropPendingStateUpdates(int64_t userID);

	struct KeySync
	{
		int64_t nextAnnounceMs = 0;
		int64_t nextStatusMs = 0;
		std::vector<uint8_t> lastStatus;
		bool retryAnnouncement = false;
	};
	std::map<int64_t, KeySync> m_keySync;	///< Per peer, when the key and the held keys were last sent.
	int64_t m_quickMatchKeyDeadlineMs = 0;
	int64_t m_quickMatchKeyLobbyID = -1;
	uint64_t m_quickMatchKeyGeneration = 0;

	struct StartRunAheadReport
	{
		uint64_t matchID = 0;
		std::vector<std::pair<int64_t, int>> rtts;	///< user and p75 round trip in ms of each connection of the reporter
		bool directSend = false;	///< the reporter sends its commands directly to every peer, else through the router
	};
	std::map<int64_t, StartRunAheadReport> m_startReports;	///< by reporter, kept until a match with another id begins
	uint64_t m_startMatchID = 0;
	bool m_startActive = false;		///< BeginStartRunAhead ran for m_startMatchID
	bool m_startIsRouter = false;
	bool m_startDecided = false;	///< the router sent its decision, or a peer applied the router's
	int64_t m_startBeginMs = 0;
	int64_t m_startRouterUserID = -1;
	std::vector<int64_t> m_startPlayers;	///< user ids of the other human players of the match
	int64_t m_startLocalUserID = -1;
	struct StartDecision
	{
		uint64_t matchID = 0;
		int runAhead = 0;
		int maxRtt = 0;
		int pairs = 0;
	};
	std::map<int64_t, StartDecision> m_startDecisions;	///< by sender, a decision can come before this client began, only the router's counts
	bool StartReportsComplete() const;
	bool IsStartPlayer(int64_t userID) const;
	bool IsStartPlayerLost(int64_t userID, int64_t nowMs);	///< No usable connection to the user for START_LOST_GRACE_MS
	std::map<int64_t, int64_t> m_startLostSinceMs;	///< by user, when its connection was first seen unusable
	void PruneLostStartPlayers(int64_t nowMs);	///< The router stops waiting for the reports of players that left
	void FallBackToRetailStart();	///< The router left before it decided, every client that has no decision starts at the retail run ahead
	void SanitizeStartReport(int64_t reporter, StartRunAheadReport& report) const;	///< keeps the entries that name a start player, clamps their round trips
	void TickStartRunAhead(int64_t nowMs);
	void DecideStartRunAhead();
	void ApplyStartDecision();
	void SendStartMessage(int64_t userID, const std::vector<uint8_t>& payload);
	// the stages of the synced start: 0 on the load screen, 1 when all the local setup is done
	enum { SYNC_STAGES = 2 };
	struct StartReady
	{
		uint64_t matchID = 0;
		bool direct = false;	///< the sender's direct path to every peer is up, or it waited long enough for it
	};
	struct SyncStage
	{
		std::map<int64_t, StartReady> ready;	///< by sender, can come before this client is ready
		uint64_t goMatchID = 0;	///< the router's go, valid for m_startMatchID only
		int goDelayMs = 0;
		int64_t goReceivedMs = 0;
		int64_t goFromUserID = -1;	///< a go before the router is known is kept only if the router sent it
		bool hasGo = false;
		bool active = false;
		bool readySent = false;
		int64_t beginMs = 0;
		int64_t allInMs = 0;	///< when the last ready came in, 0 while one is missing
		int64_t leaveAtMs = 0;	///< the common leave time once known, 0 before
	};
	SyncStage m_sync[SYNC_STAGES];
	void SendSyncReady(int stage, int64_t nowMs, bool direct);
	int CountSyncMissing(int stage, int64_t nowMs, int& total);	///< start players still to be heard from, players that left do not count
	void FinishSyncedStart(int stage, const char* szReason, int64_t nowMs);

	struct PendingSignalling
	{
		std::string strMiddlewareID;
		int64_t remoteUserID;
		uint16_t preferredPort;
		GenOnlineRealtime::ConnectionStep step;
	};
	bool m_bAwaitingTurnCredentials = false;
	std::vector<PendingSignalling> m_vecSignallingAwaitingTurn;
};
