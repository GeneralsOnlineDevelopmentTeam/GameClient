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

#include "GameClient/GenOnlineMenus.h"

#include "Common/FileSystem.h"
#include "Common/NameKeyGenerator.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/Gadget.h"
#include "GameClient/GadgetComboBox.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GadgetStaticText.h"
#include "GameClient/GadgetTextEntry.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GenOnlineUIKit.h"
#include "GameClient/HeaderTemplate.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/Shell.h"
#include "GameClient/WindowLayout.h"
#include "GameNetwork/GameSpyOverlay.h"
#include "GameNetwork/GenOnline/GenOnlineAccounts.h"
#include "GameNetwork/GenOnline/GenOnlineInterfaces.h"
#include "GameNetwork/GenOnline/GenOnlineMainMenuUtils.h"
#include "GameNetwork/GenOnline/GenOnlineQRCode.h"
#include "GameNetwork/GenOnline/ProxyLogin.h"
#include "GameNetwork/GenOnline/Provider/GenOnlineGameHooks.h"
#include "GameNetwork/GenOnline/ServiceConnectionPolicy.h"
#include "GameNetwork/GenOnline/ServiceEndpointPolicy.h"

#include <algorithm>
#include <chrono>
#include <ctime>
#include <memory>
#include <string>

namespace
{
enum class Page
{
	Checking,
	Error,
	// A login runs, its stage picks what shows.
	SignIn,
	Accounts,
	Connection,
};

const Int ACCOUNT_CARDS = static_cast<Int>(GenOnlineAccounts::MAX_ACCOUNTS);

// A saved login usually refreshes in a moment and moves on, so Choose account waits this long into the refresh before it shows.
const UnsignedInt CHOOSE_ACCOUNT_DELAY_MS = 1000;

struct Dialog
{
	WindowLayout *layout = NULL;
	GameWindow *root = NULL;
	GameWindow *title = NULL;
	GameWindow *status = NULL;
	GameWindow *message = NULL;
	GameWindow *accounts[ACCOUNT_CARDS] = {};
	GameWindow *removeAccounts[ACCOUNT_CARDS] = {};
	GameWindow *addAccount = NULL;
	GameWindow *signInBrowser = NULL;
	GameWindow *signInDevice = NULL;
	GameWindow *qrCode = NULL;
	GameWindow *deviceHint = NULL;
	GameWindow *userCode = NULL;
	GameWindow *verificationUri = NULL;
	GameWindow *serverLabel = NULL;
	GameWindow *server = NULL;
	GameWindow *serverAddressLabel = NULL;
	GameWindow *serverAddress = NULL;
	GameWindow *proxyModeLabel = NULL;
	GameWindow *proxyMode = NULL;
	GameWindow *proxyAddressLabel = NULL;
	GameWindow *proxyAddress = NULL;
	GameWindow *connectionNote = NULL;
	GameWindow *connection = NULL;
	GameWindow *testConnection = NULL;
	GameWindow *chooseAccount = NULL;
	GameWindow *retry = NULL;
	GameWindow *saveConnection = NULL;
	GameWindow *cancel = NULL;

	Page page = Page::Checking;
	GameWinMsgBoxFunc cancelFunc = NULL;
	// The error came from the login, so Retry, Connection and Choose account can follow it.
	Bool loginError = FALSE;
	// The version check failed, so the next login repeats it first.
	Bool versionPending = FALSE;

	// What the sign-in page shows, so it only changes the windows when the login moved on.
	ELoginStage shownStage = ELoginStage::None;
	Bool shownDeviceCode = FALSE;
	Int shownMinutes = -1;
	UnsignedInt stageSince = 0;

	Int accountIds[ACCOUNT_CARDS] = {};
	// The account whose remove button was pressed once, a second press removes it.
	Int confirmRemoveId = 0;

	Page connectionReturn = Page::Accounts;
	Bool showServer = FALSE;
	Bool connectionTested = FALSE;
	// The address entries show what the choice resolves to while they cannot be edited, what was typed for Custom is kept meanwhile.
	std::string proxyCustomText;
	std::string serverCustomText;
	Bool proxyEntryCustom = FALSE;
	Bool serverEntryCustom = FALSE;
	std::shared_ptr<ServiceConnection::ProxyResolution> systemProxy;
	std::string systemProxyText;

	std::string qrText;
	GenOnlineQRCode::Matrix qr;
	DisplayString *cardName = NULL;
	DisplayString *cardDetail = NULL;
};

Dialog s_dialog;
// Switch account reopens the dialog on the account cards instead of signing in with the default account.
Bool s_accountsRequested = FALSE;

GenOnlineAuthInterface *auth()
{
	return GenOnlineServicesManager::GetInterface<GenOnlineAuthInterface>();
}

GameWindow *dialogWindow(const char *name)
{
	AsciiString fullName;
	fullName.format("GOSignInDialog.wnd:%s", name);
	return TheWindowManager->winGetWindowFromId(s_dialog.root, TheNameKeyGenerator->nameToKey(fullName));
}

UnicodeString wide(const std::string &text)
{
	UnicodeString result;
	result.translate(text.c_str());
	return result;
}

std::string narrow(const UnicodeString &text)
{
	AsciiString ascii;
	ascii.translate(text);
	return ascii.str();
}

std::string trimmed(std::string text)
{
	text.erase(0, text.find_first_not_of(" \t"));
	text.erase(text.find_last_not_of(" \t") + 1);
	return text;
}

std::string hostOf(const std::string &origin)
{
	const size_t start = origin.find("://");
	return start == std::string::npos ? origin : origin.substr(start + 3);
}

Int scaleX(Int units)
{
	return GameWindowManager::winScaleRounded(units, TheDisplay->getWidth(), 800);
}

DisplayString *newString(const char *headerTemplate)
{
	DisplayString *string = TheDisplayStringManager->newDisplayString();
	GameFont *font = TheHeaderTemplateManager->getFontFromTemplate(headerTemplate);
	if (font != NULL)
	{
		string->setFont(font);
	}
	string->setWordWrap(0);
	return string;
}

void freeString(DisplayString *&string)
{
	if (string != NULL)
	{
		TheDisplayStringManager->freeDisplayString(string);
		string = NULL;
	}
}

void drawText(DisplayString *string, const UnicodeString &text, Int x, Int y, Int limit, Color color)
{
	Int width, height;
	string->setText(text);
	string->getSize(&width, &height);
	IRegion2D clip;
	clip.lo.x = x;
	clip.lo.y = y - height;
	clip.hi.x = limit;
	clip.hi.y = y + 2 * height;
	string->setClipRegion(&clip);
	string->draw(x, y, color, GameMakeColor(0, 0, 0, 255));
}

void fillCombo(GameWindow *combo, std::initializer_list<const wchar_t *> entries, Int selected)
{
	const Color white = GameMakeColor(255, 255, 255, 255);
	GadgetComboBoxReset(combo);
	for (const wchar_t *entry : entries)
	{
		GadgetComboBoxAddEntry(combo, UnicodeString(entry), white);
	}
	GadgetComboBoxSetSelectedPos(combo, selected);
}

Int comboPos(GameWindow *combo)
{
	Int pos = 0;
	GadgetComboBoxGetSelectedPos(combo, &pos);
	return pos;
}

const GenOnlineAccounts::SavedAccount *selectedAccount()
{
	GenOnlineAuthInterface *pAuth = auth();
	return pAuth != nullptr ? GenOnlineAccounts::Find(pAuth->GetSavedAccounts(), pAuth->GetSelectedAccountId()) : nullptr;
}

Bool hasSavedAccounts()
{
	GenOnlineAuthInterface *pAuth = auth();
	return pAuth != nullptr && !pAuth->GetSavedAccounts().accounts.empty();
}

UnicodeString accountName(const GenOnlineAccounts::SavedAccount &account)
{
	if (account.displayName.empty())
	{
		return TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOSignInSavedAccount", L"Saved account");
	}
	UnicodeString name;
	name.translate(account.displayName.c_str());
	return name;
}

UnicodeString lastUsedText(int64_t lastUsed)
{
	const time_t used = static_cast<time_t>(lastUsed);
	const time_t now = time(nullptr);
	tm usedLocal = {};
	tm nowLocal = {};
	if (lastUsed <= 0 || localtime_s(&usedLocal, &used) != 0 || localtime_s(&nowLocal, &now) != 0)
	{
		return UnicodeString::TheEmptyString;
	}
	const Int days = GenOnlineAccounts::CalendarDaysBetween(usedLocal, nowLocal);
	if (days < 0)
	{
		return UnicodeString::TheEmptyString;
	}
	if (days == 0)
	{
		return TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOSignInLastUsedToday", L"Last used today");
	}
	if (days == 1)
	{
		return TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOSignInLastUsedYesterday", L"Last used yesterday");
	}
	return TheGameText->FETCH_OR_SUBSTITUTE_FORMAT("GUI:GOSignInLastUsedDays", L"Last used %d days ago", days);
}

// Every control that belongs to only some pages. The title and the status line show on every page.
GameWindow **pageControls(Int &count)
{
	static GameWindow *controls[32];
	count = 0;
	controls[count++] = s_dialog.message;
	for (Int i = 0; i < ACCOUNT_CARDS; ++i)
	{
		controls[count++] = s_dialog.accounts[i];
		controls[count++] = s_dialog.removeAccounts[i];
	}
	GameWindow *const others[] = { s_dialog.addAccount, s_dialog.signInBrowser, s_dialog.signInDevice, s_dialog.qrCode, s_dialog.deviceHint,
		s_dialog.userCode, s_dialog.verificationUri, s_dialog.serverLabel, s_dialog.server, s_dialog.serverAddressLabel, s_dialog.serverAddress,
		s_dialog.proxyModeLabel, s_dialog.proxyMode, s_dialog.proxyAddressLabel, s_dialog.proxyAddress, s_dialog.connectionNote,
		s_dialog.connection, s_dialog.testConnection, s_dialog.chooseAccount, s_dialog.retry, s_dialog.saveConnection, s_dialog.cancel };
	for (GameWindow *window : others)
	{
		controls[count++] = window;
	}
	return controls;
}

void showOnly(std::initializer_list<GameWindow *> shown)
{
	Int count = 0;
	GameWindow **controls = pageControls(count);
	for (Int i = 0; i < count; ++i)
	{
		Bool hide = TRUE;
		for (GameWindow *window : shown)
		{
			hide = hide && window != controls[i];
		}
		if (controls[i]->winIsHidden() != hide)
		{
			controls[i]->winHide(hide);
		}
	}
}

void setCancelText(const char *label, const wchar_t *text)
{
	GadgetButtonSetText(s_dialog.cancel, TheGameText->FETCH_OR_SUBSTITUTE(label, text));
}

void showAccounts();
void startLogin(Int accountId);
void openConnection(Page returnTo);
void refreshSignIn(Bool force);

void showChecking(const UnicodeString &status)
{
	s_dialog.page = Page::Checking;
	s_dialog.loginError = FALSE;
	GadgetStaticTextSetText(s_dialog.status, status);
	GadgetStaticTextSetText(s_dialog.message, UnicodeString::TheEmptyString);
	showOnly({ s_dialog.message, s_dialog.cancel });
	setCancelText("GUI:Cancel", L"Cancel");
}

// A failed login that registered no session can start again in place.
Bool loginCanStartAgain()
{
	GenOnlineAuthInterface *pAuth = auth();
	return pAuth != nullptr && !pAuth->IsLoggedIn() && pAuth->GetLoginStage() == ELoginStage::Failed;
}

void showError(const UnicodeString &title, const UnicodeString &text, GameWinMsgBoxFunc closeFunc, Bool loginError)
{
	s_dialog.page = Page::Error;
	s_dialog.cancelFunc = closeFunc;
	s_dialog.loginError = loginError;
	GadgetStaticTextSetText(s_dialog.status, title);
	GadgetStaticTextSetText(s_dialog.message, text);
	if (loginError && (s_dialog.versionPending || loginCanStartAgain()))
	{
		GadgetButtonSetText(s_dialog.chooseAccount, TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOSignInChooseAccount", L"Choose account"));
		if (hasSavedAccounts())
		{
			showOnly({ s_dialog.message, s_dialog.connection, s_dialog.chooseAccount, s_dialog.retry, s_dialog.cancel });
		}
		else
		{
			showOnly({ s_dialog.message, s_dialog.connection, s_dialog.retry, s_dialog.cancel });
		}
	}
	else
	{
		showOnly({ s_dialog.message, s_dialog.cancel });
	}
	setCancelText("GUI:Ok", L"OK");
}

void drawAccountCard(GameWindow *window, WinInstanceData *instData)
{
	Int index = -1;
	for (Int i = 0; i < ACCOUNT_CARDS; ++i)
	{
		if (s_dialog.accounts[i] == window)
		{
			index = i;
		}
	}
	GenOnlineAuthInterface *pAuth = auth();
	if (index < 0 || pAuth == nullptr || s_dialog.cardName == NULL || s_dialog.cardDetail == NULL)
	{
		return;
	}
	const GenOnlineAccounts::SavedAccount *account = GenOnlineAccounts::Find(pAuth->GetSavedAccounts(), s_dialog.accountIds[index]);
	if (account == nullptr)
	{
		return;
	}
	Int x, y, width, height;
	window->winGetScreenPosition(&x, &y);
	window->winGetSize(&width, &height);
	const Bool lit = BitIsSet(instData->getState(), WIN_STATE_HILITED);
	GenOnlineDrawKitButton(x, y, width, height, lit);

	UnicodeString detail;
	if (s_dialog.confirmRemoveId == account->id)
	{
		detail = TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOSignInConfirmRemove", L"Press X again to remove this account");
	}
	else
	{
		detail = lastUsedText(account->lastUsed);
		if (pAuth->GetSavedAccounts().defaultId == account->id)
		{
			if (!detail.isEmpty())
			{
				detail.concat(L", ");
			}
			detail.concat(TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOSignInDefaultAccount", L"signs in at start"));
		}
		if (account->server.mode == "custom")
		{
			if (!detail.isEmpty())
			{
				detail.concat(L", ");
			}
			detail.concat(wide(hostOf(account->server.address)));
		}
	}

	const Int padding = scaleX(10);
	Int nameWidth, nameHeight, detailWidth, detailHeight;
	s_dialog.cardName->setText(accountName(*account));
	s_dialog.cardName->getSize(&nameWidth, &nameHeight);
	s_dialog.cardDetail->setText(detail);
	s_dialog.cardDetail->getSize(&detailWidth, &detailHeight);
	const Int top = y + (height - nameHeight - detailHeight) / 2;
	drawText(s_dialog.cardName, accountName(*account), x + padding, top, x + width - padding, GenOnlineKitTextColor(lit));
	drawText(s_dialog.cardDetail, detail, x + padding, top + nameHeight, x + width - padding, GameMakeColor(190, 190, 190, 255));
}

void showAccounts()
{
	GenOnlineAuthInterface *pAuth = auth();
	if (pAuth == nullptr)
	{
		return;
	}
	s_dialog.page = Page::Accounts;
	s_dialog.loginError = FALSE;
	GadgetStaticTextSetText(s_dialog.status, TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOSignInChooseAccountTitle", L"Choose an account"));

	const std::vector<const GenOnlineAccounts::SavedAccount *> ordered = GenOnlineAccounts::Ordered(pAuth->GetSavedAccounts());
	std::vector<GameWindow *> shown = { s_dialog.addAccount, s_dialog.connection, s_dialog.cancel };
	for (Int i = 0; i < ACCOUNT_CARDS; ++i)
	{
		s_dialog.accountIds[i] = i < static_cast<Int>(ordered.size()) ? ordered[i]->id : 0;
		if (s_dialog.accountIds[i] != 0)
		{
			shown.push_back(s_dialog.accounts[i]);
			shown.push_back(s_dialog.removeAccounts[i]);
		}
	}
	Int count = 0;
	GameWindow **controls = pageControls(count);
	for (Int i = 0; i < count; ++i)
	{
		const Bool hide = std::find(shown.begin(), shown.end(), controls[i]) == shown.end();
		if (controls[i]->winIsHidden() != hide)
		{
			controls[i]->winHide(hide);
		}
	}
	s_dialog.addAccount->winEnable(GenOnlineAccounts::CanAdd(pAuth->GetSavedAccounts()));
	setCancelText("GUI:Cancel", L"Cancel");
}

void pressRemove(Int index)
{
	GenOnlineAuthInterface *pAuth = auth();
	const Int id = s_dialog.accountIds[index];
	if (pAuth == nullptr || id == 0)
	{
		return;
	}
	if (s_dialog.confirmRemoveId != id)
	{
		s_dialog.confirmRemoveId = id;
		return;
	}
	s_dialog.confirmRemoveId = 0;
	pAuth->ForgetSavedAccount(id);
	if (pAuth->GetSavedAccounts().accounts.empty())
	{
		startLogin(0);
		return;
	}
	showAccounts();
}

void drawQRCode(GameWindow *window, WinInstanceData *instData)
{
	const GenOnlineQRCode::Matrix &qr = s_dialog.qr;
	if (qr.size == 0)
	{
		return;
	}
	Int x, y, width, height;
	window->winGetScreenPosition(&x, &y);
	window->winGetSize(&width, &height);
	const Int total = qr.size + 2 * GenOnlineQRCode::QUIET_ZONE_MODULES;
	// Whole pixels per module keep every module the same size, which a camera needs to read the code.
	const Int module = std::min(width, height) / total;
	if (module < 1)
	{
		return;
	}
	const Int side = module * total;
	const Int left = x + (width - side) / 2;
	const Int top = y + (height - side) / 2;
	TheDisplay->drawFillRect(left, top, side, side, GameMakeColor(255, 255, 255, 255));
	const Color dark = GameMakeColor(0, 0, 0, 255);
	const Int origin = GenOnlineQRCode::QUIET_ZONE_MODULES * module;
	for (Int row = 0; row < qr.size; ++row)
	{
		Int column = 0;
		while (column < qr.size)
		{
			if (!qr.IsDark(column, row))
			{
				++column;
				continue;
			}
			Int end = column;
			while (end < qr.size && qr.IsDark(end, row))
			{
				++end;
			}
			TheDisplay->drawFillRect(left + origin + column * module, top + origin + row * module, (end - column) * module, module, dark);
			column = end;
		}
	}
}

UnicodeString signingInText()
{
	const GenOnlineAccounts::SavedAccount *account = selectedAccount();
	GenOnlineAuthInterface *pAuth = auth();
	if (pAuth != nullptr && pAuth->HasDisplayName())
	{
		return TheGameText->FETCH_OR_SUBSTITUTE_FORMAT("GUI:GOSignInSigningInAs", L"Signing in as %ls...", pAuth->GetDisplayNameW().c_str());
	}
	if (account != nullptr && !account->displayName.empty())
	{
		return TheGameText->FETCH_OR_SUBSTITUTE_FORMAT("GUI:GOSignInSigningInAs", L"Signing in as %ls...", accountName(*account).str());
	}
	return TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOSignInSigningIn", L"Signing in...");
}

// Back on a waiting page returns to the account cards when there are saved accounts, otherwise Cancel ends the Online path.
Bool waitingGoesBack(ELoginStage stage)
{
	return hasSavedAccounts() && (stage == ELoginStage::WaitingForBrowser || stage == ELoginStage::WaitingForDevice);
}

void showDeviceCode(GenOnlineAuthInterface *pAuth)
{
	const GenOnlineSignIn::DeviceCode &code = pAuth->GetDeviceCode();
	if (s_dialog.qrText != code.verificationUriComplete)
	{
		s_dialog.qrText = code.verificationUriComplete;
		s_dialog.qr = GenOnlineQRCode::Encode(code.verificationUriComplete);
	}
	GadgetStaticTextSetText(s_dialog.deviceHint, TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOSignInDeviceHint",
		L"Scan the code with your phone, or open this address on any device and enter the code."));
	GadgetStaticTextSetText(s_dialog.userCode, wide(code.userCode));
	s_dialog.shownMinutes = -1;
}

void showDeviceExpiry(GenOnlineAuthInterface *pAuth)
{
	const int64_t left = pAuth->GetDeviceCodeExpiry() - static_cast<int64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count());
	const Int minutes = static_cast<Int>(std::max<int64_t>(0, (left + 59999) / 60000));
	if (minutes == s_dialog.shownMinutes)
	{
		return;
	}
	s_dialog.shownMinutes = minutes;
	UnicodeString text = wide(hostOf(pAuth->GetDeviceCode().verificationUri));
	text.concat(L"\n\n");
	text.concat(TheGameText->FETCH_OR_SUBSTITUTE_FORMAT("GUI:GOSignInDeviceExpiry", L"Waiting for you to confirm. The code runs out in %d min.", minutes));
	GadgetStaticTextSetText(s_dialog.verificationUri, text);
}

void showSignInStage(ELoginStage stage, Bool deviceCode)
{
	GenOnlineAuthInterface *pAuth = auth();
	if (pAuth == nullptr)
	{
		return;
	}
	const Bool back = waitingGoesBack(stage);
	if (back)
	{
		setCancelText("GUI:Back", L"Back");
	}
	else
	{
		setCancelText("GUI:Cancel", L"Cancel");
	}
	GadgetButtonSetText(s_dialog.chooseAccount, TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOSignInChooseAccount", L"Choose account"));

	switch (stage)
	{
	case ELoginStage::WaitingForBrowser:
		GadgetStaticTextSetText(s_dialog.status, TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOSignInContinueInBrowser", L"Continue in your web browser"));
		GadgetStaticTextSetText(s_dialog.message, TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOSignInBrowserHint",
			L"Sign in on the page that opened in your browser. If it does not load, sign in on another device instead."));
		GadgetButtonSetText(s_dialog.signInBrowser, TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOSignInOpenAgain", L"Reopen page"));
		GadgetButtonSetText(s_dialog.signInDevice, TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOSignInOnAnotherDevice", L"Other device"));
		showOnly({ s_dialog.message, s_dialog.signInBrowser, s_dialog.signInDevice, s_dialog.connection, s_dialog.cancel });
		break;
	case ELoginStage::WaitingForDevice:
		GadgetStaticTextSetText(s_dialog.status, TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOSignInOnAnotherDeviceTitle", L"Sign in on another device"));
		GadgetButtonSetText(s_dialog.signInBrowser, TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOSignInUseBrowser", L"Use browser"));
		if (deviceCode)
		{
			showDeviceCode(pAuth);
			showDeviceExpiry(pAuth);
			showOnly({ s_dialog.qrCode, s_dialog.deviceHint, s_dialog.userCode, s_dialog.verificationUri, s_dialog.signInBrowser, s_dialog.connection, s_dialog.cancel });
		}
		else
		{
			GadgetStaticTextSetText(s_dialog.message, TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOSignInGettingCode", L"Getting a code..."));
			showOnly({ s_dialog.message, s_dialog.signInBrowser, s_dialog.connection, s_dialog.cancel });
		}
		break;
	case ELoginStage::SavedLogin:
		GadgetStaticTextSetText(s_dialog.status, signingInText());
		GadgetStaticTextSetText(s_dialog.message, UnicodeString::TheEmptyString);
		showOnly({ s_dialog.message, s_dialog.cancel });
		break;
	default:
		// GenOnline @bugfix arcticdolphin 09/11/2026 Cancel stays up while the login finishes, so a websocket that never connects is no dead end.
		GadgetStaticTextSetText(s_dialog.status, signingInText());
		GadgetStaticTextSetText(s_dialog.message, UnicodeString::TheEmptyString);
		showOnly({ s_dialog.message, s_dialog.cancel });
		break;
	}
}

void refreshSignIn(Bool force)
{
	GenOnlineAuthInterface *pAuth = auth();
	if (s_dialog.layout == NULL || s_dialog.page != Page::SignIn || pAuth == nullptr)
	{
		return;
	}
	const ELoginStage stage = pAuth->GetLoginStage();
	const Bool deviceCode = pAuth->HasDeviceCode();
	const UnsignedInt now = timeGetTime();
	if (stage != s_dialog.shownStage)
	{
		s_dialog.stageSince = now;
	}
	if (force || stage != s_dialog.shownStage || deviceCode != s_dialog.shownDeviceCode)
	{
		s_dialog.shownStage = stage;
		s_dialog.shownDeviceCode = deviceCode;
		showSignInStage(stage, deviceCode);
	}
	if (stage == ELoginStage::WaitingForDevice && deviceCode)
	{
		showDeviceExpiry(pAuth);
	}
	const Bool offerAccounts = stage == ELoginStage::SavedLogin && now - s_dialog.stageSince >= CHOOSE_ACCOUNT_DELAY_MS;
	if (s_dialog.chooseAccount->winIsHidden() == offerAccounts)
	{
		s_dialog.chooseAccount->winHide(!offerAccounts);
	}
}

// The auth keeps this callback after the dialog closes until the next login registers its own, so it only acts while the dialog is up
void loginCallback(ELoginResult loginResult)
{
	if (s_dialog.layout == NULL || s_dialog.page != Page::SignIn)
	{
		return;
	}
	if (loginResult == ELoginResult::Success)
	{
		ClearGSMessageBoxes();
		GOSignInDialogDestroy();
		SignalGenOnlineShellLogin();
		TheShell->push("Menus/GenOnlineWelcomeMenu.wnd");
	}
	else if (loginResult == ELoginResult::Failed)
	{
		GenOnlineAuthInterface *pAuth = auth();
		UnicodeString title = TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOSignInFailed", L"Login failed.");
		UnicodeString text;
		if (pAuth != nullptr && !pAuth->GetLoginFailureTitle().empty())
		{
			title = UnicodeString(pAuth->GetLoginFailureTitle().c_str());
			text = UnicodeString(pAuth->GetLoginFailureText().c_str());
		}
		ClearGSMessageBoxes();
		showError(title, text, GenOnlineCancelPatchCheckCallbackAndReopenDropdown, TRUE);
	}
}

void startLogin(Int accountId)
{
	GenOnlineAuthInterface *pAuth = auth();
	if (pAuth == nullptr)
	{
		showError(TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOSignInFailed", L"Login failed."), UnicodeString::TheEmptyString,
			GenOnlineCancelPatchCheckCallbackAndReopenDropdown, FALSE);
		return;
	}
	std::string error;
	if (!pAuth->SelectAccount(accountId, error))
	{
		showError(TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOSignInConnectionTitle", L"Connection"), wide(error),
			GenOnlineCancelPatchCheckCallbackAndReopenDropdown, FALSE);
		return;
	}
	if (s_dialog.versionPending)
	{
		s_dialog.confirmRemoveId = 0;
		GenOnlineCheckVersion();
		return;
	}
	s_dialog.page = Page::SignIn;
	s_dialog.loginError = FALSE;
	s_dialog.shownStage = ELoginStage::None;
	s_dialog.shownDeviceCode = FALSE;
	s_dialog.stageSince = timeGetTime();
	s_dialog.confirmRemoveId = 0;
	pAuth->RegisterForLoginCallback(loginCallback);
	pAuth->BeginLogin();
	refreshSignIn(TRUE);
}

// Leaves a login that registered no session, so the dialog can show another page. False when the login went too far.
Bool leaveLogin()
{
	GenOnlineAuthInterface *pAuth = auth();
	return pAuth != nullptr && pAuth->AbandonLogin();
}

void cancelOnline()
{
	GenOnlineAuthInterface *pAuth = auth();
	if (pAuth != nullptr)
	{
		pAuth->CancelLogin();
	}
	GenOnlineCancelPatchCheckCallbackAndReopenDropdown();
}

const char *environmentName()
{
	return GenOnlineServicesManager::EnvironmentName();
}

// the host the Automatic server choice uses
std::string automaticServerHost()
{
	const auto routes = ServiceConnection::BootstrapRoutes(environmentName(), ServiceConnectionSettings());
	if (routes.empty())
	{
		return std::string();
	}
	const std::string host = hostOf(routes.front());
	return host.substr(0, host.find('/'));
}

void refreshConnection()
{
	if (s_dialog.layout == NULL || s_dialog.page != Page::Connection)
	{
		return;
	}
	const Int mode = comboPos(s_dialog.proxyMode);
	if (s_dialog.proxyEntryCustom)
	{
		s_dialog.proxyCustomText = narrow(GadgetTextEntryGetText(s_dialog.proxyAddress));
	}
	s_dialog.proxyEntryCustom = mode == 2;
	const std::string proxyShown = mode == 2 ? s_dialog.proxyCustomText : mode == 1 ? std::string("Direct")
		: s_dialog.systemProxyText.empty() ? std::string("Checking...") : s_dialog.systemProxyText;
	GadgetTextEntrySetText(s_dialog.proxyAddress, wide(proxyShown));
	s_dialog.proxyAddress->winEnable(mode == 2);

	const Int server = comboPos(s_dialog.server);
	if (s_dialog.serverEntryCustom)
	{
		s_dialog.serverCustomText = narrow(GadgetTextEntryGetText(s_dialog.serverAddress));
	}
	s_dialog.serverEntryCustom = s_dialog.showServer && server == 1;
	GadgetTextEntrySetText(s_dialog.serverAddress, wide(server == 1 ? s_dialog.serverCustomText : automaticServerHost()));
	s_dialog.server->winEnable(s_dialog.showServer);
	s_dialog.serverAddress->winEnable(s_dialog.showServer && server == 1);
}

// the Windows proxy policy is looked up on a worker thread, pollSystemProxy picks the result up
void startSystemProxyLookup()
{
	ServiceConnectionSettings system;
	system.proxyMode = "automatic";
	const auto routes = ServiceConnection::BootstrapRoutes(environmentName(), GenOnlineServicesManager::Settings.Network_GetConnectionSettings());
	s_dialog.systemProxyText.clear();
	s_dialog.systemProxy = ServiceConnection::StartProxyResolution(system, routes.empty() ? std::string("https://api.generals.online/") : routes.front());
}

void pollSystemProxy()
{
	if (s_dialog.systemProxy == nullptr || !s_dialog.systemProxy->ready.load(std::memory_order_acquire))
	{
		return;
	}
	const ServiceConnection::ResolvedProxyPolicy &result = s_dialog.systemProxy->result;
	s_dialog.systemProxyText = result.error.empty() && !result.source.empty() ? result.source : std::string("Unavailable");
	s_dialog.systemProxy.reset();
	refreshConnection();
}

void openConnection(Page returnTo)
{
	GenOnlineAuthInterface *pAuth = auth();
	if (pAuth == nullptr)
	{
		return;
	}
	s_dialog.page = Page::Connection;
	s_dialog.connectionReturn = returnTo;
	s_dialog.connectionTested = FALSE;
	const ServiceConnectionSettings settings = GenOnlineServicesManager::Settings.Network_GetConnectionSettings();
	const GenOnlineAccounts::SavedAccount *account = selectedAccount();
	// The account cards stand for several servers, so only the proxy shows there.
	s_dialog.showServer = returnTo != Page::Accounts;
	const GenOnlineAccounts::ServerChoice server = account != nullptr ? account->server : pAuth->GetNewAccountServer();

	GadgetStaticTextSetText(s_dialog.status, TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOSignInConnectionTitle", L"Connection"));
	GadgetStaticTextSetText(s_dialog.serverLabel, TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOSignInServer", L"Server"));
	GadgetStaticTextSetText(s_dialog.serverAddressLabel, TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOSignInServerAddress", L"Server address"));
	GadgetStaticTextSetText(s_dialog.proxyModeLabel, TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOSignInProxy", L"Proxy"));
	GadgetStaticTextSetText(s_dialog.proxyAddressLabel, TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOSignInProxyAddress", L"Proxy address"));
	s_dialog.server->winSetTooltip(UnicodeString(L"Automatic uses the Generals Online servers. Custom uses your own server."));
	s_dialog.serverAddress->winSetTooltip(UnicodeString(L"Your own server as host:port. Only https is allowed, except http://localhost, http://127.0.0.1 or http://[::1] for local development. Used with Custom."));
	s_dialog.proxyMode->winSetTooltip(UnicodeString(L"Automatic follows the Windows proxy settings. Disabled connects directly. Custom uses the proxy address."));
	s_dialog.proxyAddress->winSetTooltip(UnicodeString(L"Proxy as host:port, or a full http://, https:// or socks5h:// address. Used with Custom."));
	GadgetButtonSetText(s_dialog.testConnection, TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOSignInTestConnection", L"Test"));
	GadgetButtonSetText(s_dialog.saveConnection, TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOSignInSaveConnection", L"Save"));
	setCancelText("GUI:Back", L"Back");

	UnicodeString note = TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOSignInProxyNote", L"The proxy applies to every account on this PC.");
	if (s_dialog.showServer)
	{
		note.concat(L" ");
		note.concat(account != nullptr
			? TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOSignInServerNote", L"Each account keeps its own server. After a change of server the account signs in again.")
			: TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOSignInNewServerNote", L"The new account keeps this server."));
	}
	GadgetStaticTextSetText(s_dialog.connectionNote, note);

	fillCombo(s_dialog.proxyMode, { L"Automatic", L"Disabled", L"Custom" }, settings.proxyMode == "disabled" ? 1 : settings.proxyMode == "custom" ? 2 : 0);
	s_dialog.proxyCustomText = settings.proxyURL;
	if (s_dialog.proxyCustomText.compare(0, 7, "http://") == 0)
	{
		s_dialog.proxyCustomText.erase(0, 7);
	}
	fillCombo(s_dialog.server, { L"Automatic", L"Custom" }, server.mode == "custom" ? 1 : 0);
	s_dialog.serverCustomText = hostOf(server.address);
	if (server.address.compare(0, 7, "http://") == 0)
	{
		s_dialog.serverCustomText = server.address;
	}
	s_dialog.proxyEntryCustom = FALSE;
	s_dialog.serverEntryCustom = FALSE;

	if (s_dialog.showServer)
	{
		showOnly({ s_dialog.serverLabel, s_dialog.server, s_dialog.serverAddressLabel, s_dialog.serverAddress, s_dialog.proxyModeLabel, s_dialog.proxyMode,
			s_dialog.proxyAddressLabel, s_dialog.proxyAddress, s_dialog.connectionNote, s_dialog.testConnection, s_dialog.saveConnection, s_dialog.cancel });
	}
	else
	{
		showOnly({ s_dialog.proxyModeLabel, s_dialog.proxyMode, s_dialog.proxyAddressLabel, s_dialog.proxyAddress, s_dialog.connectionNote,
			s_dialog.testConnection, s_dialog.saveConnection, s_dialog.cancel });
	}
	startSystemProxyLookup();
	refreshConnection();
}

bool readConnection(ServiceConnectionSettings &settings, std::string &error)
{
	const Int mode = comboPos(s_dialog.proxyMode);
	settings.proxyMode = mode == 1 ? "disabled" : mode == 2 ? "custom" : "automatic";
	std::string address = trimmed(s_dialog.proxyEntryCustom ? narrow(GadgetTextEntryGetText(s_dialog.proxyAddress)) : s_dialog.proxyCustomText);
	if (!address.empty() && address.find("://") == std::string::npos)
	{
		address = "http://" + address;
	}
	settings.proxyURL = address;
	if (!ServiceConnection::ValidateProxyURL(address, error))
	{
		if (settings.proxyMode == "custom")
		{
			return false;
		}
		settings.proxyURL.clear();
		error.clear();
	}
	if (!s_dialog.showServer)
	{
		return true;
	}
	settings.serverMode = comboPos(s_dialog.server) == 1 ? "custom" : "automatic";
	settings.serverAddress.clear();
	if (settings.serverMode == "custom")
	{
		const std::string typed = trimmed(s_dialog.serverEntryCustom ? narrow(GadgetTextEntryGetText(s_dialog.serverAddress)) : s_dialog.serverCustomText);
		return ServiceConnection::NormalizeCustomEndpoint(typed, settings.serverAddress, error);
	}
	return true;
}

bool connectionChanged(const ServiceConnectionSettings &saved, const ServiceConnectionSettings &edited)
{
	if (saved.proxyMode != edited.proxyMode || saved.serverMode != edited.serverMode)
	{
		return true;
	}
	if (edited.proxyMode == "custom" && ServiceConnection::CanonicalProxyKey(saved.proxyURL) != ServiceConnection::CanonicalProxyKey(edited.proxyURL))
	{
		return true;
	}
	return edited.serverMode == "custom" && saved.serverAddress != edited.serverAddress;
}

void closeConnection()
{
	s_dialog.systemProxy.reset();
	if (s_dialog.connectionReturn == Page::Accounts)
	{
		showAccounts();
		return;
	}
	GenOnlineAuthInterface *pAuth = auth();
	startLogin(pAuth != nullptr ? pAuth->GetSelectedAccountId() : 0);
}

void saveConnection(Bool test)
{
	GenOnlineAuthInterface *pAuth = auth();
	if (pAuth == nullptr)
	{
		return;
	}
	const ServiceConnectionSettings saved = GenOnlineServicesManager::Settings.Network_GetConnectionSettings();
	ServiceConnectionSettings edited = saved;
	std::string error;
	if (!readConnection(edited, error))
	{
		GadgetStaticTextSetText(s_dialog.connectionNote, wide(error));
		return;
	}
	if ((test || connectionChanged(saved, edited)) && !s_dialog.connectionTested)
	{
		ServiceConnection::ShowAcceptTest(edited, [](ServiceConnection::AcceptChoice choice)
			{
				if (s_dialog.layout == NULL || s_dialog.page != Page::Connection)
				{
					return;
				}
				if (choice == ServiceConnection::AcceptChoice::Save)
				{
					s_dialog.connectionTested = TRUE;
					saveConnection(FALSE);
				}
				else if (choice == ServiceConnection::AcceptChoice::Discard)
				{
					closeConnection();
				}
			});
		return;
	}
	s_dialog.connectionTested = FALSE;
	if (!(s_dialog.showServer ? pAuth->SaveConnection(edited, error) : GenOnlineServicesManager::Settings.Network_SaveConnectionSettings(edited, error)))
	{
		GadgetStaticTextSetText(s_dialog.connectionNote, wide(error));
		return;
	}
	closeConnection();
}

void pressed(GameWindow *control)
{
	GenOnlineAuthInterface *pAuth = auth();
	if (control == s_dialog.cancel)
	{
		switch (s_dialog.page)
		{
		case Page::Connection:
			closeConnection();
			return;
		case Page::SignIn:
			if (pAuth != nullptr && waitingGoesBack(pAuth->GetLoginStage()) && leaveLogin())
			{
				showAccounts();
				return;
			}
			cancelOnline();
			return;
		case Page::Accounts:
			cancelOnline();
			return;
		default:
		{
			GameWinMsgBoxFunc cancelFunc = s_dialog.cancelFunc;
			if (cancelFunc != NULL)
			{
				cancelFunc();
			}
			else
			{
				GenOnlineCancelPatchCheckCallbackAndReopenDropdown();
			}
			return;
		}
		}
	}
	if (pAuth == nullptr)
	{
		return;
	}

	for (Int i = 0; i < ACCOUNT_CARDS; ++i)
	{
		if (control == s_dialog.accounts[i] && s_dialog.page == Page::Accounts && s_dialog.accountIds[i] != 0)
		{
			s_accountsRequested = FALSE;
			pAuth->UseSignInMethod(ESignInMethod::Browser);
			startLogin(s_dialog.accountIds[i]);
			return;
		}
		if (control == s_dialog.removeAccounts[i] && s_dialog.page == Page::Accounts)
		{
			pressRemove(i);
			return;
		}
	}
	if (s_dialog.page == Page::Accounts && control != s_dialog.connection)
	{
		s_dialog.confirmRemoveId = 0;
	}

	if (control == s_dialog.addAccount && s_dialog.page == Page::Accounts)
	{
		s_accountsRequested = FALSE;
		pAuth->UseSignInMethod(ESignInMethod::Browser);
		startLogin(0);
	}
	else if (control == s_dialog.signInBrowser && s_dialog.page == Page::SignIn)
	{
		pAuth->UseSignInMethod(ESignInMethod::Browser);
		refreshSignIn(TRUE);
	}
	else if (control == s_dialog.signInDevice && s_dialog.page == Page::SignIn)
	{
		pAuth->UseSignInMethod(ESignInMethod::Device);
		refreshSignIn(TRUE);
	}
	else if (control == s_dialog.chooseAccount)
	{
		if ((s_dialog.page == Page::SignIn || (s_dialog.page == Page::Error && s_dialog.loginError)) && leaveLogin())
		{
			showAccounts();
		}
	}
	else if (control == s_dialog.retry && s_dialog.page == Page::Error && s_dialog.loginError)
	{
		if (leaveLogin())
		{
			startLogin(pAuth->GetSelectedAccountId());
		}
	}
	else if (control == s_dialog.connection)
	{
		if (s_dialog.page == Page::Accounts)
		{
			openConnection(Page::Accounts);
		}
		else if ((s_dialog.page == Page::SignIn || (s_dialog.page == Page::Error && s_dialog.loginError)) && leaveLogin())
		{
			openConnection(Page::SignIn);
		}
	}
	else if (control == s_dialog.testConnection && s_dialog.page == Page::Connection)
	{
		saveConnection(TRUE);
	}
	else if (control == s_dialog.saveConnection && s_dialog.page == Page::Connection)
	{
		saveConnection(FALSE);
	}
}

WindowMsgHandledType dialogSystem(GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2)
{
	switch (msg)
	{
	case GWM_INPUT_FOCUS:
		if (mData1 == TRUE)
		{
			*(Bool *)mData2 = TRUE;
		}
		return MSG_HANDLED;
	case GBM_SELECTED:
		pressed((GameWindow *)mData1);
		return MSG_HANDLED;
	case GCM_SELECTED:
		refreshConnection();
		return MSG_HANDLED;
	}
	return MSG_IGNORED;
}

WindowMsgHandledType dialogInput(GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2)
{
	if (msg != GWM_CHAR || (UnsignedByte)mData1 != KEY_ESC)
	{
		return MSG_IGNORED;
	}
	if (BitIsSet((UnsignedByte)mData2, KEY_STATE_UP) && s_dialog.layout != NULL && !s_dialog.cancel->winIsHidden())
	{
		pressed(s_dialog.cancel);
	}
	return MSG_HANDLED;
}

Bool findWindows()
{
	Dialog &d = s_dialog;
	d.title = dialogWindow("StaticTextTitle");
	d.status = dialogWindow("StaticTextSignInStatus");
	d.message = dialogWindow("StaticTextMessage");
	Bool complete = d.title && d.status && d.message;
	for (Int i = 0; i < ACCOUNT_CARDS; ++i)
	{
		AsciiString name;
		name.format("ButtonAccount%d", i);
		d.accounts[i] = dialogWindow(name.str());
		name.format("ButtonRemoveAccount%d", i);
		d.removeAccounts[i] = dialogWindow(name.str());
		complete = complete && d.accounts[i] && d.removeAccounts[i];
	}
	d.addAccount = dialogWindow("ButtonAddAccount");
	d.signInBrowser = dialogWindow("ButtonSignInBrowser");
	d.signInDevice = dialogWindow("ButtonSignInDevice");
	d.qrCode = dialogWindow("WindowQRCode");
	d.deviceHint = dialogWindow("StaticTextDeviceHint");
	d.userCode = dialogWindow("StaticTextUserCode");
	d.verificationUri = dialogWindow("StaticTextVerificationUri");
	d.serverLabel = dialogWindow("StaticTextServer");
	d.server = dialogWindow("ComboBoxServer");
	d.serverAddressLabel = dialogWindow("StaticTextServerAddress");
	d.serverAddress = dialogWindow("TextEntryServerAddress");
	d.proxyModeLabel = dialogWindow("StaticTextProxyMode");
	d.proxyMode = dialogWindow("ComboBoxProxyMode");
	d.proxyAddressLabel = dialogWindow("StaticTextProxyAddress");
	d.proxyAddress = dialogWindow("TextEntryProxyAddress");
	d.connectionNote = dialogWindow("StaticTextConnectionNote");
	d.connection = dialogWindow("ButtonConnection");
	d.testConnection = dialogWindow("ButtonTestConnection");
	d.chooseAccount = dialogWindow("ButtonUseAnotherAccount");
	d.retry = dialogWindow("ButtonRetry");
	d.saveConnection = dialogWindow("ButtonSaveConnection");
	d.cancel = dialogWindow("ButtonCancel");
	return complete && d.addAccount && d.signInBrowser && d.signInDevice && d.qrCode && d.deviceHint && d.userCode && d.verificationUri
		&& d.serverLabel && d.server && d.serverAddressLabel && d.serverAddress && d.proxyModeLabel && d.proxyMode && d.proxyAddressLabel
		&& d.proxyAddress && d.connectionNote && d.connection && d.testConnection && d.chooseAccount && d.retry && d.saveConnection && d.cancel;
}
}

// GenOnline @feature arcticdolphin 17/12/2026 GO sign-in dialog: one modal card over the main menu for the version check, the saved
// accounts, the browser and device sign-in, the connection settings and errors.
Bool GOSignInDialogOpen(void)
{
	if (s_dialog.layout != NULL)
	{
		return TRUE;
	}

	// a mod or older data without the dialog keeps the message boxes and the sign-in screen
	if (TheFileSystem == NULL || !TheFileSystem->doesFileExist("Window\\Menus\\GOSignInDialog.wnd"))
	{
		return FALSE;
	}

	WindowLayout *layout = TheWindowManager->winCreateLayout("Menus/GOSignInDialog.wnd");
	if (layout == NULL)
	{
		return FALSE;
	}

	s_dialog = Dialog();
	s_dialog.root = TheWindowManager->winGetWindowFromId(NULL, NAMEKEY("GOSignInDialog.wnd:GOSignInDialogRoot"));
	if (s_dialog.root == NULL || !findWindows())
	{
		layout->destroyWindows();
		deleteInstance(layout);
		s_dialog = Dialog();
		return FALSE;
	}
	s_dialog.layout = layout;

	GadgetStaticTextSetText(s_dialog.title, TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOSignInTitle", L"Generals Online"));
	GadgetButtonSetText(s_dialog.addAccount, TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOSignInAddAccount", L"Add account"));
	GadgetButtonSetText(s_dialog.connection, TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOSignInConnection", L"Connection"));
	GadgetButtonSetText(s_dialog.retry, TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOSignInRetry", L"Retry"));
	for (Int i = 0; i < ACCOUNT_CARDS; ++i)
	{
		GadgetButtonSetText(s_dialog.accounts[i], UnicodeString::TheEmptyString);
		GadgetButtonSetText(s_dialog.removeAccounts[i], UnicodeString(L"X"));
		s_dialog.removeAccounts[i]->winSetTooltip(TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOSignInRemoveAccount", L"Remove this account from this PC"));
		s_dialog.accounts[i]->winSetDrawFunc(drawAccountCard);
	}
	s_dialog.qrCode->winSetDrawFunc(drawQRCode);
	s_dialog.cardName = newString("GOMinorTitle");
	s_dialog.cardDetail = newString("GOLabelRegular");
	showChecking(TheGameText->fetch("GUI:CheckingForPatches"));

	s_dialog.root->winSetSystemFunc(dialogSystem);
	s_dialog.root->winSetInputFunc(dialogInput);
	layout->hide(FALSE);
	layout->bringForward();
	s_dialog.root->winBringToTop();
	TheWindowManager->winSetModal(s_dialog.root);
	TheWindowManager->winSetFocus(s_dialog.root);
	return TRUE;
}

Bool GOSignInDialogIsOpen(void)
{
	return s_dialog.layout != NULL;
}

void GenOnlineSignInDialogRequestAccounts(void)
{
	s_accountsRequested = TRUE;
}

void GOSignInDialogShowChecking(GameWinMsgBoxFunc cancelFunc)
{
	if (s_dialog.layout == NULL)
	{
		return;
	}
	showChecking(TheGameText->fetch("GUI:CheckingForPatches"));
	s_dialog.cancelFunc = cancelFunc;
}

void GOSignInDialogShowError(UnicodeString title, UnicodeString message, GameWinMsgBoxFunc closeFunc)
{
	if (s_dialog.layout == NULL)
	{
		return;
	}
	showError(title, message, closeFunc, FALSE);
}

void GenOnlineSignInDialogShowCheckFailed(UnicodeString title, UnicodeString message, GameWinMsgBoxFunc closeFunc)
{
	if (s_dialog.layout == NULL)
	{
		return;
	}
	GenOnlineAuthInterface *pAuth = auth();
	if (pAuth != nullptr && !s_dialog.versionPending)
	{
		s_dialog.versionPending = pAuth->SelectDefaultAccount();
	}
	// Without the server of the default account a retry would sign in a new account.
	showError(title, message, closeFunc, s_dialog.versionPending);
}

void GOSignInDialogBeginSignIn(void)
{
	if (s_dialog.layout == NULL)
	{
		return;
	}

	ClearGSMessageBoxes();
	s_dialog.cancelFunc = NULL;
	GenOnlineAuthInterface *pAuth = auth();
	if (pAuth == nullptr)
	{
		showError(TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOSignInFailed", L"Login failed."), UnicodeString::TheEmptyString,
			GenOnlineCancelPatchCheckCallbackAndReopenDropdown, FALSE);
		return;
	}

	pAuth->SetSignInScreen(true);
	pAuth->SetSignInDialog(true);
	pAuth->UseSignInMethod(ESignInMethod::Browser);
	const GenOnlineAccounts::AccountList &accounts = pAuth->ReloadSavedAccounts();
	const GenOnlineAccounts::SavedAccount *preferred = GenOnlineAccounts::DefaultAccount(accounts);
	// After a failed version check the player already picked the account.
	const Bool picked = s_dialog.versionPending;
	s_dialog.versionPending = FALSE;
	const Bool showCards = s_accountsRequested || (!picked && preferred == nullptr && !accounts.accounts.empty());
	s_accountsRequested = FALSE;
	if (showCards && !accounts.accounts.empty())
	{
		pAuth->RegisterForLoginCallback(loginCallback);
		showAccounts();
		return;
	}
	startLogin(picked ? pAuth->GetSelectedAccountId() : preferred != nullptr ? preferred->id : 0);
}

void GOSignInDialogUpdate(void)
{
	if (s_dialog.layout == NULL)
	{
		return;
	}
	if (s_dialog.page == Page::SignIn)
	{
		refreshSignIn(FALSE);
	}
	else if (s_dialog.page == Page::Connection)
	{
		pollSystemProxy();
	}
}

void GOSignInDialogDestroy(void)
{
	if (s_dialog.layout == NULL)
	{
		return;
	}

	GenOnlineAuthInterface *pAuth = auth();
	if (pAuth != nullptr)
	{
		pAuth->SetSignInScreen(false);
		pAuth->SetSignInDialog(false);
		if (!pAuth->IsLoggedIn())
		{
			pAuth->ClearSelectedAccount();
		}
	}

	WindowLayout *layout = s_dialog.layout;
	TheWindowManager->winUnsetModal(s_dialog.root);
	layout->destroyWindows();
	deleteInstance(layout);
	freeString(s_dialog.cardName);
	freeString(s_dialog.cardDetail);
	s_dialog = Dialog();

	GameWindow *mainWin = TheWindowManager->winGetWindowFromId(NULL, NAMEKEY("MainMenu.wnd:MainMenuParent"));
	if (mainWin)
	{
		TheWindowManager->winSetFocus(mainWin);
	}
}
