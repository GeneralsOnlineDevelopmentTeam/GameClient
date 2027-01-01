#include <gtest/gtest.h>

#include "GameNetwork/GenOnline/Realtime/RealtimeMatchmaking.h"

#include <string>

using namespace GenOnlineRealtime;

TEST(GenOnlineMatchmakingText, TheSearchProgressCarriesItsCountsAsArguments)
{
	const MatchmakingText text = MatchmakingStatusText("matchmaking.searching", { { "players", 1 }, { "desired", 2 } });
	EXPECT_EQ(std::string(text.key), "GO:QMPlayersFound");
	EXPECT_EQ(std::wstring(text.fallback), L"Found %ls of %ls players.");
	EXPECT_EQ(text.args, std::vector<std::string>({ "1", "2" }));
}

TEST(GenOnlineMatchmakingText, AFoundMatchNamesTheMapOnlyWhenItIsKnown)
{
	const MatchmakingText named = MatchmakingStatusText("matchmaking.creating", { { "map", "Tournament Desert" } });
	EXPECT_EQ(std::string(named.key), "GO:QMMatchFoundOnMap");
	EXPECT_EQ(named.args, std::vector<std::string>({ "Tournament Desert" }));

	const MatchmakingText unnamed = MatchmakingStatusText("matchmaking.creating", nlohmann::json::object());
	EXPECT_EQ(std::string(unnamed.key), "GO:QMMatchFound");
	EXPECT_TRUE(unnamed.args.empty());
}

TEST(GenOnlineMatchmakingText, EachLeaveReasonHasItsOwnLine)
{
	EXPECT_EQ(std::string(MatchmakingStatusText("matchmaking.left", { { "reason", "join_timeout" } }).key), "GO:QMLeftJoinTimeout");
	EXPECT_EQ(std::string(MatchmakingStatusText("matchmaking.left", { { "reason", "setup_failed" } }).key), "GO:QMLeftSetupFailed");
	EXPECT_EQ(std::string(MatchmakingStatusText("matchmaking.left", { { "reason", "stats_unavailable" } }).key), "GO:QMLeftStats");
	EXPECT_EQ(std::string(MatchmakingStatusText("matchmaking.left", { { "reason", "invalid_playlist" } }).key), "GO:QMLeftPlaylist");
	EXPECT_EQ(std::string(MatchmakingStatusText("matchmaking.left", { { "reason", "other" } }).key), "GO:QMLeft");
}

TEST(GenOnlineMatchmakingText, AnUnknownStatusShowsItsCode)
{
	const MatchmakingText text = MatchmakingStatusText("matchmaking.newer_state", nlohmann::json::object());
	EXPECT_EQ(std::string(text.key), "GO:QMStatusOther");
	EXPECT_EQ(text.args, std::vector<std::string>({ "matchmaking.newer_state" }));
}

TEST(GenOnlineMatchmakingText, RequeueReasonsSayTheSearchGoesOn)
{
	EXPECT_EQ(std::string(MatchRequeueText("player_left").key), "GO:QMRequeuePlayerLeft");
	EXPECT_EQ(std::string(MatchRequeueText("lobby_gone").key), "GO:QMRequeueCancelled");
	EXPECT_EQ(std::string(MatchRequeueText("mesh_incomplete").key), "GO:QMRequeueNotConnected");
	EXPECT_EQ(std::string(MatchRequeueText("join_timeout").key), "GO:QMRequeueJoinTimeout");
	EXPECT_EQ(std::string(MatchRequeueText("setup_failed").key), "GO:QMRequeueSetupFailed");
	EXPECT_EQ(std::string(MatchRequeueText("unknown").key), "GO:QMRequeue");
	for (const char* reason : { "player_left", "lobby_gone", "mesh_incomplete", "join_timeout", "setup_failed", "unknown" })
	{
		const std::wstring fallback = MatchRequeueText(reason).fallback;
		EXPECT_NE(fallback.find(L"Searching again."), std::wstring::npos) << reason;
	}
}
