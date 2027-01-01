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

#include <algorithm>
#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <vector>

namespace GenOnlineRealtime
{

constexpr int PROTOCOL_VERSION = 1;

// Saturates instead of overflowing.
inline int64_t SecondsToMilliseconds(int64_t seconds)
{
	constexpr int64_t LIMIT = INT64_MAX / 1000;
	return (std::max)((std::min)(seconds, LIMIT), -LIMIT) * 1000;
}

// Base of every object on the wire. Each derived type lists its fields in Fields().
struct WireObject
{
};

// A field that is always sent and can be null. An absent field reads as null.
template <class T>
struct Nullable
{
	bool isNull = true;
	T value = T();

	Nullable() {}
	Nullable(const T& v) : isNull(false), value(v) {}
};

// std::optional fields are left out when empty. An absent or null field reads as empty.
// std::optional<Nullable<T>> fields tell an absent field, null and a value apart.

namespace Detail
{

template <class T>
void WriteValue(nlohmann::json& node, const T& value);

template <class T>
void WriteValue(nlohmann::json& node, const Nullable<T>& value)
{
	if (value.isNull)
		node = nullptr;
	else
		WriteValue(node, value.value);
}

template <class T>
void WriteValue(nlohmann::json& node, const std::optional<T>& value)
{
	WriteValue(node, *value);
}

template <class T>
void WriteValue(nlohmann::json& node, const T& value)
{
	node = value;
}

template <class T>
bool IsLeftOut(const T&)
{
	return false;
}

template <class T>
bool IsLeftOut(const std::optional<T>& value)
{
	return !value.has_value();
}

template <class T>
void ReadValue(const nlohmann::json& node, T& value);

template <class T>
void ReadValue(const nlohmann::json& node, Nullable<T>& value)
{
	if (node.is_null())
	{
		value = Nullable<T>();
		return;
	}
	value.isNull = false;
	ReadValue(node, value.value);
}

template <class T>
void ReadValue(const nlohmann::json& node, std::optional<T>& value)
{
	value.emplace();
	ReadValue(node, *value);
}

template <class T>
void ReadValue(const nlohmann::json& node, T& value)
{
	node.get_to(value);
}

template <class T>
bool ReadAbsent(T&)
{
	return false;
}

template <class T>
bool ReadAbsent(Nullable<T>& value)
{
	value = Nullable<T>();
	return true;
}

template <class T>
bool ReadAbsent(std::optional<T>& value)
{
	value.reset();
	return true;
}

template <class T>
bool IsPlainOptional(const T&)
{
	return false;
}

template <class T>
bool IsPlainOptional(const std::optional<T>&)
{
	return true;
}

template <class T>
bool IsPlainOptional(const std::optional<Nullable<T> >&)
{
	return false;
}

class Writer
{
public:
	explicit Writer(nlohmann::json& j) : m_json(j) {}

	template <class T>
	void operator()(const char* name, const T& value)
	{
		if (IsLeftOut(value))
			return;
		WriteValue(m_json[name], value);
	}

private:
	nlohmann::json& m_json;
};

class Reader
{
public:
	explicit Reader(const nlohmann::json& j) : m_json(j) {}

	template <class T>
	void operator()(const char* name, T& value)
	{
		auto it = m_json.find(name);
		if (it == m_json.end() || (it->is_null() && IsPlainOptional(value)))
		{
			if (!ReadAbsent(value))
				throw std::runtime_error(std::string("missing field ") + name);
			return;
		}
		ReadValue(*it, value);
	}

private:
	const nlohmann::json& m_json;
};

} // namespace Detail

template <class T, typename std::enable_if<std::is_base_of<WireObject, T>::value, int>::type = 0>
void to_json(nlohmann::json& j, const T& object)
{
	j = nlohmann::json::object();
	Detail::Writer writer(j);
	const_cast<T&>(object).Fields(writer);
}

template <class T, typename std::enable_if<std::is_base_of<WireObject, T>::value, int>::type = 0>
void from_json(const nlohmann::json& j, T& object)
{
	if (!j.is_object())
		throw std::runtime_error("expected an object");
	Detail::Reader reader(j);
	object.Fields(reader);
}


struct EmptyObject : WireObject
{
	template <class V> void Fields(V&) {}
};

// A command answer. data is set when ok is true, code and params when it is false.
struct Result : WireObject
{
	bool ok = false;
	std::optional<nlohmann::json> data;
	std::optional<std::string> code;
	std::optional<nlohmann::json> params;

	template <class V> void Fields(V& v)
	{
		v("ok", ok);
		v("data", data);
		v("code", code);
		v("params", params);
	}
};

// The clan of a player. The tag is shown dim before the name in chat lines and lists.
struct ClanRef : WireObject
{
	int64_t id = 0;
	std::string tag;

	template <class V> void Fields(V& v)
	{
		v("id", id);
		v("tag", tag);
	}
};

struct Member : WireObject
{
	int64_t id = 0;
	std::string name;
	// Four digits such as "0042" that make Name#tag unique where the name alone is not, left out of friend list entries.
	std::optional<std::string> tag;
	std::vector<std::string> badges;
	// "game", "launcher" or "chat". Member lists carry it, chat messages leave it out.
	std::optional<std::string> client;
	// "online", "idle" or "do_not_disturb". Friend entries and room member lists carry it, an older service leaves it out.
	std::optional<std::string> status;
	// Left out for a player without a clan and by a service that has no clans.
	std::optional<ClanRef> clan;

	template <class V> void Fields(V& v)
	{
		v("id", id);
		v("name", name);
		v("tag", tag);
		v("badges", badges);
		v("client", client);
		v("status", status);
		v("clan", clan);
	}
};

struct BadgeDefinition : WireObject
{
	std::string text;
	std::string color;
	// The staff rank of the role, 0 for a role without staff permissions. An older service leaves it out.
	std::optional<int64_t> rank;

	template <class V> void Fields(V& v)
	{
		v("text", text);
		v("color", color);
		v("rank", rank);
	}
};

typedef std::map<std::string, BadgeDefinition> BadgeMap;

// A message deleted by staff is a tombstone with deleted set and no type, author or content.
struct ChatMessage : WireObject
{
	std::string id;
	std::string channel_id;
	// "chat", "action" or "announcement".
	std::string type;
	Member author;
	std::string content;
	// The users the service found as @name or @name#tag in the content, in order. Absent when there is none.
	std::optional<std::vector<int64_t> > mentions;
	std::string created_at;
	std::optional<bool> deleted;

	bool IsDeleted() const { return deleted.value_or(false); }

	template <class V> void Fields(V& v)
	{
		v("id", id);
		v("channel_id", channel_id);
		v("created_at", created_at);
		v("deleted", deleted);
		if (IsDeleted())
		{
			return;
		}
		v("type", type);
		v("author", author);
		v("content", content);
		v("mentions", mentions);
	}
};

struct Group : WireObject
{
	int64_t id = 0;
	// Null when the owner set no name, clients then show the member names.
	Nullable<std::string> name;
	int64_t owner_id = 0;
	// Every member, the owner included, in the order they joined.
	std::vector<Member> members;
	std::string created_at;
	// "chat", "clan" or "staff". A service without clans leaves it out and the group is a friend chat.
	std::optional<std::string> kind;
	// Clans only.
	std::optional<std::string> tag;
	std::optional<std::string> description;
	// The user ids of the officers of a clan, the owner not included.
	std::optional<std::vector<int64_t> > officers;
	std::optional<int> member_limit;
	// Staff groups only: the linked role names.
	std::optional<std::vector<std::string> > roles;

	std::string Kind() const { return kind.has_value() && !kind->empty() ? *kind : std::string("chat"); }
	bool IsClan() const { return Kind() == "clan"; }
	bool IsStaff() const { return Kind() == "staff"; }

	template <class V> void Fields(V& v)
	{
		v("id", id);
		v("name", name);
		v("owner_id", owner_id);
		v("members", members);
		v("created_at", created_at);
		v("kind", kind);
		v("tag", tag);
		v("description", description);
		v("officers", officers);
		v("member_limit", member_limit);
		v("roles", roles);
	}
};

// An invite to a clan, answered with the REST routes of the invitee.
struct GroupInvite : WireObject
{
	int64_t group_id = 0;
	std::optional<std::string> name;
	std::optional<std::string> tag;
	Member invited_by;
	std::string expires_at;

	template <class V> void Fields(V& v)
	{
		v("group_id", group_id);
		v("name", name);
		v("tag", tag);
		v("invited_by", invited_by);
		v("expires_at", expires_at);
	}
};

struct Notice : WireObject
{
	static constexpr const char* EVENT = "Notice";

	std::string code;
	nlohmann::json params = nlohmann::json::object();

	template <class V> void Fields(V& v)
	{
		v("code", code);
		v("params", params);
	}
};

struct MapReference : WireObject
{
	std::string name;
	std::string path;
	bool official = false;

	template <class V> void Fields(V& v)
	{
		v("name", name);
		v("path", path);
		v("official", official);
	}
};

struct LobbySummaryMap : WireObject
{
	std::string name;
	bool official = false;
	// The map path the host sent, as in LobbyState. Absent from a service that does not list it.
	std::optional<std::string> path;

	template <class V> void Fields(V& v)
	{
		v("name", name);
		v("official", official);
		v("path", path);
	}
};

struct LobbySummarySettings : WireObject
{
	int starting_cash = 0;
	bool limit_superweapons = false;
	bool vanilla_teams = false;
	bool track_stats = false;
	bool allow_observers = false;

	template <class V> void Fields(V& v)
	{
		v("starting_cash", starting_cash);
		v("limit_superweapons", limit_superweapons);
		v("vanilla_teams", vanilla_teams);
		v("track_stats", track_stats);
		v("allow_observers", allow_observers);
	}
};

struct LobbySettings : LobbySummarySettings
{
	int max_camera_height = 0;

	template <class V> void Fields(V& v)
	{
		LobbySummarySettings::Fields(v);
		v("max_camera_height", max_camera_height);
	}
};

// The lobby list entry carries the camera height too. An older service leaves it out.
struct LobbyListSettings : LobbySummarySettings
{
	std::optional<int> max_camera_height;

	template <class V> void Fields(V& v)
	{
		LobbySummarySettings::Fields(v);
		v("max_camera_height", max_camera_height);
	}
};

struct BuildIdentity : WireObject
{
	uint32_t exe_crc = 0;
	uint32_t ini_crc = 0;

	template <class V> void Fields(V& v)
	{
		v("exe_crc", exe_crc);
		v("ini_crc", ini_crc);
	}
};

// A taken slot of a lobby list entry, a player or an AI.
struct LobbySummarySlot : WireObject
{
	int index = 0;
	// "player", "ai_easy", "ai_medium" or "ai_brutal".
	std::string state;
	std::optional<Member> member;

	template <class V> void Fields(V& v)
	{
		v("index", index);
		v("state", state);
		v("member", member);
	}
};

struct LobbySummary : WireObject
{
	int64_t id = 0;
	std::string name;
	Member host;
	// "setup" or "countdown".
	std::string state;
	LobbySummaryMap map;
	int players = 0;
	int max_players = 0;
	// "public" or "friends". An older service leaves it out.
	std::optional<std::string> visibility;
	bool has_password = false;
	std::string region;
	int latency_ms = 0;
	// "beacon" when every member pair was measured against the region beacons, else "geo", and an older service leaves it out.
	std::optional<std::string> latency_source;
	// "none", "go_integrated" or "easy_anticheat".
	std::string anticheat;
	LobbyListSettings settings;
	BuildIdentity build;
	// The game of the host client, "generals" or "zerohour". An older service leaves it out.
	std::optional<std::string> game;
	std::string created_at;
	// The players and AI of the lobby. An older service leaves it out.
	std::optional<std::vector<LobbySummarySlot> > slots;

	template <class V> void Fields(V& v)
	{
		v("id", id);
		v("name", name);
		v("host", host);
		v("state", state);
		v("map", map);
		v("players", players);
		v("max_players", max_players);
		v("visibility", visibility);
		v("has_password", has_password);
		v("region", region);
		v("latency_ms", latency_ms);
		v("latency_source", latency_source);
		v("anticheat", anticheat);
		v("settings", settings);
		v("build", build);
		v("game", game);
		v("created_at", created_at);
		v("slots", slots);
	}
};

struct LobbySlot : WireObject
{
	int index = 0;
	// "open", "closed", "player", "ai_easy", "ai_medium" or "ai_brutal".
	std::string state;
	std::optional<Member> member;
	bool ready = false;
	bool has_map = false;
	// Game ids, -1 is random.
	int side = -1;
	int color = -1;
	Nullable<int> team;
	int start_position = -1;
	// UTC ISO 8601 end of a moderator chat mute, absent when the player is not muted.
	std::optional<std::string> muted_until;
	// True when the member holds chat.observer_everyone, so an observer in this slot chats to the players. Absent means false.
	std::optional<bool> observer_chat_everyone;

	template <class V> void Fields(V& v)
	{
		v("index", index);
		v("state", state);
		v("member", member);
		v("ready", ready);
		v("has_map", has_map);
		v("side", side);
		v("color", color);
		v("team", team);
		v("start_position", start_position);
		v("muted_until", muted_until);
		v("observer_chat_everyone", observer_chat_everyone);
	}
};

// The start data of GameStart, so a client that reconnects after the start still starts.
struct LobbyStart : WireObject
{
	int64_t match_id = 0;
	int64_t rng_seed = 0;
	Nullable<std::string> screenshot_url;

	template <class V> void Fields(V& v)
	{
		v("match_id", match_id);
		v("rng_seed", rng_seed);
		v("screenshot_url", screenshot_url);
	}
};

struct LobbyState : WireObject
{
	int64_t id = 0;
	std::string name;
	int64_t host_id = 0;
	// "custom" or "quick_match".
	std::string type;
	// "setup", "countdown", "in_game" or "complete".
	std::string state;
	// "public" or "friends".
	std::string visibility;
	bool has_password = false;
	// Whether the user who made the lobby held the twelve slot permission. An older service leaves it out.
	std::optional<bool> twelve_slots;
	MapReference map;
	std::string region;
	std::string anticheat;
	LobbySettings settings;
	Nullable<int64_t> match_id;
	// Null until the game starts.
	Nullable<LobbyStart> start;
	// The game of the host client, "generals" or "zerohour". An older service leaves it out.
	std::optional<std::string> game;
	std::string created_at;
	std::vector<LobbySlot> slots;

	template <class V> void Fields(V& v)
	{
		v("id", id);
		v("name", name);
		v("host_id", host_id);
		v("type", type);
		v("state", state);
		v("visibility", visibility);
		v("has_password", has_password);
		v("twelve_slots", twelve_slots);
		v("map", map);
		v("region", region);
		v("anticheat", anticheat);
		v("settings", settings);
		v("match_id", match_id);
		v("start", start);
		v("game", game);
		v("created_at", created_at);
		v("slots", slots);
	}
};

struct PlaylistMap : WireObject
{
	int index = 0;
	std::string name;
	std::string path;
	bool custom = false;
	int max_players = 0;

	template <class V> void Fields(V& v)
	{
		v("index", index);
		v("name", name);
		v("path", path);
		v("custom", custom);
		v("max_players", max_players);
	}
};

struct Playlist : WireObject
{
	int id = 0;
	std::string name;
	int min_players = 0;
	int desired_players = 0;
	int min_selected_maps = 0;
	bool allow_teams = false;
	Nullable<int> team_size;
	bool allow_army_selection = false;
	bool require_easy_anticheat = false;
	int64_t grace_period_s = 0;
	std::vector<PlaylistMap> maps;

	template <class V> void Fields(V& v)
	{
		v("id", id);
		v("name", name);
		v("min_players", min_players);
		v("desired_players", desired_players);
		v("min_selected_maps", min_selected_maps);
		v("allow_teams", allow_teams);
		v("team_size", team_size);
		v("allow_army_selection", allow_army_selection);
		v("require_easy_anticheat", require_easy_anticheat);
		v("grace_period_s", grace_period_s);
		v("maps", maps);
	}
};

struct TurnCredentials : WireObject
{
	std::string username;
	std::string token;

	template <class V> void Fields(V& v)
	{
		v("username", username);
		v("token", token);
	}
};


// A parent channel resolves to its default child.
struct JoinChannelRequest : WireObject
{
	static constexpr const char* METHOD = "JoinChannel";
	static constexpr bool EXPECTS_RESULT = true;

	int64_t channel_id = 0;

	template <class V> void Fields(V& v)
	{
		v("channel_id", channel_id);
	}
};

struct LeaveChannelRequest : EmptyObject
{
	static constexpr const char* METHOD = "LeaveChannel";
	static constexpr bool EXPECTS_RESULT = true;
};

struct SendMessageRequest : WireObject
{
	static constexpr const char* METHOD = "SendMessage";
	static constexpr bool EXPECTS_RESULT = true;

	// "channel:<id>", "lobby:<id>", "dm:<user id>" or "group:<id>".
	std::string channel_id;
	std::string type;
	std::string content;

	template <class V> void Fields(V& v)
	{
		v("channel_id", channel_id);
		v("type", type);
		v("content", content);
	}
};

struct SendMessageResult : WireObject
{
	std::string message_id;

	template <class V> void Fields(V& v)
	{
		v("message_id", message_id);
	}
};

// Without before, the newest messages. The messages come oldest first.
struct GetHistoryRequest : WireObject
{
	static constexpr const char* METHOD = "GetHistory";
	static constexpr bool EXPECTS_RESULT = true;

	std::string channel_id;
	std::optional<std::string> before;
	int limit = 0;

	template <class V> void Fields(V& v)
	{
		v("channel_id", channel_id);
		v("before", before);
		v("limit", limit);
	}
};

struct GetHistoryResult : WireObject
{
	std::vector<ChatMessage> messages;
	bool has_more = false;

	template <class V> void Fields(V& v)
	{
		v("messages", messages);
		v("has_more", has_more);
	}
};

struct ChannelMessageArgument : WireObject
{
	std::string channel_id;
	std::string message_id;

	template <class V> void Fields(V& v)
	{
		v("channel_id", channel_id);
		v("message_id", message_id);
	}
};

// A whole direct or group conversation.
struct ConversationArgument : WireObject
{
	std::string channel_id;

	template <class V> void Fields(V& v)
	{
		v("channel_id", channel_id);
	}
};

// Marks the whole conversation read, up to the newest message the service holds.
struct MarkReadRequest : ConversationArgument
{
	static constexpr const char* METHOD = "MarkRead";
	static constexpr bool EXPECTS_RESULT = true;
};


struct WatchLobbyListRequest : EmptyObject
{
	static constexpr const char* METHOD = "WatchLobbyList";
	static constexpr bool EXPECTS_RESULT = true;
};

struct WatchLobbyListResult : WireObject
{
	std::vector<LobbySummary> lobbies;

	template <class V> void Fields(V& v)
	{
		v("lobbies", lobbies);
	}
};

struct UnwatchLobbyListRequest : EmptyObject
{
	static constexpr const char* METHOD = "UnwatchLobbyList";
	static constexpr bool EXPECTS_RESULT = true;
};

struct CreateLobbyRequest : WireObject
{
	static constexpr const char* METHOD = "CreateLobby";
	static constexpr bool EXPECTS_RESULT = true;

	std::string name;
	MapReference map;
	int max_players = 0;
	std::string visibility;
	Nullable<std::string> password;
	int preferred_port = 0;
	LobbySettings settings;
	bool require_anticheat = false;

	template <class V> void Fields(V& v)
	{
		v("name", name);
		v("map", map);
		v("max_players", max_players);
		v("visibility", visibility);
		v("password", password);
		v("preferred_port", preferred_port);
		v("settings", settings);
		v("require_anticheat", require_anticheat);
	}
};

struct CreateLobbyResult : WireObject
{
	int64_t lobby_id = 0;
	TurnCredentials turn;

	template <class V> void Fields(V& v)
	{
		v("lobby_id", lobby_id);
		v("turn", turn);
	}
};

struct JoinLobbyRequest : WireObject
{
	static constexpr const char* METHOD = "JoinLobby";
	static constexpr bool EXPECTS_RESULT = true;

	int64_t lobby_id = 0;
	Nullable<std::string> password;
	int preferred_port = 0;
	bool has_map = false;

	template <class V> void Fields(V& v)
	{
		v("lobby_id", lobby_id);
		v("password", password);
		v("preferred_port", preferred_port);
		v("has_map", has_map);
	}
};

struct JoinLobbyResult : WireObject
{
	TurnCredentials turn;

	template <class V> void Fields(V& v)
	{
		v("turn", turn);
	}
};

struct LeaveLobbyRequest : EmptyObject
{
	static constexpr const char* METHOD = "LeaveLobby";
	static constexpr bool EXPECTS_RESULT = true;
};

struct UpdateLobbyMap : WireObject
{
	std::string name;
	std::string path;
	bool official = false;
	int max_players = 0;

	template <class V> void Fields(V& v)
	{
		v("name", name);
		v("path", path);
		v("official", official);
		v("max_players", max_players);
	}
};

struct UpdateLobbySettings : WireObject
{
	std::optional<int> starting_cash;
	std::optional<bool> limit_superweapons;
	std::optional<bool> vanilla_teams;
	std::optional<bool> allow_observers;
	std::optional<int> max_camera_height;

	template <class V> void Fields(V& v)
	{
		v("starting_cash", starting_cash);
		v("limit_superweapons", limit_superweapons);
		v("vanilla_teams", vanilla_teams);
		v("allow_observers", allow_observers);
		v("max_camera_height", max_camera_height);
	}
};

// Only the fields that are present change.
struct UpdateLobbyRequest : WireObject
{
	static constexpr const char* METHOD = "UpdateLobby";
	static constexpr bool EXPECTS_RESULT = true;

	std::optional<UpdateLobbyMap> map;
	std::optional<UpdateLobbySettings> settings;
	std::optional<std::string> visibility;
	std::optional<std::string> name;

	template <class V> void Fields(V& v)
	{
		v("map", map);
		v("settings", settings);
		v("visibility", visibility);
		v("name", name);
	}
};

// A null password removes it.
struct SetLobbyPasswordRequest : WireObject
{
	static constexpr const char* METHOD = "SetLobbyPassword";
	static constexpr bool EXPECTS_RESULT = true;

	Nullable<std::string> password;

	template <class V> void Fields(V& v)
	{
		v("password", password);
	}
};

// Only the fields that are present change. A null team removes the slot from its team.
struct UpdateMySlotRequest : WireObject
{
	static constexpr const char* METHOD = "UpdateMySlot";
	static constexpr bool EXPECTS_RESULT = true;

	std::optional<int> side;
	std::optional<int> color;
	std::optional<Nullable<int> > team;
	std::optional<int> start_position;

	template <class V> void Fields(V& v)
	{
		v("side", side);
		v("color", color);
		v("team", team);
		v("start_position", start_position);
	}
};

struct SetHasMapRequest : WireObject
{
	static constexpr const char* METHOD = "SetHasMap";
	static constexpr bool EXPECTS_RESULT = true;

	bool has_map = false;

	template <class V> void Fields(V& v)
	{
		v("has_map", has_map);
	}
};

struct RegionLatency : WireObject
{
	std::string region;
	int rtt_ms = 0;

	template <class V> void Fields(V& v)
	{
		v("region", region);
		v("rtt_ms", rtt_ms);
	}
};

// The measured round trip per beacon region. The service keeps it in the session only.
struct ReportRegionLatencyRequest : WireObject
{
	static constexpr const char* METHOD = "ReportRegionLatency";
	static constexpr bool EXPECTS_RESULT = true;

	std::vector<RegionLatency> regions;

	template <class V> void Fields(V& v)
	{
		v("regions", regions);
	}
};

// The service posts "suggests <name>" to the lobby chat for the caller, within its map suggestion limit.
struct SuggestMapRequest : WireObject
{
	static constexpr const char* METHOD = "SuggestMap";
	static constexpr bool EXPECTS_RESULT = true;

	std::string name;

	template <class V> void Fields(V& v)
	{
		v("name", name);
	}
};

struct SetReadyRequest : WireObject
{
	static constexpr const char* METHOD = "SetReady";
	static constexpr bool EXPECTS_RESULT = true;

	bool ready = false;

	template <class V> void Fields(V& v)
	{
		v("ready", ready);
	}
};

struct SetSlotStateRequest : WireObject
{
	static constexpr const char* METHOD = "SetSlotState";
	static constexpr bool EXPECTS_RESULT = true;

	int index = 0;
	std::string state;

	template <class V> void Fields(V& v)
	{
		v("index", index);
		v("state", state);
	}
};

struct SlotUpdate : WireObject
{
	int index = 0;
	std::optional<int> side;
	std::optional<int> color;
	std::optional<Nullable<int> > team;
	std::optional<int> start_position;

	template <class V> void Fields(V& v)
	{
		v("index", index);
		v("side", side);
		v("color", color);
		v("team", team);
		v("start_position", start_position);
	}
};

struct UpdateSlotsRequest : WireObject
{
	static constexpr const char* METHOD = "UpdateSlots";
	static constexpr bool EXPECTS_RESULT = true;

	std::vector<SlotUpdate> slots;

	template <class V> void Fields(V& v)
	{
		v("slots", slots);
	}
};

struct UserIdArgument : WireObject
{
	int64_t user_id = 0;

	template <class V> void Fields(V& v)
	{
		v("user_id", user_id);
	}
};

struct KickFromLobbyRequest : UserIdArgument
{
	static constexpr const char* METHOD = "KickFromLobby";
	static constexpr bool EXPECTS_RESULT = true;
};

struct BanFromLobbyRequest : UserIdArgument
{
	static constexpr const char* METHOD = "BanFromLobby";
	static constexpr bool EXPECTS_RESULT = true;
};

struct TransferLobbyHostRequest : UserIdArgument
{
	static constexpr const char* METHOD = "TransferLobbyHost";
	static constexpr bool EXPECTS_RESULT = true;
};

// Invites a mutual friend to the lobby in setup. The friend may join it without its password for 10 minutes.
struct InviteToLobbyRequest : UserIdArgument
{
	static constexpr const char* METHOD = "InviteToLobby";
	static constexpr bool EXPECTS_RESULT = true;
};

struct ForceReadyRequest : EmptyObject
{
	static constexpr const char* METHOD = "ForceReady";
	static constexpr bool EXPECTS_RESULT = true;
};

struct StartGameRequest : EmptyObject
{
	static constexpr const char* METHOD = "StartGame";
	static constexpr bool EXPECTS_RESULT = true;
};

// The service starts the gameplay checks of a match once every member has finished loading its map.
struct MatchLoadedRequest : WireObject
{
	static constexpr const char* METHOD = "MatchLoaded";
	static constexpr bool EXPECTS_RESULT = true;

	std::string match_id;

	template <class V> void Fields(V& v)
	{
		v("match_id", match_id);
	}
};

struct MatchStats : WireObject
{
	int buildings_built = 0;
	int buildings_killed = 0;
	int buildings_lost = 0;
	int units_built = 0;
	int units_killed = 0;
	int units_lost = 0;
	int64_t total_money = 0;

	template <class V> void Fields(V& v)
	{
		v("buildings_built", buildings_built);
		v("buildings_killed", buildings_killed);
		v("buildings_lost", buildings_lost);
		v("units_built", units_built);
		v("units_killed", units_killed);
		v("units_lost", units_lost);
		v("total_money", total_money);
	}
};


struct JoinQueueRequest : WireObject
{
	static constexpr const char* METHOD = "JoinQueue";
	static constexpr bool EXPECTS_RESULT = true;

	int playlist_id = 0;
	std::vector<int> map_indexes;

	template <class V> void Fields(V& v)
	{
		v("playlist_id", playlist_id);
		v("map_indexes", map_indexes);
	}
};

struct LeaveQueueRequest : EmptyObject
{
	static constexpr const char* METHOD = "LeaveQueue";
	static constexpr bool EXPECTS_RESULT = true;
};

struct WidenSearchRequest : EmptyObject
{
	static constexpr const char* METHOD = "WidenSearch";
	static constexpr bool EXPECTS_RESULT = true;
};


struct RequestSignallingRequest : WireObject
{
	static constexpr const char* METHOD = "RequestSignalling";
	static constexpr bool EXPECTS_RESULT = false;

	int64_t target_user_id = 0;
	// The attempt of the pair that failed, which moves the pair to the next step of its connection order.
	std::optional<int> failed_attempt;

	template <class V> void Fields(V& v)
	{
		v("target_user_id", target_user_id);
		v("failed_attempt", failed_attempt);
	}
};

// One measured link of the caller to a peer of the lobby, the loss and the jitter are left out when unknown.
struct LinkReport : WireObject
{
	int64_t user_id = 0;
	int32_t rtt_ms = 0;
	std::optional<double> loss_percent;
	std::optional<int32_t> jitter_ms;
	// "direct", "relay" for the relay of the plugin provider, or "turn".
	std::string transport;
	bool connected = false;

	template <class V> void Fields(V& v)
	{
		v("user_id", user_id);
		v("rtt_ms", rtt_ms);
		v("loss_percent", loss_percent);
		v("jitter_ms", jitter_ms);
		v("transport", transport);
		v("connected", connected);
	}
};

// The links of the caller while the lobby is in setup, sent every 15 s and when the bars of a link change.
struct ReportLinkHealthRequest : WireObject
{
	static constexpr const char* METHOD = "ReportLinkHealth";
	static constexpr bool EXPECTS_RESULT = false;

	std::vector<LinkReport> links;

	template <class V> void Fields(V& v)
	{
		v("links", links);
	}
};

// The transport the link of the caller to the target won on, the next race of the pair lists it first.
struct ReportPeerTransportRequest : WireObject
{
	static constexpr const char* METHOD = "ReportPeerTransport";
	static constexpr bool EXPECTS_RESULT = false;

	int64_t target_user_id = 0;
	std::string transport;

	template <class V> void Fields(V& v)
	{
		v("target_user_id", target_user_id);
		v("transport", transport);
	}
};

// The transport of the GameNetworkingSockets steps of the connection order, see section 6.6 of the protocol.
constexpr const char* GNS_TRANSPORT = "gns";

// True for a provider name that a plugin may report and use as a peer transport: 1 to 32 characters of a-z, 0-9
// and _, never the reserved gns. The same syntax holds for SetPeerTransports, StartSignalling and connection_reports.
inline bool IsPluginTransportName(const std::string& name)
{
	if (name.empty() || name.size() > 32 || name == GNS_TRANSPORT)
	{
		return false;
	}
	for (const char c : name)
	{
		if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'))
		{
			return false;
		}
	}
	return true;
}

struct SetPeerTransportsRequest : WireObject
{
	static constexpr const char* METHOD = "SetPeerTransports";
	static constexpr bool EXPECTS_RESULT = false;

	// The plugin transports this client can use for peers: the provider names its plugins report, empty for none.
	std::vector<std::string> transports;

	template <class V> void Fields(V& v)
	{
		v("transports", transports);
	}
};

// Encodes a peer payload as standard padded base64.
inline std::string EncodePeerPayload(const std::vector<uint8_t>& data)
{
	static const char* const ALPHABET = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	std::string out;
	out.reserve((data.size() + 2) / 3 * 4);
	for (size_t i = 0; i < data.size(); i += 3)
	{
		const size_t remaining = data.size() - i;
		uint32_t n = uint32_t(data[i]) << 16;
		if (remaining > 1)
		{
			n |= uint32_t(data[i + 1]) << 8;
		}
		if (remaining > 2)
		{
			n |= uint32_t(data[i + 2]);
		}
		out += ALPHABET[(n >> 18) & 63];
		out += ALPHABET[(n >> 12) & 63];
		out += remaining > 1 ? ALPHABET[(n >> 6) & 63] : '=';
		out += remaining > 2 ? ALPHABET[n & 63] : '=';
	}
	return out;
}

// Decodes standard padded base64. Returns false for any other text.
inline bool DecodePeerPayload(const std::string& text, std::vector<uint8_t>& data)
{
	data.clear();
	if (text.size() % 4 != 0)
	{
		return false;
	}
	data.reserve(text.size() / 4 * 3);
	for (size_t i = 0; i < text.size(); i += 4)
	{
		const bool bLast = i + 4 == text.size();
		uint32_t n = 0;
		int padding = 0;
		for (size_t j = 0; j < 4; ++j)
		{
			const char c = text[i + j];
			int value = -1;
			if (c >= 'A' && c <= 'Z')
			{
				value = c - 'A';
			}
			else if (c >= 'a' && c <= 'z')
			{
				value = c - 'a' + 26;
			}
			else if (c >= '0' && c <= '9')
			{
				value = c - '0' + 52;
			}
			else if (c == '+')
			{
				value = 62;
			}
			else if (c == '/')
			{
				value = 63;
			}
			else if (c == '=' && bLast && j >= 2)
			{
				value = 0;
				++padding;
			}
			if (value < 0 || (padding > 0 && c != '='))
			{
				data.clear();
				return false;
			}
			n = (n << 6) | uint32_t(value);
		}
		data.push_back(uint8_t(n >> 16));
		if (padding < 2)
		{
			data.push_back(uint8_t(n >> 8));
		}
		if (padding < 1)
		{
			data.push_back(uint8_t(n));
		}
	}
	return true;
}

// Payloads are base64 strings.
struct PeerPayloadRequest : WireObject
{
	int64_t to = 0;
	std::string payload;

	template <class V> void Fields(V& v)
	{
		v("to", to);
		v("payload", payload);
	}
};

struct SignalRequest : PeerPayloadRequest
{
	static constexpr const char* METHOD = "Signal";
	static constexpr bool EXPECTS_RESULT = false;
};

struct BeginMeshCheckRequest : EmptyObject
{
	static constexpr const char* METHOD = "BeginMeshCheck";
	static constexpr bool EXPECTS_RESULT = true;
};

struct MeshCheckResponseRequest : WireObject
{
	static constexpr const char* METHOD = "MeshCheckResponse";
	static constexpr bool EXPECTS_RESULT = false;

	int64_t mesh_check_id = 0;
	int attempt = 0;
	std::vector<int64_t> connected;
	std::vector<int64_t> connecting;
	// The peers that this client and the peer each hold the key of, which a service gating the start on keys counts as connected.
	std::vector<int64_t> keyed;

	template <class V> void Fields(V& v)
	{
		v("mesh_check_id", mesh_check_id);
		v("attempt", attempt);
		v("connected", connected);
		v("connecting", connecting);
		v("keyed", keyed);
	}
};

struct ContentProbeResponseRequest : WireObject
{
	static constexpr const char* METHOD = "ContentProbeResponse";
	static constexpr bool EXPECTS_RESULT = false;

	std::string probe_id;
	std::string hash;

	template <class V> void Fields(V& v)
	{
		v("probe_id", probe_id);
		v("hash", hash);
	}
};

struct ProbeResponseRequest : WireObject
{
	static constexpr const char* METHOD = "ProbeResponse";
	static constexpr bool EXPECTS_RESULT = false;

	std::string probe_id;

	template <class V> void Fields(V& v)
	{
		v("probe_id", probe_id);
	}
};

struct ScannedModule : WireObject
{
	std::string path;
	int64_t size = 0;

	template <class V> void Fields(V& v)
	{
		v("path", path);
		v("size", size);
	}
};

struct ModuleScanResponseRequest : WireObject
{
	static constexpr const char* METHOD = "ModuleScanResponse";
	static constexpr bool EXPECTS_RESULT = false;

	std::string scan_id;
	std::vector<ScannedModule> modules;

	template <class V> void Fields(V& v)
	{
		v("scan_id", scan_id);
		v("modules", modules);
	}
};


struct ChannelInfo : WireObject
{
	int64_t id = 0;
	std::string name;
	// Null for a top level channel.
	Nullable<int64_t> parent_id;
	bool show_all_matches = false;
	// A player who is not staff posts at most once per this many seconds. Absent while slow mode is off.
	std::optional<int64_t> slow_mode_s;
	// True while only staff may post. Absent while the room is open.
	std::optional<bool> locked;
	// "generals" or "zerohour" for a room of one game, absent for a room of both.
	std::optional<std::string> game;

	template <class V> void Fields(V& v)
	{
		v("id", id);
		v("name", name);
		v("parent_id", parent_id);
		v("show_all_matches", show_all_matches);
		v("slow_mode_s", slow_mode_s);
		v("locked", locked);
		v("game", game);
	}
};

// Applies to channel chat only.
struct ChatRate : WireObject
{
	int messages = 0;
	int64_t window_s = 0;

	template <class V> void Fields(V& v)
	{
		v("messages", messages);
		v("window_s", window_s);
	}
};

struct SessionLimits : WireObject
{
	int chat_max_length = 0;
	ChatRate chat_rate;
	int name_min_length = 0;
	int name_max_length = 0;
	int group_max_members = 0;
	// The most users one message mentions. Absent from a service without mentions.
	std::optional<int> mention_max;

	template <class V> void Fields(V& v)
	{
		v("chat_max_length", chat_max_length);
		v("chat_rate", chat_rate);
		v("name_min_length", name_min_length);
		v("name_max_length", name_max_length);
		v("group_max_members", group_max_members);
		v("mention_max", mention_max);
	}
};

// A UDP echo beacon of a region that the client measures its round trip to.
struct PingBeacon : WireObject
{
	std::string region;
	std::string host;
	int port = 0;

	template <class V> void Fields(V& v)
	{
		v("region", region);
		v("host", host);
		v("port", port);
	}
};

// Always the first event of a connection.
struct ReadyEvent : WireObject
{
	static constexpr const char* EVENT = "Ready";

	int protocol_version = 0;
	// "game", "launcher" or "chat".
	std::string session_type;
	Member user;
	std::vector<std::string> permissions;
	// The client features switched on for this player, for example stats_exporter and observer.
	std::optional<std::vector<std::string> > features;
	// The revision of the chat filter list, GET /api/v1/chat/filter.
	std::optional<std::string> chat_filter_revision;
	// The beacons the client pings. An empty list or an older service that leaves it out means no measurement.
	std::optional<std::vector<PingBeacon> > ping_beacons;
	BadgeMap badges;
	std::vector<ChannelInfo> channels;
	SessionLimits limits;

	template <class V> void Fields(V& v)
	{
		v("protocol_version", protocol_version);
		v("session_type", session_type);
		v("user", user);
		v("permissions", permissions);
		v("features", features);
		v("chat_filter_revision", chat_filter_revision);
		v("ping_beacons", ping_beacons);
		v("badges", badges);
		v("channels", channels);
		v("limits", limits);
	}
};

// The chat filter list changed. A client that holds another revision fetches it again past any HTTP cache.
struct ChatFilterUpdateEvent : WireObject
{
	static constexpr const char* EVENT = "ChatFilterUpdate";

	std::string revision;

	template <class V> void Fields(V& v)
	{
		v("revision", revision);
	}
};

// Carries the full badge set.
struct BadgesUpdateEvent : WireObject
{
	static constexpr const char* EVENT = "BadgesUpdate";

	BadgeMap badges;

	template <class V> void Fields(V& v)
	{
		v("badges", badges);
	}
};

// Carries the full feature list whenever it changes.
struct FeaturesUpdateEvent : WireObject
{
	static constexpr const char* EVENT = "FeaturesUpdate";

	std::vector<std::string> features;

	template <class V> void Fields(V& v)
	{
		v("features", features);
	}
};

// Carries the full permission list whenever a role change alters it, Ready only sends it at sign-in.
struct PermissionsUpdateEvent : WireObject
{
	static constexpr const char* EVENT = "PermissionsUpdate";

	std::vector<std::string> permissions;

	template <class V> void Fields(V& v)
	{
		v("permissions", permissions);
	}
};

// Staff changed the message of the day. The text is formatted as GET /api/v1/config serves it, absent for an empty message.
struct MotdUpdateEvent : WireObject
{
	static constexpr const char* EVENT = "MotdUpdate";

	std::optional<std::string> motd;

	template <class V> void Fields(V& v)
	{
		v("motd", motd);
	}
};

// Staff changed the rooms. The list and its order are those of Ready.
// A session in a disabled room then gets ChannelMembers of its new room without ChannelHistory.
struct ChannelsUpdateEvent : WireObject
{
	static constexpr const char* EVENT = "ChannelsUpdate";

	std::vector<ChannelInfo> channels;

	template <class V> void Fields(V& v)
	{
		v("channels", channels);
	}
};

// A close record follows for kick and ban.
struct ModerationNoticeEvent : WireObject
{
	static constexpr const char* EVENT = "ModerationNotice";

	// "kick", "ban", "mute", "unmute" or "warn". An unmute lifts a mute early, a natural expiry sends nothing.
	// A warning restricts nothing and arrives again at every sign-in until AcknowledgeWarning names its sanction_id.
	std::string action;
	// Absent when staff gave no reason.
	std::optional<std::string> reason;
	std::optional<std::string> expires_at;
	// Present only for a warning.
	std::optional<int64_t> sanction_id;
	// Present only for a mute in one chat room, which leaves every other chat open.
	std::optional<std::string> channel_id;

	template <class V> void Fields(V& v)
	{
		v("action", action);
		v("reason", reason);
		v("expires_at", expires_at);
		v("sanction_id", sanction_id);
		v("channel_id", channel_id);
	}
};

struct AcknowledgeWarningRequest : WireObject
{
	static constexpr const char* METHOD = "AcknowledgeWarning";
	static constexpr bool EXPECTS_RESULT = true;

	int64_t sanction_id = 0;

	template <class V> void Fields(V& v)
	{
		v("sanction_id", sanction_id);
	}
};

// Staff decided a report of the local player. It never names the reported player or the sanction, and it is sent once,
// live, so a player who is offline at the decision only sees it in GET /api/v1/me/reports.
struct ReportOutcomeEvent : WireObject
{
	static constexpr const char* EVENT = "ReportOutcome";

	int64_t report_id = 0;
	std::string category;
	std::string reported_at;
	// "action_taken" or "no_action".
	std::string outcome;
	std::string decided_at;

	template <class V> void Fields(V& v)
	{
		v("report_id", report_id);
		v("category", category);
		v("reported_at", reported_at);
		v("outcome", outcome);
		v("decided_at", decided_at);
	}
};

// A planned handover to another service copy. A server.switching close follows.
struct ServerSwitchingEvent : WireObject
{
	static constexpr const char* EVENT = "ServerSwitching";

	int64_t retry_after_ms = 0;

	template <class V> void Fields(V& v)
	{
		v("retry_after_ms", retry_after_ms);
	}
};


// The full member list, on join and after every reconnect. channel_id is the channel actually joined.
struct ChannelMembersEvent : WireObject
{
	static constexpr const char* EVENT = "ChannelMembers";

	int64_t channel_id = 0;
	std::vector<Member> members;
	// A snapshot in parts numbers them from 0 and sets more on every part except the last, while a whole snapshot leaves both out.
	std::optional<int> part;
	std::optional<bool> more;

	template <class V> void Fields(V& v)
	{
		v("channel_id", channel_id);
		v("members", members);
		v("part", part);
		v("more", more);
	}

	void Append(const ChannelMembersEvent& next)
	{
		members.insert(members.end(), next.members.begin(), next.members.end());
	}
};

// Follows ChannelMembers with the last messages, oldest first.
struct ChannelHistoryEvent : WireObject
{
	static constexpr const char* EVENT = "ChannelHistory";

	std::string channel_id;
	std::vector<ChatMessage> messages;
	bool has_more = false;

	template <class V> void Fields(V& v)
	{
		v("channel_id", channel_id);
		v("messages", messages);
		v("has_more", has_more);
	}
};

struct MemberAddEvent : WireObject
{
	static constexpr const char* EVENT = "MemberAdd";

	std::string channel_id;
	Member member;

	template <class V> void Fields(V& v)
	{
		v("channel_id", channel_id);
		v("member", member);
	}
};

struct MemberRemoveEvent : WireObject
{
	static constexpr const char* EVENT = "MemberRemove";

	std::string channel_id;
	int64_t user_id = 0;

	template <class V> void Fields(V& v)
	{
		v("channel_id", channel_id);
		v("user_id", user_id);
	}
};

struct MemberUpdateEvent : WireObject
{
	static constexpr const char* EVENT = "MemberUpdate";

	Member member;

	template <class V> void Fields(V& v)
	{
		v("member", member);
	}
};

struct MessageCreateEvent : ChatMessage
{
	static constexpr const char* EVENT = "MessageCreate";
};

// A channel message mentioned the user while none of the connections of the user was in that channel.
struct MentionCreateEvent : WireObject
{
	static constexpr const char* EVENT = "MentionCreate";

	std::string channel_id;
	ChatMessage message;

	template <class V> void Fields(V& v)
	{
		v("channel_id", channel_id);
		v("message", message);
	}
};

// Staff deleted the message. Sent to everyone who received it.
struct MessageDeleteEvent : ChannelMessageArgument
{
	static constexpr const char* EVENT = "MessageDelete";
};

// The English text of a channel, lobby or match line in another language. Only staff who may read the chat logs receive it.
// A match line has no id the game knows, so author_id and content identify it.
struct MessageTranslationEvent : WireObject
{
	static constexpr const char* EVENT = "MessageTranslation";

	std::string channel_id;
	std::string message_id;
	int64_t author_id = 0;
	std::string content;
	std::string language;
	std::string translation;

	template <class V> void Fields(V& v)
	{
		v("channel_id", channel_id);
		v("message_id", message_id);
		v("author_id", author_id);
		v("content", content);
		v("language", language);
		v("translation", translation);
	}
};

struct Conversation : WireObject
{
	// "dm:<user id>" or "group:<id>".
	std::string channel_id;
	int unread = 0;
	// Null for a group or a friend with no messages yet.
	Nullable<ChatMessage> last;
	// The other user of a dm: conversation, left out for a group.
	std::optional<Member> peer;
	// The start of the friendship, sent for a dm: conversation with no messages.
	std::optional<std::string> since;

	// The time the conversation sorts by: its newest message, else the start of the friendship.
	std::string Activity() const
	{
		return !last.isNull ? last.value.created_at : since.value_or(std::string());
	}

	template <class V> void Fields(V& v)
	{
		v("channel_id", channel_id);
		v("unread", unread);
		v("last", last);
		v("peer", peer);
		v("since", since);
	}
};

// The snapshot after Friends, newest activity first.
struct ConversationsEvent : WireObject
{
	static constexpr const char* EVENT = "Conversations";

	std::vector<Conversation> conversations;
	std::vector<Group> groups;
	// Open clan invites of the user, left out by a service without clans.
	std::optional<std::vector<GroupInvite> > invites;
	// A snapshot in parts numbers them from 0 and sets more on every part except the last, while a whole snapshot leaves both out.
	std::optional<int> part;
	std::optional<bool> more;

	template <class V> void Fields(V& v)
	{
		v("conversations", conversations);
		v("groups", groups);
		v("invites", invites);
		v("part", part);
		v("more", more);
	}

	void Append(const ConversationsEvent& next)
	{
		conversations.insert(conversations.end(), next.conversations.begin(), next.conversations.end());
		groups.insert(groups.end(), next.groups.begin(), next.groups.end());
		if (next.invites.has_value())
		{
			if (!invites.has_value())
			{
				invites.emplace();
			}
			invites->insert(invites->end(), next.invites->begin(), next.invites->end());
		}
	}
};

// The conversation was read on another connection of the user.
struct ReadMarkerEvent : ConversationArgument
{
	static constexpr const char* EVENT = "ReadMarker";
};

struct GroupArgument : WireObject
{
	Group group;

	template <class V> void Fields(V& v)
	{
		v("group", group);
	}
};

struct GroupCreateEvent : GroupArgument
{
	static constexpr const char* EVENT = "GroupCreate";
};

struct GroupUpdateEvent : GroupArgument
{
	static constexpr const char* EVENT = "GroupUpdate";
};

struct GroupRemovedEvent : WireObject
{
	static constexpr const char* EVENT = "GroupRemoved";

	int64_t group_id = 0;
	// "left" or "removed".
	std::string reason;

	template <class V> void Fields(V& v)
	{
		v("group_id", group_id);
		v("reason", reason);
	}
};

struct GroupInviteCreateEvent : WireObject
{
	static constexpr const char* EVENT = "GroupInviteCreate";

	GroupInvite invite;

	template <class V> void Fields(V& v)
	{
		v("invite", invite);
	}
};

struct GroupInviteRemoveEvent : WireObject
{
	static constexpr const char* EVENT = "GroupInviteRemove";

	int64_t group_id = 0;
	// "accepted", "declined", "revoked" or "expired".
	std::string reason;

	template <class V> void Fields(V& v)
	{
		v("group_id", group_id);
		v("reason", reason);
	}
};


struct LobbyListUpsertEvent : WireObject
{
	static constexpr const char* EVENT = "LobbyListUpsert";

	LobbySummary lobby;

	template <class V> void Fields(V& v)
	{
		v("lobby", lobby);
	}
};

struct LobbyListRemoveEvent : WireObject
{
	static constexpr const char* EVENT = "LobbyListRemove";

	int64_t lobby_id = 0;

	template <class V> void Fields(V& v)
	{
		v("lobby_id", lobby_id);
	}
};

// The full lobby state after every change.
struct LobbyStateEvent : WireObject
{
	static constexpr const char* EVENT = "LobbyState";

	LobbyState lobby;

	template <class V> void Fields(V& v)
	{
		v("lobby", lobby);
	}
};

struct LobbyLeftEvent : WireObject
{
	static constexpr const char* EVENT = "LobbyLeft";

	int64_t lobby_id = 0;
	// "left", "kicked" or "closed".
	std::string reason;

	template <class V> void Fields(V& v)
	{
		v("lobby_id", lobby_id);
		v("reason", reason);
	}
};

// A moderator muted or unmuted a member of the lobby, also during its match.
struct LobbyMemberMuteEvent : WireObject
{
	static constexpr const char* EVENT = "LobbyMemberMute";

	int64_t lobby_id = 0;
	int64_t user_id = 0;
	// Absent when the member is not muted.
	std::optional<std::string> muted_until;

	template <class V> void Fields(V& v)
	{
		v("lobby_id", lobby_id);
		v("user_id", user_id);
		v("muted_until", muted_until);
	}
};

// The worse direction of a link of a player to another, as the service rates it.
struct PlayerLink : WireObject
{
	int64_t user_id = 0;
	int32_t bars = 0;
	int32_t rtt_ms = 0;
	std::optional<double> loss_percent;
	std::optional<int32_t> jitter_ms;
	std::string transport;
	bool connected = false;

	template <class V> void Fields(V& v)
	{
		v("user_id", user_id);
		v("bars", bars);
		v("rtt_ms", rtt_ms);
		v("loss_percent", loss_percent);
		v("jitter_ms", jitter_ms);
		v("transport", transport);
		v("connected", connected);
	}
};

// bars is 0 when a link of the player is not connected, else 1..5 for the worst link.
struct PlayerHealth : WireObject
{
	int64_t user_id = 0;
	int32_t bars = 0;
	bool relayed = false;
	std::vector<PlayerLink> links;

	template <class V> void Fields(V& v)
	{
		v("user_id", user_id);
		v("bars", bars);
		v("relayed", relayed);
		v("links", links);
	}
};

// The overall connection health of every player of the lobby, sent when a bucket changes and about every 15 s otherwise.
struct LobbyHealthEvent : WireObject
{
	static constexpr const char* EVENT = "LobbyHealth";

	int64_t lobby_id = 0;
	std::vector<PlayerHealth> players;

	template <class V> void Fields(V& v)
	{
		v("lobby_id", lobby_id);
		v("players", players);
	}
};

struct CountdownStartedEvent : WireObject
{
	static constexpr const char* EVENT = "CountdownStarted";

	int64_t lobby_id = 0;
	int64_t duration_s = 0;

	template <class V> void Fields(V& v)
	{
		v("lobby_id", lobby_id);
		v("duration_s", duration_s);
	}
};

struct CountdownCancelledEvent : WireObject
{
	static constexpr const char* EVENT = "CountdownCancelled";

	int64_t lobby_id = 0;
	// "player_not_ready", "mesh_incomplete", "player_left" or "settings_changed".
	std::string reason;
	std::optional<std::vector<int64_t> > missing;

	template <class V> void Fields(V& v)
	{
		v("lobby_id", lobby_id);
		v("reason", reason);
		v("missing", missing);
	}
};

struct GameStartEvent : WireObject
{
	static constexpr const char* EVENT = "GameStart";

	int64_t lobby_id = 0;
	int64_t match_id = 0;
	int64_t rng_seed = 0;
	Nullable<std::string> screenshot_url;

	template <class V> void Fields(V& v)
	{
		v("lobby_id", lobby_id);
		v("match_id", match_id);
		v("rng_seed", rng_seed);
		v("screenshot_url", screenshot_url);
	}
};


struct MatchmakingStatusEvent : WireObject
{
	static constexpr const char* EVENT = "MatchmakingStatus";

	std::string code;
	nlohmann::json params = nlohmann::json::object();

	template <class V> void Fields(V& v)
	{
		v("code", code);
		v("params", params);
	}
};

// The client joins the lobby with JoinLobby within 45 seconds.
struct MatchFoundEvent : WireObject
{
	static constexpr const char* EVENT = "MatchFound";

	int64_t lobby_id = 0;
	MapReference map;
	int players = 0;

	template <class V> void Fields(V& v)
	{
		v("lobby_id", lobby_id);
		v("map", map);
		v("players", players);
	}
};

// The mesh check has countdown_s 0, the start countdown sets both.
struct MatchSetupProgressEvent : WireObject
{
	static constexpr const char* EVENT = "MatchSetupProgress";

	int64_t timeout_s = 0;
	int64_t countdown_s = 0;

	template <class V> void Fields(V& v)
	{
		v("timeout_s", timeout_s);
		v("countdown_s", countdown_s);
	}
};

struct MatchStartEvent : WireObject
{
	static constexpr const char* EVENT = "MatchStart";

	int64_t lobby_id = 0;

	template <class V> void Fields(V& v)
	{
		v("lobby_id", lobby_id);
	}
};

struct MatchRequeueEvent : WireObject
{
	static constexpr const char* EVENT = "MatchRequeue";

	// "player_left", "lobby_gone", "mesh_incomplete", "join_timeout" or "setup_failed".
	std::string reason;

	template <class V> void Fields(V& v)
	{
		v("reason", reason);
	}
};


// "offline", "menu", "channel", "lobby", "matchmaking" or "in_game", in this environment only.
// channel_id is the channel the user is in, null when in none.
struct FriendEntry : Member
{
	bool online = false;
	std::string activity;
	Nullable<int64_t> channel_id;

	// The status of an online friend comes in Member::status, a missing one reads as online.
	template <class V> void Fields(V& v)
	{
		Member::Fields(v);
		v("online", online);
		v("activity", activity);
		v("channel_id", channel_id);
	}
};

// The snapshot after Ready.
struct FriendsEvent : WireObject
{
	static constexpr const char* EVENT = "Friends";

	std::vector<FriendEntry> friends;
	std::vector<Member> incoming;
	std::vector<Member> outgoing;
	std::vector<Member> blocked;
	// A snapshot in parts numbers them from 0 and sets more on every part except the last, while a whole snapshot leaves both out.
	std::optional<int> part;
	std::optional<bool> more;

	template <class V> void Fields(V& v)
	{
		v("friends", friends);
		v("incoming", incoming);
		v("outgoing", outgoing);
		v("blocked", blocked);
		v("part", part);
		v("more", more);
	}

	void Append(const FriendsEvent& next)
	{
		friends.insert(friends.end(), next.friends.begin(), next.friends.end());
		incoming.insert(incoming.end(), next.incoming.begin(), next.incoming.end());
		outgoing.insert(outgoing.end(), next.outgoing.begin(), next.outgoing.end());
		blocked.insert(blocked.end(), next.blocked.begin(), next.blocked.end());
	}
};

struct FriendRequestReceivedEvent : WireObject
{
	static constexpr const char* EVENT = "FriendRequestReceived";

	Member from;

	template <class V> void Fields(V& v)
	{
		v("from", from);
	}
};

struct FriendRequestAcceptedEvent : WireObject
{
	static constexpr const char* EVENT = "FriendRequestAccepted";

	Member by;

	template <class V> void Fields(V& v)
	{
		v("by", by);
	}
};

struct FriendRemovedEvent : UserIdArgument
{
	static constexpr const char* EVENT = "FriendRemoved";
};

struct FriendPresenceEvent : WireObject
{
	static constexpr const char* EVENT = "FriendPresence";

	int64_t user_id = 0;
	bool online = false;
	std::vector<std::string> clients;
	std::string activity;
	Nullable<int64_t> channel_id;
	std::optional<std::string> status;

	template <class V> void Fields(V& v)
	{
		v("user_id", user_id);
		v("online", online);
		v("clients", clients);
		v("activity", activity);
		v("channel_id", channel_id);
		v("status", status);
	}
};

// A friend invited the local player to their lobby. anticheat is "none", "go_integrated" or "easy_anticheat".
struct LobbyInviteEvent : WireObject
{
	static constexpr const char* EVENT = "LobbyInvite";

	std::string invite_id;
	int64_t from_user_id = 0;
	std::string from_name;
	int64_t lobby_id = 0;
	std::string lobby_name;
	std::string map_name;
	int players = 0;
	int max_players = 0;
	std::string anticheat;
	std::string expires_at;

	template <class V> void Fields(V& v)
	{
		v("invite_id", invite_id);
		v("from_user_id", from_user_id);
		v("from_name", from_name);
		v("lobby_id", lobby_id);
		v("lobby_name", lobby_name);
		v("map_name", map_name);
		v("players", players);
		v("max_players", max_players);
		v("anticheat", anticheat);
		v("expires_at", expires_at);
	}
};

// status is "online", "idle", "do_not_disturb" or "invisible". The service keeps it in memory per user.
struct SetPresenceStatusRequest : WireObject
{
	static constexpr const char* METHOD = "SetPresenceStatus";
	static constexpr bool EXPECTS_RESULT = true;

	std::string status;

	template <class V> void Fields(V& v)
	{
		v("status", status);
	}
};


// One link a pair races in a step of the connection order.
struct SignallingCandidate : WireObject
{
	std::string transport;
	bool relay = false;

	template <class V> void Fields(V& v)
	{
		v("transport", transport);
		v("relay", relay);
	}
};

struct StartSignallingEvent : WireObject
{
	static constexpr const char* EVENT = "StartSignalling";

	int64_t lobby_id = 0;
	int64_t user_id = 0;
	int preferred_port = 0;
	std::string middleware_id;
	// The step of the connection order, see section 6.6 of the protocol. Every StartSignalling carries all four.
	int attempt = 0;
	// "gns" or the plugin transport both peers listed in SetPeerTransports.
	std::string transport;
	// True when GameNetworkingSockets may use the TURN servers.
	bool relay = false;
	// Seconds the client tries the step before it reports the attempt failed, 0 for no limit.
	int timeout_s = 0;
	// The links of a race step in the order the pair tries them, the first one repeats transport and relay. Absent for a single link.
	std::optional<std::vector<SignallingCandidate>> candidates;

	template <class V> void Fields(V& v)
	{
		v("lobby_id", lobby_id);
		v("user_id", user_id);
		v("preferred_port", preferred_port);
		v("middleware_id", middleware_id);
		v("attempt", attempt);
		v("transport", transport);
		v("relay", relay);
		v("timeout_s", timeout_s);
		v("candidates", candidates);
	}
};

// The step of the connection order that a StartSignalling names, see section 6.6 of the protocol.
struct ConnectionStep
{
	// 0 for an invalid step, which a client treats as a malformed StartSignalling.
	int attempt = 0;
	// "gns" or the provider name of a plugin transport.
	std::string transport;
	bool relay = false;
	int timeoutS = 0;
	// Every link of the step, the first one is transport and relay.
	std::vector<SignallingCandidate> candidates;

	bool IsValid() const
	{
		return attempt > 0;
	}

	bool IsPlugin() const
	{
		return IsValid() && transport != GNS_TRANSPORT;
	}
};

// A StartSignalling with an attempt below 1 or a transport or candidate that is neither gns nor a plugin transport name gives an invalid step.
inline ConnectionStep ConnectionStepOf(const StartSignallingEvent& event)
{
	ConnectionStep step;
	if (event.attempt <= 0 || (event.transport != GNS_TRANSPORT && !IsPluginTransportName(event.transport)))
	{
		return step;
	}
	step.attempt = event.attempt;
	step.transport = event.transport;
	step.relay = event.relay;
	step.timeoutS = event.timeout_s > 0 ? event.timeout_s : 0;
	if (!event.candidates.has_value() || event.candidates->empty())
	{
		SignallingCandidate only;
		only.transport = event.transport;
		only.relay = event.relay;
		step.candidates.push_back(only);
		return step;
	}
	for (const SignallingCandidate& candidate : *event.candidates)
	{
		if (candidate.transport != GNS_TRANSPORT && !IsPluginTransportName(candidate.transport))
		{
			return ConnectionStep();
		}
	}
	step.candidates = *event.candidates;
	return step;
}

// Watches the attempt of a timed step and reports it failed at most once.
class StepAttemptWatch
{
public:
	// A step without a time limit is never watched.
	void Begin(const ConnectionStep& step, int64_t nowMs)
	{
		*this = StepAttemptWatch();
		if (step.IsValid() && step.timeoutS > 0)
		{
			m_attempt = step.attempt;
			m_deadlineMs = nowMs + static_cast<int64_t>(step.timeoutS) * 1000;
		}
	}

	// True while the watched attempt has not connected.
	bool IsOpen() const
	{
		return m_attempt > 0 && !m_connected;
	}

	void MarkConnected()
	{
		m_connected = true;
	}

	// True once, when the open attempt ends before it connects.
	bool TakeFailure()
	{
		if (!IsOpen() || m_reported)
		{
			return false;
		}
		m_reported = true;
		return true;
	}

	// True once, when the open attempt reaches its time limit.
	bool TakeTimeout(int64_t nowMs)
	{
		if (!IsOpen() || m_reported || nowMs < m_deadlineMs)
		{
			return false;
		}
		m_reported = true;
		return true;
	}

	bool IsReported() const
	{
		return m_reported;
	}

	int Attempt() const
	{
		return m_attempt;
	}

private:
	int m_attempt = 0;
	int64_t m_deadlineMs = 0;
	bool m_connected = false;
	bool m_reported = false;
};

// Holds the anti-cheat messages for each peer until the pair connects, see section 6.6 of the protocol.
class AnticheatHoldQueue
{
public:
	static constexpr size_t MAX_MESSAGES = 64;
	// RegisterPeer gives a new peer 120 seconds to send its first message.
	static constexpr int64_t MAX_AGE_MS = 120000;

	// Returns true when the queue of the peer was full and the new message was dropped, the first messages hold the anticheat handshake.
	bool Push(int64_t userID, std::vector<uint8_t> message, int64_t nowMs)
	{
		std::deque<Held>& held = m_held[userID];
		DropExpired(held, nowMs);
		if (held.size() >= MAX_MESSAGES)
		{
			return true;
		}
		held.push_back(Held{ std::move(message), nowMs });
		return false;
	}

	// Returns the messages of the peer that are not too old, oldest first, and forgets the peer.
	std::vector<std::vector<uint8_t>> Take(int64_t userID, int64_t nowMs)
	{
		std::vector<std::vector<uint8_t>> messages;
		auto it = m_held.find(userID);
		if (it == m_held.end())
		{
			return messages;
		}
		DropExpired(it->second, nowMs);
		messages.reserve(it->second.size());
		for (Held& held : it->second)
		{
			messages.push_back(std::move(held.message));
		}
		m_held.erase(it);
		return messages;
	}

	void Clear(int64_t userID)
	{
		m_held.erase(userID);
	}

	void ClearAll()
	{
		m_held.clear();
	}

	size_t Count(int64_t userID) const
	{
		auto it = m_held.find(userID);
		return it != m_held.end() ? it->second.size() : 0;
	}

private:
	struct Held
	{
		std::vector<uint8_t> message;
		int64_t heldSinceMs = 0;
	};

	static void DropExpired(std::deque<Held>& held, int64_t nowMs)
	{
		while (!held.empty() && nowMs - held.front().heldSinceMs > MAX_AGE_MS)
		{
			held.pop_front();
		}
	}

	std::map<int64_t, std::deque<Held>> m_held;
};

struct DisconnectPeerEvent : WireObject
{
	static constexpr const char* EVENT = "DisconnectPeer";

	int64_t lobby_id = 0;
	int64_t user_id = 0;

	template <class V> void Fields(V& v)
	{
		v("lobby_id", lobby_id);
		v("user_id", user_id);
	}
};

// The service sets from to the authenticated sender.
struct PeerPayloadEvent : WireObject
{
	int64_t from = 0;
	std::string payload;

	template <class V> void Fields(V& v)
	{
		v("from", from);
		v("payload", payload);
	}
};

struct SignalEvent : PeerPayloadEvent
{
	static constexpr const char* EVENT = "Signal";
};

struct MeshCheckRequestEvent : WireObject
{
	static constexpr const char* EVENT = "MeshCheckRequest";

	int64_t mesh_check_id = 0;
	int attempt = 0;

	template <class V> void Fields(V& v)
	{
		v("mesh_check_id", mesh_check_id);
		v("attempt", attempt);
	}
};

struct MeshLink : WireObject
{
	int64_t source_user_id = 0;
	int64_t target_user_id = 0;

	template <class V> void Fields(V& v)
	{
		v("source_user_id", source_user_id);
		v("target_user_id", target_user_id);
	}
};

struct MeshCheckResultEvent : WireObject
{
	static constexpr const char* EVENT = "MeshCheckResult";

	int64_t mesh_check_id = 0;
	int attempt = 0;
	bool complete = false;
	std::string reason;
	std::vector<MeshLink> missing;

	template <class V> void Fields(V& v)
	{
		v("mesh_check_id", mesh_check_id);
		v("attempt", attempt);
		v("complete", complete);
		v("reason", reason);
		v("missing", missing);
	}
};

struct AnticheatPeerArgument : WireObject
{
	int64_t user_id = 0;
	std::string middleware_id;

	template <class V> void Fields(V& v)
	{
		v("user_id", user_id);
		v("middleware_id", middleware_id);
	}
};

struct AnticheatRegisterEvent : AnticheatPeerArgument
{
	static constexpr const char* EVENT = "AnticheatRegister";
};

struct AnticheatDeregisterEvent : AnticheatPeerArgument
{
	static constexpr const char* EVENT = "AnticheatDeregister";
};

struct ProbeRequestEvent : WireObject
{
	static constexpr const char* EVENT = "ProbeRequest";

	std::string probe_id;
	std::string url;
	std::optional<std::map<std::string, std::string> > fields;

	template <class V> void Fields(V& v)
	{
		v("probe_id", probe_id);
		v("url", url);
		v("fields", fields);
	}
};

struct ContentProbeSelector : WireObject
{
	std::string table;
	int part = 0;
	int parts = 1;

	template <class V> void Fields(V& v)
	{
		v("table", table);
		v("part", part);
		v("parts", parts);
	}
};

struct ContentProbeRequestEvent : WireObject
{
	static constexpr const char* EVENT = "ContentProbeRequest";

	std::string probe_id;
	std::string nonce;
	ContentProbeSelector selector;

	template <class V> void Fields(V& v)
	{
		v("probe_id", probe_id);
		v("nonce", nonce);
		v("selector", selector);
	}
};

struct ModuleScanRequestEvent : WireObject
{
	static constexpr const char* EVENT = "ModuleScanRequest";

	std::string scan_id;

	template <class V> void Fields(V& v)
	{
		v("scan_id", scan_id);
	}
};

// The client sends this header at connect so the service may split a snapshot into parts.
constexpr const char* JOINS_SNAPSHOT_PARTS_HEADER = "X-GenOnline-Chunked-Snapshots: 1";

// Joins the parts of a snapshot event because a snapshot list has no size limit and the service sends a long one in several events.
template <class E>
class SnapshotJoiner
{
public:
	// Returns the whole snapshot once its last part arrives and drops one with a missing part, since it would show fewer entries than the service holds.
	const E* Offer(const E& part)
	{
		const int index = part.part.value_or(0);
		if (index == 0)
		{
			m_whole = part;
			m_next = 1;
		}
		else if (index == m_next)
		{
			m_whole.Append(part);
			++m_next;
		}
		else
		{
			m_next = -1;
			return nullptr;
		}

		if (part.more.value_or(false))
		{
			return nullptr;
		}
		m_next = -1;
		return &m_whole;
	}

private:
	E m_whole;
	int m_next = -1;
};

} // namespace GenOnlineRealtime
