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

#include "GameNetwork/GenOnline/Realtime/RealtimeSignIn.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <set>
#include <string>
#include <vector>

class LoopbackListener;

class GenOnlineSignIn
{
public:
	enum class Outcome
	{
		Succeeded,
		// The refresh token is no longer valid, so only a new sign-in helps.
		InvalidGrant,
		// The player cancelled, or the browser reported access_denied.
		Cancelled,
		// The player declined the sign-in on the other device.
		Denied,
		// The code for the other device ran out before the player confirmed it.
		Expired,
		// The server offers no sign-in on another device.
		Unsupported,
		Failed,
	};

	struct Result
	{
		Outcome outcome = Outcome::Failed;
		GenOnlineRealtime::TokenResponse tokens;
		std::string error;
	};

	typedef std::function<void(const Result& result)> DoneFn;

	// What the player needs to confirm the sign-in on another device.
	struct DeviceCode
	{
		std::string userCode;
		std::string verificationUri;
		// The address with the user code in it, for the QR code. Equal to verificationUri when the server sends none.
		std::string verificationUriComplete;
		int64_t expiresInSeconds = 0;
	};

	typedef std::function<void(const DeviceCode& code)> DeviceCodeFn;

	GenOnlineSignIn();
	~GenOnlineSignIn();

	// Signs in in the system browser. origin is the origin of the environment, https or a loopback http origin.
	// A successful sign-in brings the game window back to the front.
	// promptLogin shows the sign-in form even when the browser is still signed in, for another account.
	void Start(const std::string& origin, DoneFn done, bool promptLogin = false);

	// Signs in on another device with the device authorization grant (RFC 8628). codeReady runs once with the code to show,
	// then the game polls the token endpoint until the player confirmed, declined or the code ran out.
	void StartOnDevice(const std::string& origin, DeviceCodeFn codeReady, DoneFn done);

	typedef std::function<void(const GenOnlineRealtime::TokenResponse& tokens)> LateTokensFn;

	// Exchanges a refresh token for new tokens. The refresh token rotates on every use.
	// lateTokens runs instead of done when the tokens arrive after Cancel, because the old refresh token is spent by then.
	void Refresh(const std::string& origin, const std::string& refreshToken, DoneFn done, LateTokensFn lateTokens);
	// True while the service may still answer a refresh, cancelled or not.
	bool HasRefreshInFlight() const { return !m_refreshTokensInFlight.empty(); }
	// True while the service may still answer a refresh with this token. A second refresh would spend the token twice.
	bool IsRefreshing(const std::string& refreshToken) const { return m_refreshTokensInFlight.count(refreshToken) > 0; }

	// Revokes a refresh token. Best effort. The done callback runs once the service answered, or once nothing can be sent.
	// An origin without known endpoints is discovered first, apart from the running sign-in.
	// A standby answer sends the request again. The send callback runs before each send.
	void Revoke(const std::string& origin, const std::string& refreshToken, std::function<void()> done = nullptr, std::function<void()> onSend = nullptr);

	// Drops the running sign-in, device poll or refresh. Its callback never runs.
	void Cancel();


	void Tick();

private:
	void WithDiscovery(const std::string& origin, int attempt, std::function<void()> next);
	void OpenBrowser(int attempt);
	void RequestDeviceCode(int attempt, DeviceCodeFn codeReady);
	void PollDevice(int attempt);
	void TickDevice();
	void ExchangeCode(const std::string& code, int attempt);
	void PostTokenForm(const GenOnlineRealtime::FormFields& form, int attempt, const std::string& refreshToken = std::string(), LateTokensFn lateTokens = nullptr);
	void Finish(int attempt, const Result& result);

	int m_attempt = 0;
	std::multiset<std::string> m_refreshTokensInFlight;
	DoneFn m_done;
	std::string m_discoveredOrigin;
	// The endpoints did not answer, so the next attempt discovers again. A revoke still uses the known endpoint.
	bool m_discoverAgain = false;
	GenOnlineRealtime::OpenIdConfiguration m_discovery;
	std::unique_ptr<LoopbackListener> m_listener;
	std::string m_state;
	std::string m_codeVerifier;
	std::string m_redirectUri;
	int64_t m_browserDeadline = -1;
	// The running sign-in went through the browser, so a success brings the game window back to the front.
	bool m_viaBrowser = false;
	bool m_promptLogin = false;
	std::string m_deviceCode;
	int m_deviceIntervalSeconds = 0;
	int64_t m_deviceNextPoll = -1;
	int64_t m_deviceDeadline = -1;
	bool m_devicePollInFlight = false;
};
