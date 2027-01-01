#include <gtest/gtest.h>

#include "GameNetwork/GenOnline/Realtime/RealtimeSignIn.h"
#include "GameNetwork/GenOnline/ServiceEndpointPolicy.h"

using namespace GenOnlineRealtime;

static std::string Discovery(const std::string& issuer, const std::string& origin)
{
	return R"({"issuer":")" + issuer + R"(","authorization_endpoint":")" + origin + R"(/oauth/authorize","token_endpoint":")" + origin + R"(/oauth/token"})";
}

static bool Parse(const std::string& issuer, const std::string& origin, std::string& error)
{
	OpenIdConfiguration configuration;
	return ParseOpenIdConfiguration(Discovery(issuer, origin), origin, ServiceConnection::SignInIssuer(origin), configuration, error);
}

TEST(GenOnlineSignInDiscovery, LiveAcceptsItsSignInHostAsIssuer)
{
	std::string error;
	EXPECT_TRUE(Parse("https://login.generals.online/", "https://api.generals.online", error)) << error;
	EXPECT_TRUE(Parse("https://login.generals.online/", "https://api.go.oldanal.com", error)) << error;
}

TEST(GenOnlineSignInDiscovery, LiveRefusesItsOwnOriginAsIssuer)
{
	std::string error;
	EXPECT_FALSE(Parse("https://api.generals.online/", "https://api.generals.online", error));
	EXPECT_EQ(error, "discovery issuer does not match the service origin");
}

TEST(GenOnlineSignInDiscovery, TestKeepsItsOwnOriginAsIssuer)
{
	std::string error;
	EXPECT_TRUE(Parse("https://api-test.generals.online/", "https://api-test.generals.online", error)) << error;
	EXPECT_FALSE(Parse("https://login.generals.online/", "https://api-test.generals.online", error));
	EXPECT_EQ(error, "discovery issuer does not match the service origin");
}

TEST(GenOnlineSignInDiscovery, CustomServerKeepsItsOwnOriginAsIssuer)
{
	std::string error;
	EXPECT_TRUE(Parse("https://play.example.org", "https://play.example.org", error)) << error;
	EXPECT_FALSE(Parse("https://login.generals.online/", "https://play.example.org", error));
}

TEST(GenOnlineSignInDiscovery, TestMirrorsAcceptTheMainTestRouteAsIssuer)
{
	std::string error;
	EXPECT_EQ(ServiceConnection::SignInIssuer("https://api-test.go.oldanal.com"), "https://api-test.generals.online");
	EXPECT_TRUE(Parse("https://api-test.generals.online/", "https://api-test.go.killtoll.dad", error)) << error;
	EXPECT_FALSE(Parse("https://api-test.go.killtoll.dad/", "https://api-test.go.killtoll.dad", error));
}

using Hosts = std::vector<std::string>;

TEST(GenOnlineSignInDiscovery, LiveSignsInOnItsSignInHost)
{
	EXPECT_EQ(ServiceConnection::SignInHosts("https://api.generals.online"), Hosts({"https://login.generals.online"}));
	EXPECT_EQ(ServiceConnection::SignInDiscoveryURL("https://login.generals.online"), "https://login.generals.online/.well-known/openid-configuration");
}

TEST(GenOnlineSignInDiscovery, LiveMirrorsTryTheirOwnLoginPathBeforeTheIssuer)
{
	EXPECT_EQ(ServiceConnection::SignInHosts("https://api.go.oldanal.com"), Hosts({"https://api.go.oldanal.com/login", "https://login.generals.online"}));
	EXPECT_EQ(ServiceConnection::SignInHosts("https://api.go.killtoll.dad"), Hosts({"https://api.go.killtoll.dad/login", "https://login.generals.online"}));
	EXPECT_EQ(ServiceConnection::SignInHosts("https://api.go.youbantoo.club"), Hosts({"https://api.go.youbantoo.club/login", "https://login.generals.online"}));
}

TEST(GenOnlineSignInDiscovery, TestMirrorsTryThemselvesBeforeTheIssuer)
{
	EXPECT_EQ(ServiceConnection::SignInHosts("https://api-test.go.oldanal.com"), Hosts({"https://api-test.go.oldanal.com", "https://api-test.generals.online"}));
	EXPECT_EQ(ServiceConnection::SignInHosts("https://api-test.generals.online"), Hosts({"https://api-test.generals.online"}));
}

TEST(GenOnlineSignInDiscovery, OtherServicesSignInOnTheirOwnOrigin)
{
	EXPECT_EQ(ServiceConnection::SignInHosts("https://play.example.org"), Hosts({"https://play.example.org"}));
	EXPECT_EQ(ServiceConnection::SignInHosts("https://api.go.example.org"), Hosts({"https://api.go.example.org"}));
}

TEST(GenOnlineSignInDiscovery, EndpointsOnTheIssuerMoveToTheHostThatAnswered)
{
	const std::string issuer = "https://login.generals.online";
	EXPECT_EQ(ServiceConnection::ThroughSignInHost("https://login.generals.online/oauth/token", issuer, "https://api.go.youbantoo.club/login"), "https://api.go.youbantoo.club/login/oauth/token");
	EXPECT_EQ(ServiceConnection::SignInDiscoveryURL("https://api.go.youbantoo.club/login"), "https://api.go.youbantoo.club/login/.well-known/openid-configuration");
	EXPECT_EQ(ServiceConnection::ThroughSignInHost("https://login.generals.online/oauth/token", issuer, issuer), "https://login.generals.online/oauth/token");
	EXPECT_EQ(ServiceConnection::ThroughSignInHost("https://api-test.generals.online/oauth/revoke", "https://api-test.generals.online", "https://api-test.go.oldanal.com"), "https://api-test.go.oldanal.com/oauth/revoke");
}

TEST(GenOnlineSignInDiscovery, EndpointsOnOtherHostsStayWhereTheyAre)
{
	const std::string issuer = "https://login.generals.online";
	const std::string mirror = "https://api.go.oldanal.com/login";
	EXPECT_EQ(ServiceConnection::ThroughSignInHost("", issuer, mirror), "");
	EXPECT_EQ(ServiceConnection::ThroughSignInHost("https://accounts.example.org/oauth/token", issuer, mirror), "https://accounts.example.org/oauth/token");
	EXPECT_EQ(ServiceConnection::ThroughSignInHost("https://login.generals.online.example.org/oauth/token", issuer, mirror), "https://login.generals.online.example.org/oauth/token");
	EXPECT_EQ(ServiceConnection::ThroughSignInHost("https://login.generals.online", issuer, mirror), "https://login.generals.online");
}

TEST(GenOnlineSignInDiscovery, LiveAcceptsTheEndpointsOfItsSignInHost)
{
	OpenIdConfiguration configuration;
	std::string error;
	const std::string login = "https://login.generals.online";
	EXPECT_TRUE(ParseOpenIdConfiguration(Discovery("https://login.generals.online/", login), login, ServiceConnection::SignInIssuer("https://api.generals.online"), configuration, error)) << error;
	EXPECT_EQ(configuration.authorization_endpoint, "https://login.generals.online/oauth/authorize");
}

static OpenIdConfiguration ParseNamed(const std::string& nameJson)
{
	const std::string origin = "https://play.example.org";
	std::string body = Discovery(origin, origin);
	body.insert(body.size() - 1, R"(,"service_name":)" + nameJson);
	OpenIdConfiguration configuration;
	std::string error;
	EXPECT_TRUE(ParseOpenIdConfiguration(body, origin, ServiceConnection::SignInIssuer(origin), configuration, error)) << error;
	return configuration;
}

TEST(GenOnlineSignInDiscovery, ReadsTheServiceName)
{
	EXPECT_EQ(ParseNamed(R"("Generals Online")").service_name, "Generals Online");
}

TEST(GenOnlineSignInDiscovery, DropsAServiceNameItCannotShow)
{
	EXPECT_EQ(ParseNamed(R"("line\nbreak")").service_name, "");
	EXPECT_EQ(ParseNamed("\"" + std::string(SERVICE_NAME_MAX_BYTES + 1, 'x') + "\"").service_name, "");
	EXPECT_EQ(ParseNamed("42").service_name, "");
}

TEST(GenOnlineSignInCallbackPage, EscapesTheServiceName)
{
	const std::string page = CallbackPage(true, "You're signed in", "Close this tab.", "<b>Evil</b> & co");
	EXPECT_EQ(page.find("<b>Evil"), std::string::npos);
	EXPECT_NE(page.find("&lt;b&gt;Evil&lt;/b&gt; &amp; co"), std::string::npos);
	EXPECT_NE(page.find("class=\"ok\""), std::string::npos);
}

TEST(GenOnlineSignInCallbackPage, LeavesTheBrandOutWithoutAName)
{
	const std::string page = CallbackPage(false, "Sign-in didn't finish", "Try again.", "");
	EXPECT_EQ(page.find("class=\"brand\""), std::string::npos);
	EXPECT_NE(page.find("<title>Sign-in didn&#39;t finish</title>"), std::string::npos);
	EXPECT_NE(page.find("class=\"fail\""), std::string::npos);
}
