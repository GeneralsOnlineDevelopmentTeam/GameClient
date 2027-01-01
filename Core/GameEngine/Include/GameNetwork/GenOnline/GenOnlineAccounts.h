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

#include <cstddef>
#include <cstdint>
#include <ctime>
#include <string>
#include <vector>

struct ServiceConnectionSettings;

// The saved accounts of one game. Each one keeps its own refresh token, permission ticket and server, and the default one signs in
// at the start. The list lives in the accounts section of credentials.json, one entry per OAuth client, because Generals and Zero Hour
// sign in as different clients.
namespace GenOnlineAccounts
{
constexpr size_t MAX_ACCOUNTS = 3;

struct ServerChoice
{
	// "automatic" or "custom", as ServiceConnectionSettings::serverMode
	std::string mode = "automatic";
	// the normalized origin of a custom server, empty for automatic
	std::string address;

	bool operator==(const ServerChoice& other) const { return mode == other.mode && address == other.address; }
	bool operator!=(const ServerChoice& other) const { return !(*this == other); }
};

struct SavedAccount
{
	// Local to this list and never reused within it, so the default survives a removal.
	int id = 0;
	// 0 for a login carried over from a client that saved no account, until its first sign-in names it.
	int64_t userId = 0;
	std::string displayName;
	// Unix seconds of the last sign-in.
	int64_t lastUsed = 0;
	// Empty after a change of server until the next sign-in.
	std::string refreshToken;
	std::string permissionTicket;
	ServerChoice server;
};

struct AccountList
{
	std::vector<SavedAccount> accounts;
	// The id of the account that signs in at the start, 0 for none.
	int defaultId = 0;
};

bool CanAdd(const AccountList& list);
SavedAccount* Find(AccountList& list, int id);
const SavedAccount* Find(const AccountList& list, int id);
const SavedAccount* DefaultAccount(const AccountList& list);
// Most recently used first.
std::vector<const SavedAccount*> Ordered(const AccountList& list);

// Saves account into the entry with intoId, or into the entry of the same user on the same server, or as a new entry. Another entry
// of the same user on the same server is dropped. Past the limit the least recently used other entry goes. Returns the id of the entry.
int Upsert(AccountList& list, const SavedAccount& account, int intoId);
// A removed default passes to the most recently used account left.
void Remove(AccountList& list, int id);
void SetDefault(AccountList& list, int id);
// Drops the refresh token and permission ticket of an account the service no longer accepts. The account and its server stay for the next sign-in.
void DropLogin(AccountList& list, int id);
// Moves an account to another server and drops its refresh token and permission ticket, which only the old server accepts.
// False when the account is missing or already on that server.
bool ChangeServer(AccountList& list, int id, const ServerChoice& server);

std::string ToJson(const AccountList& list);
// Entries without a refresh token or a user that are not marked as waiting for their first sign-in, with an unknown server mode or past the limit are dropped.
AccountList FromJson(const std::string& text);

// Gives the account that holds oldToken the token the service replaced it with. False when no account holds it.
bool ReplaceRefreshToken(AccountList& list, const std::string& oldToken, const std::string& newToken);
// The number of midnights between two local times, negative when to is on an earlier day.
int CalendarDaysBetween(const std::tm& from, const std::tm& to);

ServerChoice ServerOf(const ServiceConnectionSettings& settings);
// settings with the server of choice, the proxy stays as it is
ServiceConnectionSettings WithServer(const ServiceConnectionSettings& settings, const ServerChoice& choice);
// The key of the server in the tokens section that a client before saved accounts used, empty for a custom server without a valid address.
std::string LegacyTokenKey(const ServerChoice& choice);

// The saved accounts of clientId. A login saved by a client before saved accounts, under the key of server with or without the
// client id, moves into the list as its first account in the same write.
AccountList Load(const std::string& clientId, const ServerChoice& server);
// false when the list could not be written to the file, it is then kept for this session
bool Save(const std::string& clientId, const AccountList& list);
}
