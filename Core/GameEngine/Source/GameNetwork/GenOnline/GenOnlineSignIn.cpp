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

#if defined(_WIN32)
#include <winsock2.h>
#include <ws2tcpip.h>
#include <bcrypt.h>
#include "GameNetwork/GenOnline/Provider/GenOnlinePluginPlatform.h"
#include <shellapi.h>
#else
#include <winsock.h>
#include <openssl/sha.h>
#include <spawn.h>
#include <sys/wait.h>
#if !defined(__APPLE__)
#include <sys/random.h>
#endif
extern char** environ;
#endif

#include "GameNetwork/GenOnline/GenOnlineSignIn.h"
#include "GameNetwork/GenOnline/GenOnlineInterfaces.h"
#include "GameNetwork/GenOnline/GenOnlineRealtimeBridge.h"
#include "GameNetwork/GenOnline/HTTP/HTTPManager.h"
#include "GameNetwork/GenOnline/HTTP/HTTPRequest.h"
#include "GameNetwork/GenOnline/ServiceEndpointPolicy.h"

#if defined(_WIN32)
#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "bcrypt.lib")
#endif

using namespace GenOnlineRealtime;

extern HWND ApplicationHWnd;

namespace
{

// Brings the game window back in front of the browser. Windows refuses this while another program has the focus, the taskbar button then flashes instead.
void BringGameWindowToFront()
{
#if !defined(_WIN32)
	// Raise the SDL window after the browser sign-in.
#else
	if (ApplicationHWnd == nullptr)
	{
		return;
	}
	if (IsIconic(ApplicationHWnd))
	{
		ShowWindow(ApplicationHWnd, SW_RESTORE);
	}
	if (SetForegroundWindow(ApplicationHWnd))
	{
		return;
	}
	FLASHWINFO flash = {};
	flash.cbSize = sizeof(flash);
	flash.hwnd = ApplicationHWnd;
	flash.dwFlags = FLASHW_ALL | FLASHW_TIMERNOFG;
	FlashWindowEx(&flash);
#endif
}

constexpr int64_t BROWSER_TIMEOUT_MS = 10 * 60 * 1000;
constexpr int64_t LOOPBACK_REQUEST_TIMEOUT_MS = 3000;
constexpr size_t LOOPBACK_MAX_REQUEST_BYTES = 8192;

int64_t SignInNowMs()
{
	return static_cast<int64_t>(GetTickCount64());
}

std::vector<uint8_t> RandomBytes(size_t count)
{
	std::vector<uint8_t> bytes(count);
#if !defined(_WIN32)
#if defined(__APPLE__)
	arc4random_buf(bytes.data(), bytes.size());
#elif defined(__EMSCRIPTEN__)
	// getentropy fills at most 256 bytes per call.
	for (size_t offset = 0; offset < bytes.size(); offset += 256)
	{
		if (getentropy(bytes.data() + offset, std::min<size_t>(256, bytes.size() - offset)) != 0)
		{
			bytes.clear();
			break;
		}
	}
#else
	if (getrandom(bytes.data(), bytes.size(), 0) != (ssize_t)bytes.size())
	{
		bytes.clear();
	}
#endif
#else
	if (!BCRYPT_SUCCESS(BCryptGenRandom(nullptr, bytes.data(), static_cast<ULONG>(bytes.size()), BCRYPT_USE_SYSTEM_PREFERRED_RNG)))
	{
		bytes.clear();
	}
#endif
	return bytes;
}

std::vector<uint8_t> Sha256(const std::string& data)
{
	std::vector<uint8_t> digest(32);
#if !defined(_WIN32)
	SHA256(reinterpret_cast<const unsigned char*>(data.data()), data.size(), digest.data());
#else
	// BCryptHash needs Windows 10, the platform hash runs on Windows 7.
	std::array<uint8_t, 32> hash;
	if (GenOnlinePluginPlatform::ComputeSha256OfData(data.data(), data.size(), hash))
	{
		digest.assign(hash.begin(), hash.end());
	}
	else
	{
		digest.clear();
	}
#endif
	return digest;
}

// The configuration is null when no host answered with a valid one.
typedef std::function<void(const OpenIdConfiguration* configuration, const std::string& error)> DiscoveredFn;

void Discover(const std::string& origin, const std::vector<std::string>& hosts, size_t index, DiscoveredFn done)
{
	const std::string host = hosts[index];
	const std::string url = ServiceConnection::SignInDiscoveryURL(host);
	std::map<std::string, std::string> headers;
	GenOnlineServicesManager::GetInstance()->GetHTTPManager()->SendGETRequest(url.c_str(), EIPProtocolVersion::DONT_CARE, headers,
		[origin, hosts, index, host, done](bool bSuccess, int statusCode, std::string strBody, HTTPRequest*)
		{
			std::string error;
			const std::string issuer = ServiceConnection::SignInIssuer(origin);
			OpenIdConfiguration configuration;
			if (!bSuccess || statusCode != 200)
			{
				error = "the discovery document on " + host + " answered " + std::to_string(statusCode);
			}
			else if (ParseOpenIdConfiguration(strBody, issuer, issuer, configuration, error))
			{
				// Only the game calls through the base that answered, the browser keeps the issuer host where the providers send the player back.
				configuration.token_endpoint = ServiceConnection::ThroughSignInHost(configuration.token_endpoint, issuer, host);
				configuration.revocation_endpoint = ServiceConnection::ThroughSignInHost(configuration.revocation_endpoint, issuer, host);
				configuration.device_authorization_endpoint = ServiceConnection::ThroughSignInHost(configuration.device_authorization_endpoint, issuer, host);
				done(&configuration, std::string());
				return;
			}
			if (index + 1 < hosts.size())
			{
				Discover(origin, hosts, index + 1, done);
				return;
			}
			done(nullptr, error);
		});
}

void SendRevoke(const std::string& endpoint, const std::string& refreshToken, std::function<void()> done, std::function<void()> onSend)
{
	const std::string body = EncodeForm(RevokeTokenForm(GENONLINE_CLIENT_ID, refreshToken));
	// Revoking the old token is safe at any time, so the retry needs no wanted check.
	GenOnlineRealtimeBridge::SendWithStandbyRetry("POST revoke",
		[endpoint, body, onSend](GenOnlineRealtimeBridge::HTTPDoneCallback fnAnswer)
		{
			if (onSend != nullptr)
			{
				onSend();
			}
			GenOnlineServicesManager* pManager = GenOnlineServicesManager::GetInstance();
			if (pManager == nullptr || pManager->GetHTTPManager() == nullptr)
			{
				fnAnswer(false, 0, std::string(), nullptr);
				return;
			}
			std::map<std::string, std::string> headers;
			headers["Content-Type"] = "application/x-www-form-urlencoded";
			pManager->GetHTTPManager()->SendPOSTRequest(endpoint.c_str(), EIPProtocolVersion::DONT_CARE, headers, body.c_str(), fnAnswer, nullptr, -1, true);
		},
		[done](bool, int statusCode, std::string, HTTPRequest*)
		{
			NetworkLog(ELogVerbosity::LOG_RELEASE, "[SignIn] Revoke answered %d", statusCode);
			if (done != nullptr)
			{
				done();
			}
		});
}

} // namespace

// Waits on 127.0.0.1 for the browser to return from the sign-in. Only the loopback interface is
// bound, so other machines cannot reach it. Requests other than the callback get a 404.
class LoopbackListener
{
public:
	~LoopbackListener()
	{
		Close();
	}

	bool Open()
	{
		WSADATA data;
		if (WSAStartup(MAKEWORD(2, 2), &data) != 0)
		{
			return false;
		}
		m_wsaStarted = true;

		m_listen = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
		if (m_listen == INVALID_SOCKET)
		{
			return false;
		}
		sockaddr_in address = {};
		address.sin_family = AF_INET;
		address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
		address.sin_port = 0;
		u_long nonBlocking = 1;
#if defined(_WIN32)
		int length = sizeof(address);
#else
		socklen_t length = sizeof(address);
#endif
		if (bind(m_listen, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0 ||
			listen(m_listen, 4) != 0 ||
			ioctlsocket(m_listen, FIONBIO, &nonBlocking) != 0 ||
			getsockname(m_listen, reinterpret_cast<sockaddr*>(&address), &length) != 0)
		{
			return false;
		}
		m_port = ntohs(address.sin_port);
		return true;
	}

	int Port() const
	{
		return m_port;
	}

	// Returns true when a request carried the callback of this sign-in. Other requests, including a callback
	// with another state, are answered and dropped, so a stray request cannot end the sign-in.
	bool Poll(const std::string& expectedState, const std::string& serviceName, LoopbackCallback& result)
	{
		if (m_listen == INVALID_SOCKET)
		{
			return false;
		}
		if (m_client == INVALID_SOCKET)
		{
			m_client = accept(m_listen, nullptr, nullptr);
			if (m_client == INVALID_SOCKET)
			{
				return false;
			}
			u_long nonBlocking = 1;
			ioctlsocket(m_client, FIONBIO, &nonBlocking);
			m_request.clear();
			m_clientDeadline = SignInNowMs() + LOOPBACK_REQUEST_TIMEOUT_MS;
		}

		char buffer[2048];
		const int received = recv(m_client, buffer, sizeof(buffer), 0);
		if (received > 0)
		{
			m_request.append(buffer, received);
		}
		else if (received == 0 || WSAGetLastError() != WSAEWOULDBLOCK)
		{
			CloseClient();
			return false;
		}

		if (m_request.find("\r\n") == std::string::npos)
		{
			if (m_request.size() > LOOPBACK_MAX_REQUEST_BYTES || SignInNowMs() > m_clientDeadline)
			{
				CloseClient();
			}
			return false;
		}

		result = ParseLoopbackRequest(m_request, expectedState);
		switch (result.kind)
		{
		case LoopbackCallback::Kind::Code:
			Respond("200 OK", true, "You're signed in", "You can close this tab and return to the game.", serviceName);
			break;
		case LoopbackCallback::Kind::Ignore:
			Respond("404 Not Found", false, "Not found", "There is nothing here.", serviceName);
			break;
		default:
			Respond("400 Bad Request", false, "Sign-in didn't finish", "Return to the game and try again.", serviceName);
			break;
		}
		CloseClient();
		return result.kind == LoopbackCallback::Kind::Code || result.kind == LoopbackCallback::Kind::Error;
	}

	void Close()
	{
		CloseClient();
		if (m_listen != INVALID_SOCKET)
		{
			closesocket(m_listen);
			m_listen = INVALID_SOCKET;
		}
		if (m_wsaStarted)
		{
			WSACleanup();
			m_wsaStarted = false;
		}
	}

private:
	void Respond(const char* status, bool success, const char* title, const char* text, const std::string& serviceName)
	{
		std::string body = CallbackPage(success, title, text, serviceName);
		std::string response = std::string("HTTP/1.1 ") + status + "\r\nContent-Type: text/html; charset=utf-8\r\nCache-Control: no-store\r\nConnection: close\r\nContent-Length: " +
			std::to_string(body.size()) + "\r\n\r\n" + body;
		// The answer is small, a short wait for the send buffer is enough.
		u_long blocking = 0;
		ioctlsocket(m_client, FIONBIO, &blocking);
		DWORD timeout = 1000;
		setsockopt(m_client, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&timeout), sizeof(timeout));
		send(m_client, response.data(), static_cast<int>(response.size()), 0);
		shutdown(m_client, SD_SEND);
	}

	void CloseClient()
	{
		if (m_client != INVALID_SOCKET)
		{
			closesocket(m_client);
			m_client = INVALID_SOCKET;
		}
		m_request.clear();
	}

	bool m_wsaStarted = false;
	SOCKET m_listen = INVALID_SOCKET;
	SOCKET m_client = INVALID_SOCKET;
	int m_port = 0;
	std::string m_request;
	int64_t m_clientDeadline = 0;
};

GenOnlineSignIn::GenOnlineSignIn()
{
}

GenOnlineSignIn::~GenOnlineSignIn()
{
}

void GenOnlineSignIn::Start(const std::string& origin, DoneFn done, bool promptLogin)
{
	Cancel();
	const int attempt = m_attempt;
	m_done = done;
	m_viaBrowser = true;
	m_promptLogin = promptLogin;
	WithDiscovery(origin, attempt, [this, attempt]()
		{
			OpenBrowser(attempt);
		});
}

void GenOnlineSignIn::StartOnDevice(const std::string& origin, DeviceCodeFn codeReady, DoneFn done)
{
	Cancel();
	const int attempt = m_attempt;
	m_done = done;
	m_viaBrowser = false;
	WithDiscovery(origin, attempt, [this, attempt, codeReady]()
		{
			RequestDeviceCode(attempt, codeReady);
		});
}

void GenOnlineSignIn::Refresh(const std::string& origin, const std::string& refreshToken, DoneFn done, LateTokensFn lateTokens)
{
	Cancel();
	const int attempt = m_attempt;
	m_done = done;
	m_viaBrowser = false;
	WithDiscovery(origin, attempt, [this, attempt, refreshToken, lateTokens]()
		{
			PostTokenForm(RefreshTokenForm(GENONLINE_CLIENT_ID, refreshToken), attempt, refreshToken, lateTokens);
		});
}

void GenOnlineSignIn::Revoke(const std::string& origin, const std::string& refreshToken, std::function<void()> done, std::function<void()> onSend)
{
	auto fnRevoke = [refreshToken, done, onSend](const std::string& endpoint)
	{
		if (!endpoint.empty())
		{
			SendRevoke(endpoint, refreshToken, done, onSend);
		}
		else if (done != nullptr)
		{
			done();
		}
	};
	GenOnlineServicesManager* pManager = GenOnlineServicesManager::GetInstance();
	if (refreshToken.empty() || origin.empty() || pManager == nullptr || pManager->GetHTTPManager() == nullptr)
	{
		fnRevoke(std::string());
		return;
	}
	if (origin == m_discoveredOrigin)
	{
		fnRevoke(m_discovery.revocation_endpoint);
		return;
	}
	// A player who removes a saved account before any sign-in has no endpoints yet.
	Discover(origin, ServiceConnection::SignInHosts(origin), 0, [fnRevoke](const OpenIdConfiguration* configuration, const std::string& error)
		{
			if (configuration == nullptr)
			{
				NetworkLog(ELogVerbosity::LOG_RELEASE, "[SignIn] The removed login was not revoked, %s", error.c_str());
			}
			fnRevoke(configuration != nullptr ? configuration->revocation_endpoint : std::string());
		});
}

void GenOnlineSignIn::Cancel()
{
	++m_attempt;
	m_done = nullptr;
	m_listener.reset();
	m_browserDeadline = -1;
	m_state.clear();
	m_codeVerifier.clear();
	m_deviceCode.clear();
	m_deviceNextPoll = -1;
	m_deviceDeadline = -1;
	m_devicePollInFlight = false;
}

void GenOnlineSignIn::Tick()
{
	TickDevice();
	if (m_listener == nullptr)
	{
		return;
	}
	const int attempt = m_attempt;
	if (SignInNowMs() > m_browserDeadline)
	{
		Result result;
		result.error = "the browser sign-in timed out";
		Finish(attempt, result);
		return;
	}

	LoopbackCallback callback;
	if (!m_listener->Poll(m_state, m_discovery.service_name, callback))
	{
		return;
	}
	m_listener.reset();
	m_browserDeadline = -1;

	if (callback.kind == LoopbackCallback::Kind::Code)
	{
		ExchangeCode(callback.code, attempt);
		return;
	}
	Result result;
	result.outcome = callback.kind == LoopbackCallback::Kind::Error && callback.error == "access_denied" ? Outcome::Cancelled : Outcome::Failed;
	result.error = callback.error;
	Finish(attempt, result);
}

void GenOnlineSignIn::WithDiscovery(const std::string& origin, int attempt, std::function<void()> next)
{
	if (!origin.empty() && origin == m_discoveredOrigin && !m_discoverAgain)
	{
		next();
		return;
	}
	if (origin.empty())
	{
		Result result;
		result.error = "no service origin";
		Finish(attempt, result);
		return;
	}

	Discover(origin, ServiceConnection::SignInHosts(origin), 0, [this, attempt, origin, next](const OpenIdConfiguration* configuration, const std::string& error)
		{
			if (attempt != m_attempt)
			{
				return;
			}
			if (configuration == nullptr)
			{
				Result result;
				result.error = error;
				Finish(attempt, result);
				return;
			}
			m_discovery = *configuration;
			m_discoveredOrigin = origin;
			m_discoverAgain = false;
			next();
		});
}

void GenOnlineSignIn::OpenBrowser(int attempt)
{
	if (attempt != m_attempt)
	{
		return;
	}
	Result failure;
	const std::vector<uint8_t> verifierBytes = RandomBytes(32);
	const std::vector<uint8_t> stateBytes = RandomBytes(16);
	if (verifierBytes.empty() || stateBytes.empty())
	{
		failure.error = "no random bytes for the sign-in";
		Finish(attempt, failure);
		return;
	}

	m_listener = std::make_unique<LoopbackListener>();
	if (!m_listener->Open())
	{
		m_listener.reset();
		failure.error = "the sign-in listener could not start";
		Finish(attempt, failure);
		return;
	}

	m_codeVerifier = PkceVerifier(verifierBytes);
	m_state = Base64UrlEncode(stateBytes);
	m_redirectUri = LoopbackRedirectUri(m_listener->Port());
	const std::string challenge = PkceChallenge(m_codeVerifier, Sha256);
	if (challenge.empty())
	{
		m_listener.reset();
		failure.error = "the sign-in challenge could not be computed";
		Finish(attempt, failure);
		return;
	}
	m_browserDeadline = SignInNowMs() + BROWSER_TIMEOUT_MS;

	const std::string url = BuildAuthorizeUrl(m_discovery.authorization_endpoint, GENONLINE_CLIENT_ID, m_redirectUri, m_state, challenge, m_promptLogin);
	NetworkLog(ELogVerbosity::LOG_RELEASE, "[SignIn] Opening the browser sign-in, listening on port %d", m_listener->Port());
#if !defined(_WIN32)
	// The desktop opens the sign-in page in the default browser.
#if defined(__APPLE__)
	const char* opener = "open";
#else
	const char* opener = "xdg-open";
#endif
	// GenOnline @fix bobtista 05/12/2026 Start the opener in the background through the shell, which exits at once, so an opener that waits for the browser cannot block the game.
	char* const arguments[] = { const_cast<char*>("/bin/sh"), const_cast<char*>("-c"), const_cast<char*>("\"$0\" \"$1\" >/dev/null 2>&1 &"), const_cast<char*>(opener), const_cast<char*>(url.c_str()), nullptr };
	pid_t child = 0;
	if (posix_spawn(&child, "/bin/sh", nullptr, nullptr, arguments, environ) == 0)
	{
		int status = 0;
		waitpid(child, &status, 0);
	}
#else
	ShellExecuteA(NULL, "open", url.c_str(), NULL, NULL, SW_SHOWNORMAL);
#endif
}

void GenOnlineSignIn::RequestDeviceCode(int attempt, DeviceCodeFn codeReady)
{
	if (attempt != m_attempt)
	{
		return;
	}
	if (m_discovery.device_authorization_endpoint.empty())
	{
		Result result;
		result.outcome = Outcome::Unsupported;
		result.error = "the server offers no sign-in on another device";
		Finish(attempt, result);
		return;
	}
	std::map<std::string, std::string> headers;
	headers["Content-Type"] = "application/x-www-form-urlencoded";
	const std::string body = EncodeForm(DeviceAuthorizationForm(GENONLINE_CLIENT_ID));
	const std::string origin = m_discoveredOrigin;
	GenOnlineServicesManager::GetInstance()->GetHTTPManager()->SendPOSTRequest(m_discovery.device_authorization_endpoint.c_str(), EIPProtocolVersion::DONT_CARE, headers, body.c_str(),
		[this, attempt, codeReady, origin](bool bSuccess, int statusCode, std::string strBody, HTTPRequest*)
		{
			m_discoverAgain |= ShouldDiscoverAgain(bSuccess, statusCode);
			if (attempt != m_attempt)
			{
				return;
			}
			Result result;
			DeviceAuthorization authorization;
			if (!bSuccess || statusCode != 200)
			{
				OAuthError error;
				try
				{
					error = nlohmann::json::parse(strBody).get<OAuthError>();
				}
				catch (const std::exception&)
				{
				}
				// A client the server has not allowed the grant for answers unauthorized_client.
				result.outcome = error.error == "unauthorized_client" || error.error == "unsupported_grant_type" ? Outcome::Unsupported : Outcome::Failed;
				result.error = "the device authorization endpoint answered " + std::to_string(statusCode) + (error.error.empty() ? std::string() : " " + error.error);
				Finish(attempt, result);
				return;
			}
			if (!ParseDeviceAuthorization(strBody, origin, authorization, result.error))
			{
				Finish(attempt, result);
				return;
			}
			m_deviceCode = authorization.device_code;
			m_deviceIntervalSeconds = authorization.interval;
			m_deviceDeadline = SignInNowMs() + authorization.expires_in * 1000;
			m_deviceNextPoll = SignInNowMs() + m_deviceIntervalSeconds * 1000;
			m_devicePollInFlight = false;
			NetworkLog(ELogVerbosity::LOG_RELEASE, "[SignIn] Waiting for the sign-in on another device, polling every %d s for %lld s", m_deviceIntervalSeconds, (long long)authorization.expires_in);

			DeviceCode code;
			code.userCode = authorization.user_code;
			code.verificationUri = authorization.verification_uri;
			code.verificationUriComplete = authorization.verification_uri_complete.empty() ? authorization.verification_uri : authorization.verification_uri_complete;
			code.expiresInSeconds = authorization.expires_in;
			if (codeReady != nullptr)
			{
				codeReady(code);
			}
		}, nullptr, -1, true);
}

void GenOnlineSignIn::TickDevice()
{
	if (m_deviceNextPoll == -1 || m_devicePollInFlight)
	{
		return;
	}
	const int attempt = m_attempt;
	const int64_t now = SignInNowMs();
	if (now >= m_deviceDeadline)
	{
		Result result;
		result.outcome = Outcome::Expired;
		result.error = "the code for the other device ran out";
		Finish(attempt, result);
		return;
	}
	if (now >= m_deviceNextPoll)
	{
		PollDevice(attempt);
	}
}

void GenOnlineSignIn::PollDevice(int attempt)
{
	m_devicePollInFlight = true;
	std::map<std::string, std::string> headers;
	headers["Content-Type"] = "application/x-www-form-urlencoded";
	const std::string body = EncodeForm(DeviceCodeTokenForm(GENONLINE_CLIENT_ID, m_deviceCode));
	GenOnlineServicesManager::GetInstance()->GetHTTPManager()->SendPOSTRequest(m_discovery.token_endpoint.c_str(), EIPProtocolVersion::DONT_CARE, headers, body.c_str(),
		[this, attempt](bool bSuccess, int statusCode, std::string strBody, HTTPRequest*)
		{
			m_discoverAgain |= ShouldDiscoverAgain(bSuccess, statusCode);
			if (attempt != m_attempt)
			{
				return;
			}
			m_devicePollInFlight = false;
			const DevicePollResult poll = DecideDevicePoll(bSuccess, statusCode, strBody);
			Result result;
			result.error = poll.error;
			switch (poll.action)
			{
			case DevicePollAction::Wait:
			case DevicePollAction::SlowDown:
				m_deviceIntervalSeconds = NextDeviceInterval(m_deviceIntervalSeconds, poll.action);
				m_deviceNextPoll = SignInNowMs() + m_deviceIntervalSeconds * 1000;
				return;
			case DevicePollAction::Succeeded:
				result.outcome = Outcome::Succeeded;
				result.tokens = poll.tokens;
				break;
			case DevicePollAction::Denied:
				result.outcome = Outcome::Denied;
				break;
			case DevicePollAction::Expired:
				result.outcome = Outcome::Expired;
				break;
			case DevicePollAction::Failed:
				result.outcome = Outcome::Failed;
				break;
			}
			Finish(attempt, result);
		}, nullptr, -1, true);
}

void GenOnlineSignIn::ExchangeCode(const std::string& code, int attempt)
{
	PostTokenForm(CodeTokenForm(GENONLINE_CLIENT_ID, code, m_codeVerifier, m_redirectUri), attempt);
}

static bool ParseTokens(const std::string& body, TokenResponse& tokens)
{
	try
	{
		tokens = nlohmann::json::parse(body).get<TokenResponse>();
	}
	catch (const std::exception&)
	{
		return false;
	}
	return !tokens.access_token.empty() && !tokens.refresh_token.empty();
}

// A public client sends no secret, and the session token never goes to the token endpoint.
void GenOnlineSignIn::PostTokenForm(const FormFields& form, int attempt, const std::string& refreshToken, LateTokensFn lateTokens)
{
	if (attempt != m_attempt)
	{
		return;
	}
	std::map<std::string, std::string> headers;
	headers["Content-Type"] = "application/x-www-form-urlencoded";
	const std::string body = EncodeForm(form);
	if (!refreshToken.empty())
	{
		m_refreshTokensInFlight.insert(refreshToken);
	}
	GenOnlineServicesManager::GetInstance()->GetHTTPManager()->SendPOSTRequest(m_discovery.token_endpoint.c_str(), EIPProtocolVersion::DONT_CARE, headers, body.c_str(),
		[this, attempt, refreshToken, lateTokens](bool bSuccess, int statusCode, std::string strBody, HTTPRequest*)
		{
			const auto spent = m_refreshTokensInFlight.find(refreshToken);
			if (spent != m_refreshTokensInFlight.end())
			{
				m_refreshTokensInFlight.erase(spent);
			}
			m_discoverAgain |= ShouldDiscoverAgain(bSuccess, statusCode);
			if (attempt != m_attempt)
			{
				TokenResponse tokens;
				if (lateTokens != nullptr && bSuccess && statusCode == 200 && ParseTokens(strBody, tokens))
				{
					lateTokens(tokens);
				}
				return;
			}
			Result result;
			if (bSuccess && statusCode == 200)
			{
				try
				{
					result.tokens = nlohmann::json::parse(strBody).get<TokenResponse>();
					if (!result.tokens.access_token.empty() && !result.tokens.refresh_token.empty())
					{
						result.outcome = Outcome::Succeeded;
					}
					else
					{
						result.error = "the token response has no tokens";
					}
				}
				catch (const std::exception&)
				{
					result.error = "malformed token response";
				}
				Finish(attempt, result);
				return;
			}

			// The body of a failed token request holds only the OAuth error, never a token.
			OAuthError error;
			try
			{
				error = nlohmann::json::parse(strBody).get<OAuthError>();
			}
			catch (const std::exception&)
			{
			}
			result.outcome = error.error == "invalid_grant" ? Outcome::InvalidGrant : Outcome::Failed;
			result.error = "the token endpoint answered " + std::to_string(statusCode) + (error.error.empty() ? std::string() : " " + error.error);
			// The description says why a saved login was refused, such as a refresh token that was already redeemed or revoked.
			if (error.error_description.has_value() && !error.error_description->empty())
			{
				result.error += ": " + error.error_description->substr(0, 200);
			}
			Finish(attempt, result);
		}, nullptr, -1, true);
}

void GenOnlineSignIn::Finish(int attempt, const Result& result)
{
	if (attempt != m_attempt)
	{
		return;
	}
	m_listener.reset();
	m_browserDeadline = -1;
	m_codeVerifier.clear();
	m_state.clear();
	m_deviceCode.clear();
	m_deviceNextPoll = -1;
	m_deviceDeadline = -1;
	m_devicePollInFlight = false;
	DoneFn done = m_done;
	m_done = nullptr;
	if (result.outcome != Outcome::Succeeded)
	{
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[SignIn] %s", result.error.c_str());
	}
	else if (m_viaBrowser)
	{
		BringGameWindowToFront();
	}
	if (done)
	{
		done(result);
	}
}
