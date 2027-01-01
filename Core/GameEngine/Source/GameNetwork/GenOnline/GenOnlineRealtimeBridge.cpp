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

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameNetwork/GenOnline/GenOnlineRealtimeBridge.h"
#include "GameNetwork/GenOnline/Realtime/RealtimeMatchmaking.h"
#include "GameNetwork/GenOnline/Realtime/RealtimeBadges.h"
#include "GameNetwork/GenOnline/Realtime/RealtimeNoticeText.h"
#include "GameNetwork/GenOnline/Realtime/RealtimeGroups.h"
#include "GameNetwork/GenOnline/GenOnlineInterfaces.h"
#include "GameNetwork/GenOnline/GenOnlineModeration.h"
#include "GameNetwork/GenOnline/GenOnlineRegionPing.h"
#include "GameNetwork/GenOnline/HTTP/HTTPManager.h"
#include "GameClient/GenOnlineMenus.h"
#include "GameClient/GenOnlineChatWrap.h"
#include "Common/GOUIColors.h"
#include "GameNetwork/GenOnline/GenOnlinePermissionTicket.h"
#include "GameLogic/GameLogic.h"

#include <chrono>
#include <format>
#include <map>
#include <mutex>
#include <algorithm>

using namespace GenOnlineRealtime;

namespace GenOnlineRealtimeBridge
{

namespace
{

const wchar_t* const GENERIC_FAILURE_TEXT = L"Something went wrong. Please try again.";

std::wstring Wide(const std::string& text)
{
	return from_utf8(text);
}

int64_t ParamInt(const nlohmann::json& params, const char* key, int64_t fallback)
{
	auto it = params.find(key);
	return it != params.end() && it->is_number_integer() ? it->get<int64_t>() : fallback;
}

std::string ParamText(const nlohmann::json& params, const char* key)
{
	auto it = params.find(key);
	return it != params.end() && it->is_string() ? it->get<std::string>() : std::string();
}

BadgeMap s_badges;
std::vector<std::string> s_permissions;
std::vector<std::string> s_features;

} // namespace

bool BadgeColor(const std::vector<std::string>& badges, int& color)
{
	return FirstBadgeColor(s_badges, badges, color);
}

std::string BadgeTag(const std::vector<std::string>& badges)
{
	return FirstBadgeTag(s_badges, badges);
}

// Reads the minute of an ISO 8601 UTC time as local time.
bool UtcTextToLocalTime(const std::string& strTime, SYSTEMTIME& localTime)
{
	int year = 0;
	int month = 0;
	int day = 0;
	int hour = 0;
	int minute = 0;
	if (sscanf_s(strTime.c_str(), "%d-%d-%dT%d:%d", &year, &month, &day, &hour, &minute) != 5)
	{
		return false;
	}
	SYSTEMTIME utcTime = {};
	utcTime.wYear = static_cast<WORD>(year);
	utcTime.wMonth = static_cast<WORD>(month);
	utcTime.wDay = static_cast<WORD>(day);
	utcTime.wHour = static_cast<WORD>(hour);
	utcTime.wMinute = static_cast<WORD>(minute);
	return SystemTimeToTzSpecificLocalTime(nullptr, &utcTime, &localTime) != FALSE;
}

void FillChatTime(GenOnlineChatLineParts& parts, const GenOnlineRealtime::ChannelChatLine& line)
{
	SYSTEMTIME systemTime;
	if (line.live || !UtcTextToLocalTime(line.message.created_at, systemTime))
	{
		GetLocalTime(&systemTime);
	}
	parts.time.format(L"%2.2d:%2.2d", systemTime.wHour, systemTime.wMinute);
}

void FillChatAuthor(GenOnlineChatLineParts& parts, const GenOnlineRealtime::Member& author, bool bOwn)
{
	parts.name = UnicodeString(from_utf8(author.name).c_str());
	parts.clan = UnicodeString(from_utf8(ClanTagText(author)).c_str());
	parts.dimColor = GOUIColor(GOUICOLOR_CHAT_TIME, GameMakeColor(106, 109, 150, 255));
	parts.nameColor = bOwn ? GOUIColor(GOUICOLOR_CHAT_NAME_SELF, GameMakeColor(125, 134, 255, 255)) : GOUIColor(GOUICOLOR_CHAT_NAME, GameMakeColor(178, 183, 255, 255));
	const std::string role = RoleTagText(BadgeTag(author.badges));
	if (role.empty())
	{
		return;
	}
	int color = 0;
	parts.role = UnicodeString(from_utf8(role).c_str());
	parts.roleColor = BadgeColor(author.badges, color) ? color : GOUIColor(GOUICOLOR_NOTICE, GameMakeColor(255, 194, 15, 255));
	parts.nameColor = parts.roleColor;
}

namespace
{
	int64_t SignedInUserID();

	GenOnlinePermissionTicket::Contents s_ticket;
	bool s_hasTicket = false;
	bool s_ticketLoaded = false;
	// Each fetch and each forget starts a new generation, so an answer that arrives after a forget or a newer fetch is dropped.
	uint64_t s_ticketGeneration = 0;

	std::string TicketEnvironment()
	{
		switch (GenOnlineServicesManager::GetEnvironment())
		{
		case GenOnlineServicesManager::EEnvironment::DEV: return "dev";
		case GenOnlineServicesManager::EEnvironment::TEST: return "test";
		default: return "live";
		}
	}

	int64_t UnixNowSeconds()
	{
		return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
	}

	bool AcceptTicket(const std::string& text, const char* source, int64_t expectedUserID)
	{
		const std::string env = TicketEnvironment();
		GenOnlinePermissionTicket::Contents contents;
		const char* reason = "";
		if (!GenOnlinePermissionTicket::Verify(text, GenOnlinePermissionTicket::BuiltInKeys(env), env, UnixNowSeconds(), contents, reason))
		{
			NetworkLog(ELogVerbosity::LOG_RELEASE, "[Realtime] The %s permission ticket was refused: %s", source, reason);
			return false;
		}
		if (expectedUserID >= 0 && contents.uid != expectedUserID)
		{
			NetworkLog(ELogVerbosity::LOG_RELEASE, "[Realtime] The %s permission ticket was refused: another account", source);
			return false;
		}
		s_ticket = contents;
		s_hasTicket = true;
		return true;
	}

	// The saved ticket only stands in for the live values while signed out and away from online play, an online game or lobby always follows the service.
	const GenOnlinePermissionTicket::Contents* OfflineTicket()
	{
		GenOnlineAuthInterface* pAuth = GenOnlineServicesManager::GetInterface<GenOnlineAuthInterface>();
		GenOnlineLobbyInterface* pLobby = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
		if ((pAuth != nullptr && pAuth->IsLoggedIn()) || (pLobby != nullptr && pLobby->IsInLobby())
			|| (TheGameLogic != nullptr && TheGameLogic->getGameMode() == GAME_INTERNET))
		{
			return nullptr;
		}
		if (!s_ticketLoaded)
		{
			s_ticketLoaded = true;
			std::string text;
			if (GenOnlineAuthInterface::LoadSavedPermissionTicket(text))
			{
				AcceptTicket(text, "saved", -1);
			}
		}
		return s_hasTicket && s_ticket.expiresAt > UnixNowSeconds() ? &s_ticket : nullptr;
	}
}

bool HasClientFeature(const char* szFeature)
{
	if (szFeature == nullptr)
	{
		return false;
	}
	if (const GenOnlinePermissionTicket::Contents* pTicket = OfflineTicket())
	{
		return std::find(pTicket->features.begin(), pTicket->features.end(), szFeature) != pTicket->features.end();
	}
	return std::find(s_features.begin(), s_features.end(), szFeature) != s_features.end();
}

bool HasPermission(const char* szPermission)
{
	if (szPermission == nullptr)
	{
		return false;
	}
	if (const GenOnlinePermissionTicket::Contents* pTicket = OfflineTicket())
	{
		return std::find(pTicket->permissions.begin(), pTicket->permissions.end(), szPermission) != pTicket->permissions.end();
	}
	return std::find(s_permissions.begin(), s_permissions.end(), szPermission) != s_permissions.end();
}

void FetchPermissionTicket()
{
	const uint64_t generation = ++s_ticketGeneration;
	const int64_t userID = SignedInUserID();
	CallRestWithRetry(RestMethod::Get, "/api/v1/me/permission-ticket", std::string(), [generation, userID](const RestOutcome& outcome)
		{
			if (generation != s_ticketGeneration || userID < 0 || SignedInUserID() != userID || !outcome.Succeeded())
			{
				return;
			}
			const nlohmann::json body = nlohmann::json::parse(outcome.body, nullptr, false);
			if (!body.is_object() || !body.contains("ticket") || !body["ticket"].is_string())
			{
				NetworkLog(ELogVerbosity::LOG_RELEASE, "[Realtime] The permission ticket answer holds no ticket");
				return;
			}
			const std::string text = body["ticket"].get<std::string>();
			if (AcceptTicket(text, "new", userID))
			{
				s_ticketLoaded = true;
				GenOnlineAuthInterface::SavePermissionTicket(text);
			}
		});
}

void ForgetPermissionTicket()
{
	++s_ticketGeneration;
	s_hasTicket = false;
	s_ticketLoaded = true;
	GenOnlineAuthInterface::DeleteSavedPermissionTicket();
}

void ReloadPermissionTicket()
{
	++s_ticketGeneration;
	s_hasTicket = false;
	s_ticketLoaded = false;
}

namespace
{
	std::mutex s_tagsMutex;
	std::map<int64_t, std::string> s_tags;
	std::map<int64_t, std::vector<std::string>> s_memberBadges;
	std::map<int64_t, std::string> s_names;
	std::map<int64_t, std::string> s_clanTags;
}

void RememberMember(const GenOnlineRealtime::Member& member)
{
	if (member.id <= 0)
	{
		return;
	}
	std::scoped_lock<std::mutex> lock(s_tagsMutex);
	if (member.tag.has_value() && !member.tag->empty())
	{
		s_tags[member.id] = *member.tag;
	}
	s_memberBadges[member.id] = member.badges;
	// A member without a clan field has no clan, an older service never sends the field.
	const std::string clanTag = ClanTagText(member);
	if (clanTag.empty())
	{
		s_clanTags.erase(member.id);
	}
	else
	{
		s_clanTags[member.id] = clanTag;
	}
	if (!member.name.empty())
	{
		s_names[member.id] = member.name;
	}
}

std::string ClanTagOf(int64_t userID)
{
	std::scoped_lock<std::mutex> lock(s_tagsMutex);
	auto it = s_clanTags.find(userID);
	return it != s_clanTags.end() ? it->second : std::string();
}

std::string NameOf(int64_t userID)
{
	std::scoped_lock<std::mutex> lock(s_tagsMutex);
	auto it = s_names.find(userID);
	return it != s_names.end() ? it->second : std::string();
}

std::vector<std::string> BadgesOf(int64_t userID)
{
	std::scoped_lock<std::mutex> lock(s_tagsMutex);
	auto it = s_memberBadges.find(userID);
	return it != s_memberBadges.end() ? it->second : std::vector<std::string>();
}

std::optional<int64_t> StaffRankOf(int64_t userID)
{
	std::scoped_lock<std::mutex> lock(s_tagsMutex);
	auto it = s_memberBadges.find(userID);
	if (it == s_memberBadges.end())
	{
		return std::nullopt;
	}
	return GenOnlineRealtime::StaffRankOf(s_badges, it->second);
}

std::string TagOf(int64_t userID)
{
	std::scoped_lock<std::mutex> lock(s_tagsMutex);
	auto it = s_tags.find(userID);
	return it != s_tags.end() ? it->second : std::string();
}

bool HasModerationPermission()
{
	for (const std::string& permission : s_permissions)
	{
		if (permission.compare(0, 11, "moderation.") == 0)
		{
			return true;
		}
	}
	return false;
}

std::string ActivityText(const std::string& activity)
{
	if (activity == "menu")
		return "In menus";
	if (activity == "channel")
		return "In a room";
	if (activity == "lobby")
		return "In a lobby";
	if (activity == "matchmaking")
		return "Searching for a match";
	if (activity == "in_game")
		return "In game";
	return std::string();
}

std::wstring FailureText(const InvokeOutcome& outcome)
{
	if (!outcome.delivered)
	{
		return L"The online service is not reachable right now. Please try again.";
	}
	const nlohmann::json params = outcome.result.params.has_value() && outcome.result.params->is_object() ? *outcome.result.params : nlohmann::json::object();
	return FailureText(outcome.Code(), params);
}

std::wstring FailureText(const RestOutcome& outcome)
{
	if (!outcome.delivered)
	{
		return L"The online service is not reachable right now. Please try again.";
	}
	if (outcome.error.code.empty())
	{
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[Realtime] Request failed with HTTP %d and no error code", outcome.status);
		return GENERIC_FAILURE_TEXT;
	}
	return FailureText(outcome.error.code, outcome.error.params);
}

namespace
{

// The phrase of a text rule category, or an empty string for a category without its own phrase.
const wchar_t* RuleCategoryPhrase(const std::string& category)
{
	if (category == "slur")
		return L"a slur";
	if (category == "sexual")
		return L"sexual content";
	if (category == "insult")
		return L"an insult";
	if (category == "profanity")
		return L"profanity";
	return L"";
}

} // namespace

std::wstring WaitText(const nlohmann::json& params)
{
	const int64_t waitMs = ParamInt(params, "retry_after_ms", 0);
	if (waitMs <= 0)
	{
		return L"Please wait a moment.";
	}
	const int64_t seconds = (waitMs + 999) / 1000;
	return seconds == 1 ? std::wstring(L"Please wait 1 second.") : std::format(L"Please wait {} seconds.", seconds);
}

namespace
{

// A refusal of a text rule never carries the matched word, only its category and an optional staff message.
std::wstring ChatBlockedText(const nlohmann::json& params)
{
	const std::string message = ParamText(params, "message");
	if (!message.empty())
	{
		return L"Your message was not sent. " + Wide(message);
	}
	// The service refuses chat only for extreme words and staff rules, the categories extreme and custom.
	if (ParamText(params, "category") == "extreme")
	{
		return L"Your message was not sent because it contains a word that is never allowed in chat.";
	}
	return L"Your message was not sent because it breaks the chat rules.";
}

// The noun is "name" or "tag", so a refused clan tag reads like a refused name.
std::wstring NameReservedText(const nlohmann::json& params, const std::wstring& noun = L"name")
{
	const std::wstring that = L"That " + noun;
	const std::wstring another = L" Please choose another " + noun + L".";
	const std::string message = ParamText(params, "message");
	if (!message.empty())
	{
		return that + L" is not allowed. " + Wide(message);
	}
	const std::string category = ParamText(params, "category");
	if (category == "reserved")
	{
		return that + L" is reserved." + another;
	}
	if (category == "impersonation")
	{
		return that + L" is not allowed because it could be mistaken for staff or another known player." + another;
	}
	const std::wstring phrase = RuleCategoryPhrase(category);
	if (phrase.empty())
	{
		return that + L" is not allowed." + another;
	}
	return that + L" is not allowed because it contains " + phrase + L"." + another;
}

std::wstring NotFoundText(const nlohmann::json& params)
{
	const std::string what = ParamText(params, "what");
	if (what.empty() || what == "user")
	{
		return L"That player could not be found.";
	}
	if (what == "match")
	{
		return L"That match could not be found.";
	}
	if (what == "lobby")
	{
		return L"That game could not be found. It may have closed.";
	}
	if (what == "friend_request")
	{
		return L"That friend request no longer exists.";
	}
	NetworkLog(ELogVerbosity::LOG_RELEASE, "[Realtime] Request failed with not_found for %s", what.c_str());
	return GENERIC_FAILURE_TEXT;
}

std::wstring NotReadyText(const nlohmann::json& params)
{
	auto it = params.find("missing");
	if (it == params.end() || !it->is_array() || it->empty())
	{
		return L"Not all players are ready yet.";
	}
	return it->size() == 1 ? std::wstring(L"1 player is not ready yet.") : std::format(L"{} players are not ready yet.", it->size());
}

// The texts of codes without params.
const std::map<std::string, const wchar_t*>& FixedFailureTexts()
{
	static const std::map<std::string, const wchar_t*> texts = {
		{ "session.not_registered", L"Your online session is not ready yet. Please wait a moment and try again." },
		{ "lobby.army_selection_disabled", L"This playlist plays random armies, so the army cannot be changed." },
		{ "lobby.invite_pending", L"This player already has an invite to your game." },
		{ "lobby.invite_offline", L"This player is not in the game right now." },
		{ "lobby.not_in_setup", L"Friends can only be invited while the game is in setup." },
		{ "lobby.already_member", L"This player is already in your game." },
		{ "lobby.not_host", L"Only the host can change this." },
		{ "lobby.already_started", L"The game has already started." },
		{ "lobby.full", L"This game is full." },
		{ "lobby.wrong_password", L"The password is wrong. Please check it and try again." },
		{ "lobby.not_member", L"You are not in that game." },
		{ "lobby.blocked", L"You cannot join this game because of a block between you and a player in it." },
		{ "lobby.banned", L"The host has kept you out of this game." },
		{ "lobby.friends_only", L"Only friends of the host can join this game." },
		{ "lobby.not_matched", L"Only matched players can join this quick match game." },
		{ "lobby.anticheat_mismatch", L"This game requires Easy Anti-Cheat." },
		{ "lobby.anticheat_required", L"Anti-cheat is not running. Start the game through the Generals Online launcher." },
		{ "lobby.easy_anticheat_unavailable", L"Easy Anti-Cheat is not running. Start the game through the Generals Online launcher." },
		{ "lobby.build_mismatch", L"This game runs a different game version." },
		{ "lobby.slot_occupied", L"That slot is already taken." },
		{ "lobby.mesh_incomplete", L"Not all players could connect to each other. Please try again." },
		{ "chat.not_friends", L"You can only send messages to your friends." },
		{ "chat.recipient_offline", L"That player is offline." },
		{ GenOnlineRealtime::REASON_CHAT_SAME_MATCH, GenOnlineRealtime::MATCH_PRIVATE_MESSAGE_TEXT },
		{ "agreements.owed", L"Please accept the current Generals Online agreements first. Sign in again to see them." },
		{ "match.result_closed", L"The time to report the result of this match is over." },
		{ "name.invalid_characters", L"Your new name contains characters that are not allowed." },
		{ "name.whitespace", L"Your new name cannot start or end with a space or contain double spaces." },
		{ "name.taken", L"That name is already taken." },
		{ "name.managed", L"Your name is managed by Generals Online and cannot be changed here." },
		{ "name.unavailable", L"Names cannot be changed right now. Please try again later." },
		{ "social.blocked", L"That player cannot be added." },
		{ "moderation.target_offline", L"That player is not online." },
		{ "forbidden", L"You are not allowed to do that." },
		{ "session.game_required", L"This needs a game session. Please sign in again." },
		{ "service.unavailable", L"The online service is busy right now. Please try again in a moment." },
		{ "conflict", L"Something changed at the same time. Please try again." },
		{ "linked_account.invalid_proof", L"The linked account could not be verified. Please try again." },
		{ "linked_account.mismatch", L"That linked account belongs to another Generals Online account." },
		{ "linked_account.in_use", L"Another player has already linked that account." },
		{ "linked_account.locked", L"This linked account is locked and cannot be changed." },
		{ "appeal.not_allowed", L"This sanction cannot be appealed." },
		{ "appeal.exists", L"You have already appealed this sanction." },
		{ "appeal.decided", L"This appeal has already been decided." },
	};
	return texts;
}

} // namespace

std::wstring FailureText(const std::string& code, const nlohmann::json& params)
{
	const std::string matchmakingText = MatchmakingFailureText(code, params);
	if (!matchmakingText.empty())
	{
		return Wide(matchmakingText);
	}
	const std::string ruleText = RuleFailureText(code, params, GenOnlineLocalTimeText);
	if (!ruleText.empty())
	{
		return Wide(ruleText);
	}
	if (code == "chat.blocked")
	{
		return ChatBlockedText(params);
	}
	if (code == "name.reserved")
	{
		return NameReservedText(params);
	}
	if (code == "clan.tag_reserved")
	{
		return NameReservedText(params, L"tag");
	}
	if (code == "chat.rate_limited")
	{
		return L"You are sending messages too quickly. " + WaitText(params);
	}
	if (code == "rate_limited")
	{
		return L"You are sending reports too quickly. " + WaitText(params);
	}
	if (code == "chat.too_long")
	{
		return std::format(L"Your message is too long. Messages can have up to {} characters.", ParamInt(params, "max", 140));
	}
	if (code == "invalid_argument")
	{
		const std::string field = ParamText(params, "field");
		if (field == "color" || field == "slots.color")
		{
			return L"That colour is already taken.";
		}
		if (field == "name")
		{
			return L"That name is not accepted.";
		}
		if (field == "text")
		{
			return L"That message cannot be sent.";
		}
		return L"That value is not accepted.";
	}
	if (code == "name.length")
	{
		return std::format(L"Your new name must be between {} and {} characters.", ParamInt(params, "min", 3), ParamInt(params, "max", 16));
	}
	if (code == "social.friend_list_full")
	{
		const int64_t maximum = ParamInt(params, "max", 0);
		if (maximum > 0)
		{
			return std::format(L"Cannot send the friend request. A friends list is full. Lists can have up to {} friends.", maximum);
		}
		return L"Cannot send the friend request. A friends list is full.";
	}
	if (code == "moderation.reason_too_long")
	{
		const int64_t maximum = ParamInt(params, "max", 0);
		if (maximum > 0)
		{
			return std::format(L"The reason is too long. It can have up to {} characters.", maximum);
		}
		return L"The reason is too long. Please shorten it.";
	}
	if (code == "lobby.not_ready")
	{
		return NotReadyText(params);
	}
	if (code == "not_found")
	{
		return NotFoundText(params);
	}
	auto fixed = FixedFailureTexts().find(code);
	if (fixed != FixedFailureTexts().end())
	{
		return fixed->second;
	}
	// The code stays in the log because a player cannot act on it.
	NetworkLog(ELogVerbosity::LOG_RELEASE, "[Realtime] Request failed with unknown code %s", code.c_str());
	return GENERIC_FAILURE_TEXT;
}

void ShowRoomNotice(const std::wstring& text, bool bError)
{
	GenOnlineRoomsInterface* pRooms = GenOnlineServicesManager::GetInterface<GenOnlineRoomsInterface>();
	if (pRooms != nullptr && pRooms->m_OnChatCallback != nullptr)
	{
		pRooms->m_OnChatCallback(UnicodeString(text.c_str()), DetermineSystemNoticeColor(!bError, bError));
	}
}

void OnReady(const ReadyEvent& ready, bool bFirstReady)
{
	s_badges = ready.badges;
	s_permissions = ready.permissions;
	s_features = ready.features.has_value() ? *ready.features : std::vector<std::string>();
	FetchPermissionTicket();
	GenOnlineRoomsInterface* pRooms = GenOnlineServicesManager::GetInterface<GenOnlineRoomsInterface>();
	if (pRooms != nullptr)
	{
		pRooms->SetRealtimeRooms(ready.channels);
	}
	GenOnlineAuthInterface* pAuth = GenOnlineServicesManager::GetInterface<GenOnlineAuthInterface>();
	if (pAuth != nullptr)
	{
		pAuth->OnDisplayNameChanged(ready.user.name);
		RememberMember(ready.user);
	}
	GenOnlineSocialInterface* pSocial = GenOnlineServicesManager::GetInterface<GenOnlineSocialInterface>();
	if (pSocial != nullptr && bFirstReady)
	{
		pSocial->ExpectRealtimeWelcome();
	}
	GenOnlineLobbyInterface* pLobby = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
	if (pLobby != nullptr)
	{
		pLobby->OnRealtimeReady();
	}
	OnChatFilterRevision(ready.chat_filter_revision.value_or(std::string()), bFirstReady, false);
	GenOnlineRegionPing::OnReady(ready.ping_beacons.value_or(std::vector<PingBeacon>()));
}

void RegisterHandlers(HubSession& session)
{
	session.On<LobbyListUpsertEvent>([](const LobbyListUpsertEvent& event)
		{
			GenOnlineLobbyInterface* pLobby = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
			if (pLobby != nullptr)
			{
				pLobby->OnRealtimeLobbyListUpsert(event.lobby);
			}
		});
	session.On<LobbyListRemoveEvent>([](const LobbyListRemoveEvent& event)
		{
			GenOnlineLobbyInterface* pLobby = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
			if (pLobby != nullptr)
			{
				pLobby->OnRealtimeLobbyListRemove(event.lobby_id);
			}
		});
	session.On<LobbyStateEvent>([](const LobbyStateEvent& event)
		{
			GenOnlineLobbyInterface* pLobby = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
			if (pLobby != nullptr)
			{
				pLobby->OnRealtimeLobbyState(event.lobby);
			}
		});
	session.On<LobbyLeftEvent>([](const LobbyLeftEvent& event)
		{
			GenOnlineLobbyInterface* pLobby = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
			if (pLobby != nullptr)
			{
				pLobby->OnRealtimeLobbyLeft(event);
			}
		});
	session.On<CountdownStartedEvent>([](const CountdownStartedEvent& event)
		{
			GenOnlineLobbyInterface* pLobby = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
			if (pLobby != nullptr)
			{
				pLobby->OnRealtimeCountdownStarted(event);
			}
		});
	session.On<CountdownCancelledEvent>([](const CountdownCancelledEvent& event)
		{
			GenOnlineLobbyInterface* pLobby = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
			if (pLobby != nullptr)
			{
				pLobby->OnRealtimeCountdownCancelled(event);
			}
		});
	session.On<GameStartEvent>([](const GameStartEvent& event)
		{
			GenOnlineLobbyInterface* pLobby = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
			if (pLobby != nullptr)
			{
				pLobby->OnRealtimeGameStart(event);
			}
		});
	session.On<MatchmakingStatusEvent>([](const MatchmakingStatusEvent& event)
		{
			GenOnlineLobbyInterface* pLobby = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
			if (pLobby != nullptr)
			{
				pLobby->OnRealtimeMatchmakingStatus(event);
			}
		});
	session.On<MatchFoundEvent>([](const MatchFoundEvent& event)
		{
			GenOnlineLobbyInterface* pLobby = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
			if (pLobby != nullptr)
			{
				pLobby->HandleMatchFound(event.lobby_id, utf8_to_local(event.map.path), event.map.official);
			}
		});
	session.On<MatchSetupProgressEvent>([](const MatchSetupProgressEvent& event)
		{
			GenOnlineLobbyInterface* pLobby = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
			if (pLobby != nullptr)
			{
				pLobby->HandleMatchSetupProgress(SecondsToMilliseconds(event.timeout_s), SecondsToMilliseconds(event.countdown_s));
			}
		});
	session.On<MatchStartEvent>([](const MatchStartEvent& event)
		{
			GenOnlineLobbyInterface* pLobby = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
			if (pLobby != nullptr)
			{
				pLobby->OnRealtimeMatchStart(event);
			}
		});
	session.On<MatchRequeueEvent>([](const MatchRequeueEvent& event)
		{
			GenOnlineLobbyInterface* pLobby = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
			if (pLobby != nullptr)
			{
				pLobby->OnRealtimeMatchRequeue(event);
			}
		});
	session.On<BadgesUpdateEvent>([](const BadgesUpdateEvent& event)
		{
			s_badges = event.badges;
		});
	session.On<ChatFilterUpdateEvent>([](const ChatFilterUpdateEvent& event)
		{
			OnChatFilterRevision(event.revision, false, true);
		});
	session.On<MotdUpdateEvent>([](const MotdUpdateEvent& event)
		{
			if (GenOnlineServicesManager::GetInstance() != nullptr)
			{
				GenOnlineServicesManager::GetInstance()->ProcessMOTD(event.motd.value_or(std::string()).c_str());
			}
		});
	session.On<ChannelsUpdateEvent>([](const ChannelsUpdateEvent& event)
		{
			GenOnlineRoomsInterface* pRooms = GenOnlineServicesManager::GetInterface<GenOnlineRoomsInterface>();
			if (pRooms != nullptr)
			{
				pRooms->OnRealtimeChannelsUpdate(event.channels);
			}
		});
	session.On<FeaturesUpdateEvent>([](const FeaturesUpdateEvent& event)
		{
			s_features = event.features;
			NetworkLog(ELogVerbosity::LOG_RELEASE, "[Realtime] Client features changed, %d active", (int)s_features.size());
			// The old ticket goes first, so a failed fetch leaves no stale grant behind.
			ForgetPermissionTicket();
			FetchPermissionTicket();
		});
	session.On<PermissionsUpdateEvent>([](const PermissionsUpdateEvent& event)
		{
			s_permissions = event.permissions;
			NetworkLog(ELogVerbosity::LOG_RELEASE, "[Realtime] Permissions changed, %d held", (int)s_permissions.size());
			ForgetPermissionTicket();
			FetchPermissionTicket();
		});
	session.On<ChannelMembersEvent>([](const ChannelMembersEvent& part)
		{
			static SnapshotJoiner<ChannelMembersEvent> s_joiner;
			const ChannelMembersEvent* whole = s_joiner.Offer(part);
			if (whole == nullptr)
			{
				return;
			}
			const ChannelMembersEvent& event = *whole;
			GenOnlineRoomsInterface* pRooms = GenOnlineServicesManager::GetInterface<GenOnlineRoomsInterface>();
			if (pRooms != nullptr)
			{
				pRooms->OnRealtimeChannelMembers(event);
			}
		});
	session.On<MemberAddEvent>([](const MemberAddEvent& event)
		{
			GenOnlineRoomsInterface* pRooms = GenOnlineServicesManager::GetInterface<GenOnlineRoomsInterface>();
			if (pRooms != nullptr)
			{
				pRooms->OnRealtimeMemberAdd(event);
			}
		});
	session.On<MemberRemoveEvent>([](const MemberRemoveEvent& event)
		{
			GenOnlineRoomsInterface* pRooms = GenOnlineServicesManager::GetInterface<GenOnlineRoomsInterface>();
			if (pRooms != nullptr)
			{
				pRooms->OnRealtimeMemberRemove(event);
			}
		});
	session.On<MemberUpdateEvent>([](const MemberUpdateEvent& event)
		{
			GenOnlineRoomsInterface* pRooms = GenOnlineServicesManager::GetInterface<GenOnlineRoomsInterface>();
			if (pRooms != nullptr)
			{
				pRooms->OnRealtimeMemberUpdate(event.member);
			}
			GenOnlineLobbyInterface* pLobby = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
			if (pLobby != nullptr)
			{
				pLobby->OnRealtimeMemberUpdate(event.member);
			}
			GenOnlineSocialInterface* pSocial = GenOnlineServicesManager::GetInterface<GenOnlineSocialInterface>();
			if (pSocial != nullptr)
			{
				pSocial->OnRealtimeMemberUpdate(event.member);
			}
			GenOnlineAuthInterface* pAuth = GenOnlineServicesManager::GetInterface<GenOnlineAuthInterface>();
			if (pAuth != nullptr && pAuth->GetUserID() == event.member.id)
			{
				pAuth->OnDisplayNameChanged(event.member.name);
			}
		});
	session.On<MessageCreateEvent>([](const MessageCreateEvent& event)
		{
			if (event.channel_id.compare(0, 8, "channel:") == 0)
			{
				GenOnlineRoomsInterface* pRooms = GenOnlineServicesManager::GetInterface<GenOnlineRoomsInterface>();
				if (pRooms != nullptr)
				{
					pRooms->OnRealtimeRoomMessage(event);
				}
			}
			else if (event.channel_id.compare(0, 6, "lobby:") == 0)
			{
				GenOnlineLobbyInterface* pLobby = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
				if (pLobby != nullptr)
				{
					pLobby->OnRealtimeLobbyMessageCreate(event);
				}
			}
			else if (event.channel_id.compare(0, 3, "dm:") == 0 || event.channel_id.compare(0, 6, "group:") == 0)
			{
				GenOnlineSocialInterface* pSocial = GenOnlineServicesManager::GetInterface<GenOnlineSocialInterface>();
				if (pSocial != nullptr)
				{
					pSocial->OnRealtimeDirectMessage(event);
				}
			}
		});
	session.On<ChannelHistoryEvent>([](const ChannelHistoryEvent& event)
		{
			if (event.channel_id.compare(0, 8, "channel:") == 0)
			{
				GenOnlineRoomsInterface* pRooms = GenOnlineServicesManager::GetInterface<GenOnlineRoomsInterface>();
				if (pRooms != nullptr)
				{
					pRooms->OnRealtimeChannelHistory(event);
				}
			}
			else if (event.channel_id.compare(0, 6, "lobby:") == 0)
			{
				GenOnlineLobbyInterface* pLobby = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
				if (pLobby != nullptr)
				{
					pLobby->OnRealtimeLobbyHistory(event);
				}
			}
		});
	session.On<MessageDeleteEvent>([](const MessageDeleteEvent& event)
		{
			if (event.channel_id.compare(0, 8, "channel:") == 0)
			{
				GenOnlineRoomsInterface* pRooms = GenOnlineServicesManager::GetInterface<GenOnlineRoomsInterface>();
				if (pRooms != nullptr)
				{
					pRooms->OnRealtimeMessageDelete(event);
				}
			}
			else if (event.channel_id.compare(0, 6, "lobby:") == 0)
			{
				GenOnlineLobbyInterface* pLobby = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
				if (pLobby != nullptr)
				{
					pLobby->OnRealtimeLobbyMessageDelete(event);
				}
			}
			else if (event.channel_id.compare(0, 3, "dm:") == 0 || event.channel_id.compare(0, 6, "group:") == 0)
			{
				GenOnlineSocialInterface* pSocial = GenOnlineServicesManager::GetInterface<GenOnlineSocialInterface>();
				if (pSocial != nullptr)
				{
					pSocial->OnRealtimeDirectMessageDelete(event);
				}
			}
		});
	session.On<MentionCreateEvent>([](const MentionCreateEvent& event)
		{
			GenOnlineRoomsInterface* pRooms = GenOnlineServicesManager::GetInterface<GenOnlineRoomsInterface>();
			if (pRooms != nullptr)
			{
				pRooms->OnRealtimeMentionCreate(event);
			}
		});
	session.On<MessageTranslationEvent>([](const MessageTranslationEvent& event)
		{
			AddChatTranslation(event);
			if (event.channel_id.compare(0, 8, "channel:") == 0)
			{
				GenOnlineRoomsInterface* pRooms = GenOnlineServicesManager::GetInterface<GenOnlineRoomsInterface>();
				if (pRooms != nullptr)
				{
					pRooms->OnRealtimeMessageTranslation(event);
				}
			}
			else if (event.channel_id.compare(0, 6, "lobby:") == 0)
			{
				GenOnlineLobbyInterface* pLobby = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
				if (pLobby != nullptr)
				{
					pLobby->OnRealtimeLobbyMessageTranslation(event);
				}
			}
		});
	session.On<ConversationsEvent>([](const ConversationsEvent& part)
		{
			static SnapshotJoiner<ConversationsEvent> s_joiner;
			const ConversationsEvent* whole = s_joiner.Offer(part);
			if (whole == nullptr)
			{
				return;
			}
			const ConversationsEvent& event = *whole;
			GenOnlineSocialInterface* pSocial = GenOnlineServicesManager::GetInterface<GenOnlineSocialInterface>();
			if (pSocial != nullptr)
			{
				pSocial->OnRealtimeConversations(event);
			}
		});
	session.On<GroupCreateEvent>([](const GroupCreateEvent& event)
		{
			GenOnlineSocialInterface* pSocial = GenOnlineServicesManager::GetInterface<GenOnlineSocialInterface>();
			if (pSocial != nullptr)
			{
				pSocial->OnRealtimeGroupUpsert(event.group);
			}
		});
	session.On<GroupUpdateEvent>([](const GroupUpdateEvent& event)
		{
			GenOnlineSocialInterface* pSocial = GenOnlineServicesManager::GetInterface<GenOnlineSocialInterface>();
			if (pSocial != nullptr)
			{
				pSocial->OnRealtimeGroupUpsert(event.group);
			}
		});
	session.On<GroupRemovedEvent>([](const GroupRemovedEvent& event)
		{
			GenOnlineSocialInterface* pSocial = GenOnlineServicesManager::GetInterface<GenOnlineSocialInterface>();
			if (pSocial != nullptr)
			{
				pSocial->OnRealtimeGroupRemoved(event);
			}
		});
	session.On<GroupInviteCreateEvent>([](const GroupInviteCreateEvent& event)
		{
			GenOnlineSocialInterface* pSocial = GenOnlineServicesManager::GetInterface<GenOnlineSocialInterface>();
			if (pSocial != nullptr)
			{
				pSocial->OnRealtimeGroupInviteCreate(event.invite);
			}
		});
	session.On<GroupInviteRemoveEvent>([](const GroupInviteRemoveEvent& event)
		{
			GenOnlineSocialInterface* pSocial = GenOnlineServicesManager::GetInterface<GenOnlineSocialInterface>();
			if (pSocial != nullptr)
			{
				pSocial->OnRealtimeGroupInviteRemove(event);
			}
		});
	session.On<ReadMarkerEvent>([](const ReadMarkerEvent& event)
		{
			GenOnlineSocialInterface* pSocial = GenOnlineServicesManager::GetInterface<GenOnlineSocialInterface>();
			if (pSocial != nullptr)
			{
				pSocial->OnRealtimeReadMarker(event);
			}
		});
	session.On<Notice>([](const Notice& notice)
		{
			if (notice.code == "name.changed")
			{
				GenOnlineRoomsInterface* pRooms = GenOnlineServicesManager::GetInterface<GenOnlineRoomsInterface>();
				if (pRooms != nullptr)
				{
					pRooms->OnRealtimeNameChanged(ParamText(notice.params, "old_name"), ParamText(notice.params, "new_name"));
				}
				return;
			}
			if (notice.code == "server.announcement")
			{
				// An operator announcement shows in the room chat and, inside a lobby, in the lobby chat.
				const std::wstring text = L"Announcement: " + Wide(ParamText(notice.params, "message"));
				ShowRoomNotice(text, false);
				GenOnlineLobbyInterface* pLobby = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
				if (pLobby != nullptr && pLobby->IsInLobby() && pLobby->m_OnChatCallback != nullptr)
				{
					pLobby->m_OnChatCallback(UnicodeString(text.c_str()), DetermineSystemNoticeColor(true, false));
				}
				return;
			}
			NetworkLog(ELogVerbosity::LOG_RELEASE, "[Realtime] Unhandled notice %s", notice.code.c_str());
		});
	session.On<ModerationNoticeEvent>([](const ModerationNoticeEvent& notice)
		{
			if (notice.action == "ban")
			{
				OnlineBanDetails ban;
				ban.reason = notice.reason.value_or(std::string());
				if (HasNoticeText(notice.expires_at))
				{
					ban.expiresAt = notice.expires_at;
				}
				HandleModerationBan(ban);
			}
			else if (notice.action == "kick")
			{
				HandleModerationKick(notice.reason.value_or(std::string()));
			}
			else if (notice.channel_id.has_value())
			{
				GenOnlineRoomsInterface* pRooms = GenOnlineServicesManager::GetInterface<GenOnlineRoomsInterface>();
				const std::string roomName = pRooms != nullptr ? ChannelNameOf(pRooms->GetRealtimeChannels(), *notice.channel_id) : *notice.channel_id;
				const std::string text = RoomModerationNoticeText(notice, roomName, GenOnlineLocalTimeText);
				if (!text.empty())
				{
					ShowRoomNotice(Wide(text), false);
				}
			}
			else if (notice.action == "mute")
			{
				ApplyModerationNoticeToChatMute(notice);
				ShowRoomNotice(Wide(ModerationNoticeText(notice, GenOnlineLocalTimeText)), false);
			}
			else if (notice.action == "unmute")
			{
				ApplyModerationNoticeToChatMute(notice);
			}
			else if (notice.action == "warn")
			{
				HandleModerationWarning(notice.sanction_id.value_or(0), notice.reason.value_or(std::string()));
			}
		});
	session.On<ReportOutcomeEvent>([](const ReportOutcomeEvent& event)
		{
			HandleReportOutcome(event);
		});
	session.On<LobbyMemberMuteEvent>([](const LobbyMemberMuteEvent& event)
		{
			SetMemberChatMute(event.user_id, event.muted_until);
		});
	session.On<LobbyHealthEvent>([](const LobbyHealthEvent& event)
		{
			GenOnlineLinkHealth::TheBoard().Apply(event);
		});
	session.On<FriendsEvent>([](const FriendsEvent& part)
		{
			static SnapshotJoiner<FriendsEvent> s_joiner;
			const FriendsEvent* whole = s_joiner.Offer(part);
			if (whole == nullptr)
			{
				return;
			}
			const FriendsEvent& event = *whole;
			GenOnlineSocialInterface* pSocial = GenOnlineServicesManager::GetInterface<GenOnlineSocialInterface>();
			if (pSocial != nullptr)
			{
				pSocial->OnRealtimeFriends(event);
			}
		});
	session.On<FriendRequestReceivedEvent>([](const FriendRequestReceivedEvent& event)
		{
			GenOnlineSocialInterface* pSocial = GenOnlineServicesManager::GetInterface<GenOnlineSocialInterface>();
			if (pSocial != nullptr)
			{
				pSocial->OnRealtimeFriendRequestReceived(event.from);
			}
		});
	session.On<FriendRequestAcceptedEvent>([](const FriendRequestAcceptedEvent& event)
		{
			GenOnlineSocialInterface* pSocial = GenOnlineServicesManager::GetInterface<GenOnlineSocialInterface>();
			if (pSocial != nullptr)
			{
				pSocial->OnRealtimeFriendRequestAccepted(event.by);
			}
		});
	session.On<FriendRemovedEvent>([](const FriendRemovedEvent& event)
		{
			GenOnlineSocialInterface* pSocial = GenOnlineServicesManager::GetInterface<GenOnlineSocialInterface>();
			if (pSocial != nullptr)
			{
				pSocial->OnRealtimeFriendRemoved(event.user_id);
			}
		});
	session.On<FriendPresenceEvent>([](const FriendPresenceEvent& event)
		{
			GenOnlineSocialInterface* pSocial = GenOnlineServicesManager::GetInterface<GenOnlineSocialInterface>();
			if (pSocial != nullptr)
			{
				pSocial->OnRealtimeFriendPresence(event);
			}
		});
	session.On<LobbyInviteEvent>([](const LobbyInviteEvent& event)
		{
			GenOnlineSocialInterface* pSocial = GenOnlineServicesManager::GetInterface<GenOnlineSocialInterface>();
			if (pSocial != nullptr)
			{
				pSocial->OnRealtimeLobbyInvite(event);
			}
		});
}

namespace
{

struct PendingRestRetry
{
	RestMethod method = RestMethod::Get;
	std::string path;
	std::string body;
	int sends = 0;
	int64_t sendAtMs = 0;
	int64_t userID = -1;
	RestOutcome lastOutcome;
	RestCallback callback;
	bool bRetry = true;
	bool bTokenResent = false;
	StandbyRetry standby;
};

// Touched on the main thread only, where the HTTP callbacks and the services tick run.
std::vector<PendingRestRetry> s_restRetries;

// Touched on the main thread only, like s_restRetries.
RejectedTokenPolicy s_rejectedToken;

struct PendingStandbyRetry
{
	std::string label;
	int64_t sendAtMs = 0;
	StandbyRetry standby;
	HTTPSendFunction fnSend;
	HTTPDoneCallback fnDone;
	std::function<bool()> fnWanted;
};

// Touched on the main thread only, like s_restRetries.
std::vector<PendingStandbyRetry> s_standbyRetries;

int64_t RestNowMs()
{
	return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

const char* RestMethodName(RestMethod method)
{
	switch (method)
	{
	case RestMethod::Get:
		return "GET";
	case RestMethod::Post:
		return "POST";
	case RestMethod::Put:
		return "PUT";
	case RestMethod::Delete:
		return "DELETE";
	case RestMethod::Patch:
		return "PATCH";
	}
	return "?";
}

int64_t SignedInUserID()
{
	GenOnlineAuthInterface* pAuth = GenOnlineServicesManager::GetInterface<GenOnlineAuthInterface>();
	return pAuth != nullptr && pAuth->IsLoggedIn() ? pAuth->GetUserID() : -1;
}

std::string SessionToken()
{
	GenOnlineAuthInterface* pAuth = GenOnlineServicesManager::GetInterface<GenOnlineAuthInterface>();
	return pAuth != nullptr && pAuth->IsLoggedIn() ? pAuth->GetAuthToken() : std::string();
}

void SendRest(RestMethod method, const std::string& path, const std::string& body, bool bRetry, int sendsBefore, const StandbyRetry& standby, bool bTokenResent, RestCallback callback)
{
	GenOnlineServicesManager* pManager = GenOnlineServicesManager::GetInstance();
	const std::string origin = GenOnlineAuthInterface::ServiceOrigin();
	if (pManager == nullptr || pManager->GetHTTPManager() == nullptr || origin.empty() || SignedInUserID() < 0)
	{
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[REST] %s %s not sent, no session or service route", RestMethodName(method), RestPathForLog(path).c_str());
		if (callback)
		{
			callback(MakeRestOutcome(false, 0, std::string()));
		}
		return;
	}

	const int64_t userID = SignedInUserID();
	const std::string token = SessionToken();
	auto onDone = [method, path, body, bRetry, sendsBefore, standby, bTokenResent, callback, userID, token](bool bSuccess, int statusCode, std::string strBody, HTTPRequest*)
		{
			const RestOutcome outcome = MakeRestOutcome(bSuccess, statusCode, strBody);
			// A standby answer sends the same call again without a failure and without counting the send.
			StandbyRetry nextStandby = standby;
			const int64_t standbyDelayMs = nextStandby.NextDelayMs(IsStandbyAnswer(outcome, false), RestNowMs());
			if (standbyDelayMs >= 0)
			{
				NetworkLog(ELogVerbosity::LOG_RELEASE, "[REST] %s %s answered standby, sends again in %lld ms", RestMethodName(method), RestPathForLog(path).c_str(), static_cast<long long>(standbyDelayMs));
				PendingRestRetry retry;
				retry.method = method;
				retry.path = path;
				retry.body = body;
				retry.sends = sendsBefore;
				retry.sendAtMs = RestNowMs() + standbyDelayMs;
				retry.userID = userID;
				retry.lastOutcome = outcome;
				retry.callback = callback;
				retry.bRetry = bRetry;
				retry.bTokenResent = bTokenResent;
				retry.standby = nextStandby;
				s_restRetries.push_back(retry);
				return;
			}
			const int sends = sendsBefore + 1;
			if (!outcome.Succeeded())
			{
				NetworkLog(ELogVerbosity::LOG_RELEASE, "[REST] %s %s failed: status %d code %s", RestMethodName(method), RestPathForLog(path).c_str(), statusCode, outcome.error.code.c_str());
			}
			const RejectedTokenPolicy::Step step = SignedInUserID() == userID
				? s_rejectedToken.OnAnswer(outcome, token, SessionToken(), bTokenResent) : RejectedTokenPolicy::Step::Finish;
			if (step != RejectedTokenPolicy::Step::Finish)
			{
				GenOnlineServicesManager::GetInterface<GenOnlineAuthInterface>()->RenewRejectedToken(token,
					[method, path, body, bRetry, sends, nextStandby, callback, userID, token, outcome](bool bRenewed)
					{
						if (bRenewed && SignedInUserID() == userID)
						{
							NetworkLog(ELogVerbosity::LOG_RELEASE, "[REST] %s %s sends again with a renewed token", RestMethodName(method), RestPathForLog(path).c_str());
							SendRest(method, path, body, bRetry, sends, nextStandby, true, callback);
							return;
						}
						s_rejectedToken.OnRenewFailed(token);
						if (callback)
						{
							callback(outcome);
						}
					});
				return;
			}
			const int64_t delayMs = bRetry ? RestRetryDelayMs(outcome, sends) : -1;
			if (delayMs >= 0)
			{
				NetworkLog(ELogVerbosity::LOG_RELEASE, "[REST] %s %s sends again in %lld ms", RestMethodName(method), RestPathForLog(path).c_str(), static_cast<long long>(delayMs));
				PendingRestRetry retry;
				retry.method = method;
				retry.path = path;
				retry.body = body;
				retry.sends = sends;
				retry.sendAtMs = RestNowMs() + delayMs;
				retry.userID = userID;
				retry.lastOutcome = outcome;
				retry.callback = callback;
				retry.bTokenResent = bTokenResent;
				retry.standby = nextStandby;
				s_restRetries.push_back(retry);
				return;
			}
			if (callback)
			{
				callback(outcome);
			}
		};

	std::map<std::string, std::string> mapHeaders;
	mapHeaders["Content-Type"] = "application/json";
	const std::string uri = origin + path;
	HTTPManager* pHTTP = pManager->GetHTTPManager();
	switch (method)
	{
	case RestMethod::Get:
		pHTTP->SendGETRequest(uri.c_str(), EIPProtocolVersion::DONT_CARE, mapHeaders, onDone);
		break;
	case RestMethod::Post:
		pHTTP->SendPOSTRequest(uri.c_str(), EIPProtocolVersion::DONT_CARE, mapHeaders, body.c_str(), onDone);
		break;
	case RestMethod::Put:
		pHTTP->SendPUTRequest(uri.c_str(), EIPProtocolVersion::DONT_CARE, mapHeaders, body.c_str(), onDone);
		break;
	case RestMethod::Delete:
		pHTTP->SendDELETERequest(uri.c_str(), EIPProtocolVersion::DONT_CARE, mapHeaders, body.c_str(), onDone);
		break;
	case RestMethod::Patch:
		pHTTP->SendPATCHRequest(uri.c_str(), EIPProtocolVersion::DONT_CARE, mapHeaders, body.c_str(), onDone);
		break;
	}
}

void SendStandbyTry(const PendingStandbyRetry& pending)
{
	const HTTPSendFunction fnSend = pending.fnSend;
	fnSend([pending](bool bSuccess, int statusCode, std::string strBody, HTTPRequest* pRequest)
		{
			PendingStandbyRetry next = pending;
			const bool bStandby = IsStandbyAnswer(MakeRestOutcome(bSuccess, statusCode, strBody), false);
			const int64_t delayMs = next.standby.NextDelayMs(bStandby, RestNowMs());
			if (delayMs >= 0)
			{
				NetworkLog(ELogVerbosity::LOG_RELEASE, "[REST] %s answered standby, sends again in %lld ms", next.label.c_str(), static_cast<long long>(delayMs));
				next.sendAtMs = RestNowMs() + delayMs;
				s_standbyRetries.push_back(next);
				return;
			}
			if (next.fnDone)
			{
				next.fnDone(bSuccess, statusCode, strBody, pRequest);
			}
		});
}

void TickStandbyRetries()
{
	if (s_standbyRetries.empty())
	{
		return;
	}
	const int64_t now = RestNowMs();
	std::vector<PendingStandbyRetry> due;
	for (auto it = s_standbyRetries.begin(); it != s_standbyRetries.end();)
	{
		if (it->sendAtMs <= now)
		{
			due.push_back(*it);
			it = s_standbyRetries.erase(it);
		}
		else
		{
			++it;
		}
	}
	for (const PendingStandbyRetry& retry : due)
	{
		if (retry.fnWanted && !retry.fnWanted())
		{
			NetworkLog(ELogVerbosity::LOG_RELEASE, "[REST] %s dropped while it waited for a standby retry", retry.label.c_str());
			continue;
		}
		SendStandbyTry(retry);
	}
}

} // namespace

void CallRest(RestMethod method, const std::string& path, const std::string& body, RestCallback callback)
{
	SendRest(method, path, body, false, 0, StandbyRetry(), false, callback);
}

void CallRestBestEffort(RestMethod method, const std::string& path, const std::string& body, RestCallback callback)
{
	if (s_rejectedToken.IsRejected(SessionToken()))
	{
		if (callback)
		{
			callback(MakeRestOutcome(false, 0, std::string()));
		}
		return;
	}
	CallRest(method, path, body, callback);
}

void CallRestWithRetry(RestMethod method, const std::string& path, const std::string& body, RestCallback callback)
{
	SendRest(method, path, body, true, 0, StandbyRetry(), false, callback);
}

void SendWithStandbyRetry(const std::string& label, HTTPSendFunction fnSend, HTTPDoneCallback fnDone, std::function<bool()> fnWanted)
{
	PendingStandbyRetry pending;
	pending.label = label;
	pending.fnSend = fnSend;
	pending.fnDone = fnDone;
	pending.fnWanted = fnWanted;
	SendStandbyTry(pending);
}

void ShutdownRest()
{
	s_restRetries.clear();
	s_standbyRetries.clear();
	s_rejectedToken.Reset();
	ResetChatFilterFetch();
}

void TickRest()
{
	TickStandbyRetries();
	if (s_restRetries.empty())
	{
		return;
	}
	const int64_t now = RestNowMs();
	const int64_t userID = SignedInUserID();
	std::vector<PendingRestRetry> due;
	std::vector<PendingRestRetry> dropped;
	for (auto it = s_restRetries.begin(); it != s_restRetries.end();)
	{
		if (it->userID != userID)
		{
			dropped.push_back(*it);
			it = s_restRetries.erase(it);
		}
		else if (it->sendAtMs <= now)
		{
			due.push_back(*it);
			it = s_restRetries.erase(it);
		}
		else
		{
			++it;
		}
	}
	for (const PendingRestRetry& retry : dropped)
	{
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[REST] %s %s dropped, the signed in user changed", RestMethodName(retry.method), RestPathForLog(retry.path).c_str());
		if (retry.callback)
		{
			retry.callback(retry.lastOutcome);
		}
	}
	for (const PendingRestRetry& retry : due)
	{
		SendRest(retry.method, retry.path, retry.body, retry.bRetry, retry.sends, retry.standby, retry.bTokenResent, retry.callback);
	}
}

} // namespace GenOnlineRealtimeBridge
