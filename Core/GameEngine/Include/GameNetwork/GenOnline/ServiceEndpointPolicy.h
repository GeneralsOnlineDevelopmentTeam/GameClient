#pragma once
#include <string>
#include <vector>
#include <curl/curl.h>

struct ServiceConnectionSettings
{
	// "automatic" picks a working route, "custom" uses only serverAddress
	std::string serverMode = "automatic";
	// https origin of the custom server, or an http origin on a loopback host, empty unless serverMode is custom
	std::string serverAddress;
	// "automatic" follows the Windows proxy settings, "disabled" connects directly, "custom" uses proxyURL
	std::string proxyMode = "automatic";
	std::string proxyURL;
	// try the current Windows account when the proxy asks for a login
	bool windowsLogin = true;
};

namespace ServiceConnection
{
// host[:port] or https://host[:port] to its origin (https, lower case host, default port dropped), or http://host[:port] for a loopback host only, false with a reason for anything else
bool NormalizeCustomEndpoint(const std::string& typed, std::string& origin, std::string& error);
// The key the login token is stored under: one for every GO route, one per custom origin, empty when a custom server has no valid address
std::string CredentialServerKey(const ServiceConnectionSettings& settings);
std::vector<std::string> BootstrapRoutes(const std::string& environment, const ServiceConnectionSettings& settings);
// The hosts that pass a signed match data upload on to its bucket unchanged, for players whose network cannot reach the bucket
std::vector<std::string> MatchDataProxyHosts();
// The signed upload URL with https and the proxy host in place of its scheme and host, the path and query byte for byte, empty
// for a URL the proxies do not serve
std::string ThroughMatchDataProxy(const std::string& signedURL, const std::string& proxyHost);
// The token issuer the service at origin must announce, without a trailing slash
std::string SignInIssuer(const std::string& origin);
// The bases the game reaches the sign-in of the service at origin on, in order: the mirror route's own sign-in base, then the issuer
std::vector<std::string> SignInHosts(const std::string& origin);
// The discovery document on a base from SignInHosts
std::string SignInDiscoveryURL(const std::string& signInHost);
// An endpoint of the discovery document on the issuer moved to signInHost, any other endpoint unchanged
std::string ThroughSignInHost(const std::string& endpoint, const std::string& issuer, const std::string& signInHost);
std::string RouteHost(const std::string& route);
// https and wss on the base host and port, http and ws instead when the base is http on a loopback host
bool IsTrustedServiceURL(const std::string& url, const std::string& base, bool websocket);
// wss address of the realtime hub on the host of a service base, ws for a loopback http base, empty for any other base
std::string RealtimeHubURLForBase(const std::string& base);
std::string RequestURLForLog(const std::string& url, const std::string& serviceBase);
// A response body with a token or a device code, which never goes to the log.
bool HoldsCredential(std::string body);
// The anonymous compatibility GET of this build, which every route check sends
std::string CompatibilityProbePath();
// Verified TLS (not in _DEBUG builds), no redirects, no embedded credentials, direct connection, HTTPS or WSS only, or HTTP or WS on a loopback host.
bool ConfigureServiceTransport(CURL* curl, const std::string& url, std::string& error);
}
