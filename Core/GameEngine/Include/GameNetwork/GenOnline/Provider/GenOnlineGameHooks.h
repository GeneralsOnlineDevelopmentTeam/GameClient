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

#include "GameNetwork/Online/IOnlineGameHooks.h"

class GenOnlineDiscordRPC;

// Ends the GenOnline services on the next engine update and tells the player why.
void TearDownGenOnline();

// Signals the shell map login hook, and the teardown signals its logout hook for it.
void SignalGenOnlineShellLogin();

// Ends the session but keeps the saved account, then opens the sign-in dialog on the saved accounts once the services are down.
void GenOnlineSwitchAccount();

class GenOnlineGameHooks : public IOnlineGameHooks
{
public:
	GenOnlineGameHooks();
	virtual ~GenOnlineGameHooks() override;

	virtual void onGlobalDataLoaded() override;
	virtual void loadSettings() override;
	virtual void onDisplayCreated() override;
	virtual void onEngineInitialized() override;
	virtual void onEngineUpdate() override;
	virtual void onEngineShutdown() override;
	virtual void onEngineExit() override;

	virtual Bool getMatchFrameRateLimit( Int &outLimit ) override;

	virtual GameInfo *getGameInfo() override;
	virtual Bool isLoggedIn() override;
	virtual void onCRCMismatch( const UnicodeString &details ) override;
	virtual Bool shouldLeaveGame() override;
	virtual void onReplayWritten( const AsciiString &replayPath ) override;
	virtual Bool beginSyncedStart( Int phase ) override;
	virtual Bool isSyncedStartDone( Int phase ) override;

	virtual Int getChatMessageLifeSeconds() override;
	virtual void drawNetworkOverlay( DisplayString *text, Int dropColor ) override;
	virtual void releaseNetworkOverlay() override;

	virtual const char *getOverlayLayout( Int overlay, const char *gameSpyLayout ) override;
	virtual void onShellScreenChanged() override;
	virtual void onCloseAllOverlays() override;

	virtual void startOnline() override;
	virtual void updateMainMenu() override;
	virtual void updateDownloadMenu( WindowLayout *layout, void *userData ) override;
	virtual void onDownloadCanceled() override;
	virtual void stopOnlineChecks() override;
	virtual void cancelPatchCheck() override;
	virtual void startDownloadingPatches() override;

	virtual void onOptionsMenuInit( Bool locked, OptionPreferences &pref ) override;
	virtual Bool onOptionsMenuComboSelected( GameWindow *control ) override;
	virtual void onOptionsMenuSliderMoved( GameWindow *control ) override;
	virtual Bool onOptionsMenuButtonSelected( GameWindow *control ) override;
	virtual Bool onOptionsMenuAccept( OptionPreferences &pref ) override;
	virtual void onOptionsMenuDefaults() override;

private:
	GenOnlineDiscordRPC *m_discordRichPresence;
};
