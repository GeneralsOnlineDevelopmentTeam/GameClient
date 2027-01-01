/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2026 TheSuperHackers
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

///////////////////////////////////////////////////////////////////////////////

#pragma once

#include "GameNetwork/GenOnline/json.hpp"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace GenOnlineRealtime
{

inline int64_t MatchmakingParamInt(const nlohmann::json& params, const char* key)
{
	if (params.is_object() && params.contains(key) && params[key].is_number_integer())
	{
		return params[key].get<int64_t>();
	}
	return 0;
}

inline std::string MatchmakingParamText(const nlohmann::json& params, const char* key)
{
	if (params.is_object() && params.contains(key) && params[key].is_string())
	{
		return params[key].get<std::string>();
	}
	return std::string();
}

// A line for the player: the string table key, the English text with a %ls for each argument, and the arguments in UTF-8.
struct MatchmakingText
{
	const char* key = "";
	const wchar_t* fallback = L"";
	std::vector<std::string> args;
};

inline MatchmakingText MakeMatchmakingText(const char* key, const wchar_t* fallback, std::vector<std::string> args = {})
{
	MatchmakingText text;
	text.key = key;
	text.fallback = fallback;
	text.args = std::move(args);
	return text;
}

// The quick match menu line of a MatchmakingStatus code. An unknown code shows the code itself.
inline MatchmakingText MatchmakingStatusText(const std::string& code, const nlohmann::json& params)
{
	if (code == "matchmaking.queued")
	{
		return MakeMatchmakingText("GO:QMSearching", L"Searching for a match.");
	}
	if (code == "matchmaking.searching")
	{
		return MakeMatchmakingText("GO:QMPlayersFound", L"Found %ls of %ls players.",
			{ std::to_string(MatchmakingParamInt(params, "players")), std::to_string(MatchmakingParamInt(params, "desired")) });
	}
	if (code == "matchmaking.expanding")
	{
		return MakeMatchmakingText("GO:QMWidening", L"Widening the search to more players.");
	}
	if (code == "matchmaking.grace_countdown")
	{
		return MakeMatchmakingText("GO:QMGraceCountdown", L"Starting with the players found so far in %ls seconds.", { std::to_string(MatchmakingParamInt(params, "seconds")) });
	}
	if (code == "matchmaking.grace_cancelled")
	{
		return MakeMatchmakingText("GO:QMGraceCancelled", L"Waiting for more players.");
	}
	if (code == "matchmaking.creating")
	{
		const std::string map = MatchmakingParamText(params, "map");
		return map.empty() ? MakeMatchmakingText("GO:QMMatchFound", L"Match found. Setting it up.")
			: MakeMatchmakingText("GO:QMMatchFoundOnMap", L"Match found on %ls. Setting it up.", { map });
	}
	if (code == "matchmaking.preparing")
	{
		return MakeMatchmakingText("GO:QMPreparing", L"Connecting to the other players.");
	}
	if (code == "matchmaking.starting")
	{
		return MakeMatchmakingText("GO:QMStarting", L"Starting in %ls seconds.", { std::to_string(MatchmakingParamInt(params, "seconds")) });
	}
	if (code == "matchmaking.left")
	{
		const std::string reason = MatchmakingParamText(params, "reason");
		if (reason == "join_timeout")
		{
			return MakeMatchmakingText("GO:QMLeftJoinTimeout", L"You did not join the match in time, so the search stopped.");
		}
		if (reason == "setup_failed")
		{
			return MakeMatchmakingText("GO:QMLeftSetupFailed", L"The match could not be set up, so the search stopped. Search again when you're ready.");
		}
		if (reason == "stats_unavailable")
		{
			return MakeMatchmakingText("GO:QMLeftStats", L"Your rating could not be loaded, so the search stopped. Try again in a few minutes.");
		}
		if (reason == "invalid_playlist")
		{
			return MakeMatchmakingText("GO:QMLeftPlaylist", L"This playlist is no longer available. Choose another one.");
		}
		return MakeMatchmakingText("GO:QMLeft", L"The search stopped.");
	}
	return MakeMatchmakingText("GO:QMStatusOther", L"Search: %ls", { code });
}

// The text of a refused matchmaking method. Returns an empty string for any other code, the caller logs an unknown one.
inline std::string MatchmakingFailureText(const std::string& code, const nlohmann::json& params)
{
	if (code.compare(0, 12, "matchmaking.") != 0)
	{
		return std::string();
	}
	if (code == "matchmaking.invalid_playlist")
	{
		return "That playlist is not available.";
	}
	if (code == "matchmaking.too_few_maps")
	{
		const int64_t minimum = MatchmakingParamInt(params, "min");
		return minimum > 0 ? "Select at least " + std::to_string(minimum) + " maps." : std::string("Select more maps.");
	}
	if (code == "matchmaking.stats_unavailable")
	{
		return "Your rating could not be loaded. Please try again later.";
	}
	if (code == "matchmaking.already_queued")
	{
		return "You are already searching for a match.";
	}
	if (code == "matchmaking.not_queued")
	{
		return "You are not searching for a match.";
	}
	return std::string();
}

inline MatchmakingText MatchRequeueText(const std::string& reason)
{
	if (reason == "player_left")
	{
		return MakeMatchmakingText("GO:QMRequeuePlayerLeft", L"A player left. Searching again.");
	}
	if (reason == "lobby_gone")
	{
		return MakeMatchmakingText("GO:QMRequeueCancelled", L"The match was cancelled. Searching again.");
	}
	if (reason == "mesh_incomplete")
	{
		return MakeMatchmakingText("GO:QMRequeueNotConnected", L"Could not connect to every player. Searching again.");
	}
	if (reason == "join_timeout")
	{
		return MakeMatchmakingText("GO:QMRequeueJoinTimeout", L"A player did not join in time. Searching again.");
	}
	if (reason == "setup_failed")
	{
		return MakeMatchmakingText("GO:QMRequeueSetupFailed", L"The match could not be set up. Searching again.");
	}
	return MakeMatchmakingText("GO:QMRequeue", L"Searching again.");
}

// Turns positions in the playlist map list into the map indexes of the playlist. Returns false and an
// empty list when a position is outside the list.
inline bool TranslateMapIndexes(const std::vector<int>& positions, const std::vector<int>& mapIndexes, std::vector<int>& out)
{
	out.clear();
	for (int position : positions)
	{
		if (position < 0 || position >= (int)mapIndexes.size())
		{
			out.clear();
			return false;
		}
		out.push_back(mapIndexes[position]);
	}
	return true;
}

} // namespace GenOnlineRealtime
