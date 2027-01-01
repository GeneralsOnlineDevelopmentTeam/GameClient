#include "GameNetwork/GenOnline/ServiceEndpointPolicy.h"
#include "GameNetwork/GenOnline/GenOnlineDefines.h"
#include "GameNetwork/GenOnline/Realtime/RealtimeRest.h"
#include "GameNetwork/GenOnline/Realtime/RealtimeSignIn.h"
#include "gitinfo.h"
#include "GameNetwork/GenOnline/json.hpp"
#include <algorithm>
#include <memory>
#include <cstdint>

namespace ServiceConnection
{
static std::string Lower(std::string value);
static std::string Part(CURLU* url, CURLUPart part);

bool NormalizeCustomEndpoint(const std::string& typed, std::string& origin, std::string& error)
{
	const std::string input = typed;
	origin.clear();
	error.clear();
	size_t first = input.find_first_not_of(" \t");
	if (first == std::string::npos)
	{
		error = "Enter the server address.";
		return false;
	}
	std::string value = input.substr(first, input.find_last_not_of(" \t") - first + 1);
	if (std::any_of(value.begin(), value.end(), [](unsigned char c) { return c <= 32 || c >= 127 || c == '\\'; }))
	{
		error = "The server address has characters that are not allowed.";
		return false;
	}
	const std::string lower = Lower(value);
	// plain http is only for a local development server on this computer
	const bool plain = lower.compare(0, 7, "http://") == 0;
	if (plain)
	{
		value.erase(0, 7);
	}
	else if (lower.compare(0, 8, "https://") == 0)
		value.erase(0, 8);
	else if (value.find("://") != std::string::npos)
	{
		error = "The server must use https, or http for a server on localhost, 127.0.0.1 or [::1].";
		return false;
	}
	if (value.find('@') != std::string::npos)
	{
		error = "The server address can't contain a user name or password.";
		return false;
	}
	if (value.find('?') != std::string::npos)
	{
		error = "The server address can't contain a query.";
		return false;
	}
	if (value.find('#') != std::string::npos)
	{
		error = "The server address can't contain a fragment.";
		return false;
	}
	const auto slash = value.find('/');
	if (slash != std::string::npos && slash + 1 != value.size())
	{
		error = "Enter only the host and port, without a path.";
		return false;
	}
	if (slash != std::string::npos)
		value.erase(slash);
	std::unique_ptr<CURLU, decltype(&curl_url_cleanup)> url(curl_url(), curl_url_cleanup);
	const std::string scheme = plain ? "http" : "https";
	const std::string defaultPort = plain ? "80" : "443";
	if (!url || curl_url_set(url.get(), CURLUPART_URL, (scheme + "://" + value).c_str(), 0) != CURLUE_OK)
	{
		error = "Enter a host name with an optional port, like server.example:8443.";
		return false;
	}
	const auto host = Lower(Part(url.get(), CURLUPART_HOST));
	const auto port = Part(url.get(), CURLUPART_PORT);
	if (host.empty() || host.find('%') != std::string::npos || !Part(url.get(), CURLUPART_ZONEID).empty() || port == "0")
	{
		error = "Enter a host name with an optional port, like server.example:8443.";
		return false;
	}
	if (plain && !GenOnlineRealtime::IsLoopbackHost(host))
	{
		error = "Plain http is allowed only for a server on localhost, 127.0.0.1 or [::1]. Other servers must use https.";
		return false;
	}
	origin = scheme + "://" + host + (port.empty() || port == defaultPort ? "" : ":" + port);
	return true;
}

std::string CredentialServerKey(const ServiceConnectionSettings& settings)
{
	if (settings.serverMode != "custom")
		return "go";
	std::string origin, error;
	return NormalizeCustomEndpoint(settings.serverAddress, origin, error) ? "custom:" + origin : std::string();
}

std::vector<std::string> BootstrapRoutes(const std::string& environment, const ServiceConnectionSettings& settings)
{
	// a custom server is the only route there is: no other server is tried for it
	if (settings.serverMode == "custom")
	{
		std::string origin, error;
		if ((environment != "dev" && environment != "test" && environment != "live") || !NormalizeCustomEndpoint(settings.serverAddress, origin, error))
			return {};
		return {origin};
	}
	if (environment == "dev")
		return {"https://localhost:9000"};
	// The alternate domains mirror the services for players whose network blocks generals.online.
	if (environment == "test")
		return {"https://api-test.generals.online", "https://api-test.go.oldanal.com", "https://api-test.go.killtoll.dad", "https://api-test.go.youbantoo.club"};
	if (environment != "live")
		return {};
	if (settings.serverMode != "automatic")
		return {};
	return {"https://api.generals.online", "https://api.go.oldanal.com", "https://api.go.killtoll.dad", "https://api.go.youbantoo.club"};
}

std::vector<std::string> MatchDataProxyHosts()
{
	// The mirror domains of the services, as for the API routes above.
	return {"matchdata.go.oldanal.com", "matchdata.go.killtoll.dad", "matchdata.go.youbantoo.club"};
}

std::string ThroughMatchDataProxy(const std::string& signedURL, const std::string& proxyHost)
{
	static const std::string scheme = "https://";
	if (proxyHost.empty() || signedURL.compare(0, scheme.size(), scheme) != 0)
		return {};
	const size_t pathStart = signedURL.find('/', scheme.size());
	if (pathStart == std::string::npos)
		return {};
	// the proxies forward the match data buckets of live and test, and refuse everything else
	const std::string path = signedURL.substr(pathStart);
	static const std::string bucketPrefix = "/genonline-matchdata-";
	if (path.compare(0, bucketPrefix.size(), bucketPrefix) != 0)
		return {};
	return scheme + proxyHost + path;
}

static const char* const LIVE_SIGN_IN_HOST = "https://login.generals.online";

std::string SignInIssuer(const std::string& origin)
{
	// Live issues its tokens from its sign-in host, test from its main route, every other service from its own origin.
	ServiceConnectionSettings automatic;
	for (const std::string environment : {"live", "test"})
	{
		const std::vector<std::string> routes = BootstrapRoutes(environment, automatic);
		if (std::find(routes.begin(), routes.end(), origin) != routes.end())
			return environment == "live" ? LIVE_SIGN_IN_HOST : routes.front();
	}
	return origin;
}

std::vector<std::string> SignInHosts(const std::string& origin)
{
	const std::string issuer = SignInIssuer(origin);
	// A mirror route tries the sign-in through its own host first. A live mirror forwards /login to the live sign-in host.
	std::string mirror;
	if (issuer == LIVE_SIGN_IN_HOST)
	{
		static const std::string livePrefix = "api.go.";
		if (RouteHost(origin).compare(0, livePrefix.size(), livePrefix) == 0)
			mirror = origin + "/login";
	}
	else if (issuer != origin)
		mirror = origin;
	if (mirror.empty())
		return {issuer};
	return {mirror, issuer};
}

std::string SignInDiscoveryURL(const std::string& signInHost)
{
	return signInHost + "/.well-known/openid-configuration";
}

std::string ThroughSignInHost(const std::string& endpoint, const std::string& issuer, const std::string& signInHost)
{
	if (endpoint.compare(0, issuer.size() + 1, issuer + "/") != 0)
		return endpoint;
	return signInHost + endpoint.substr(issuer.size());
}

std::string RouteHost(const std::string& route)
{
	const auto schemeEnd = route.find("://");
	if (schemeEnd == std::string::npos)
		return {};
	const auto start = schemeEnd + 3;
	return route.substr(start, route.find_first_of(":/", start) - start);
}

static std::string Lower(std::string value)
{
	std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) { return static_cast<char>(tolower(c)); });
	return value;
}

static bool EndsWith(const std::string& value, const std::string& suffix)
{
	return value.size() >= suffix.size() && value.compare(value.size() - suffix.size(), suffix.size(), suffix) == 0;
}

static std::string Part(CURLU* url, CURLUPart part)
{
	char* value = nullptr;
	if (curl_url_get(url, part, &value, CURLU_DEFAULT_PORT) != CURLUE_OK)
		return {};
	std::string result(value);
	curl_free(value);
	return result;
}

bool IsTrustedServiceURL(const std::string& value, const std::string& base, bool websocket)
{
	if (value.find_first_of("\\\r\n\t #") != std::string::npos)
		return false;
	const auto schemeEnd = value.find("://");
	if (schemeEnd == std::string::npos)
		return false;
	const auto authorityEnd = value.find_first_of("/?", schemeEnd + 3);
	const auto authority = value.substr(schemeEnd + 3,
		authorityEnd == std::string::npos ? std::string::npos : authorityEnd - schemeEnd - 3);
	if (authority.find('@') != std::string::npos || (websocket && value.find('?') != std::string::npos))
		return false;
	std::string rawPath;
	if (authorityEnd != std::string::npos && value[authorityEnd] == '/')
		rawPath = value.substr(authorityEnd, value.find('?', authorityEnd) - authorityEnd);
	// query escaping is legitimate, path separators and dot segments must not change after validation
	const auto lowerPath = Lower(rawPath);
	if ((websocket && rawPath.find('%') != std::string::npos) || lowerPath.find("%2e") != std::string::npos ||
		lowerPath.find("%2f") != std::string::npos || lowerPath.find("%5c") != std::string::npos ||
		rawPath.find("/../") != std::string::npos || rawPath.find("/./") != std::string::npos ||
		EndsWith(rawPath, "/..") || EndsWith(rawPath, "/."))
		return false;
	std::unique_ptr<CURLU, decltype(&curl_url_cleanup)> url(curl_url(), curl_url_cleanup);
	std::unique_ptr<CURLU, decltype(&curl_url_cleanup)> expected(curl_url(), curl_url_cleanup);
	if (!url || !expected || curl_url_set(url.get(), CURLUPART_URL, value.c_str(), CURLU_NON_SUPPORT_SCHEME) != CURLUE_OK ||
		curl_url_set(expected.get(), CURLUPART_URL, base.c_str(), 0) != CURLUE_OK)
		return false;
	// the scheme follows the base: https and wss, or http and ws for a loopback http base
	const auto baseScheme = Part(expected.get(), CURLUPART_SCHEME);
	const bool plain = baseScheme == "http" && GenOnlineRealtime::IsLoopbackHost(Lower(Part(expected.get(), CURLUPART_HOST)));
	if (baseScheme != "https" && !plain)
		return false;
	if (Part(url.get(), CURLUPART_SCHEME) != (websocket ? (plain ? "ws" : "wss") : (plain ? "http" : "https")))
		return false;
	auto port = Part(url.get(), CURLUPART_PORT);
	if (port.empty() && websocket)
		port = plain ? "80" : "443";
	if (Lower(Part(url.get(), CURLUPART_HOST)) != Lower(Part(expected.get(), CURLUPART_HOST)) ||
		port != Part(expected.get(), CURLUPART_PORT))
		return false;
	const auto path = Part(url.get(), CURLUPART_PATH);
	const auto expectedPath = Part(expected.get(), CURLUPART_PATH);
	if (!websocket)
		return path.compare(0, expectedPath.size(), expectedPath) == 0;
	return EndsWith(path, expectedPath + "ws");
}

std::string RealtimeHubURLForBase(const std::string& base)
{
	const auto origin = GenOnlineRealtime::OriginOfBase(base);
	if (origin.empty())
		return {};
	return GenOnlineRealtime::WebSocketPrefixOfOrigin(origin) + origin.substr(origin.find("://") + 3) + "/realtime";
}

std::string RequestURLForLog(const std::string& value, const std::string& serviceBase)
{
	if (value.size() > 8192 || std::any_of(value.begin(), value.end(), [](unsigned char c) { return c <= 32 || c >= 127; }))
		return "[invalid-url]";
	const auto schemeEnd = value.find("://");
	if (schemeEnd == std::string::npos)
		return "[invalid-url]";
	const auto authority = value.substr(schemeEnd + 3, value.find_first_of("/?#", schemeEnd + 3) - schemeEnd - 3);
	if (authority.find('@') != std::string::npos)
		return "[redacted-url]";
	std::unique_ptr<CURLU, decltype(&curl_url_cleanup)> url(curl_url(), curl_url_cleanup);
	if (!url || curl_url_set(url.get(), CURLUPART_URL, value.c_str(), 0) != CURLUE_OK)
		return "[invalid-url]";
	const auto scheme = Part(url.get(), CURLUPART_SCHEME);
	const auto host = Lower(Part(url.get(), CURLUPART_HOST));
	if ((scheme != "https" && (scheme != "http" || !GenOnlineRealtime::IsLoopbackHost(host))) ||
		host.empty() || host.find('%') != std::string::npos || !Part(url.get(), CURLUPART_ZONEID).empty())
		return "[invalid-url]";
	const auto port = Part(url.get(), CURLUPART_PORT);
	const std::string origin = scheme + "://" + host + (port.empty() || port == (scheme == "http" ? "80" : "443") ? "" : ":" + port);
	const auto path = Part(url.get(), CURLUPART_PATH);
	// only known service routes are logged, other paths may carry private identifiers
	if (path.find('%') != std::string::npos || !IsTrustedServiceURL(origin + path, serviceBase, false))
		return origin + "/[redacted]";
	return origin + GenOnlineRealtime::RestPathForLog(path);
}

bool HoldsCredential(std::string body)
{
	std::transform(body.begin(), body.end(), body.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
	return body.find("token") != std::string::npos || body.find("device_code") != std::string::npos;
}

std::string CompatibilityProbePath()
{
	return GenOnlineRealtime::RestCompatibilityPath(GENONLINE_CLIENT_ID, GenOnlineRealtime::CompatibilityVersion(GitReleaseTag, GitCommitDate));
}

bool ConfigureServiceTransport(CURL* curl, const std::string& url, std::string& error)
{
	error.clear();
	const char* protocol = url.compare(0, 6, "wss://") == 0 ? "wss" : url.compare(0, 8, "https://") == 0 ? "https" :
		GenOnlineRealtime::IsLoopbackURL(url, "ws") ? "ws" : GenOnlineRealtime::IsLoopbackURL(url, "http") ? "http" : nullptr;
	if (!curl || protocol == nullptr)
	{
		error = "Service connections require HTTPS or WSS, or HTTP or WS on localhost, 127.0.0.1 or [::1].";
		return false;
	}
	auto set = [&](CURLoption option, auto value) {
		const CURLcode code = curl_easy_setopt(curl, option, value);
		if (code != CURLE_OK && error.empty())
			error = "Unable to configure service transport: " + std::string(curl_easy_strerror(code));
		return code == CURLE_OK;
	};
#if _DEBUG
	// debug builds skip certificate checks for local service testing
	constexpr long verifyPeer = 0L;
	constexpr long verifyHost = 0L;
#else
	constexpr long verifyPeer = 1L;
	constexpr long verifyHost = 2L;
#endif
	return set(CURLOPT_SSL_VERIFYPEER, verifyPeer) && set(CURLOPT_SSL_VERIFYHOST, verifyHost) &&
		set(CURLOPT_SSL_OPTIONS, static_cast<long>(CURLSSLOPT_NATIVE_CA)) &&
		set(CURLOPT_DISALLOW_USERNAME_IN_URL, 1L) && set(CURLOPT_FOLLOWLOCATION, 0L) &&
		set(CURLOPT_PROTOCOLS_STR, protocol) && set(CURLOPT_PROXY, "");
}
}
