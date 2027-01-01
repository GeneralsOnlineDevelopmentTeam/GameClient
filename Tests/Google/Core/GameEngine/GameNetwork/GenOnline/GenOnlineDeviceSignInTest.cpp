#include <gtest/gtest.h>

#include "GameNetwork/GenOnline/Realtime/RealtimeSignIn.h"
#include "GameNetwork/GenOnline/ServiceEndpointPolicy.h"

using namespace GenOnlineRealtime;

namespace
{
const char* const LIVE_ORIGIN = "https://api.generals.online";

std::string Discovery(const std::string& deviceEndpoint)
{
	return R"({"issuer":"https://login.generals.online/","authorization_endpoint":"https://login.generals.online/oauth/authorize",)"
		R"("token_endpoint":"https://login.generals.online/oauth/token","device_authorization_endpoint":")" + deviceEndpoint + R"("})";
}

std::string Authorization(const std::string& extra)
{
	return R"({"device_code":"GmRhmhcxhwAzkoEqiMEg_DnyEysNkuNhszIySk9eS","user_code":"WDJB-MJHT",)"
		R"("verification_uri":"https://login.generals.online/device","expires_in":600)" + extra + "}";
}
}

TEST(GenOnlineDeviceSignIn, DiscoveryReadsTheDeviceEndpoint)
{
	OpenIdConfiguration configuration;
	std::string error;
	ASSERT_TRUE(ParseOpenIdConfiguration(Discovery("https://login.generals.online/oauth/device"), LIVE_ORIGIN,
		ServiceConnection::SignInIssuer(LIVE_ORIGIN), configuration, error)) << error;
	EXPECT_EQ(configuration.device_authorization_endpoint, "https://login.generals.online/oauth/device");
}

TEST(GenOnlineDeviceSignIn, DiscoveryDropsAnUnsafeDeviceEndpointButKeepsTheSignIn)
{
	for (const char* endpoint : { "http://login.generals.online/oauth/device", "https://login.generals.online/oauth/device?x=1", "https://user@login.generals.online/oauth/device" })
	{
		OpenIdConfiguration configuration;
		std::string error;
		ASSERT_TRUE(ParseOpenIdConfiguration(Discovery(endpoint), LIVE_ORIGIN, ServiceConnection::SignInIssuer(LIVE_ORIGIN), configuration, error)) << error;
		EXPECT_TRUE(configuration.device_authorization_endpoint.empty()) << endpoint;
	}
}

TEST(GenOnlineDeviceSignIn, AMirrorPostsTheDeviceRequestThroughItsOwnSignInBase)
{
	const std::vector<std::string> hosts = ServiceConnection::SignInHosts("https://api.go.oldanal.com");
	ASSERT_FALSE(hosts.empty());
	EXPECT_EQ(ServiceConnection::ThroughSignInHost("https://login.generals.online/oauth/device", "https://login.generals.online", hosts.front()),
		"https://api.go.oldanal.com/login/oauth/device");
}

TEST(GenOnlineDeviceSignIn, FormsFollowRfc8628)
{
	EXPECT_EQ(EncodeForm(DeviceAuthorizationForm("genonline_zerohour")), "client_id=genonline_zerohour&scope=openid%20offline_access%20game");
	EXPECT_EQ(EncodeForm(DeviceCodeTokenForm("genonline_generals", "abc")),
		"grant_type=urn%3Aietf%3Aparams%3Aoauth%3Agrant-type%3Adevice_code&device_code=abc&client_id=genonline_generals");
}

TEST(GenOnlineDeviceSignIn, ParsesTheDeviceAuthorization)
{
	DeviceAuthorization authorization;
	std::string error;
	ASSERT_TRUE(ParseDeviceAuthorization(Authorization(R"(,"interval":7,"verification_uri_complete":"https://login.generals.online/device?user_code=WDJB-MJHT")"),
		LIVE_ORIGIN, authorization, error)) << error;
	EXPECT_EQ(authorization.user_code, "WDJB-MJHT");
	EXPECT_EQ(authorization.verification_uri, "https://login.generals.online/device");
	EXPECT_EQ(authorization.verification_uri_complete, "https://login.generals.online/device?user_code=WDJB-MJHT");
	EXPECT_EQ(authorization.expires_in, 600);
	EXPECT_EQ(authorization.interval, 7);
}

TEST(GenOnlineDeviceSignIn, TheIntervalDefaultsToFiveSeconds)
{
	DeviceAuthorization authorization;
	std::string error;
	ASSERT_TRUE(ParseDeviceAuthorization(Authorization(""), LIVE_ORIGIN, authorization, error)) << error;
	EXPECT_EQ(authorization.interval, DEVICE_DEFAULT_INTERVAL_SECONDS);
	EXPECT_TRUE(authorization.verification_uri_complete.empty());
}

TEST(GenOnlineDeviceSignIn, TheIntervalOfTheServerIsNeverShortened)
{
	DeviceAuthorization authorization;
	std::string error;
	ASSERT_TRUE(ParseDeviceAuthorization(Authorization(R"(,"interval":90)"), LIVE_ORIGIN, authorization, error)) << error;
	EXPECT_EQ(authorization.interval, 90);
	ASSERT_TRUE(ParseDeviceAuthorization(Authorization(R"(,"interval":5.5)"), LIVE_ORIGIN, authorization, error)) << error;
	EXPECT_EQ(authorization.interval, 6);
	EXPECT_FALSE(ParseDeviceAuthorization(Authorization(R"(,"interval":1e12)"), LIVE_ORIGIN, authorization, error));
}

TEST(GenOnlineDeviceSignIn, TheLogHidesDeviceCodesAndTokens)
{
	EXPECT_TRUE(ServiceConnection::HoldsCredential(Authorization("")));
	EXPECT_TRUE(ServiceConnection::HoldsCredential(R"({"Access_Token":"a"})"));
	EXPECT_FALSE(ServiceConnection::HoldsCredential(R"({"display_name":"One"})"));
}

TEST(GenOnlineDeviceSignIn, ACompleteAddressOnAnotherOriginIsDropped)
{
	DeviceAuthorization authorization;
	std::string error;
	ASSERT_TRUE(ParseDeviceAuthorization(Authorization(R"(,"verification_uri_complete":"https://evil.example/device?user_code=WDJB-MJHT")"), LIVE_ORIGIN, authorization, error)) << error;
	EXPECT_TRUE(authorization.verification_uri_complete.empty());
}

TEST(GenOnlineDeviceSignIn, RefusesAnUnusableAuthorization)
{
	DeviceAuthorization authorization;
	std::string error;
	EXPECT_FALSE(ParseDeviceAuthorization("not json", LIVE_ORIGIN, authorization, error));
	EXPECT_FALSE(ParseDeviceAuthorization(R"({"user_code":"WDJB-MJHT","verification_uri":"https://login.generals.online/device","expires_in":600})", LIVE_ORIGIN, authorization, error));
	EXPECT_FALSE(ParseDeviceAuthorization(R"({"device_code":"x","user_code":"WDJB MJHT","verification_uri":"https://login.generals.online/device","expires_in":600})", LIVE_ORIGIN, authorization, error));
	EXPECT_FALSE(ParseDeviceAuthorization(R"({"device_code":"x","user_code":"WDJB-MJHT","verification_uri":"http://login.generals.online/device","expires_in":600})", LIVE_ORIGIN, authorization, error));
	EXPECT_FALSE(ParseDeviceAuthorization(R"({"device_code":"x","user_code":"WDJB-MJHT","verification_uri":"https://login.generals.online/device"})", LIVE_ORIGIN, authorization, error));
}

TEST(GenOnlineDeviceSignIn, ALoopbackDevelopmentServerMayUsePlainHttp)
{
	DeviceAuthorization authorization;
	std::string error;
	EXPECT_TRUE(ParseDeviceAuthorization(R"({"device_code":"x","user_code":"WDJB-MJHT","verification_uri":"http://localhost:9000/device","expires_in":600})",
		"http://localhost:9000", authorization, error)) << error;
}

TEST(GenOnlineDeviceSignIn, PendingAndSlowDownKeepPolling)
{
	EXPECT_EQ(DecideDevicePoll(true, 400, R"({"error":"authorization_pending"})").action, DevicePollAction::Wait);
	EXPECT_EQ(DecideDevicePoll(true, 400, R"({"error":"slow_down"})").action, DevicePollAction::SlowDown);
	EXPECT_EQ(DecideDevicePoll(true, 429, "").action, DevicePollAction::SlowDown);
	EXPECT_EQ(NextDeviceInterval(5, DevicePollAction::SlowDown), 10);
	EXPECT_EQ(NextDeviceInterval(5, DevicePollAction::Wait), 5);
	EXPECT_EQ(NextDeviceInterval(60, DevicePollAction::SlowDown), 65);
}

TEST(GenOnlineDeviceSignIn, AMissingAnswerKeepsPolling)
{
	EXPECT_EQ(DecideDevicePoll(false, 0, "").action, DevicePollAction::SlowDown);
	EXPECT_EQ(DecideDevicePoll(true, 503, "").action, DevicePollAction::Wait);
}

TEST(GenOnlineDeviceSignIn, DeniedExpiredAndOtherErrorsEndThePoll)
{
	EXPECT_EQ(DecideDevicePoll(true, 400, R"({"error":"access_denied"})").action, DevicePollAction::Denied);
	EXPECT_EQ(DecideDevicePoll(true, 400, R"({"error":"expired_token"})").action, DevicePollAction::Expired);
	const DevicePollResult other = DecideDevicePoll(true, 400, R"({"error":"invalid_grant"})");
	EXPECT_EQ(other.action, DevicePollAction::Failed);
	EXPECT_EQ(other.error, "the token endpoint answered 400 invalid_grant");
}

TEST(GenOnlineDeviceSignIn, TheTokensEndThePoll)
{
	const DevicePollResult result = DecideDevicePoll(true, 200, R"({"access_token":"a","token_type":"Bearer","expires_in":900,"scope":"openid","refresh_token":"r"})");
	ASSERT_EQ(result.action, DevicePollAction::Succeeded);
	EXPECT_EQ(result.tokens.access_token, "a");
	EXPECT_EQ(result.tokens.refresh_token, "r");
	EXPECT_EQ(DecideDevicePoll(true, 200, R"({"access_token":"a","token_type":"Bearer","expires_in":900,"scope":"openid"})").action, DevicePollAction::Failed);
}

TEST(GenOnlineDeviceSignIn, OnlyAFailedServerIsDiscoveredAgain)
{
	EXPECT_TRUE(ShouldDiscoverAgain(false, 0));
	EXPECT_TRUE(ShouldDiscoverAgain(true, 502));
	EXPECT_FALSE(ShouldDiscoverAgain(true, 200));
	EXPECT_FALSE(ShouldDiscoverAgain(true, 400));
}
