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

#include "GameNetwork/GenOnline/GenOnlineAccounts.h"

#include "GameNetwork/GenOnline/CredentialStore.h"
#include "GameNetwork/GenOnline/ServiceEndpointPolicy.h"
#include "GameNetwork/GenOnline/json.hpp"

#include <algorithm>
#include <chrono>
#include <limits>

namespace GenOnlineAccounts
{
namespace
{
using Json = nlohmann::json;

int NextId(const AccountList& list)
{
	int id = 0;
	for (const SavedAccount& account : list.accounts)
	{
		id = std::max(id, account.id);
	}
	if (id < std::numeric_limits<int>::max())
	{
		return id + 1;
	}
	// Only a damaged file holds the highest id, so any free one serves.
	id = 1;
	while (Find(list, id) != nullptr)
	{
		++id;
	}
	return id;
}

bool SameUser(const SavedAccount& a, const SavedAccount& b)
{
	return a.userId != 0 && a.userId == b.userId && a.server == b.server;
}

int64_t NowSeconds()
{
	return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}

std::string Text(const Json& object, const char* key)
{
	const auto it = object.find(key);
	return it != object.end() && it->is_string() ? it->get<std::string>() : std::string();
}

int64_t Number(const Json& object, const char* key)
{
	const auto it = object.find(key);
	return it != object.end() && it->is_number_integer() ? it->get<int64_t>() : 0;
}
}

bool CanAdd(const AccountList& list)
{
	return list.accounts.size() < MAX_ACCOUNTS;
}

SavedAccount* Find(AccountList& list, int id)
{
	for (SavedAccount& account : list.accounts)
	{
		if (account.id == id)
		{
			return &account;
		}
	}
	return nullptr;
}

const SavedAccount* Find(const AccountList& list, int id)
{
	return Find(const_cast<AccountList&>(list), id);
}

const SavedAccount* DefaultAccount(const AccountList& list)
{
	return list.defaultId != 0 ? Find(list, list.defaultId) : nullptr;
}

std::vector<const SavedAccount*> Ordered(const AccountList& list)
{
	std::vector<const SavedAccount*> ordered;
	for (const SavedAccount& account : list.accounts)
	{
		ordered.push_back(&account);
	}
	std::stable_sort(ordered.begin(), ordered.end(), [](const SavedAccount* a, const SavedAccount* b) { return a->lastUsed > b->lastUsed; });
	return ordered;
}

int Upsert(AccountList& list, const SavedAccount& account, int intoId)
{
	SavedAccount* target = intoId != 0 ? Find(list, intoId) : nullptr;
	if (target == nullptr)
	{
		for (SavedAccount& existing : list.accounts)
		{
			if (SameUser(existing, account))
			{
				target = &existing;
				break;
			}
		}
	}
	int id;
	if (target != nullptr)
	{
		id = target->id;
		*target = account;
		target->id = id;
	}
	else
	{
		id = NextId(list);
		list.accounts.push_back(account);
		list.accounts.back().id = id;
	}

	const SavedAccount saved = *Find(list, id);
	list.accounts.erase(std::remove_if(list.accounts.begin(), list.accounts.end(),
		[&saved](const SavedAccount& other) { return other.id != saved.id && SameUser(other, saved); }), list.accounts.end());
	while (list.accounts.size() > MAX_ACCOUNTS)
	{
		auto oldest = list.accounts.end();
		for (auto it = list.accounts.begin(); it != list.accounts.end(); ++it)
		{
			if (it->id != id && (oldest == list.accounts.end() || it->lastUsed < oldest->lastUsed))
			{
				oldest = it;
			}
		}
		list.accounts.erase(oldest);
	}
	if (Find(list, list.defaultId) == nullptr)
	{
		list.defaultId = 0;
	}
	return id;
}

void Remove(AccountList& list, int id)
{
	list.accounts.erase(std::remove_if(list.accounts.begin(), list.accounts.end(), [id](const SavedAccount& account) { return account.id == id; }), list.accounts.end());
	if (list.defaultId == id || Find(list, list.defaultId) == nullptr)
	{
		const std::vector<const SavedAccount*> ordered = Ordered(list);
		list.defaultId = ordered.empty() ? 0 : ordered.front()->id;
	}
}

void SetDefault(AccountList& list, int id)
{
	if (Find(list, id) != nullptr)
	{
		list.defaultId = id;
	}
}

void DropLogin(AccountList& list, int id)
{
	if (SavedAccount* account = Find(list, id))
	{
		account->refreshToken.clear();
		account->permissionTicket.clear();
	}
}

bool ChangeServer(AccountList& list, int id, const ServerChoice& server)
{
	SavedAccount* account = Find(list, id);
	if (account == nullptr || account->server == server)
	{
		return false;
	}
	account->server = server;
	DropLogin(list, id);
	return true;
}

std::string ToJson(const AccountList& list)
{
	Json accounts = Json::array();
	for (const SavedAccount& account : list.accounts)
	{
		Json entry = {
			{ "id", account.id },
			{ "user_id", account.userId },
			{ "display_name", account.displayName },
			{ "last_used", account.lastUsed },
			{ "refresh_token", account.refreshToken },
			{ "server_mode", account.server.mode },
			{ "server_address", account.server.address },
		};
		if (account.refreshToken.empty() && account.userId == 0)
		{
			entry["sign_in_pending"] = true;
		}
		if (!account.permissionTicket.empty())
		{
			entry["permission_ticket"] = account.permissionTicket;
		}
		accounts.push_back(entry);
	}
	const Json document = { { "default", list.defaultId }, { "accounts", accounts } };
	return document.dump();
}

AccountList FromJson(const std::string& text)
{
	AccountList list;
	const Json document = Json::parse(text, nullptr, false);
	if (document.is_discarded() || !document.is_object())
	{
		return list;
	}
	const auto accounts = document.find("accounts");
	if (accounts == document.end() || !accounts->is_array())
	{
		return list;
	}
	for (const Json& entry : *accounts)
	{
		if (!entry.is_object() || list.accounts.size() >= MAX_ACCOUNTS)
		{
			continue;
		}
		SavedAccount account;
		account.id = static_cast<int>(Number(entry, "id"));
		account.userId = Number(entry, "user_id");
		account.displayName = Text(entry, "display_name");
		account.lastUsed = Number(entry, "last_used");
		account.refreshToken = Text(entry, "refresh_token");
		account.permissionTicket = Text(entry, "permission_ticket");
		account.server.mode = Text(entry, "server_mode");
		account.server.address = Text(entry, "server_address");
		// A carried over login that changed its server before its first sign-in has neither a token nor a user.
		const auto pending = entry.find("sign_in_pending");
		const bool signInPending = pending != entry.end() && pending->is_boolean() && pending->get<bool>();
		if ((account.refreshToken.empty() && account.userId == 0 && !signInPending) || (account.server.mode != "automatic" && account.server.mode != "custom"))
		{
			continue;
		}
		if (account.server.mode == "automatic")
		{
			account.server.address.clear();
		}
		if (account.id <= 0 || Find(list, account.id) != nullptr)
		{
			account.id = NextId(list);
		}
		list.accounts.push_back(account);
	}
	list.defaultId = static_cast<int>(Number(document, "default"));
	if (Find(list, list.defaultId) == nullptr)
	{
		list.defaultId = 0;
	}
	return list;
}

bool ReplaceRefreshToken(AccountList& list, const std::string& oldToken, const std::string& newToken)
{
	for (SavedAccount& account : list.accounts)
	{
		if (!oldToken.empty() && account.refreshToken == oldToken)
		{
			account.refreshToken = newToken;
			return true;
		}
	}
	return false;
}

int CalendarDaysBetween(const std::tm& from, const std::tm& to)
{
	const auto day = [](const std::tm& date)
	{
		return std::chrono::sys_days(std::chrono::year(date.tm_year + 1900) / (date.tm_mon + 1) / date.tm_mday);
	};
	return static_cast<int>((day(to) - day(from)).count());
}

ServerChoice ServerOf(const ServiceConnectionSettings& settings)
{
	ServerChoice choice;
	choice.mode = settings.serverMode == "custom" ? "custom" : "automatic";
	if (choice.mode == "custom")
	{
		choice.address = settings.serverAddress;
	}
	return choice;
}

ServiceConnectionSettings WithServer(const ServiceConnectionSettings& settings, const ServerChoice& choice)
{
	ServiceConnectionSettings result = settings;
	result.serverMode = choice.mode;
	result.serverAddress = choice.mode == "custom" ? choice.address : std::string();
	return result;
}

std::string LegacyTokenKey(const ServerChoice& choice)
{
	return ServiceConnection::CredentialServerKey(WithServer(ServiceConnectionSettings(), choice));
}

AccountList Load(const std::string& clientId, const ServerChoice& server)
{
	std::string document;
	if (ServiceConnection::LoadAccounts(clientId, document))
	{
		return FromJson(document);
	}
	const std::string serverKey = LegacyTokenKey(server);
	if (serverKey.empty())
	{
		return AccountList();
	}
	document = ServiceConnection::MoveLegacyLoginToAccounts(clientId, { serverKey + "|" + clientId, serverKey },
		[&server](const std::string& token, const std::string& ticket)
		{
			AccountList carried;
			SavedAccount account;
			account.refreshToken = token;
			account.permissionTicket = ticket;
			account.server = server;
			account.lastUsed = NowSeconds();
			carried.defaultId = Upsert(carried, account, 0);
			return ToJson(carried);
		});
	return FromJson(document);
}

bool Save(const std::string& clientId, const AccountList& list)
{
	return ServiceConnection::SaveAccounts(clientId, ToJson(list));
}
}
