/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

///////////////////////////////////////////////////////////////////////////////////////
// Author: Chris Huybregts, November 2001
// Description: Lan Lobby Menu
///////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameClient/GenOnlineMenus.h"
#include "GameClient/GenOnlineFeedbackDialog.h"
#include "GameClient/GenOnlineUserSection.h"

#include "Common/GameEngine.h"
#include "Common/GOUIColors.h"
#include "Common/QuickmatchPreferences.h"
#include "Common/LadderPreferences.h"
#include "Common/MultiplayerSettings.h"
#include "Common/OptionPreferences.h"
#include "Common/PlayerTemplate.h"
#include "GameClient/AnimateWindowManager.h"
#include "GameClient/WindowLayout.h"
#include "GameClient/Gadget.h"
#include "GameClient/GameText.h"
#include "GameClient/InGameUI.h"
#include "GameClient/Display.h"
#include "GameClient/Shell.h"
#include "GameClient/ShellHooks.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GadgetComboBox.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GadgetListBox.h"
#include "GameClient/GadgetTextEntry.h"
#include "GameClient/GadgetStaticText.h"
#include "GameClient/MapUtil.h"
#include "GameClient/GameWindowTransitions.h"
#include "GameClient/ChallengeGenerals.h"

#include "GameLogic/GameLogic.h"

#include "GameNetwork/NAT.h"
#include "GameNetwork/GameSpyOverlay.h"
#include "GameNetwork/GameSpy/BuddyDefs.h"
#include "GameNetwork/GameSpy/GSConfig.h"
#include "GameNetwork/GameSpy/PeerDefs.h"
#include "GameNetwork/GameSpy/PeerThread.h"
#include "GameNetwork/GameSpy/PersistentStorageDefs.h"
#include "GameNetwork/GameSpy/PersistentStorageThread.h"
#include "GameNetwork/RankPointValue.h"
#include "GameNetwork/GameSpy/LadderDefs.h"

#ifdef DEBUG_LOGGING
#include "Common/MiniLog.h"
//#define PERF_TEST
static LogClass s_perfLog("QMPerf.txt");
static Bool s_inQM = FALSE;

#define PERF_LOG(x) s_perfLog.log x
#else // DEBUG_LOGGING
#define PERF_LOG(x)
#endif // DEBUG_LOGGING

// The ladder list belongs to the stats interface, which a sign out shuts down while the menu can still be open.
static const LadderInfo *quickMatchLadderByIndex( Int index )
{
	return TheLadderList != nullptr ? TheLadderList->findLadderByIndex( index ) : nullptr;
}

static const LadderInfo *quickMatchLadder( const AsciiString &addr, UnsignedShort port )
{
	return TheLadderList != nullptr ? TheLadderList->findLadder( addr, port ) : nullptr;
}

#include "GameNetwork/GenOnline/GenOnlineInit.h"
#include "GameNetwork/GenOnline/GenOnlineAnticheatKind.h"
#include "GameNetwork/GenOnline/GenOnlineAuth.h"
#include "GameNetwork/GenOnline/GenOnlineGame.h"
extern GenOnlineGame* TheGenOnlineGame;
#include "GameNetwork/GenOnline/GenOnlineMatchmakingInterface.h"
#include "GameNetwork/GenOnline/GenOnlineLobbyInterface.h"
#include "GameNetwork/GenOnline/GenOnlineSocialInterface.h"
#include "GameNetwork/GenOnline/GenOnlineStatsInterface.h"
#include "GameClient/GenOnlineMiniProfile.h"
#include "GameClient/HeaderTemplate.h"

// PRIVATE DATA ///////////////////////////////////////////////////////////////////////////////////
// window ids ------------------------------------------------------------------------------
static NameKeyType parentWOLQuickMatchID = NAMEKEY_INVALID;
static NameKeyType buttonBackID = NAMEKEY_INVALID;
static NameKeyType buttonStartID = NAMEKEY_INVALID;
static NameKeyType buttonStopID = NAMEKEY_INVALID;
static NameKeyType buttonWidenID = NAMEKEY_INVALID;
static NameKeyType buttonBuddiesID = NAMEKEY_INVALID;
static NameKeyType listboxQuickMatchID = NAMEKEY_INVALID;
static NameKeyType listboxMapSelectID = NAMEKEY_INVALID;
static NameKeyType buttonSelectAllMapsID = NAMEKEY_INVALID;
static NameKeyType buttonSelectNoMapsID = NAMEKEY_INVALID;
static NameKeyType textEntryWaitTimeID = NAMEKEY_INVALID;
static NameKeyType comboBoxNumPlayersID = NAMEKEY_INVALID;
static NameKeyType comboBoxMaxPingID = NAMEKEY_INVALID;
static NameKeyType comboBoxLadderID = NAMEKEY_INVALID;
static NameKeyType comboBoxMaxDisconnectsID = NAMEKEY_INVALID;
static NameKeyType staticTextNumPlayersID = NAMEKEY_INVALID;
static NameKeyType comboBoxSideID = NAMEKEY_INVALID;
static NameKeyType comboBoxColorID = NAMEKEY_INVALID;


// Bumped on Init/Shutdown; async callbacks bail if this changed before they fire.
static uint64_t s_quickMatchMenuGeneration = 0;

// The players searching in quick match for this game, polled from the global stats while the menu is open.
static DisplayString *s_queueValue = nullptr;
static DisplayString *s_queueLabel = nullptr;
static Int s_queuePlayers = -1;
// The queue count reads like the other fields of its row: the label band of the ladder label above the box band of the ladder box.
static Int s_queueLabelHeight = 0;
static Color s_queueLabelColor = 0;
static Color s_queueValueColor = 0;
static UnsignedInt s_nextQueuePoll = 0;
constexpr UnsignedInt QUEUE_POLL_MS = 10000;

static DisplayString *newQueueString(const char *headerTemplate)
{
	DisplayString *string = TheDisplayStringManager->newDisplayString();
	if (GameFont *font = TheHeaderTemplateManager->getFontFromTemplate(headerTemplate))
		string->setFont(font);
	string->setWordWrap(0);
	return string;
}

static void freeQueueStrings()
{
	DisplayString **strings[] = { &s_queueValue, &s_queueLabel };
	for (DisplayString **string : strings)
	{
		if (*string != nullptr)
		{
			TheDisplayStringManager->freeDisplayString(*string);
			*string = nullptr;
		}
	}
}

static void drawQueue(GameWindow *window, WinInstanceData *)
{
	if (s_queueValue == nullptr || s_queueLabel == nullptr)
		return;
	Int left, top, width, height;
	window->winGetScreenPosition(&left, &top);
	window->winGetSize(&width, &height);
	if (s_queueLabelHeight <= 0 || s_queueLabelHeight >= height || s_queueLabel->getFont() == nullptr || s_queueValue->getFont() == nullptr)
	{
		GenOnlineDrawCountStat(s_queueValue, s_queueLabel, s_queuePlayers, TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOQuickMatchSearchingTitle", L"SEARCHING"), left, top, left + width, top + height);
		return;
	}

	UnicodeString label = TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOQuickMatchInQueue", L"Searching:");
	UnicodeString value;
	if (s_queuePlayers < 0)
		value = UnicodeString(L"...");
	else if (s_queuePlayers == 1)
		value = TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOQuickMatchQueueOne", L"1 player");
	else
		value.format(TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOQuickMatchQueueMany", L"%d players").str(), s_queuePlayers);
	if (s_queueLabel->getText().compare(label) != 0)
		s_queueLabel->setText(label);
	if (s_queueValue->getText().compare(value) != 0)
		s_queueValue->setText(value);

	// The insets are the ones the label and box of the ladder draw their text with.
	const Int boxTop = top + s_queueLabelHeight;
	const Int boxHeight = height - s_queueLabelHeight;
	const Int labelTop = top + (s_queueLabelHeight - s_queueLabel->getFont()->height) / 2;
	const Int valueTop = boxTop + (boxHeight - s_queueValue->getFont()->height) / 2;
	s_queueLabel->draw(left + GameWindowManager::winScaleLayoutSize(5), labelTop, s_queueLabelColor, GameMakeColor(0, 0, 0, 255));
	s_queueValue->draw(left + GameWindowManager::winScaleLayoutSize(7), valueTop, s_queueValueColor, GameMakeColor(0, 0, 0, 255));
}

static void pollQueue()
{
	const UnsignedInt now = timeGetTime();
	if (now < s_nextQueuePoll)
		return;
	s_nextQueuePoll = now + QUEUE_POLL_MS;
	GenOnlineStatsInterface *pStatsInterface = GenOnlineServicesManager::GetInterface<GenOnlineStatsInterface>();
	if (pStatsInterface == nullptr)
		return;
	const uint64_t generation = s_quickMatchMenuGeneration;
	pStatsInterface->GetGlobalStats([generation](GlobalStats stats)
		{
			if (generation == s_quickMatchMenuGeneration)
				s_queuePlayers = stats.quickmatchQueue;
		});
}

// Window Pointers ------------------------------------------------------------------------
static GameWindow *parentWOLQuickMatch = nullptr;
static GameWindow *buttonBack = nullptr;
static GameWindow *buttonStart = nullptr;
static GameWindow *buttonStop = nullptr;
static GameWindow *buttonWiden = nullptr;
GameWindow *GenOnlineQuickMatchTextWindow = nullptr;
static GameWindow *listboxMapSelect = nullptr;
// The playlist map position of each map list row. The list leaves out maps that are missing or too small.
static std::vector<int> s_mapListPlaylistPositions;
static GameWindow *textEntryWaitTime = nullptr;
static GameWindow *comboBoxNumPlayers = nullptr;
static GameWindow *comboBoxMaxPing = nullptr;
static GameWindow *comboBoxLadder = nullptr;
static GameWindow *comboBoxDisabledLadder = nullptr; // enable and disable this, but never use it.  it is a stand-in for comboBoxLadder for when there are no ladders
static GameWindow *comboBoxMaxDisconnects = nullptr;
static GameWindow *staticTextNumPlayers = nullptr;
static GameWindow *comboBoxSide = nullptr;
static GameWindow *comboBoxColor = nullptr;

static Bool isShuttingDown = false;
static Bool buttonPushed = false;
static const char *nextScreen = nullptr;
static Bool raiseMessageBoxes = false;
static Bool isInInit = FALSE;
static const Image *selectedImage = nullptr;
static const Image *unselectedImage = nullptr;
static GameWinDrawFunc mapListboxPreviewFunc = nullptr;

static bool isPopulatingLadderBox = false;
static Int maxPingEntries = 0;
static Int maxPoints= 100;
static Int minPoints = 0;

static Int matchFoundTimeoutStart = 0;
static const Int lobbyTimeoutMs = 10000;
static Int matchFoundTimeoutDurationMs = lobbyTimeoutMs;

static const UnsignedInt keyWaitMs = 5000;
struct PendingQuickMatchStart
{
	int64_t lobbyID = -1;
	uint64_t generation = 0;
	uint64_t matchID = 0;
	UnsignedInt since = 0;
};
static PendingQuickMatchStart s_pendingStart;
static uint64_t s_queueRequest = 0;
static void (*s_startQuickMatch)() = nullptr;

struct QuickMatchSearch
{
	uint16_t playlistID = 0;
	std::vector<int> maps;
	Bool valid = FALSE;
};
static QuickMatchSearch s_lastSearch;
// Set after a failed start searched again on its own, so a second failure in a row stops the search instead.
static Bool s_searchedAgainAfterFailedStart = FALSE;

static std::wstring GroupedThousands(Int value)
{
	std::wstring digits = std::to_wstring(value < 0 ? -value : value);
	for (Int pos = (Int)digits.size() - 3; pos > 0; pos -= 3)
	{
		digits.insert(pos, L",");
	}
	return value < 0 ? L"-" + digits : digits;
}

static void addQuickMatchNotice(const UnicodeString& text)
{
	Int index = GadgetListBoxAddEntryText(GenOnlineQuickMatchTextWindow, text, GOUIColor(GOUICOLOR_NOTICE, GameMakeColor(255, 194, 25, 255)), -1, -1);
	GadgetListBoxSetItemData(GenOnlineQuickMatchTextWindow, (void*)-1, index);
}

static void enableOptionsGadgets(Bool doIt);

static void showSearchStopped()
{
	buttonBack->winEnable(TRUE);
	buttonWiden->winEnable(FALSE);
	buttonStart->winEnable(TRUE);
	buttonStart->winHide(FALSE);
	buttonStop->winHide(TRUE);
	enableOptionsGadgets(TRUE);
}

static void startSearch(const QuickMatchSearch& search)
{
	GenOnlineMatchmakingInterface* pMatchmakingInterface = GenOnlineServicesManager::GetInterface<GenOnlineMatchmakingInterface>();
	if (pMatchmakingInterface == nullptr)
	{
		return;
	}
	s_lastSearch = search;
	const uint64_t generationForStart = s_quickMatchMenuGeneration;
	const uint64_t request = ++s_queueRequest;
	pMatchmakingInterface->StartMatchmaking(search.playlistID, search.maps, [generationForStart, request](bool bSuccess)
		{
			// The menu may have closed and left the window pointers stale, or a newer request may own the buttons.
			if (generationForStart != s_quickMatchMenuGeneration || request != s_queueRequest)
			{
				return;
			}

			if (bSuccess)
			{
				buttonWiden->winEnable(TRUE);
				buttonStart->winHide(TRUE);
				buttonStop->winHide(FALSE);
				buttonStop->winEnable(TRUE);
			}
			else
			{
				Int index = GadgetListBoxAddEntryText(GenOnlineQuickMatchTextWindow, TheGameText->FETCH_OR_SUBSTITUTE("GO:QMSearchStartFailed", L"Could not start searching. Check your connection and try again."), GameSpyColor[GSCOLOR_DEFAULT], -1, -1);
				GadgetListBoxSetItemData(GenOnlineQuickMatchTextWindow, (void*)-1, index);
				showSearchStopped();
			}
		});
}

static void failedMatchStart()
{
	s_pendingStart = {};
	matchFoundTimeoutStart = 0;
	GenOnlineLobbyInterface* pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
	if (pLobbyInterface != nullptr && pLobbyInterface->IsInLobby() && pLobbyInterface->GetCurrentLobby().lobby_type == ELobbyType::QuickMatch)
	{
		pLobbyInterface->LeaveCurrentLobby();
	}
	if (!GenOnlineQuickMatchTextWindow || !buttonBack || !buttonStop || !buttonWiden || !buttonStart)
	{
		return;
	}

	if (!s_searchedAgainAfterFailedStart && s_lastSearch.valid)
	{
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[QUICKMATCH] The match could not start, searching again");
		s_searchedAgainAfterFailedStart = TRUE;
		addQuickMatchNotice(TheGameText->FETCH_OR_SUBSTITUTE("GO:QMStartFailedSearchingAgain", L"The match could not start. Searching again."));
		buttonBack->winEnable(TRUE);
		buttonWiden->winEnable(FALSE);
		buttonStart->winHide(TRUE);
		buttonStop->winHide(FALSE);
		buttonStop->winEnable(TRUE);
		startSearch(s_lastSearch);
		return;
	}

	NetworkLog(ELogVerbosity::LOG_RELEASE, "[QUICKMATCH] The match could not start again, the search stops");
	s_searchedAgainAfterFailedStart = FALSE;
	++s_queueRequest;
	GenOnlineMatchmakingInterface* pMatchmakingInterface = GenOnlineServicesManager::GetInterface<GenOnlineMatchmakingInterface>();
	if (pMatchmakingInterface != nullptr)
	{
		pMatchmakingInterface->CancelMatchmaking();
	}
	addQuickMatchNotice(TheGameText->FETCH_OR_SUBSTITUTE("GO:QMLeftSetupFailedRetry", L"The match could not be set up, so the search stopped. Search again when you're ready."));
	showSearchStopped();
}

static Bool quickMatchKeysReady()
{
	GenOnlineLobbyInterface* pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
	GenOnlineAuthInterface* pAuth = GenOnlineServicesManager::GetInterface<GenOnlineAuthInterface>();
	NetworkMesh* pMesh = GenOnlineServicesManager::GetNetworkMesh();
	GenOnlineGame* pGame = pLobbyInterface == nullptr ? nullptr : pLobbyInterface->GetCurrentGame();
	if (pAuth == nullptr || pMesh == nullptr || pGame == nullptr)
	{
		return FALSE;
	}

	std::vector<int64_t> peers;
	for (Int slot = 0; slot < MAX_SLOTS; ++slot)
	{
		const int64_t userID = pGame->getUserOfSlot(slot);
		if (userID >= 0 && userID != pAuth->GetUserID())
		{
			peers.push_back(userID);
		}
	}
	return pMesh->HasMatchKeysOf(peers);
}

static void tryQuickMatchStart()
{
	if (s_pendingStart.lobbyID == -1)
	{
		return;
	}
	auto* lobby = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
	if (!lobby || !lobby->IsInLobby() || !lobby->GetCurrentGame())
	{
		failedMatchStart();
		return;
	}
	if (lobby->GetLobbyJoinGeneration() != s_pendingStart.generation || lobby->GetCurrentLobby().lobbyID != s_pendingStart.lobbyID
		|| lobby->GetCurrentMatchID() != s_pendingStart.matchID || lobby->GetCurrentLobby().lobby_type != ELobbyType::QuickMatch)
	{
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[QUICKMATCH] Dropped pending start after the lobby or match changed");
		s_pendingStart = {};
		return;
	}
	if (!quickMatchKeysReady())
	{
		const UnsignedInt waitedMs = timeGetTime() - s_pendingStart.since;
		if (waitedMs < keyWaitMs)
		{
			return;
		}
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[QUICKMATCH] Match key wait expired after %u ms", waitedMs);
		failedMatchStart();
		return;
	}
	s_pendingStart = {};
	if (s_startQuickMatch != nullptr)
	{
		s_startQuickMatch();
	}
}

static const LadderInfo * getLadderInfo();
static Bool selectedPlaylistLocksArmy();

static Bool isInfoShown()
{
	static NameKeyType parentStatsID = NAMEKEY("WOLQuickMatchMenu.wnd:ParentStats");
	GameWindow *parentStats = TheWindowManager->winGetWindowFromId( parentWOLQuickMatch, parentStatsID );
	if (parentStats)
		return !parentStats->winIsHidden();
	return FALSE;
}

static void hideInfoGadgets(Bool doIt)
{
	static NameKeyType parentStatsID = NAMEKEY("WOLQuickMatchMenu.wnd:ParentStats");
	GameWindow *parentStats = TheWindowManager->winGetWindowFromId( parentWOLQuickMatch, parentStatsID );
	if (parentStats)
	{
		parentStats->winHide(doIt);
	}
}

static void hideOptionsGadgets(Bool doIt)
{
	static NameKeyType parentOptionsID = NAMEKEY("WOLQuickMatchMenu.wnd:ParentOptions");
	GameWindow *parentOptions = TheWindowManager->winGetWindowFromId( parentWOLQuickMatch, parentOptionsID );
	if (parentOptions)
	{
		parentOptions->winHide(doIt);
		if (comboBoxSide)
			comboBoxSide->winHide(doIt);
		if (comboBoxColor)
			comboBoxColor->winHide(doIt);
		if (comboBoxNumPlayers)
			comboBoxNumPlayers->winHide(doIt);
		if (comboBoxLadder)
			comboBoxLadder->winHide(doIt);
		if (comboBoxDisabledLadder)
			comboBoxDisabledLadder->winHide(doIt);
		// Max Ping and Max Disconnects reach no matchmaking request, so they stay out of the screen.
		if (comboBoxMaxPing)
			comboBoxMaxPing->winHide(TRUE);
		if (comboBoxMaxDisconnects)
			comboBoxMaxDisconnects->winHide(TRUE);
	}
}

// The row of Max Ping and Max Disconnects holds the ladder over their two columns and the queue count in the ladder's own
// column, which leaves the place of the queue count in the bottom row to Send feedback.
static void arrangeLadderRow()
{
	auto find = [](const char *name) { return TheWindowManager->winGetWindowFromId(parentWOLQuickMatch, TheNameKeyGenerator->nameToKey(name)); };
	GameWindow *pingLabel = find("WOLQuickMatchMenu.wnd:StaticTextMaxPing");
	GameWindow *pingCombo = find("WOLQuickMatchMenu.wnd:ComboBoxMaxPing");
	GameWindow *disconnectsLabel = find("WOLQuickMatchMenu.wnd:StaticTextMaxDisconnects");
	GameWindow *disconnectsCombo = find("WOLQuickMatchMenu.wnd:ComboBoxMaxDisconnects");
	GameWindow *ladderLabel = find("WOLQuickMatchMenu.wnd:StaticTextLadder");
	GameWindow *ladderCombo = find("WOLQuickMatchMenu.wnd:ComboBoxLadder");
	GameWindow *queue = find("WOLQuickMatchMenu.wnd:StaticTextQueue");
	if (!pingLabel || !pingCombo || !disconnectsLabel || !disconnectsCombo || !ladderLabel || !ladderCombo || !queue)
		return;
	for (GameWindow *window : { pingLabel, pingCombo, disconnectsLabel, disconnectsCombo })
		window->winHide(TRUE);

	// The queue count takes the screen rectangle the ladder label and box had.
	Int labelX, labelY, comboX, comboY, ladderWidth, comboHeight, unused;
	ladderLabel->winGetScreenPosition(&labelX, &labelY);
	ladderCombo->winGetScreenPosition(&comboX, &comboY);
	ladderCombo->winGetSize(&ladderWidth, &comboHeight);
	Int parentX = 0, parentY = 0;
	if (GameWindow *queueParent = queue->winGetParent())
		queueParent->winGetScreenPosition(&parentX, &parentY);
	queue->winSetPosition(labelX - parentX, labelY - parentY);
	queue->winSetSize(ladderWidth, comboY + comboHeight - labelY);
	s_queueLabelHeight = comboY - labelY;
	s_queueLabelColor = ladderLabel->winGetEnabledTextColor();
	s_queueValueColor = GOUIColor(GOUICOLOR_TEXT, GameMakeColor(255, 255, 255, 255));
	if (s_queueLabel != nullptr && ladderLabel->winGetFont() != nullptr)
		s_queueLabel->setFont(ladderLabel->winGetFont());
	if (s_queueValue != nullptr && ladderCombo->winGetFont() != nullptr)
		s_queueValue->setFont(ladderCombo->winGetFont());

	// The ladder runs from the first column to the end of the second.
	Int x, y, width, height;
	disconnectsCombo->winGetPosition(&x, &y);
	disconnectsCombo->winGetSize(&width, &height);
	const Int right = x + width;
	for (const auto &pair : { std::make_pair(ladderLabel, pingLabel), std::make_pair(ladderCombo, pingCombo) })
	{
		Int fromX, fromY, toHeight;
		pair.second->winGetPosition(&fromX, &fromY);
		pair.second->winGetSize(&unused, &toHeight);
		pair.first->winSetPosition(fromX, fromY);
		pair.first->winSetSize(right - fromX, toHeight);
	}
}

static void enableOptionsGadgets(Bool doIt)
{
#ifdef PERF_TEST
	s_inQM = !doIt;
#endif // PERF_TEST
	static NameKeyType parentOptionsID = NAMEKEY("WOLQuickMatchMenu.wnd:ParentOptions");
	GameWindow *parentOptions = TheWindowManager->winGetWindowFromId( parentWOLQuickMatch, parentOptionsID );
	const LadderInfo *li = getLadderInfo();
	if (parentOptions)
	{
		parentOptions->winEnable(doIt);
		if (comboBoxSide)
			comboBoxSide->winEnable(doIt && (!li || !li->randomFactions) && !selectedPlaylistLocksArmy());
		if (comboBoxColor)
			comboBoxColor->winEnable(doIt);
		if (comboBoxNumPlayers)
			comboBoxNumPlayers->winEnable(doIt);

	}
}

enum
{
	MAX_DISCONNECTS_ANY = 0,
	MAX_DISCONNECTS_5 = 5,
	MAX_DISCONNECTS_10 = 10,
	MAX_DISCONNECTS_25 = 25,
	MAX_DISCONNECTS_50 = 50,
};
enum{ MAX_DISCONNECTS_COUNT = 5 };

static Int MAX_DISCONNECTS[MAX_DISCONNECTS_COUNT] = {
	MAX_DISCONNECTS_ANY,
	MAX_DISCONNECTS_5,
	MAX_DISCONNECTS_10,
	MAX_DISCONNECTS_25,
	MAX_DISCONNECTS_50
};
// The check box of a map row fills the text row less a small margin, so every row keeps the height of its text.
static Int mapCheckBoxSize()
{
	const Int size = TheWindowManager->winFontHeight(listboxMapSelect->winGetFont()) - GameWindowManager::winScaleLayoutSize(2);
	return (std::max)(1, (std::min)(GadgetListBoxGetColumnWidth(listboxMapSelect, 0), size));
}

void GenOnlineUpdateMapHoverPreview(GameWindow* window, WinInstanceData* instData)
{
	if (mapListboxPreviewFunc)
		mapListboxPreviewFunc(window, instData);
	if (listboxMapSelect == nullptr)
		return;

	const MouseIO* mouseStatus = TheMouse->getMouseStatus();
	Int mouseX = mouseStatus->pos.x;
	Int mouseY = mouseStatus->pos.y;
	Int listboxX, listboxY, listboxW, listboxH;
	listboxMapSelect->winGetScreenPosition(&listboxX, &listboxY);
	listboxMapSelect->winGetSize(&listboxW, &listboxH);

	// The card hides itself once the mouse leaves the list.
	if (mouseX < listboxX || mouseX > listboxX + listboxW || mouseY < listboxY || mouseY > listboxY + listboxH)
		return;

	Int hoveredRow, col;
	GadgetListBoxGetEntryBasedOnXY(listboxMapSelect, mouseX, mouseY, hoveredRow, col);
	const MapMetaData* mapData = (const MapMetaData*)GadgetListBoxGetItemData(listboxMapSelect, hoveredRow, 1);
	// The map shows in a hover card like the players and games of the other screens.
	GenOnlineShowMapCard(mapData != nullptr ? mapData->m_fileName : AsciiString::TheEmptyString, listboxX, listboxY, listboxX + listboxW, listboxY + listboxH);
}

void GenOnlineUpdateQuickMatchStartButton()
{
	if (!comboBoxLadder || !buttonStart || !listboxMapSelect)
		return;

	Int index;
	Int selected;
	GadgetComboBoxGetSelectedPos( comboBoxLadder, &selected );
	index = (Int)(intptr_t)GadgetComboBoxGetItemData( comboBoxLadder, selected );
	const LadderInfo *li = quickMatchLadderByIndex( index );
	if (li)
	{
		buttonStart->winEnable(TRUE);
		return;
	}

	Int numMaps = GadgetListBoxGetNumEntries(listboxMapSelect);
	for ( Int i=0; i<numMaps; ++i )
	{
		if ((Bool)GadgetListBoxGetItemData(listboxMapSelect, i, 0))
		{
			buttonStart->winEnable(TRUE);
			return;
		}
	}
	buttonStart->winEnable(FALSE);
}

// -----------------------------------------------------------------------------

static void populateQMColorComboBox(QuickMatchPreferences& pref)
{
	Int numColors = TheMultiplayerSettings->getNumColors();
	UnicodeString colorName;

	GadgetComboBoxReset(comboBoxColor);

	MultiplayerColorDefinition *def = TheMultiplayerSettings->getColor(PLAYERTEMPLATE_RANDOM);
	Int newIndex = GadgetComboBoxAddEntry(comboBoxColor, TheGameText->fetch("GUI:???"), def->getColor());
	GadgetComboBoxSetItemData(comboBoxColor, newIndex, (void *)-1);

	for (Int c=0; c<numColors; ++c)
	{
		def = TheMultiplayerSettings->getColor(c);
		if (!def)
			continue;

		// A colour name missing from the game text shows the part of its key after the colon, as on the setup screens.
		const char *rawName = strchr(def->getTooltipName().str(), ':');
		UnicodeString placeholder;
		placeholder.format(L"%hs", rawName != nullptr ? rawName + 1 : def->getTooltipName().str());
		colorName = TheGameText->FETCH_OR_SUBSTITUTE(def->getTooltipName().str(), placeholder.str());
		newIndex = GadgetComboBoxAddEntry(comboBoxColor, colorName, def->getColor());
		GadgetComboBoxSetItemData(comboBoxColor, newIndex, (void *)c);
	}
	GadgetComboBoxSetSelectedPos(comboBoxColor, pref.getColor());
}

// -----------------------------------------------------------------------------

// The selected playlist plays random armies, so the army list shows Random only.
static Bool selectedPlaylistLocksArmy()
{
	if (comboBoxNumPlayers == nullptr)
		return FALSE;
	Int selected = -1;
	GadgetComboBoxGetSelectedPos(comboBoxNumPlayers, &selected);
	GenOnlineMatchmakingInterface* pMatchmakingInterface = GenOnlineServicesManager::GetInterface<GenOnlineMatchmakingInterface>();
	if (selected < 0 || pMatchmakingInterface == nullptr)
		return FALSE;
	const PlaylistEntry plEntry = pMatchmakingInterface->GetCachedPlaylistFromIndex(selected);
	return plEntry.PlaylistID != -1 && !plEntry.AllowArmySelection;
}

static void populateQMSideComboBox(Int favSide, const LadderInfo *li = nullptr)
{
	Int numPlayerTemplates = ThePlayerTemplateStore->getPlayerTemplateCount();
	UnicodeString playerTemplateName;

	GadgetComboBoxReset(comboBoxSide);

	MultiplayerColorDefinition *def = TheMultiplayerSettings->getColor(PLAYERTEMPLATE_RANDOM);
	Int newIndex = GadgetComboBoxAddEntry(comboBoxSide, TheGameText->fetch("GUI:Random"), def->getColor());
	GadgetComboBoxSetItemData(comboBoxSide, newIndex, (void *)PLAYERTEMPLATE_RANDOM);

	std::set<AsciiString> seenSides;

	Int entryToSelect = 0; // select Random by default

	for (Int c=0; c<numPlayerTemplates; ++c)
	{
		const PlayerTemplate *fac = ThePlayerTemplateStore->getNthPlayerTemplate(c);
		if (!fac)
			continue;

		if (fac->getStartingBuilding().isEmpty())
			continue;

		AsciiString side;
		side.format("SIDE:%s", fac->getSide().str());
		if (seenSides.find(side) != seenSides.end())
			continue;

		if (li)
		{
			if (std::find(li->validFactions.begin(), li->validFactions.end(), fac->getSide()) == li->validFactions.end())
				continue; // ladder doesn't allow it.
		}

		// Remove disallowed generals from the choice list.
		// This is also enforced at GUI setup (GUIUtil.cpp and UserPreferences.cpp).
		// @todo: unlock these when something rad happens
		Bool disallowLockedGenerals = TRUE;
		// Generals has no challenge generals.
		const GeneralPersona *general = TheChallengeGenerals ? TheChallengeGenerals->getGeneralByTemplateName(fac->getName()) : nullptr;
		Bool startsLocked = general ? !general->isStartingEnabled() : FALSE;
		if (disallowLockedGenerals && startsLocked)
			continue;

		seenSides.insert(side);

		newIndex = GadgetComboBoxAddEntry(comboBoxSide, TheGameText->fetch(side), def->getColor());
		GadgetComboBoxSetItemData(comboBoxSide, newIndex, (void *)c);

		if (c == favSide)
			entryToSelect = newIndex;
	}
	seenSides.clear();

	const Bool randomOnly = (li && li->randomFactions) || selectedPlaylistLocksArmy();
	GadgetComboBoxSetSelectedPos(comboBoxSide, randomOnly ? 0 : entryToSelect);
	if (randomOnly)
		comboBoxSide->winEnable(FALSE);
	else
		comboBoxSide->winEnable(TRUE);
}

void GenOnlineHandleQMLadderSelection(Int ladderID)
{
	if (!parentWOLQuickMatch)
		return;

	QuickMatchPreferences pref;

	if (ladderID < 1)
	{
		pref.setLastLadder(AsciiString::TheEmptyString, 0);
		pref.write();
		return;
	}

	const LadderInfo *info = quickMatchLadderByIndex(ladderID);
	if (!info)
	{
		pref.setLastLadder(AsciiString::TheEmptyString, 0);
	}
	else
	{
		pref.setLastLadder(info->address, info->port);
	}

	pref.write();
}

static inline Bool isValidLadder( const LadderInfo *lad )
{
	if (lad && lad->index > 0 && lad->validQM)
	{
		PSPlayerStats stats;
		GenOnlineAuthInterface* pAuthInterface = GenOnlineServicesManager::GetInterface<GenOnlineAuthInterface>();
		GenOnlineStatsInterface* pStatsInterface = GenOnlineServicesManager::GetInterface<GenOnlineStatsInterface>();
		if (pAuthInterface != nullptr && pStatsInterface != nullptr)
		{
			pStatsInterface->getPlayerStatsFromCache(pAuthInterface->GetUserID(), &stats);
		}
		Int numWins = 0;
		PerGeneralMap::iterator it;
		for (it = stats.wins.begin(); it != stats.wins.end(); ++it)
		{
			numWins += it->second;
		}
		if (!lad->maxWins || lad->maxWins >=numWins)
		{
			if (!lad->minWins || lad->minWins<=numWins)
			{
				return TRUE;
			}
		}
	}
	return FALSE;
}

void GenOnlinePopulateQMLadderListBox( GameWindow *win )
{
	if (!parentWOLQuickMatch || !comboBoxLadder)
		return;

	isPopulatingLadderBox = true;

	QuickMatchPreferences pref;
	AsciiString userPrefFilename;

	
	Color normalColor = GameSpyColor[GSCOLOR_MAP_UNSELECTED];
	Int index;
	GadgetListBoxReset( win );

	std::set<const LadderInfo *> usedLadders;

	// start with "No Ladder"
	index = GadgetListBoxAddEntryText(win, UnicodeString(L"Automatic Ladder"), normalColor, -1);
	GadgetListBoxSetItemData(win, 0, index);
	isPopulatingLadderBox = false;
}

static const LadderInfo * getLadderInfo()
{
	Int index;
	Int selected;
	GadgetComboBoxGetSelectedPos( comboBoxLadder, &selected );
	index = (Int)(intptr_t)GadgetComboBoxGetItemData( comboBoxLadder, selected );
	const LadderInfo *li = quickMatchLadderByIndex( index );
	return li;
}

void GenOnlinePopulateQMLadderComboBox()
{
	if (!parentWOLQuickMatch || !comboBoxLadder)
		return;

	isPopulatingLadderBox = true;

	QuickMatchPreferences pref;

	GenOnlineAuthInterface* pAuthInterface = GenOnlineServicesManager::GetInterface<GenOnlineAuthInterface>();

	int64_t localProfile = pAuthInterface != nullptr ? pAuthInterface->GetUserID() : -1;

	Color specialColor = GameSpyColor[GSCOLOR_MAP_SELECTED];
	Color normalColor = GameSpyColor[GSCOLOR_MAP_UNSELECTED];
	Int index;
	GadgetComboBoxReset( comboBoxLadder );
	index = GadgetComboBoxAddEntry( comboBoxLadder, TheGameText->fetch("GUI:NoLadder"), normalColor );
	GadgetComboBoxSetItemData( comboBoxLadder, index, nullptr );

	std::set<const LadderInfo *> usedLadders;

	Int selectedPos = 0;
	AsciiString lastLadderAddr = pref.getLastLadderAddr();
	UnsignedShort lastLadderPort = pref.getLastLadderPort();
	const LadderInfo *info = quickMatchLadder( lastLadderAddr, lastLadderPort );
	if (isValidLadder(info))
	{
		usedLadders.insert(info);
		index = GadgetComboBoxAddEntry( comboBoxLadder, info->name, specialColor );
		GadgetComboBoxSetItemData( comboBoxLadder, index, (void *)(info->index) );
		selectedPos = index;

		// we selected a ladder?  No game size choice for us...
		GadgetComboBoxSetSelectedPos(comboBoxNumPlayers, info->playersPerTeam-1);
		comboBoxNumPlayers->winEnable( FALSE );
	}
	else
	{
		comboBoxNumPlayers->winEnable( TRUE );
	}

	LadderPreferences ladPref;
	ladPref.loadProfile( localProfile );
	const LadderPrefMap recentLadders = ladPref.getRecentLadders();
	for (LadderPrefMap::const_iterator cit = recentLadders.begin(); cit != recentLadders.end(); ++cit)
	{
		AsciiString addr = cit->second.address;
		UnsignedShort port = cit->second.port;
		if (addr == lastLadderAddr && port == lastLadderPort)
			continue;
		const LadderInfo *info = quickMatchLadder( addr, port );
		if (isValidLadder(info) && usedLadders.find(info) == usedLadders.end())
		{
			usedLadders.insert(info);
			index = GadgetComboBoxAddEntry( comboBoxLadder, info->name, normalColor );
			GadgetComboBoxSetItemData( comboBoxLadder, index, (void *)(info->index) );
		}
	}

	index = GadgetComboBoxAddEntry( comboBoxLadder, TheGameText->fetch("GUI:ChooseLadder"), normalColor );
	GadgetComboBoxSetItemData( comboBoxLadder, index, (void *)-1 );

	GadgetComboBoxSetSelectedPos( comboBoxLadder, selectedPos );
	isPopulatingLadderBox = false;

	populateQMSideComboBox(pref.getSide(), getLadderInfo()); // this will set side to random and disable if necessary
}

static void populateQuickMatchMapSelectListbox( QuickMatchPreferences& pref )
{
	NetworkLog(ELogVerbosity::LOG_DEBUG, "Begin Map Dump");
	for (auto it = TheMapCache->begin(); it != TheMapCache->end(); ++it)
	{
		if (it->second.m_isOfficial && it->second.m_isMultiplayer)
		{
			NetworkLog(ELogVerbosity::LOG_DEBUG, "%ls - %s", it->second.m_displayName.str(), it->second.m_fileName.str());
		}
	}
	NetworkLog(ELogVerbosity::LOG_DEBUG, "End Map Dump");

	std::list<AsciiString> maps;
	std::vector<int> mapPlaylistPositions;
	Int numPlayers = 0;
	Int playlistIndex = -1;
	GadgetComboBoxGetSelectedPos(comboBoxNumPlayers, &playlistIndex);

	if (playlistIndex != -1)
	{
		GenOnlineMatchmakingInterface* pMatchmakingInterface = GenOnlineServicesManager::GetInterface<GenOnlineMatchmakingInterface>();
		if (pMatchmakingInterface != nullptr)
		{
			PlaylistEntry plEntry = pMatchmakingInterface->GetCachedPlaylistFromIndex(playlistIndex);
			if (plEntry.PlaylistID != -1)
			{
				// take the min player count, we'll offer maps in that range, up to desired player count
				numPlayers = plEntry.MinPlayers;

				// maps
				for (PlaylistMapEntry& mapEntry : plEntry.Maps)
				{
					// format into game format (Maps\\name\\name.map) for official EA maps or full path for custom maps
					std::string correctedMapPath;
					
					// custom maps need the full path
					if (mapEntry.Custom)
					{
						// TODO_QUICKMATCH: How did the original gamespy service handle this?
						correctedMapPath = std::format("{}maps\\{}\\{}.map", TheGlobalData->getPath_UserData().str(), mapEntry.Path, mapEntry.Path);
					}
					else
					{
						correctedMapPath = std::format("maps\\{}\\{}.map", mapEntry.Path, mapEntry.Path);
					}

					AsciiString mapPath = correctedMapPath.c_str();
					mapPath.toLower();
					mapPlaylistPositions.push_back((int)maps.size());
					maps.push_back(mapPath);
				}
			}
			else
			{
				// TODO_QUICKMATCH: Error?
			}
		}
	}
	else
	{
		// TODO_QUICKMATCH: Error?
	}
	

	// enable/disable box based on ladder status
	Int index;
	Int selected;
	GadgetComboBoxGetSelectedPos( comboBoxLadder, &selected );
	index = (Int)(intptr_t)GadgetComboBoxGetItemData( comboBoxLadder, selected );
	const LadderInfo *li = quickMatchLadderByIndex( index );
	//listboxMapSelect->winEnable( li == nullptr || li->randomMaps == FALSE );

	// GO does this differently (and does it above)


	GadgetListBoxReset(listboxMapSelect);
	s_mapListPlaylistPositions.clear();
	std::vector<int>::const_iterator positionIt = mapPlaylistPositions.begin();
	for (std::list<AsciiString>::const_iterator it = maps.begin(); it != maps.end(); ++it, ++positionIt)
	{
		const AsciiString &theMap = *it;
		const MapMetaData *md = TheMapCache->findMap(theMap);
		if (md && md->m_numPlayers >= numPlayers)
		{
			UnicodeString displayName;
			displayName = md->m_displayName;
			Bool isSelected = pref.isMapSelected(theMap);
			if (li && li->randomMaps)
				isSelected = TRUE;
			const Int width = mapCheckBoxSize();
			const Int height = width;
			const Image *img = (isSelected)?selectedImage:unselectedImage;
			Int index = GadgetListBoxAddEntryImage(listboxMapSelect, img, -1, 0, height, width);
			GadgetListBoxAddEntryText(listboxMapSelect, displayName, GameSpyColor[(isSelected)?GSCOLOR_MAP_SELECTED:GSCOLOR_MAP_UNSELECTED], index, 1);
			GadgetListBoxSetItemData(listboxMapSelect, (void *)isSelected, index);
			GadgetListBoxSetItemData(listboxMapSelect, (void *)md, index, 1);
			if (index >= 0)
			{
				if ((size_t)index >= s_mapListPlaylistPositions.size())
				{
					s_mapListPlaylistPositions.resize(index + 1, -1);
				}
				s_mapListPlaylistPositions[index] = *positionIt;
			}
		}
	}
}

static void saveQuickMatchOptions()
{
	if(isInInit)
		return;
	QuickMatchPreferences pref;

	Int numPlayers = 0;
	std::list<AsciiString> maps;
	Int selected = -1;
	GadgetComboBoxGetSelectedPos(comboBoxNumPlayers, &selected);

	if (selected != -1)
	{
		GenOnlineMatchmakingInterface* pMatchmakingInterface = GenOnlineServicesManager::GetInterface<GenOnlineMatchmakingInterface>();
		if (pMatchmakingInterface != nullptr)
		{
			PlaylistEntry plEntry = pMatchmakingInterface->GetCachedPlaylistFromIndex(selected);
			if (plEntry.PlaylistID != -1)
			{
				// take the min player count, we'll offer maps in that range, up to desired player count
				numPlayers = plEntry.MinPlayers;

				// maps
				for (PlaylistMapEntry& mapEntry : plEntry.Maps)
				{
					// format into game format (Maps\\name\\name.map)
					std::string correctedMapPath = std::format("maps\\{}\\{}.map", mapEntry.Path, mapEntry.Path);
					maps.push_back(AsciiString(correctedMapPath.c_str()));
				}

				// ladder
				pref.setLastLadder(AsciiString::TheEmptyString, 0);

				// map
				Int row = 0;
				Int entries = GadgetListBoxGetNumEntries(listboxMapSelect);
				while (row < entries)
				{
					const MapMetaData* md = (const MapMetaData*)GadgetListBoxGetItemData(listboxMapSelect, row, 1);
					if (md)
						pref.setMapSelected(md->m_fileName, (Bool)GadgetListBoxGetItemData(listboxMapSelect, row));
					row++;
				}
			}
			else
			{
				// TODO_QUICKMATCH: Error?
			}
		}
	}
	else
	{
		// TODO_QUICKMATCH: Error?
	}

	UnicodeString u;
	AsciiString a;

	GadgetComboBoxGetSelectedPos(comboBoxNumPlayers, &selected);
	pref.setNumPlayers(selected);
	GadgetComboBoxGetSelectedPos(comboBoxMaxPing, &selected);
	pref.setMaxPing(selected);

	Int item;
	// A locked army list shows Random only, which is not a choice of the player to keep.
	if (BitIsSet(comboBoxSide->winGetStatus(), WIN_STATUS_ENABLED))
	{
		GadgetComboBoxGetSelectedPos(comboBoxSide, &selected);
		item = (Int)(intptr_t)GadgetComboBoxGetItemData(comboBoxSide, selected);
		pref.setSide(std::max(0, item));
	}
	GadgetComboBoxGetSelectedPos(comboBoxColor, &selected);
	pref.setColor(std::max(0, selected));

	GadgetComboBoxGetSelectedPos(comboBoxMaxDisconnects, &selected);
	pref.setMaxDisconnects(selected);


	pref.write();
}

//-------------------------------------------------------------------------------------------------
/** Initialize the WOL Quick Match Menu */
//-------------------------------------------------------------------------------------------------
void GenOnlineQuickMatchMenuInit( WindowLayout *layout, void *userData )
{
	++s_quickMatchMenuGeneration;

	isInInit = TRUE;

	nextScreen = nullptr;
	buttonPushed = false;
	isShuttingDown = false;
	raiseMessageBoxes = true;
	matchFoundTimeoutStart = 0;
	matchFoundTimeoutDurationMs = lobbyTimeoutMs;
	s_pendingStart = {};
	s_lastSearch = {};
	s_searchedAgainAfterFailedStart = FALSE;

	delete TheNAT;
	TheNAT = nullptr;

	parentWOLQuickMatchID = NAMEKEY( "WOLQuickMatchMenu.wnd:WOLQuickMatchMenuParent" );
	buttonBackID = NAMEKEY( "WOLQuickMatchMenu.wnd:ButtonBack" );
	buttonBuddiesID = NAMEKEY( "WOLQuickMatchMenu.wnd:ButtonBuddies" );
	buttonStartID = NAMEKEY( "WOLQuickMatchMenu.wnd:ButtonStart" );
	buttonStopID = NAMEKEY( "WOLQuickMatchMenu.wnd:ButtonStop" );
	buttonWidenID = NAMEKEY( "WOLQuickMatchMenu.wnd:ButtonWiden" );
	listboxQuickMatchID = NAMEKEY( "WOLQuickMatchMenu.wnd:ListboxQuickMatch" );
	listboxMapSelectID = NAMEKEY( "WOLQuickMatchMenu.wnd:ListBoxMapSelect" );
	buttonSelectAllMapsID = NAMEKEY( "WOLQuickMatchMenu.wnd:ButtonSelectAllMaps" );
	buttonSelectNoMapsID = NAMEKEY( "WOLQuickMatchMenu.wnd:ButtonSelectNoMaps" );
	textEntryWaitTimeID = NAMEKEY( "WOLQuickMatchMenu.wnd:TextEntryWaitTime" );
	comboBoxMaxPingID = NAMEKEY( "WOLQuickMatchMenu.wnd:ComboBoxMaxPing" );
	comboBoxNumPlayersID = NAMEKEY( "WOLQuickMatchMenu.wnd:ComboBoxNumPlayers" );
	comboBoxLadderID = NAMEKEY( "WOLQuickMatchMenu.wnd:ComboBoxLadder" );
	comboBoxMaxDisconnectsID = NAMEKEY( "WOLQuickMatchMenu.wnd:ComboBoxMaxDisconnects" );
	staticTextNumPlayersID = NAMEKEY( "WOLQuickMatchMenu.wnd:StaticTextNumPlayers" );
	comboBoxSideID = NAMEKEY( "WOLQuickMatchMenu.wnd:ComboBoxSide" );
	comboBoxColorID = NAMEKEY( "WOLQuickMatchMenu.wnd:ComboBoxColor" );

	parentWOLQuickMatch = TheWindowManager->winGetWindowFromId( nullptr, parentWOLQuickMatchID );
	buttonBack = TheWindowManager->winGetWindowFromId( parentWOLQuickMatch,  buttonBackID);
	buttonStart = TheWindowManager->winGetWindowFromId( parentWOLQuickMatch,  buttonStartID);
	buttonStop = TheWindowManager->winGetWindowFromId( parentWOLQuickMatch,  buttonStopID);
	buttonWiden = TheWindowManager->winGetWindowFromId( parentWOLQuickMatch,  buttonWidenID);
	GenOnlineQuickMatchTextWindow = TheWindowManager->winGetWindowFromId( parentWOLQuickMatch,  listboxQuickMatchID);
	listboxMapSelect = TheWindowManager->winGetWindowFromId( parentWOLQuickMatch,  listboxMapSelectID);
	if (listboxMapSelect)
	{
		mapListboxPreviewFunc = listboxMapSelect->winGetDrawFunc();
		listboxMapSelect->winSetDrawFunc(GenOnlineUpdateMapHoverPreview);
	}
	SetListBoxRowAnimMode(GenOnlineQuickMatchTextWindow, LIST_ROW_ANIM_SLOT);
	SetListBoxRowAnimMode(listboxMapSelect, LIST_ROW_ANIM_SLOT);
	textEntryWaitTime = TheWindowManager->winGetWindowFromId( parentWOLQuickMatch, textEntryWaitTimeID );
	comboBoxMaxPing = TheWindowManager->winGetWindowFromId( parentWOLQuickMatch, comboBoxMaxPingID );
	comboBoxNumPlayers = TheWindowManager->winGetWindowFromId( parentWOLQuickMatch, comboBoxNumPlayersID );
	comboBoxLadder = TheWindowManager->winGetWindowFromId( parentWOLQuickMatch, comboBoxLadderID );
	comboBoxMaxDisconnects = TheWindowManager->winGetWindowFromId( parentWOLQuickMatch, comboBoxMaxDisconnectsID );

	staticTextNumPlayers = TheWindowManager->winGetWindowFromId( parentWOLQuickMatch, staticTextNumPlayersID );
	comboBoxSide = TheWindowManager->winGetWindowFromId( parentWOLQuickMatch, comboBoxSideID );
	comboBoxColor = TheWindowManager->winGetWindowFromId( parentWOLQuickMatch, comboBoxColorID );

	if (TheLadderList == nullptr || TheLadderList->getStandardLadders()->empty() &&
		TheLadderList->getSpecialLadders()->empty() &&
		TheLadderList->getLocalLadders()->empty())
	{
		// no ladders, so just disable them
		comboBoxDisabledLadder = comboBoxLadder;
		comboBoxLadder = nullptr;

		isPopulatingLadderBox = TRUE;

		Color normalColor = GameSpyColor[GSCOLOR_MAP_UNSELECTED];
		Int index;
		GadgetComboBoxReset( comboBoxDisabledLadder );

		index = GadgetComboBoxAddEntry(comboBoxDisabledLadder, UnicodeString(L"Automatic Ladder"), normalColor);
		GadgetComboBoxSetItemData( comboBoxDisabledLadder, index, 0 );
		GadgetComboBoxSetSelectedPos( comboBoxDisabledLadder, index );

		isPopulatingLadderBox = FALSE;

		/** This code would actually *hide* the combo box, but it doesn't look as good.  Left here since someone will want to
		 ** see it at some point.  :P
		if (comboBoxLadder)
		{
			comboBoxLadder->winHide(TRUE);
			comboBoxLadder->winEnable(FALSE);
		}
		comboBoxLadder = nullptr;
		GameWindow *staticTextLadder = TheWindowManager->winGetWindowFromId( parentWOLQuickMatch,
			NAMEKEY("WOLQuickMatchMenu.wnd:StaticTextLadder") );
		if (staticTextLadder)
			staticTextLadder->winHide(TRUE);
		*/
	}

	GameWindow *buttonBuddies = TheWindowManager->winGetWindowFromId(nullptr, buttonBuddiesID);
	if (buttonBuddies)
		buttonBuddies->winEnable(TRUE);

	GameWindow *staticTextTitle = TheWindowManager->winGetWindowFromId( parentWOLQuickMatch,
		NAMEKEY("WOLQuickMatchMenu.wnd:StaticTextTitle") );
	if (staticTextTitle)
	{
		UnicodeString tmp;
		GenOnlineAuthInterface* pAuthInterface = GenOnlineServicesManager::GetInterface<GenOnlineAuthInterface>();
		if (pAuthInterface != nullptr)
		{
			tmp.format(WidenFormatSpecifiers(TheGameText->fetch("GUI:QuickMatchTitle").str()).c_str(), pAuthInterface->GetDisplayNameW().c_str());
		}
		GadgetStaticTextSetText(staticTextTitle, tmp);
	}

	// QM is not going yet, so disable the Widen Search button
	if (buttonWiden) buttonWiden->winEnable( FALSE );
	if (buttonStop)  { buttonStop->winHide( TRUE ); buttonStop->winEnable(TRUE); }
	if (buttonStart) buttonStart->winHide( FALSE );
	if (GenOnlineQuickMatchTextWindow) GadgetListBoxReset(GenOnlineQuickMatchTextWindow);
	enableOptionsGadgets(TRUE);
	// The player info and the setup share one screen, so both show and the button that swapped them stays hidden.
	hideInfoGadgets(FALSE);
	hideOptionsGadgets(FALSE);

	// Show Menu
	layout->hide( FALSE );

	// Set Keyboard to Main Parent
	TheWindowManager->winSetFocus( parentWOLQuickMatch );

	// fill in preferences
	// The map rows take the check box art of the UI kit, the retail custom match images are the fallback.
	selectedImage = TheMappedImageCollection->findImageByName("Active-Checked");
	unselectedImage = TheMappedImageCollection->findImageByName("Active-Unchecked");
	if (selectedImage == nullptr || unselectedImage == nullptr)
	{
		selectedImage = TheMappedImageCollection->findImageByName("CustomMatch_selected");
		unselectedImage = TheMappedImageCollection->findImageByName("CustomMatch_deselected");
	}
	QuickMatchPreferences pref;


	UnicodeString s;
	maxPoints= pref.getMaxPoints();
	minPoints = pref.getMinPoints();

	// NOTE: On GO, this comes from the service
	Int i;
	Color c = GameSpyColor[GSCOLOR_DEFAULT];

	GadgetComboBoxReset(comboBoxMaxDisconnects);
	GadgetComboBoxAddEntry( comboBoxMaxDisconnects, TheGameText->fetch("GUI:Any"), c);
	for( i = 1; i < MAX_DISCONNECTS_COUNT; ++i )
	{
		s.format(L"%d", MAX_DISCONNECTS[i]);
		GadgetComboBoxAddEntry( comboBoxMaxDisconnects, s, c );
	}
	Int maxDisconIndex = std::max(0, pref.getMaxDisconnects());
	GadgetComboBoxSetSelectedPos(comboBoxMaxDisconnects, maxDisconIndex);

	GadgetComboBoxReset( comboBoxMaxPing );
	// not supported in GO
	maxPingEntries = 0;

	maxPingEntries++; // need to add the entry for the actual timeout
	for (i=1; i <maxPingEntries; ++i)
	{
		s.format(TheGameText->fetch("GUI:TimeInMilliseconds"), i*100);
		GadgetComboBoxAddEntry( comboBoxMaxPing, s, c );
	}
	GadgetComboBoxAddEntry( comboBoxMaxPing, TheGameText->fetch("GUI:ANY"), c );
	i = pref.getMaxPing();
	if( i < 0 )
		i = 0;
	if( i >= maxPingEntries )
		i = maxPingEntries - 1;
	GadgetComboBoxSetSelectedPos( comboBoxMaxPing, i );

	populateQMColorComboBox(pref);
	populateQMSideComboBox(pref.getSide(), getLadderInfo());

	GenOnlinePopulateQMLadderComboBox();
	TheShell->showShellMap(TRUE);

	if (TheGenOnlineGame != nullptr)
		TheGenOnlineGame->reset();

	GadgetListBoxReset(listboxMapSelect);
	populateQuickMatchMapSelectListbox(pref);

	GenOnlineUpdateLocalPlayerStats();
	GenOnlineUpdateQuickMatchStartButton();
	TheTransitionHandler->setGroup("WOLQuickMatchMenuFade");
	isInInit= FALSE;

	buttonStart->winEnable(TRUE);
	buttonStart->winSetText(TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOQuickMatchSearch", L"SEARCH"));
	buttonStop->winSetText(TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOQuickMatchStopSearching", L"STOP SEARCHING"));
	buttonBack->winEnable(TRUE);

	// not supported in GO
	if (comboBoxLadder)
		comboBoxLadder->winEnable(FALSE);
	if (comboBoxDisabledLadder)
		comboBoxDisabledLadder->winEnable(FALSE);
	if (comboBoxMaxPing)
		comboBoxMaxPing->winEnable(FALSE);
	if (comboBoxMaxDisconnects)
		comboBoxMaxDisconnects->winEnable(FALSE);
	if (comboBoxSide)
		comboBoxSide->winEnable(FALSE);
	if (comboBoxColor)
		comboBoxColor->winEnable(FALSE);

	// welcome msg + instructions
	GadgetListBoxAddEntryText(GenOnlineQuickMatchTextWindow, TheGameText->FETCH_OR_SUBSTITUTE("GO:QMWelcome", L"Choose a playlist and your maps, then select Search."), GOUIColor(GOUICOLOR_NOTICE, GameMakeColor(255, 194, 25, 255)), -1, -1);


	// refresh out stats, needed for ELO data
	GenOnlineAuthInterface* pAuthInterface = GenOnlineServicesManager::GetInterface<GenOnlineAuthInterface>();
    GenOnlineStatsInterface* pStatsInterface = GenOnlineServicesManager::GetInterface<GenOnlineStatsInterface>();
    if (pAuthInterface != nullptr && pStatsInterface != nullptr)
    {
		const uint64_t generationForStats = s_quickMatchMenuGeneration;
		pStatsInterface->findPlayerStatsByID(pAuthInterface->GetUserID(), [=](bool bSuccess, PSPlayerStats stats)
			{
				if (generationForStats != s_quickMatchMenuGeneration)
				{
					return;
				}

				if (bSuccess)
				{
					const std::wstring matches = GroupedThousands(stats.elo_num_matches);
#if defined(WORLD_SERIES_CLIENT)
					UnicodeString eloStr = stats.elo_num_matches == 1
						? TheGameText->FETCH_OR_SUBSTITUTE_FORMAT("GO:QMRatingWorldSeriesOne", L"Rating: %d (World Series: %d) after 1 match.", stats.elo_rating, stats.monthly_elo_rating)
						: TheGameText->FETCH_OR_SUBSTITUTE_FORMAT("GO:QMRatingWorldSeries", L"Rating: %d (World Series: %d) after %ls matches.", stats.elo_rating, stats.monthly_elo_rating, matches.c_str());
#else
					UnicodeString eloStr = stats.elo_num_matches == 1
						? TheGameText->FETCH_OR_SUBSTITUTE_FORMAT("GO:QMRatingOne", L"Rating: %d (this month: %d) after 1 match.", stats.elo_rating, stats.monthly_elo_rating)
						: TheGameText->FETCH_OR_SUBSTITUTE_FORMAT("GO:QMRating", L"Rating: %d (this month: %d) after %ls matches.", stats.elo_rating, stats.monthly_elo_rating, matches.c_str());
#endif
					GadgetListBoxAddEntryText(GenOnlineQuickMatchTextWindow, eloStr, GOUIColor(GOUICOLOR_NOTICE, GameMakeColor(255, 194, 25, 255)), -1, -1);
				}
			}, EStatsRequestPolicy::BYPASS_CACHE_FORCE_REQUEST);
    }


	GenOnlineLobbyInterface* pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();

	// cannot connect to the lobby we joined
	if (pLobbyInterface != nullptr)
	{

	pLobbyInterface->RegisterForCannotConnectToLobbyCallback([](void)
		{
			s_pendingStart = {};
			Int index = GadgetListBoxAddEntryText(GenOnlineQuickMatchTextWindow, TheGameText->FETCH_OR_SUBSTITUTE("GO:QMRequeueNotConnected", L"Could not connect to every player. Searching again."), GameSpyColor[GSCOLOR_DEFAULT], -1, -1);
			GadgetListBoxSetItemData(GenOnlineQuickMatchTextWindow, (void*)-1, index);

			// don't cancel: racing a server-issued requeue could unregister us from its bucket
			matchFoundTimeoutStart = 0;

			buttonBack->winEnable(TRUE);
			buttonStop->winEnable(TRUE);
		});
	}


	// get playlist list
	GenOnlineMatchmakingInterface* pMatchmakingInterface = GenOnlineServicesManager::GetInterface<GenOnlineMatchmakingInterface>();
	if (pMatchmakingInterface != nullptr)
	{
		const uint64_t generationForPlaylists = s_quickMatchMenuGeneration;
		pMatchmakingInterface->RetrievePlaylists([generationForPlaylists](std::vector<PlaylistEntry> vecPlaylists)
			{
				if (generationForPlaylists != s_quickMatchMenuGeneration)
				{
					return;
				}

				// add playlists
				UnicodeString s;

				// clear ui element
				GadgetComboBoxReset(comboBoxNumPlayers);


				for (PlaylistEntry& playlist : vecPlaylists)
				{
					s = UnicodeString(from_utf8(playlist.Name).c_str());
					Color color = GameSpyColor[GSCOLOR_DEFAULT];
					if (playlist.RequireEasyAnticheat)
					{
						s.concat(L" (");
						s.concat(AnticheatKindText(EAnticheatKind::Eac));
						s.concat(L")");
						// The service refuses a client without Easy Anti-Cheat from this queue.
						if (LocalAnticheatKind() != EAnticheatKind::Eac)
						{
							color = GameSpyColor[GSCOLOR_GAME_CRCMISMATCH];
						}
					}
					GadgetComboBoxAddEntry(comboBoxNumPlayers, s, color);
				}

				GadgetComboBoxSetSelectedPos(comboBoxNumPlayers, 0);
			});
	}


	if (pLobbyInterface != nullptr)
	{
		// TODO_QUICKMATCH: Deregister when leaving QM
		pLobbyInterface->RegisterForMatchmakingMessageCallback([](std::string strMsg)
			{
				UnicodeString uMsg;
				uMsg = UnicodeString(from_utf8(strMsg).c_str());

				Int index = GadgetListBoxAddEntryText(GenOnlineQuickMatchTextWindow, uMsg, GameSpyColor[GSCOLOR_DEFAULT], -1, -1);
				GadgetListBoxSetItemData(GenOnlineQuickMatchTextWindow, (void*)-1, index);
			});

		pLobbyInterface->RegisterForMatchmakingMatchFoundCallback([]()
			{
				++s_queueRequest;
				s_pendingStart = {};
				buttonStart->winHide(TRUE);
				buttonStop->winHide(FALSE);
				buttonBack->winEnable(FALSE);
				buttonStop->winEnable(FALSE);
				matchFoundTimeoutDurationMs = lobbyTimeoutMs;
				matchFoundTimeoutStart = timeGetTime();
                if (TheAudio)
				{
					AudioEventRTS evt("GUICommunicatorOpen");
					TheAudio->addAudioEvent(&evt);
				}
			});

		pLobbyInterface->RegisterForMatchmakingRequeueCallback([]()
			{
				++s_queueRequest;
				s_pendingStart = {};
				matchFoundTimeoutStart = 0;
				matchFoundTimeoutDurationMs = lobbyTimeoutMs;
				buttonBack->winEnable(TRUE);
				buttonStart->winHide(TRUE);
				buttonStop->winHide(FALSE);
				buttonStop->winEnable(TRUE);
				buttonWiden->winEnable(TRUE);
			});

		pLobbyInterface->RegisterForMatchmakingLeftCallback([]()
			{
				++s_queueRequest;
				s_pendingStart = {};
				matchFoundTimeoutStart = 0;
				matchFoundTimeoutDurationMs = lobbyTimeoutMs;
				buttonBack->winEnable(TRUE);
				buttonStop->winEnable(TRUE);
				buttonWiden->winEnable(FALSE);
				buttonStart->winEnable(TRUE);
				buttonStart->winHide(FALSE);
				buttonStop->winHide(TRUE);
				enableOptionsGadgets(TRUE);
			});

		// The service says the countdown once, so the screen only tracks the setup timeout.
		pLobbyInterface->RegisterForMatchmakingSetupProgressCallback([](int timeoutMs, int)
			{
				matchFoundTimeoutDurationMs = timeoutMs;
				matchFoundTimeoutStart = timeGetTime();
			});

		pLobbyInterface->RegisterForMatchmakingStartGameCallback([]()
			{
				auto* lobby = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
				if (!lobby || !lobby->IsInLobby() || lobby->GetCurrentLobby().lobby_type != ELobbyType::QuickMatch)
				{
					return;
				}
				matchFoundTimeoutStart = 0;
				NetworkLog(ELogVerbosity::LOG_DEBUG, "[QUICKMATCH] GOT START GAME EVENT");
				s_pendingStart = { lobby->GetCurrentLobby().lobbyID, lobby->GetLobbyJoinGeneration(), lobby->GetCurrentMatchID(), timeGetTime() };
				tryQuickMatchStart();
			});

		static auto startMatch = []()
			{
				if (!TheGenOnlineGame)
				{
					NetworkLog(ELogVerbosity::LOG_DEBUG, "[QUICKMATCH] NO GenOnline GAME INSTANCE");
					failedMatchStart();
					return;
				}

				// mark everyone as having the map, we dont allow user provided custom maps or map transfers in QM
				// TODO_QUICKMATCH: Do this automatically for game type quickmatch, or better yet, do it on the service
				for (int i = 0; i < MAX_SLOTS; i++)
				{
					GameSlot* slot = TheGenOnlineGame->getSlot(i);
					if (slot != nullptr)
					{
						slot->setMapAvailability(TRUE);
					}
				}

				// start
				GenOnlineLobbyInterface* pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
				GenOnlineGame* myGame = pLobbyInterface == nullptr ? nullptr : pLobbyInterface->GetCurrentGame();

				if (pLobbyInterface == nullptr || !myGame || !myGame->isInGame())
				{
					NetworkLog(ELogVerbosity::LOG_DEBUG, "[QUICKMATCH] Checks failed, %d, %d, %d", pLobbyInterface == nullptr, myGame == nullptr, myGame != nullptr && !myGame->isInGame());
					failedMatchStart();
					return;
				}


				GameWindow* buttonBuddy = TheWindowManager->winGetWindowFromId(NULL, NAMEKEY("GameSpyGameOptionsMenu.wnd:ButtonCommunicator"));
				if (buttonBuddy)
					buttonBuddy->winEnable(FALSE);
				GameSpyCloseOverlay(GSOVERLAY_BUDDY);
				GameSpyCloseOverlay(GSOVERLAY_PLAYERINFO);

				const uint64_t generation = s_quickMatchMenuGeneration;
				const uint64_t request = s_queueRequest;
				*TheGenOnlineGame = *myGame;
				TheGenOnlineGame->startGame(0);
				if (generation != s_quickMatchMenuGeneration || request != s_queueRequest)
				{
					return;
				}
				// A refused launch resets the game and leaves it out of progress without deleting it.
				if (TheGenOnlineGame == nullptr || !TheGenOnlineGame->isGameInProgress())
				{
					failedMatchStart();
					return;
				}
				s_searchedAgainAfterFailedStart = FALSE;
			};
		s_startQuickMatch = startMatch;

		pLobbyInterface->RegisterForJoinLobbyCallback([](EJoinLobbyResult result)
			{
				GenOnlineLobbyInterface* pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();

				if (result != EJoinLobbyResult::JoinLobbyResult_Success || !pLobbyInterface->IsInLobby())
				{
					s_pendingStart = {};
					Int index = GadgetListBoxAddEntryText(GenOnlineQuickMatchTextWindow, TheGameText->FETCH_OR_SUBSTITUTE("GO:QMJoinFailed", L"Could not join the match. Searching again."), GameSpyColor[GSCOLOR_DEFAULT], -1, -1);
					GadgetListBoxSetItemData(GenOnlineQuickMatchTextWindow, (void*)-1, index);

					matchFoundTimeoutStart = 0;

					buttonBack->winEnable(TRUE);
					buttonStop->winEnable(TRUE);
					return;
				}

				if (TheGenOnlineGame == nullptr)
				{
					TheGenOnlineGame = new GenOnlineGame();
				}
				// A refused launch resets the game, which drops the quick match mark.
				TheGenOnlineGame->markGameAsQM();
				pLobbyInterface->UpdateRoomDataCache([](bool bSuccess)
					{

					});

				// connection events (for debug really)
				NetworkMesh* pMesh = GenOnlineServicesManager::GetNetworkMesh();
				if (pMesh != nullptr)
				{
					pMesh->RegisterForConnectionEvents([](int64_t userID, std::wstring strDisplayName, PlayerConnection* connection)
						{
#if _DEBUG // not enabled in quickmatch because then people see their opponent during matchmaking
							std::string strState = "Unknown";

							EConnectionState connState = connection->GetState();

							switch (connState)
							{
							case EConnectionState::NOT_CONNECTED:
								strState = "Not Connected";
								break;

							case EConnectionState::CONNECTING_DIRECT:
								strState = "Connecting";
								break;
							case EConnectionState::FINDING_ROUTE:
								strState = "Connecting (Finding Route)";
								break;

							case EConnectionState::CONNECTED_DIRECT:
								strState = "Connected";
								break;

							case EConnectionState::CONNECTION_FAILED:
								strState = "Connection Failed";
								break;

							case EConnectionState::CONNECTION_DISCONNECTED:
								strState = "Disconnected (Was Connected Previously)";
								break;

							default:
								strState = "Unknown";
								break;
							}

							UnicodeString strConnectionMessage;
							if (connState == EConnectionState::CONNECTING_DIRECT || connState == EConnectionState::FINDING_ROUTE)
							{
								strConnectionMessage = TheGameText->FETCH_OR_SUBSTITUTE_FORMAT("GO:QMConnectingTo", L"Connecting to %ls\u2026", strDisplayName.c_str());

								Int index = GadgetListBoxAddEntryText(GenOnlineQuickMatchTextWindow, strConnectionMessage, GOUIColor(GOUICOLOR_NOTICE, GameMakeColor(255, 194, 15, 255)), -1, -1);
								GadgetListBoxSetItemData(GenOnlineQuickMatchTextWindow, (void*)-1, index);
							}
							else if (connState == EConnectionState::CONNECTED_DIRECT)
							{
								strConnectionMessage = TheGameText->FETCH_OR_SUBSTITUTE_FORMAT("GO:QMConnectedTo", L"Connected to %ls.", strDisplayName.c_str());

								Int index = GadgetListBoxAddEntryText(GenOnlineQuickMatchTextWindow, strConnectionMessage, GOUIColor(GOUICOLOR_NOTICE, GameMakeColor(255, 194, 15, 255)), -1, -1);
								GadgetListBoxSetItemData(GenOnlineQuickMatchTextWindow, (void*)-1, index);
							}
							else
							{
								if (connState == EConnectionState::CONNECTION_FAILED || connState == EConnectionState::CONNECTION_DISCONNECTED)
								{
									strConnectionMessage = TheGameText->FETCH_OR_SUBSTITUTE_FORMAT("GO:QMConnectionFailedTo", L"Could not connect to %ls.", strDisplayName.c_str());
									Int index = GadgetListBoxAddEntryText(GenOnlineQuickMatchTextWindow, strConnectionMessage, GOUIColor(GOUICOLOR_NOTICE, GameMakeColor(255, 194, 15, 255)), -1, -1);
									GadgetListBoxSetItemData(GenOnlineQuickMatchTextWindow, (void*)-1, index);
								}
							}
#endif
						});
				}

			});
	}

	GenOnlineUserSectionShow(parentWOLQuickMatch);

	freeQueueStrings();
	s_queueValue = newQueueString("GOLabelRegular");
	s_queueLabel = newQueueString("GOLabelTiny");
	s_queuePlayers = -1;
	s_nextQueuePoll = 0;
	if (GameWindow *queueWindow = TheWindowManager->winGetWindowFromId(parentWOLQuickMatch, NAMEKEY("WOLQuickMatchMenu.wnd:StaticTextQueue")))
		queueWindow->winSetDrawFunc(drawQueue);
	arrangeLadderRow();

    // Update the communicator button anytime we get notifications
    GenOnlineSocialInterface* pSocialInterface = GenOnlineServicesManager::GetInterface<GenOnlineSocialInterface>();
    if (pSocialInterface != nullptr)
    {
        // notifiactions callback
        pSocialInterface->RegisterForCallback_OnNumberGlobalNotificationsChanged([](int numNotifications)
            {
                GameWindow* button = TheWindowManager->winGetWindowFromId(nullptr, buttonBuddiesID);
                if (button != nullptr)
                {
                    UnicodeString buttonText;
                    if (numNotifications > 0)
                    {
                        buttonText.format(L"%s [%d]", TheGameText->fetch("GUI:Buddies").str(), numNotifications);
                    }
                    else
                    {
                        buttonText.format(L"%s", TheGameText->fetch("GUI:Buddies").str());
                    }
					button->winSetText(buttonText);
                }
            });
    }

    // And also initialize it
    if (buttonBuddies != nullptr && pSocialInterface != nullptr && pSocialInterface->GetNumTotalNotifications() > 0)
    {
        UnicodeString buttonText;
        buttonText.format(L"%s [%d]", TheGameText->fetch("GUI:Buddies").str(), pSocialInterface->GetNumTotalNotifications());
        buttonBuddies->winSetText(buttonText);
    }
}

//-------------------------------------------------------------------------------------------------
/** This is called when a shutdown is complete for this menu */
//-------------------------------------------------------------------------------------------------
static void shutdownComplete( WindowLayout *layout )
{

	isShuttingDown = false;

	// hide the layout
	layout->hide( TRUE );

	// our shutdown is complete
	TheShell->shutdownComplete( layout, (nextScreen != nullptr) );

	if (nextScreen != nullptr)
	{
		TheShell->push(nextScreen);
	}

	nextScreen = nullptr;

}

//-------------------------------------------------------------------------------------------------
/** WOL Quick Match Menu shutdown method */
//-------------------------------------------------------------------------------------------------
void GenOnlineQuickMatchMenuShutdown( WindowLayout *layout, void *userData )
{
	GenOnlineUserSectionHide();
	++s_quickMatchMenuGeneration;
	freeQueueStrings();

	GenOnlineSocialInterface* pSocialInterface = GenOnlineServicesManager::GetInterface<GenOnlineSocialInterface>();
	if (pSocialInterface != nullptr)
	{
		pSocialInterface->RegisterForCallback_OnNumberGlobalNotificationsChanged(nullptr);
	}


	GenOnlineMatchmakingInterface* pMatchmakingInterface = GenOnlineServicesManager::GetInterface<GenOnlineMatchmakingInterface>();
	if (pMatchmakingInterface != nullptr)
	{
		// Shutdown is invokved for UI exit but also for going to game... so don't tear down lobby on service in the latter case
		if (TheGenOnlineGame == nullptr || !TheGenOnlineGame->isGameInProgress())
		{
			pMatchmakingInterface->CancelMatchmaking();
		}
	}

	GenOnlineLobbyInterface* pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
	if (pLobbyInterface != nullptr)
	{
		pLobbyInterface->DeregisterForMatchmakingMessageCallback();
		pLobbyInterface->DeRegisterForMatchmakingMatchFoundCallback();
		pLobbyInterface->DeregisterForMatchmakingRequeueCallback();
		pLobbyInterface->DeregisterForMatchmakingLeftCallback();
		pLobbyInterface->DeregisterForMatchmakingSetupProgressCallback();
		pLobbyInterface->DeregisterForMatchmakingStartGameCallback();

		pLobbyInterface->DeregisterForJoinLobbyCallback();
		pLobbyInterface->DeregisterForCannotConnectToLobbyCallback();
	}

	if (!TheGameEngine->getQuitting())
		saveQuickMatchOptions();

	if (listboxMapSelect && mapListboxPreviewFunc)
		listboxMapSelect->winSetDrawFunc(mapListboxPreviewFunc);

	mapListboxPreviewFunc = nullptr;
	GenOnlineHidePlayerCard();
	listboxMapSelect = nullptr;

	parentWOLQuickMatch = nullptr;
	buttonBack = nullptr;
	buttonStart = nullptr;
	buttonStop = nullptr;
	buttonWiden = nullptr;
	comboBoxNumPlayers = nullptr;
	GenOnlineQuickMatchTextWindow = nullptr;
	selectedImage = unselectedImage = nullptr;
	matchFoundTimeoutStart = 0;
	s_pendingStart = {};
	s_startQuickMatch = nullptr;

	isShuttingDown = true;

	// if we are shutting down for an immediate pop, skip the animations
	Bool popImmediate = *(Bool *)userData;
	if( popImmediate )
	{

		shutdownComplete( layout );
		return;

	}

	TheShell->reverseAnimatewindow();
	TheTransitionHandler->reverse("WOLQuickMatchMenuFade");

	RaiseGSMessageBox();
}


#ifdef PERF_TEST
static const char* getMessageString(Int t)
{
	switch(t)
	{
		case PeerResponse::PEERRESPONSE_LOGIN:
			return "login";
		case PeerResponse::PEERRESPONSE_DISCONNECT:
			return "disconnect";
		case PeerResponse::PEERRESPONSE_MESSAGE:
			return "message";
		case PeerResponse::PEERRESPONSE_GROUPROOM:
			return "group room";
		case PeerResponse::PEERRESPONSE_STAGINGROOM:
			return "staging room";
		case PeerResponse::PEERRESPONSE_STAGINGROOMPLAYERINFO:
			return "staging room player info";
		case PeerResponse::PEERRESPONSE_JOINGROUPROOM:
			return "group room join";
		case PeerResponse::PEERRESPONSE_CREATESTAGINGROOM:
			return "staging room create";
		case PeerResponse::PEERRESPONSE_JOINSTAGINGROOM:
			return "staging room join";
		case PeerResponse::PEERRESPONSE_PLAYERJOIN:
			return "player join";
		case PeerResponse::PEERRESPONSE_PLAYERLEFT:
			return "player part";
		case PeerResponse::PEERRESPONSE_PLAYERCHANGEDNICK:
			return "player nick";
		case PeerResponse::PEERRESPONSE_PLAYERINFO:
			return "player info";
		case PeerResponse::PEERRESPONSE_PLAYERCHANGEDFLAGS:
			return "player flags";
		case PeerResponse::PEERRESPONSE_ROOMUTM:
			return "room UTM";
		case PeerResponse::PEERRESPONSE_PLAYERUTM:
			return "player UTM";
		case PeerResponse::PEERRESPONSE_QUICKMATCHSTATUS:
			return "QM status";
		case PeerResponse::PEERRESPONSE_GAMESTART:
			return "game start";
		case PeerResponse::PEERRESPONSE_FAILEDTOHOST:
			return "host failure";
	}
	return "unknown";
}
#endif // PERF_TEST

//-------------------------------------------------------------------------------------------------
/** WOL Quick Match Menu update method */
//-------------------------------------------------------------------------------------------------
void GenOnlineQuickMatchMenuUpdate( WindowLayout * layout, void *userData)
{
	// Send feedback takes the place in the bottom row that the queue count left.
	GenOnlineUpdateMenuFeedbackButton(buttonStart, buttonBack, 2, 3);
    // need to exit?
    if (GenOnlineServicesManager::GetInstance() != nullptr && GenOnlineServicesManager::GetInstance()->IsPendingFullTeardown())
    {
        // Only if not in game and not in anim
        if ((TheGenOnlineGame == nullptr || !TheGenOnlineGame->isGameInProgress()) && TheShell->isAnimFinished() && TheTransitionHandler->isFinished())
        {
            bool bForceShutdown = true;
            GenOnlineQuickMatchMenuShutdown(layout, (void*)&bForceShutdown); // userdata is 'force shutdown'
            TearDownGenOnline();

            TheShell->pop();
            return;
        }
    }

	if (TheGameLogic->isInShellGame() && TheGameLogic->getFrame() == 1)
	{
		SignalUIInteraction(SHELL_SCRIPT_HOOK_GENERALS_ONLINE_ENTERED_FROM_GAME);
	}

	// We'll only be successful if we've requested to
	if(isShuttingDown && TheShell->isAnimFinished()&& TheTransitionHandler->isFinished())
		shutdownComplete(layout);

	if (raiseMessageBoxes)
	{
		RaiseGSMessageBox();
		raiseMessageBoxes = false;
	}

	GenOnlineHandleBuddyResponses();

	// Leave time for the server's START_GAME event to arrive.
	Int effectiveTimeoutMs = matchFoundTimeoutDurationMs < lobbyTimeoutMs ? lobbyTimeoutMs : matchFoundTimeoutDurationMs;
	if (matchFoundTimeoutStart != 0 && timeGetTime() - matchFoundTimeoutStart >= effectiveTimeoutMs)
	{
		matchFoundTimeoutStart = 0;
		buttonBack->winEnable(TRUE);
		buttonStop->winEnable(TRUE);
		Int index = GadgetListBoxAddEntryText(GenOnlineQuickMatchTextWindow, TheGameText->FETCH_OR_SUBSTITUTE("GO:QMSetupSlow", L"The match is taking longer than usual to set up. Keep waiting, or stop searching."), GOUIColor(GOUICOLOR_NOTICE, GameMakeColor(255, 194, 25, 255)), -1, -1);
		GadgetListBoxSetItemData(GenOnlineQuickMatchTextWindow, (void*)-1, index);
	}

	/// @todo: MDC handle disconnects in-game the same way as Custom Match!

	tryQuickMatchStart();
	pollQueue();

}

//-------------------------------------------------------------------------------------------------
/** WOL Quick Match Menu input callback */
//-------------------------------------------------------------------------------------------------
WindowMsgHandledType GenOnlineQuickMatchMenuInput( GameWindow *window, UnsignedInt msg,
																			 WindowMsgData mData1, WindowMsgData mData2 )
{
	switch( msg )
	{

		// --------------------------------------------------------------------------------------------
		case GWM_CHAR:
		{
			UnsignedByte key = mData1;
			UnsignedByte state = mData2;
			if (buttonPushed)
				break;

			switch( key )
			{

				// ----------------------------------------------------------------------------------------
				case KEY_ESC:
				{

					//
					// send a simulated selected event to the parent window of the
					// back/exit button
					//
					if( BitIsSet( state, KEY_STATE_UP ) )
					{
						// ESC must not do what the disabled back button can't, e.g. leave during match setup
						if(!buttonBack->winIsHidden() && buttonBack->winGetEnabled())
							TheWindowManager->winSendSystemMsg( window, GBM_SELECTED,
																							(WindowMsgData)buttonBack, buttonBackID );

					}

					// don't let key fall through anywhere else
					return MSG_HANDLED;

				}

			}

		}

	}

	return MSG_IGNORED;
}

//-------------------------------------------------------------------------------------------------
/** WOL Quick Match Menu window system callback */
//-------------------------------------------------------------------------------------------------
WindowMsgHandledType GenOnlineQuickMatchMenuSystem( GameWindow *window, UnsignedInt msg,
														 WindowMsgData mData1, WindowMsgData mData2 )
{
	UnicodeString txtInput;

	switch( msg )
	{


		case GWM_CREATE:
			{

				break;
			}

		case GWM_DESTROY:
			{
				break;
			}

		case GWM_INPUT_FOCUS:
			{
				// if we're givin the opportunity to take the keyboard focus we must say we want it
				if( mData1 == TRUE )
					*(Bool *)mData2 = TRUE;

				return MSG_HANDLED;
			}

		case GCM_SELECTED:
			{
				if (buttonPushed)
					break;
				GameWindow *control = (GameWindow *)mData1;
				Int controlID = control->winGetWindowId();
				Int pos = -1;
				GadgetComboBoxGetSelectedPos(control, &pos);

				saveQuickMatchOptions();
				if (controlID == comboBoxLadderID && !isPopulatingLadderBox)
				{
					if (pos >= 0)
					{
						QuickMatchPreferences pref;
						Int ladderID = (Int)(intptr_t)GadgetComboBoxGetItemData(control, pos);
						if (ladderID == 0)
						{
							// no ladder selected - enable buttons
							GadgetComboBoxSetSelectedPos(comboBoxNumPlayers, std::max(0, pref.getNumPlayers()/2-1));
							comboBoxNumPlayers->winEnable( TRUE );
							populateQMSideComboBox(pref.getSide()); // this will set side to random and disable if necessary
						}
						else if (ladderID > 0)
						{
							// ladder selected - disable buttons
							const LadderInfo *li = quickMatchLadderByIndex(ladderID);
							if (li)
								GadgetComboBoxSetSelectedPos(comboBoxNumPlayers, li->playersPerTeam-1);
							else
								GadgetComboBoxSetSelectedPos(comboBoxNumPlayers, 0);
							comboBoxNumPlayers->winEnable( FALSE );

							populateQMSideComboBox(pref.getSide(), li); // this will set side to random and disable if necessary
						}
						else
						{
							// "Choose a ladder" selected - open overlay
							GenOnlinePopulateQMLadderComboBox(); // this restores the non-"Choose a ladder" selection
							GameSpyOpenOverlay( GSOVERLAY_LADDERSELECT );
						}
					}
				}
				if (!isInInit)
				{
					QuickMatchPreferences pref;
					if (controlID == comboBoxNumPlayersID)
						populateQMSideComboBox(pref.getSide(), getLadderInfo());
					populateQuickMatchMapSelectListbox(pref);
					GenOnlineUpdateQuickMatchStartButton();
				}
				break;
			}

		case GBM_SELECTED:
			{
				if (buttonPushed)
					break;
				GameWindow *control = (GameWindow *)mData1;
				Int controlID = control->winGetWindowId();
				static NameKeyType buttonOptionsID = NAMEKEY("WOLQuickMatchMenu.wnd:ButtonOptions");
				if (GenOnlineIsMenuFeedbackButton(control))
				{
					GenOnlineOpenFeedbackDialog();
					break;
				}

				if ( controlID == buttonStopID )
				{
					++s_queueRequest;
					s_pendingStart = {};
					matchFoundTimeoutStart = 0;
					buttonBack->winEnable(TRUE);
					buttonWiden->winEnable(FALSE);
					buttonStart->winEnable(TRUE);
					buttonStart->winHide(FALSE);
					buttonStop->winHide(TRUE);
					enableOptionsGadgets(TRUE);

					Int index = GadgetListBoxAddEntryText(GenOnlineQuickMatchTextWindow, TheGameText->fetch("GUI:QMAborted"), GameSpyColor[GSCOLOR_DEFAULT], -1, -1);
					GadgetListBoxSetItemData(GenOnlineQuickMatchTextWindow, (void*)-1, index);

					GenOnlineMatchmakingInterface* pMatchmakingInterface = GenOnlineServicesManager::GetInterface<GenOnlineMatchmakingInterface>();
					if (pMatchmakingInterface != nullptr)
					{
						pMatchmakingInterface->CancelMatchmaking();
					}
				}
				else if ( controlID == buttonOptionsID )
				{
					GameWindow *win =TheWindowManager->winGetWindowFromId(parentWOLQuickMatch,buttonOptionsID);
					if (isInfoShown())
					{
						hideInfoGadgets(TRUE);
						hideOptionsGadgets(FALSE);
						GadgetButtonSetText(win, TheGameText->fetch("GUI:PlayerInfo"));
					}
					else
					{
						hideInfoGadgets(FALSE);
						hideOptionsGadgets(TRUE);
						GadgetButtonSetText(win, TheGameText->fetch("GUI:Setup"));
					}
				}
				else if ( controlID == buttonWidenID )
				{
					GadgetListBoxAddEntryText(GenOnlineQuickMatchTextWindow, TheGameText->fetch("QM:WIDENINGSEARCH"), GameSpyColor[GSCOLOR_DEFAULT], -1, -1);

					GenOnlineMatchmakingInterface* pMatchmakingInterface = GenOnlineServicesManager::GetInterface<GenOnlineMatchmakingInterface>();
					if (pMatchmakingInterface != nullptr)
					{
						pMatchmakingInterface->WidenSearch();

						// disable widen button
						buttonWiden->winEnable(FALSE);
					}
				}
				else if ( controlID == buttonStartID )
				{

					std::vector<int> vecSelectedMapIndexes;
					uint16_t playlistID = 0;
					int minSelectedMaps = 0;

					// get maps and playlist ID
					std::list<AsciiString> maps;
					Int playlistIndex = -1;
					GadgetComboBoxGetSelectedPos(comboBoxNumPlayers, &playlistIndex);

					if (playlistIndex != -1)
					{
						GenOnlineMatchmakingInterface* pMatchmakingInterface = GenOnlineServicesManager::GetInterface<GenOnlineMatchmakingInterface>();
						if (pMatchmakingInterface != nullptr)
						{
							PlaylistEntry plEntry = pMatchmakingInterface->GetCachedPlaylistFromIndex(playlistIndex);
							if (plEntry.PlaylistID != -1)
							{
								playlistID = plEntry.PlaylistID;
								minSelectedMaps = plEntry.MinSelectedMaps;

								// maps
								Int numMaps = GadgetListBoxGetNumEntries(listboxMapSelect);
								for (Int i = 0; i < numMaps; ++i)
								{
									bool bMapSelected = GadgetListBoxGetItemData(listboxMapSelect, i, 0);
									if (bMapSelected && i < (Int)s_mapListPlaylistPositions.size() && s_mapListPlaylistPositions[i] >= 0)
									{
										vecSelectedMapIndexes.push_back(s_mapListPlaylistPositions[i]);
									}
								}
							}
							else
							{
								// TODO_QUICKMATCH: Error?
							}
						}
					}
					else
					{
						// TODO_QUICKMATCH: Error?
					}
					
					if (static_cast<int>(vecSelectedMapIndexes.size()) < minSelectedMaps)
					{
						UnicodeString msg = TheGameText->FETCH_OR_SUBSTITUTE_FORMAT("GO:QMTooFewMaps", L"Select at least %d maps.", minSelectedMaps);
						Int index = GadgetListBoxAddEntryText(GenOnlineQuickMatchTextWindow, msg, GameSpyColor[GSCOLOR_DEFAULT], -1, -1);
						GadgetListBoxSetItemData(GenOnlineQuickMatchTextWindow, (void*)-1, index);
						
						// buttons
						buttonWiden->winEnable(FALSE);
						buttonStart->winHide(FALSE);
						buttonStart->winEnable(TRUE);
						buttonStop->winHide(TRUE);
						
						break;
					}

					// buttons
					buttonWiden->winEnable(FALSE);
					buttonStart->winEnable(FALSE);
					buttonStop->winHide(TRUE);

					QuickMatchSearch search;
					search.playlistID = playlistID;
					search.maps = vecSelectedMapIndexes;
					search.valid = TRUE;
					s_searchedAgainAfterFailedStart = FALSE;
					startSearch(search);
				}
				else if ( controlID == buttonBuddiesID )
				{
					GameSpyToggleOverlay( GSOVERLAY_BUDDY );
				}
				else if ( controlID == buttonBackID )
				{
					buttonPushed = true;			
					nextScreen = "Menus/GenOnlineWelcomeMenu.wnd";
					TheShell->pop();
				}
				else if ( controlID == buttonSelectAllMapsID )
				{
					Int numMaps = GadgetListBoxGetNumEntries(listboxMapSelect);
					for ( Int i=0; i<numMaps; ++i )
					{
						GadgetListBoxAddEntryImage(listboxMapSelect, selectedImage, i, 0, mapCheckBoxSize(), mapCheckBoxSize());
						GadgetListBoxSetItemData(listboxMapSelect, (void *)1, i);
						GadgetListBoxAddEntryText(listboxMapSelect, GadgetListBoxGetText(listboxMapSelect, i, 1), GameSpyColor[GSCOLOR_MAP_SELECTED], i, 1);
					}
				}
				else if ( controlID == buttonSelectNoMapsID )
				{
					Int numMaps = GadgetListBoxGetNumEntries(listboxMapSelect);
					for ( Int i=0; i<numMaps; ++i )
					{
						GadgetListBoxAddEntryImage(listboxMapSelect, unselectedImage, i, 0, mapCheckBoxSize(), mapCheckBoxSize());
						GadgetListBoxSetItemData(listboxMapSelect, (void *)nullptr, i);
						GadgetListBoxAddEntryText(listboxMapSelect, GadgetListBoxGetText(listboxMapSelect, i, 1), GameSpyColor[GSCOLOR_MAP_UNSELECTED], i, 1);
					}
				}
				break;
			}

		case GLM_SELECTED:
			{
				GameWindow *control = (GameWindow *)mData1;
				Int controlID = control->winGetWindowId();
				Int selected = (Int)mData2;

				if ( controlID == listboxMapSelectID )
				{
					const LadderInfo *li = getLadderInfo();
					if (selected >= 0 && (!li || !li->randomMaps))
					{
						Bool wasSelected = (Bool)GadgetListBoxGetItemData(control, selected, 0);
						GadgetListBoxSetItemData(control, (void *)(!wasSelected), selected, 0);
						Int width = 10;
						Int height = 10;
						const Image *img = (!wasSelected)?selectedImage:unselectedImage;
						width = mapCheckBoxSize();
						height = width;
						GadgetListBoxAddEntryImage(control, img, selected, 0, height, width);
						GadgetListBoxAddEntryText(control, GadgetListBoxGetText(control, selected, 1), GameSpyColor[(wasSelected)?GSCOLOR_MAP_UNSELECTED:GSCOLOR_MAP_SELECTED], selected, 1);
					}
					if (selected >= 0)
						GadgetListBoxSetSelected(control, -1);
				}
				GenOnlineUpdateQuickMatchStartButton();
				break;
			}

		case GEM_EDIT_DONE:
			{
				break;
			}
		default:
			return MSG_IGNORED;

	}

	return MSG_HANDLED;
}


