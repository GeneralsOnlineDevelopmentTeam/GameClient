#pragma once
#include "GenOnlineTypes.h"
#include "GameNetwork/GenOnline/GenOnlineSignIn.h"
#include "GameNetwork/GenOnline/GenOnlineAccounts.h"

#include <memory>
#include <vector>

enum class ELoginStage
{
	None,
	SavedLogin,
	WaitingForBrowser,
	// Waiting for the player to confirm the sign-in on another device, GetDeviceCode holds what to show once it arrived.
	WaitingForDevice,
	Finishing,
	Failed
};

enum class ESignInMethod
{
	Browser,
	Device
};

class GenOnlineAuthInterface
{
public:

	// GenOnline @feature arcticdolphin 08/11/2026 With the sign-in screen up, the login reports its stage instead of showing message boxes.
	void SetSignInScreen(bool bSignInScreen) { m_bSignInScreen = bSignInScreen; }
	ELoginStage GetLoginStage() const { return m_loginStage; }
	bool HasDisplayName() const { return !m_strDisplayName.empty() && m_strDisplayName != "NO_USER"; }

	// GenOnline @feature arcticdolphin 09/11/2026 The sign-in dialog shows a failed login in place and closes itself, so failures are reported to its callback instead of popping a screen.
	void SetSignInDialog(bool bSignInDialog) { m_bSignInDialog = bSignInDialog; }
	bool ReportLoginFailure(const wchar_t* szTitle, const wchar_t* szText);
	const std::wstring& GetLoginFailureTitle() const { return m_strLoginFailureTitle; }
	const std::wstring& GetLoginFailureText() const { return m_strLoginFailureText; }

	void CancelLogin();

	// The saved accounts of this game, loaded again from the credentials file.
	const GenOnlineAccounts::AccountList& ReloadSavedAccounts();
	const GenOnlineAccounts::AccountList& GetSavedAccounts() const { return m_accounts; }
	// The account the next login signs in with, 0 for a new account.
	int GetSelectedAccountId() const { return m_selectedAccountId; }
	// Picks the account of the next login and applies its server, 0 for a new account on the server of SaveConnection.
	// False with a reason when the server could not be applied.
	bool SelectAccount(int accountId, std::string& error);
	// Loads the saved accounts and selects the default one, or a new account when there is none.
	// False when the server of that account could not be applied.
	bool SelectDefaultAccount();
	// Forgets which account was picked, so the offline permissions follow the default account again.
	void ClearSelectedAccount();
	const GenOnlineAccounts::ServerChoice& GetNewAccountServer() const { return m_newAccountServer; }
	// Saves the connection with the server of the selected account, or of a new account. A saved account on another server signs in again.
	// False with a reason when nothing was saved, the account and its login then stay as they are.
	bool SaveConnection(const ServiceConnectionSettings& connection, std::string& error);
	// Removes a saved account and revokes its login when the service of this session issued it.
	void ForgetSavedAccount(int accountId);

	// The interactive sign-in of a new or expired login. Switching while one waits starts the other one at once.
	ESignInMethod GetSignInMethod() const { return m_signInMethod; }
	void UseSignInMethod(ESignInMethod method);
	bool HasDeviceCode() const { return m_bHasDeviceCode; }
	const GenOnlineSignIn::DeviceCode& GetDeviceCode() const { return m_deviceCode; }
	// Milliseconds of the clock of UtcNowMs when the shown code runs out.
	int64_t GetDeviceCodeExpiry() const { return m_deviceCodeExpiry; }
	// Drops a login that has not registered its session yet without tearing the services down, so the dialog can offer another account.
	// False when the login already went too far.
	bool AbandonLogin();

	std::string GetDisplayName()
	{
		return m_strDisplayName;
	}

	std::wstring GetDisplayNameW()
	{
		return from_utf8(m_strDisplayName);
	}

	int64_t GetUserID() const { return m_userID; }

	// The realtime hub reports the name in Ready and after a rename.
	void OnDisplayNameChanged(const std::string& strDisplayName)
	{
		if (!strDisplayName.empty())
		{
			m_strDisplayName = strDisplayName;
		}
	}

	void GoToDetermineNetworkCaps();

	// Links the account at the provider that the plugin reports, with the proof of that account issued by the provider.
	void SendMiddlewareToken(const std::string& strProvider, const std::string& strProof);

	// Mints the short-lived token the plugin of the provider signs in to its platform with. The callback gets an empty token on failure, and does not run once the services tear down.
	void RequestSignInToken(const std::string& strProvider, std::function<void(const std::string& strToken)> fnDone);

	void BeginLogin();
	void BeginLoginOnSelectedRoute();

	void Tick();

	void OnLoginComplete(ELoginResult loginResult, const char* szWSAddr);

	void RegisterForLoginCallback(std::function<void(ELoginResult)> callback)
	{
		m_cb_LoginPendingCallback = callback;
	}

	void DeregisterForLoginCallback()
	{
		m_cb_LoginPendingCallback = nullptr;
	}

	std::string& GetAuthToken() { return m_strToken; }

	bool IsLoggedIn() const
	{
		return m_userID != -1 && !m_strToken.empty();
	}

	// Ends the session on the service and revokes the refresh token. The done callback runs once both answered or the logout timed out.
	// The online services must stay up until then, because their teardown cancels the requests.
	// The done callback runs inside the HTTP tick, so it only sets flags and never tears the services down itself.
	// bForget false keeps the saved account and its refresh token, for Switch account.
	void LogoutOfMyAccount(std::function<void()> fnDone, bool bForget = true);

	static std::string GetCredentialsFilePath();

	// Refreshes the tokens and registers the session again, for a realtime hub that refused or revoked the session.
	// Each step runs only when its flag is set.
	void RecoverRealtimeSession(bool bRefreshToken, bool bRegisterSession, std::function<void(bool bRecovered)> fnDone);

	// Refreshes the tokens after the service refused the given access token. Calls that arrive together share one refresh.
	// Fails without a request when the sign-in ended or a failed refresh already waits for its retry.
	void RenewRejectedToken(const std::string& strRejectedToken, std::function<void(bool bRenewed)> fnDone);

	// The origin of the realtime hub and the v1 REST endpoints, or empty without a trusted route.
	static std::string ServiceOrigin();

	// The permission ticket of the signed in account, or of the default account while signed out.
	static bool LoadSavedPermissionTicket(std::string& ticket);
	static void SavePermissionTicket(const std::string& ticket);
	static void DeleteSavedPermissionTicket();

private:
	void LoginAsSecondaryDevAccount();

	bool GetCredentials();
	void DeleteSavedCredentials();
	// The service rejected the saved login. The account stays selected, so a retry signs in again on its server.
	void DropSavedLogin();
	// Saves the signed in account into the selected entry once the session named the user, and makes it the default.
	void RememberSignedInAccount();
	void SaveAccounts();
	// Stores the refresh token that replaced a spent one after the login that asked for it was left.
	void KeepLateTokens(const std::string& strOrigin, const std::string& strSpentToken, const GenOnlineRealtime::TokenResponse& tokens);

	// promptLogin shows the sign-in form even when the browser is still signed in: no saved login, or the player chose another account.
	void StartInteractiveSignIn(int loginAttempt, bool promptLogin);
	void StartBrowserSignIn(int loginAttempt, bool promptLogin);
	void StartDeviceSignIn(int loginAttempt);
	// Where a set of tokens comes from. Only a refresh is known to belong to the user of the selected account.
	enum class ETokenSource
	{
		Refresh,
		Interactive
	};
	void CompleteSignIn(const GenOnlineRealtime::TokenResponse& tokens, ETokenSource source, int loginAttempt);
	void ApplyTokens(const GenOnlineRealtime::TokenResponse& tokens, ETokenSource source);
	void RegisterSession(std::function<void(int statusCode, const std::string& strBody)> fnDone);
	void SendSessionRegistration(std::function<void(int statusCode, const std::string& strBody)> fnDone);
	void RefreshTokens(std::function<void(bool bRefreshed)> fnDone);
	void FailLogin(const wchar_t* szText);
	void ClearSession();
	void StopRefreshing();
	void AbandonRefresh();
	void FinishLogout();

private:
	bool m_bSignInScreen = false;
	bool m_bSignInDialog = false;
	std::wstring m_strLoginFailureTitle;
	std::wstring m_strLoginFailureText;
	ELoginStage m_loginStage = ELoginStage::None;
	// GenOnline @feature arcticdolphin 08/11/2026 Bumped by each login start so replies to an abandoned attempt are dropped.
	int m_loginAttempt = 0;
	// The login attempt that waits until an earlier refresh with its token is answered, -1 for none.
	int m_loginAwaitingRefresh = -1;

	std::string m_strToken = std::string();
	int64_t m_userID = -1;
	std::string m_strDisplayName = "NO_USER";

	std::function<void(ELoginResult)> m_cb_LoginPendingCallback = nullptr;

	std::string m_strRefreshToken = std::string();

	// if a refresh fails we still have ~5m before the token actually expires, so retry quickly rather than waiting for the next scheduled refresh
	const int m_secondsUntilRefreshRetry = 30;

	// The sign-in. The access token lives in m_strToken and the rotating refresh token in m_strRefreshToken.
	std::unique_ptr<GenOnlineSignIn> m_pSignIn = std::make_unique<GenOnlineSignIn>();
	int64_t m_accessTokenExpiry = -1;
	int64_t m_accessTokenRefreshAt = -1;
	int64_t m_nextRefreshRetry = -1;
	bool m_bRefreshInFlight = false;
	std::vector<std::function<void(bool)>> m_refreshWaiters;
	std::function<void()> m_logoutDone;
	int64_t m_logoutDeadline = -1;
	bool m_bLogoutKeepsAccount = false;
	// Only the answer of a running refresh of a kept account is missing.
	bool m_bLogoutAwaitsRefresh = false;

	GenOnlineAccounts::AccountList m_accounts;
	int m_selectedAccountId = 0;
	GenOnlineAccounts::ServerChoice m_newAccountServer;
	ESignInMethod m_signInMethod = ESignInMethod::Browser;
	bool m_bPromptLogin = true;
	bool m_bHasDeviceCode = false;
	GenOnlineSignIn::DeviceCode m_deviceCode;
	int64_t m_deviceCodeExpiry = -1;
};
