#pragma once

#include <functional>
#include <string>
#include <vector>

// One DPAPI-protected credentials.json holds the GO login token of every server and the proxy logins.
// Every save reads the whole file, changes its own entry and writes the file back, so no entry wipes another.
// When the file cannot be read, decrypted or written, one log line with the error code is written (no secrets), the value
// stays in memory for this session and nothing blocks.
namespace ServiceConnection
{
// the file path is asked for on every use, so it follows the instance of a multi-instance debug build
void ConfigureCredentialStore(std::string (*pathProvider)());
void SetCredentialLogSink(void (*sink)(const std::string&));

// returns false when the value could not be saved to the file, it is then kept for this session
bool SaveProxyLogin(const std::string& proxyKey, const std::string& user, const std::string& password);
bool LoadProxyLogin(const std::string& proxyKey, std::string& user, std::string& password);
bool DeleteProxyLogin(const std::string& proxyKey);

bool SaveRefreshToken(const std::string& serverKey, const std::string& token);
bool LoadRefreshToken(const std::string& serverKey, std::string& token);
bool DeleteRefreshToken(const std::string& serverKey);
// the permission ticket the service signed for the saved login of a server
bool SavePermissionTicket(const std::string& serverKey, const std::string& ticket);
bool LoadPermissionTicket(const std::string& serverKey, std::string& ticket);
bool DeletePermissionTicket(const std::string& serverKey);

// the saved accounts of one OAuth client as a JSON document, see GenOnlineAccounts
bool LoadAccounts(const std::string& clientId, std::string& document);
bool SaveAccounts(const std::string& clientId, const std::string& document);
// When clientId has no saved accounts, takes the token and ticket of the first of legacyKeys that holds a token, builds the accounts of
// clientId from them with makeDocument and writes that document and the removal of that key in one write. Returns the
// document, empty when clientId already had accounts or no legacy key held a token.
std::string MoveLegacyLoginToAccounts(const std::string& clientId, const std::vector<std::string>& legacyKeys,
	const std::function<std::string(const std::string& token, const std::string& ticket)>& makeDocument);
}
