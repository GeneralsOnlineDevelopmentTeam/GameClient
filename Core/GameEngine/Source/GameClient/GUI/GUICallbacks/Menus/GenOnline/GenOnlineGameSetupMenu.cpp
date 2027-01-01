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
// Author: Matt Campbell, December 2001
// Description: WOL Game Options Menu
///////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameClient/GenOnlineChatWrap.h"
#include "GameClient/GenOnlineFeedbackDialog.h"
#include "GameClient/GenOnlineMenus.h"
#include "GameClient/GenOnlineMiniProfile.h"
#include "GameClient/GenOnlineUserSection.h"
#include "GameNetwork/GenOnline/GenOnlineRealtimeBridge.h"
#include "GameNetwork/GenOnline/Realtime/RealtimeBadges.h"

#include "Common/GameEngine.h"
#include "Common/GOUIColors.h"
#include "Common/GameState.h"
#include "Common/MultiplayerSettings.h"
#include "GameClient/GenOnlineTextEntryEdit.h"
#include "Common/OptionPreferences.h"
#include "GameClient/Display.h"
#include "GameClient/GameText.h"
#include "Common/PlayerTemplate.h"
#include "Common/CustomMatchPreferences.h"
#include "GameClient/AnimateWindowManager.h"
#include "GameClient/InGameUI.h"
#include "GameClient/WindowLayout.h"
#include "GameClient/Mouse.h"
#include "GameClient/Gadget.h"
#include "GameClient/Shell.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GadgetComboBox.h"
#include "GameClient/GenOnlineStartingCash.h"
#include "GameClient/GadgetListBox.h"
#include "GameClient/GadgetTextEntry.h"
#include "GameClient/GUI/ChatCompletionSets.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GadgetStaticText.h"
#include "GameClient/GadgetCheckBox.h"
#include "GameClient/MapUtil.h"
#include "GameClient/MessageBox.h"
#include "GameClient/GenOnlineContextMenu.h"
#include "GameClient/GenOnlineUIKit.h"
#include "GameClient/EstablishConnectionsMenu.h"
#include "GameClient/GameWindowTransitions.h"
#include "GameNetwork/GameSpy/LobbyUtils.h"

#include "GameNetwork/GameSpy/BuddyDefs.h"
#include "GameNetwork/GameSpy/PeerDefs.h"
#include "GameNetwork/GameSpy/PeerThread.h"
#include "GameNetwork/GameSpy/PersistentStorageDefs.h"
#include "GameNetwork/GameSpy/PersistentStorageThread.h"
#include "GameNetwork/GameSpyOverlay.h"
#include "GameNetwork/NAT.h"
#include "GameNetwork/GUIUtil.h"
#include "Common/LocalApiLobby.h"
#include "GameNetwork/GameSpy/GSConfig.h"

#include "GameNetwork/GenOnline/GenOnlineInterfaces.h"
#if defined(_WIN32)
#include <ws2ipdef.h>
#endif
#include <format>
#include <cmath>
#include <algorithm>
#include "GameNetwork/GenOnline/GenOnlineInit.h"
#include "GameNetwork/GenOnline/GenOnlineOpenWindows.h"
#include "GameNetwork/GenOnline/GenOnlineAnticheatKind.h"
#include "GameNetwork/GenOnline/GenOnlineSlotValidation.h"
#include "GameNetwork/GenOnline/GenOnlineReadyLock.h"
#include "GameNetwork/GenOnline/LinkHealth.h"
#include "GameNetwork/GenOnline/GenOnlineModeration.h"
#include "GameClient/Image.h"
#include "GameLogic/GameLogic.h"
GenOnlineGame* TheGenOnlineGame = NULL;

void GenOnlineDisplaySlotList( void );
static void WOLRefreshConnectionIndicators( void );


extern std::list<PeerResponse> TheGenOnlineLobbyQueuedUTMs;
extern void MapSelectorTooltip(GameWindow *window, WinInstanceData *instData,	UnsignedInt mouse);


#if defined(RTS_DEBUG)
extern Bool g_genOnlineDebugSlots;
void GenOnlineSlotListDebugLog(const char *fmt, ...)
{
	static char buf[1024];
	va_list va;
	va_start( va, fmt );
	vsnprintf(buf, 1024, fmt, va );
	va_end( va );

	DEBUG_LOG(("%s", buf));
}
#define SLOTLIST_DEBUG_LOG(x) GenOnlineSlotListDebugLog x
#else
#define SLOTLIST_DEBUG_LOG(x) DEBUG_LOG(x)
#endif

// PRIVATE DATA ///////////////////////////////////////////////////////////////////////////////////
static Bool isShuttingDown = false;
static Bool buttonPushed = false;
static const char *nextScreen = NULL;
static Bool raiseMessageBoxes = false;
static Bool launchGameNext = FALSE;

// window ids ------------------------------------------------------------------------------
static NameKeyType parentWOLGameSetupID = NAMEKEY_INVALID;

// The rows of the setup screen are the slots of the lobby, 8 or 12.
static Int GenOnlineSetupSlots()
{
	return TheGenOnlineGame ? TheGenOnlineGame->getSlotCount() : GENONLINE_RETAIL_SLOTS;
}

static NameKeyType comboBoxPlayerID[MAX_SLOTS] = { NAMEKEY_INVALID,NAMEKEY_INVALID,
																											NAMEKEY_INVALID,NAMEKEY_INVALID,
																											NAMEKEY_INVALID,NAMEKEY_INVALID,
																											NAMEKEY_INVALID,NAMEKEY_INVALID };

static NameKeyType staticTextPlayerID[MAX_SLOTS] = { NAMEKEY_INVALID,NAMEKEY_INVALID,
																											NAMEKEY_INVALID,NAMEKEY_INVALID,
																											NAMEKEY_INVALID,NAMEKEY_INVALID,
																											NAMEKEY_INVALID,NAMEKEY_INVALID };

static NameKeyType buttonAcceptID[MAX_SLOTS] = { NAMEKEY_INVALID,NAMEKEY_INVALID,
																									NAMEKEY_INVALID,NAMEKEY_INVALID,
																									NAMEKEY_INVALID,NAMEKEY_INVALID,
																									NAMEKEY_INVALID,NAMEKEY_INVALID };

static NameKeyType comboBoxColorID[MAX_SLOTS] = { NAMEKEY_INVALID,NAMEKEY_INVALID,
																										NAMEKEY_INVALID,NAMEKEY_INVALID,
																										NAMEKEY_INVALID,NAMEKEY_INVALID,
																										NAMEKEY_INVALID,NAMEKEY_INVALID };

static NameKeyType comboBoxPlayerTemplateID[MAX_SLOTS] = { NAMEKEY_INVALID,NAMEKEY_INVALID,
																										NAMEKEY_INVALID,NAMEKEY_INVALID,
																										NAMEKEY_INVALID,NAMEKEY_INVALID,
																										NAMEKEY_INVALID,NAMEKEY_INVALID };

static NameKeyType comboBoxTeamID[MAX_SLOTS] = { NAMEKEY_INVALID,NAMEKEY_INVALID,
																										NAMEKEY_INVALID,NAMEKEY_INVALID,
																										NAMEKEY_INVALID,NAMEKEY_INVALID,
																										NAMEKEY_INVALID,NAMEKEY_INVALID };
//static NameKeyType buttonStartPositionID[MAX_SLOTS] = { NAMEKEY_INVALID,NAMEKEY_INVALID,
//																										NAMEKEY_INVALID,NAMEKEY_INVALID,
//																										NAMEKEY_INVALID,NAMEKEY_INVALID,
//																										NAMEKEY_INVALID,NAMEKEY_INVALID };

static NameKeyType buttonMapStartPositionID[MAX_SLOTS] = { NAMEKEY_INVALID,NAMEKEY_INVALID,
																										NAMEKEY_INVALID,NAMEKEY_INVALID,
																										NAMEKEY_INVALID,NAMEKEY_INVALID,
																										NAMEKEY_INVALID,NAMEKEY_INVALID };
static NameKeyType genericPingWindowID[MAX_SLOTS] = { NAMEKEY_INVALID,NAMEKEY_INVALID,
																										NAMEKEY_INVALID,NAMEKEY_INVALID,
																										NAMEKEY_INVALID,NAMEKEY_INVALID,
																										NAMEKEY_INVALID,NAMEKEY_INVALID };

static NameKeyType textEntryChatID = NAMEKEY_INVALID;
static NameKeyType textEntryMapDisplayID = NAMEKEY_INVALID;
static NameKeyType buttonBackID = NAMEKEY_INVALID;
static NameKeyType buttonStartID = NAMEKEY_INVALID;
static NameKeyType buttonChatID = NAMEKEY_INVALID;
static NameKeyType buttonSelectMapID = NAMEKEY_INVALID;
static NameKeyType windowMapID = NAMEKEY_INVALID;

static NameKeyType windowMapSelectMapID = NAMEKEY_INVALID;
static NameKeyType checkBoxUseStatsID = NAMEKEY_INVALID;
static NameKeyType checkBoxLimitSuperweaponsID = NAMEKEY_INVALID;
static NameKeyType comboBoxStartingCashID = NAMEKEY_INVALID;
static NameKeyType checkBoxLimitArmiesID = NAMEKEY_INVALID;

// Window Pointers ------------------------------------------------------------------------
static GameWindow *parentWOLGameSetup = nullptr;
static GameWindow *buttonBack = nullptr;
static GameWindow *buttonStart = nullptr;
static GameWindow *buttonSelectMap = nullptr;
// Whether the maker of the current lobby held the twelve slot permission, empty when the service does not say.
static std::optional<bool> lobbyTwelveSlots()
{
	GenOnlineLobbyInterface *lobby = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
	return lobby != nullptr ? lobby->GetCurrentLobby().twelve_slots : std::optional<bool>();
}

// The host's label of the map button, which the suggestion label replaces for the other players.
static UnicodeString s_selectMapLabel;
static int64_t s_shownSuggestSeconds = -1;
static GameWindow *buttonChat = nullptr;
static GameWindow *textEntryChat = nullptr;
static GameWindow *textEntryMapDisplay = nullptr;
static GameWindow *windowMap = nullptr;

static ChatTabCycler s_gameSetupChatCycler;
static GameWindow *checkBoxUseStats = nullptr;
static GameWindow *checkBoxLimitSuperweapons = nullptr;
static GameWindow *comboBoxStartingCash = nullptr;
static GameWindow *checkBoxLimitArmies = nullptr;
static GameWindow *checkBoxAllowObservers = nullptr;

// The Zero Hour string file has the use stats texts, the Generals one does not, so they fall back to English.
static UnicodeString GenOnlineUseStatsTooltip(Bool on)
{
	return on ? TheGameText->FETCH_OR_SUBSTITUTE("TOOLTIP:UseStatsOn", L"Statistics from this game will be recorded")
		: TheGameText->FETCH_OR_SUBSTITUTE("TOOLTIP:UseStatsOff", L"Statistics from this game will not be recorded");
}

static GameWindow *comboBoxPlayer[MAX_SLOTS] = {NULL,NULL,NULL,NULL,
																									 NULL,NULL,NULL,NULL };
static GameWindow *staticTextPlayer[MAX_SLOTS] = {NULL,NULL,NULL,NULL,
																									 NULL,NULL,NULL,NULL };
static GameWindow *buttonAccept[MAX_SLOTS] = {NULL,NULL,NULL,NULL,
																								NULL,NULL,NULL,NULL };

static GameWindow *comboBoxColor[MAX_SLOTS] = {NULL,NULL,NULL,NULL,
																								NULL,NULL,NULL,NULL };

static GameWindow *comboBoxPlayerTemplate[MAX_SLOTS] = {NULL,NULL,NULL,NULL,
																								NULL,NULL,NULL,NULL };

static GameWindow *comboBoxTeam[MAX_SLOTS] = {NULL,NULL,NULL,NULL,
																								NULL,NULL,NULL,NULL };

//static GameWindow *buttonStartPosition[MAX_SLOTS] = {NULL,NULL,NULL,NULL,
//																								NULL,NULL,NULL,NULL };
//
static GameWindow *buttonMapStartPosition[MAX_SLOTS] = {NULL,NULL,NULL,NULL,
																								NULL,NULL,NULL,NULL };

static GameWindow *genericPingWindow[MAX_SLOTS] = {NULL,NULL,NULL,NULL,
																								NULL,NULL,NULL,NULL };

static NameKeyType kickButtonID[MAX_SLOTS];
static NameKeyType banButtonID[MAX_SLOTS];
static GameWindow *kickButton[MAX_SLOTS] = {NULL,NULL,NULL,NULL,
																								NULL,NULL,NULL,NULL };
static GameWindow *banButton[MAX_SLOTS] = {NULL,NULL,NULL,NULL,
																								NULL,NULL,NULL,NULL };
static int64_t pendingBanUserID = 0;

// Connection indicator per slot: 0..4 is the signal level (1..5 bars), negative values are special states.
enum
{
	CONNECTION_INDICATOR_CONNECTING = -1,
	CONNECTION_INDICATOR_WARNING = -2,
	CONNECTION_INDICATOR_NONE = -3,
};
static Int connectionIndicatorState[MAX_SLOTS];

// GenOnline @feature arcticdolphin 22/11/2026 The ping window of a row is its status cell: the accept box, the anti-cheat shield and the connection bars.
struct IconCellState
{
	Bool human;
	Bool host;
	Bool ready;
	Bool shield;
};
static IconCellState iconCellState[MAX_SLOTS];
static const Image *iconCellShield = nullptr;

// The draw and the hover test share this layout, so the hover lands on the drawn bars.
struct IconCellLayout
{
	Int box;
	Int boxTop;
	Int shieldLeft;
	Int shieldSize;
	Int barsLeft;
	Int barsTop;
	Int barsSize;
};

static IconCellLayout iconCellLayout(const IconCellState &cell, Int x, Int y, Int height)
{
	IconCellLayout layout;
	const Int pad = (std::max)(1, GameWindowManager::winScaleLayoutSize(1));
	const Int gap = (std::max)(1, GameWindowManager::winScaleLayoutSize(3));
	// The layout scale makes some rows a unit taller, so the icons size from the 20 unit row and every row packs alike.
	const Int size = (std::min)(height, GameWindowManager::winScaleLayoutSize(20));
	const Int top = y + (height - size) / 2;
	layout.box = size - 2 * pad;
	layout.boxTop = top + pad;
	// The shield is lobby wide, so a lobby without one packs the bars against the box on every row.
	layout.shieldSize = cell.shield ? (Int)(size * 0.7f) : 0;
	layout.barsSize = (Int)(size * 0.6f);
	layout.shieldLeft = x + layout.box + gap;
	layout.barsLeft = cell.shield ? layout.shieldLeft + layout.shieldSize + gap : layout.shieldLeft;
	layout.barsTop = top + (size - layout.barsSize) / 2;
	return layout;
}

// The icons are square and the cell stretches with the screen width, so the cell shrinks to its icons and the player column takes the rest.
static void packIconCell(GameWindow *cell, GameWindow *playerCombo, GameWindow *playerText, GameWindow *heading)
{
	Int width, height;
	cell->winGetSize(&width, &height);
	IconCellState withShield = {};
	withShield.shield = TRUE;
	const IconCellLayout layout = iconCellLayout(withShield, 0, 0, height);
	const Int freed = width - (layout.barsLeft + layout.barsSize);
	if (freed <= 0)
		return;
	cell->winSetSize(width - freed, height);
	GameWindow *players[] = { playerCombo, playerText, heading };
	for (GameWindow *player : players)
	{
		if (player == nullptr)
			continue;
		Int x, y, playerWidth, playerHeight;
		player->winGetPosition(&x, &y);
		player->winGetSize(&playerWidth, &playerHeight);
		player->winSetPosition(x - freed, y);
		player->winSetSize(playerWidth + freed, playerHeight);
	}
}
static GameWindow *listboxInfo = nullptr;
static const Int INFO_ROW_STATS = 0;
// GenOnline @feature arcticdolphin 02/12/2026 The names the host waits for, shown as the tooltip of the disabled Play Game button.
static UnicodeString s_startWaitingText;
static void StartButtonTooltip(GameWindow *window, WinInstanceData *instData, UnsignedInt mouse)
{
	if (!s_startWaitingText.isEmpty())
		TheMouse->setCursorTooltip(s_startWaitingText, -1, NULL);
}
static const Int INFO_COLUMN_LABEL = 0;
static const Int INFO_COLUMN_ICON = 1;
static const Int INFO_COLUMN_VALUE = 2;
static const Int INFO_ICON_EXTENT = 16;

// GenOnline @feature arcticdolphin 22/11/2026 The Game panel info rows are a scrollable list that is rewritten in place.
static void setInfoCell(Int row, Int column, const UnicodeString &text, Color color)
{
	GadgetListBoxAddEntryText(listboxInfo, text, color, row, column);
}

static void setStatsInfo(Bool recorded)
{
	if (listboxInfo != nullptr && GadgetListBoxGetNumEntries(listboxInfo) > INFO_ROW_STATS)
	{
		setInfoCell(INFO_ROW_STATS, INFO_COLUMN_VALUE, recorded ? TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlineSetupStatsRecorded", L"Recorded") : TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlineSetupStatsNotRecorded", L"Not recorded"), GameMakeColor(254, 254, 254, 255));
		// A recorded game shows the stats icon of the lobby list in the icon column, like the shield of an Easy Anti-Cheat game.
		const Image *statsImage = recorded ? TheMappedImageCollection->findImageByName("GOLobbyIconStats") : nullptr;
		const Int extent = GameWindowManager::winScaleLayoutSize(INFO_ICON_EXTENT);
		GadgetListBoxAddEntryImage(listboxInfo, statsImage, INFO_ROW_STATS, INFO_COLUMN_ICON, extent, extent, TRUE);
	}
}

WindowLayout *GenOnlineMapSelectLayout = NULL;

void GenOnlinePopBackToLobby()
{
	// delete TheNAT, its no good for us anymore.
	if (TheNAT != nullptr)
	{
		delete TheNAT;
		TheNAT = NULL;
	}

	if (TheGenOnlineGame) // this can be blown away by a disconnect on the map transfer screen
	{
		TheGenOnlineGame->reset();


	}

	DEBUG_LOG(("PopBackToLobby() - parentWOLGameSetup is %X", parentWOLGameSetup));
	GenOnlineLobbyInterface* pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
	if (pLobbyInterface != nullptr)
	{
		pLobbyInterface->LeaveCurrentLobby();
	}

	if (parentWOLGameSetup)
	{
		nextScreen = "Menus/GenOnlineCustomLobby.wnd";
		TheShell->pop();


	}
}

void updateMapStartSpots( GameInfo *myGame, GameWindow *buttonMapStartPositions[], Bool onLoadScreen = FALSE );
void positionStartSpots( GameInfo *myGame, GameWindow *buttonMapStartPositions[], GameWindow *mapWindow);
void positionStartSpots(AsciiString mapName, GameWindow *buttonMapStartPositions[], GameWindow *mapWindow);
// The map select dialog fills the shared marker lists for its own preview, so the setup preview behind it draws only the map image.
static GameWinDrawFunc s_setupMapWindowDraw = nullptr;

// A chat line that shows its English translation has the translated icon drawn in its indent.
static GameWinDrawFunc s_setupChatDraw = nullptr;

static void drawSetupChat(GameWindow *window, WinInstanceData *instData)
{
	if (s_setupChatDraw != nullptr)
		s_setupChatDraw(window, instData);
	GenOnlineDrawChatListTranslatedIcons(window);
}
static void drawSetupMapWindow(GameWindow *window, WinInstanceData *instData)
{
	if (s_setupMapWindowDraw == nullptr)
	{
		return;
	}
	if (GenOnlineMapSelectLayout == nullptr)
	{
		s_setupMapWindowDraw(window, instData);
		return;
	}
	TechAndSupplyImages markers;
	std::swap(markers, TheSupplyAndTechImageLocations);
	s_setupMapWindowDraw(window, instData);
	std::swap(markers, TheSupplyAndTechImageLocations);
}

static Int s_startSpotLimit = GENONLINE_MAX_SLOTS;

int GenOnlineStartSpotLimit()
{
	return s_startSpotLimit;
}

// The markers of a map preview follow the slots the lobby offers, so a lobby made without the 12 slot permission shows 8.
void GenOnlineShowMapStartSpots(AsciiString map, GameWindow *buttonMapStartPositions[], GameWindow *mapWindow)
{
	s_startSpotLimit = TheGenOnlineGame ? GenOnlineOfferedSlotCount(TheGenOnlineGame) : GENONLINE_MAX_SLOTS;
	positionStartSpots(map, buttonMapStartPositions, mapWindow);
	s_startSpotLimit = GENONLINE_MAX_SLOTS;
}

void GenOnlinePositionStartSpots()
{
	GameWindow *win = windowMap;
	if (GenOnlineMapSelectLayout != NULL) {
		win = TheWindowManager->winGetWindowFromId(NULL, windowMapSelectMapID);

		// get the controls.
		NameKeyType listboxMapID = TheNameKeyGenerator->nameToKey( "WOLMapSelectMenu.wnd:ListboxMap" );
		GameWindow *listboxMap = TheWindowManager->winGetWindowFromId( NULL, listboxMapID );

		if (listboxMap != NULL) {
			Int selected;
			UnicodeString map;

			// get the selected index
			GadgetListBoxGetSelected( listboxMap, &selected );

			if( selected != -1 )
			{

				// get text of the map to load
				map = GadgetListBoxGetText( listboxMap, selected, 0 );


				// set the map name in the global data map name
				AsciiString asciiMap;
				const char *mapFname = (const char *)GadgetListBoxGetItemData( listboxMap, selected );
				DEBUG_ASSERTCRASH(mapFname, ("No map item data"));
				if (mapFname) {
					asciiMap = mapFname;
				} else {
					asciiMap.translate( map );
				}

				GenOnlineShowMapStartSpots(asciiMap, buttonMapStartPosition, win);
			}
		}

	} else {
		DEBUG_ASSERTCRASH(win != NULL, ("no map preview window"));

		AsciiString map = TheGenOnlineGame->getMap();
		GenOnlineShowMapStartSpots( map, buttonMapStartPosition, win);
	}
}
// A pick becomes the preferred choice once the service shows it, so a refused pick is never saved.
struct PendingChoice
{
	Bool pending;
	Int value;
};
static PendingChoice s_pendingColor = {};
static PendingChoice s_pendingFaction = {};
// Whether the lobby already got the observer seat the player saved.
static Bool s_observerRestoreDone = FALSE;
static AsciiString s_pendingMap;

void GenOnlineRememberMapOnConfirm(const AsciiString &map)
{
	s_pendingMap = map;
}

static void savePendingChoices(GenOnlineGame *game, GenOnlineLobbyInterface *lobby)
{
	const Int slotNum = game->getLocalSlotNum();
	const GameSlot *slot = slotNum >= 0 ? game->getConstSlot(slotNum) : nullptr;
	const Bool colorConfirmed = slot != nullptr && s_pendingColor.pending && slot->getColor() == s_pendingColor.value;
	const Bool factionConfirmed = slot != nullptr && s_pendingFaction.pending && slot->getPlayerTemplate() == s_pendingFaction.value;
	const Bool mapConfirmed = !s_pendingMap.isEmpty() && s_pendingMap.compareNoCase(lobby->GetCurrentLobby().map_path.c_str()) == 0;
	if (!colorConfirmed && !factionConfirmed && !mapConfirmed)
		return;
	CustomMatchPreferences pref;
	if (colorConfirmed)
	{
		pref.setPreferredColor(s_pendingColor.value);
		s_pendingColor.pending = FALSE;
	}
	if (factionConfirmed)
	{
		pref.setPreferredFaction(s_pendingFaction.value);
		s_pendingFaction.pending = FALSE;
	}
	if (mapConfirmed)
	{
		pref.setPreferredMap(s_pendingMap);
		s_pendingMap.clear();
	}
	pref.write();
}

static void savePlayerInfo()
{
	if (TheGenOnlineGame)
	{
		Int slotNum = TheGenOnlineGame->getLocalSlotNum();
		if (slotNum >= 0)
		{
			GenOnlineGameSlot *slot = TheGenOnlineGame->getGameSpySlot(slotNum);
			if (slot)
			{
				// save off some prefs
				CustomMatchPreferences pref;
				pref.setPreferredColor(slot->getColor());
				pref.setPreferredFaction(slot->getPlayerTemplate());
				if (TheGenOnlineGame->amIHost())
				{
					pref.setPreferredMap(TheGenOnlineGame->getMap());
				}
				pref.write();
			}
		}
	}
}

// Tooltips -------------------------------------------------------------------------------

static Bool appendConnectionHealth(GenOnlinePlayerCardInfo& info, GenOnlineGame* game, Int slotIdx);
static void showSlotCard(GameWindow *window, Int slotIdx);

static void playerTooltip(GameWindow *window,
													WinInstanceData *instData,
													UnsignedInt mouse)
{
	// A combo box hands its tooltip to its edit box and drop-down button, so a child window stands for its combo box.
	if (window != nullptr && window->winGetParent() != nullptr && BitIsSet(window->winGetParent()->winGetStyle(), GWS_COMBO_BOX))
	{
		window = window->winGetParent();
	}
	Int slotIdx = -1;
	for (Int i=0; i<GenOnlineSetupSlots(); ++i)
	{
		if (window == comboBoxPlayer[i] || window == staticTextPlayer[i])
		{
			slotIdx = i;
			break;
		}
	}
	showSlotCard(window, slotIdx);
}

// The name of a slot and its connection bars show the same card, with the connection lines of the lobby health once it arrived.
static void showSlotCard(GameWindow *window, Int slotIdx)
{
	GenOnlineLobbyInterface* pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
	GenOnlineGame* game = (slotIdx >= 0 && pLobbyInterface != nullptr) ? pLobbyInterface->GetCurrentGame() : nullptr;
	GenOnlineGameSlot *slot = game != nullptr ? game->getGameSpySlot(slotIdx) : nullptr;
	if (slot == nullptr || !slot->isHuman())
	{
		GenOnlineHidePlayerCard();
		return;
	}

	GenOnlinePlayerCardInfo info;
	info.user = slot->m_userID;
	info.name = slot->getName();

	int64_t localPlayerID = -1;
	GenOnlineAuthInterface* pAuthInterface = GenOnlineServicesManager::GetInterface<GenOnlineAuthInterface>();
	if (pAuthInterface != nullptr)
	{
		localPlayerID = pAuthInterface->GetUserID();
	}

	// The local player has no connection to itself, every other player shows how the mesh reaches it.
	LobbyMemberEntry member = pLobbyInterface->GetRoomMemberFromID(slot->m_userID);
	const Bool hasHealth = appendConnectionHealth(info, game, slotIdx);
	if (!hasHealth && localPlayerID != slot->m_userID)
	{
		PlayerConnection* pConnection = GenOnlineServicesManager::GetNetworkMesh() != nullptr ? GenOnlineServicesManager::GetNetworkMesh()->GetConnectionForUser(slot->m_userID) : nullptr;
		if (pConnection != nullptr && pConnection->GetState() == EConnectionState::CONNECTED_DIRECT && pConnection->ComputeConnectionRating() >= 0)
		{
			const int connectionBars = pConnection->ComputeConnectionRating();
			int connectionLatency = pConnection->GetSeedLatency();
			if (connectionLatency < 0)
			{
				connectionLatency = pConnection->GetLatency();
			}
			const int connectionJitter = pConnection->GetJitter();
			const float sustainedLoss = pConnection->GetSustainedLossPercent(60000);
			const int connectionLossPct = (sustainedLoss >= 0.0f) ? static_cast<int>(sustainedLoss + 0.5f) : -1;
			const int connectionDelayMs = (connectionBars > 0) ? pConnection->m_rating.delayMs : -1;
			auto milliseconds = [](int value)
			{
				UnicodeString text;
				if (value >= 0)
					text.format(L"%d ms", value);
				else
					text = TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOUnknown", L"Unknown");
				return text;
			};
			UnicodeString connected;
			connected = TheGameText->FETCH_OR_SUBSTITUTE_FORMAT("GUI:GOConnectedRoute", L"Connected (%hs)", pConnection->GetRouteLabel().c_str());
			UnicodeString loss;
			if (connectionLossPct >= 0)
				loss.format(L"%d%%", connectionLossPct);
			else
				loss = TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOUnknown", L"Unknown");
			info.lines.push_back({ TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOConnection", L"Connection"), connected });
			info.lines.push_back({ TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOPingRoundTrip", L"Ping (round trip)"), milliseconds(connectionLatency) });
			info.lines.push_back({ TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOPacketLoss", L"Packet loss"), loss });
			info.lines.push_back({ TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOJitter", L"Jitter"), milliseconds(connectionJitter) });
			info.lines.push_back({ TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOExpectedInputDelay", L"Expected input delay"), milliseconds(connectionDelayMs) });
		}
		else
		{
			info.lines.push_back({ TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOConnection", L"Connection"), TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOConnecting", L"Connecting...") });
		}
	}

	Int left, top, width, height;
	window->winGetScreenPosition(&left, &top);
	window->winGetSize(&width, &height);
	GenOnlineShowPlayerCard(info, left, top, left + width, top + height);
}

void GenOnlineGameAcceptTooltip(GameWindow *window, WinInstanceData *instData, UnsignedInt mouse)
{
	Int x, y;
	x = LOLONGTOSHORT(mouse);
	y = HILONGTOSHORT(mouse);

	Int winPosX, winPosY, winWidth, winHeight;

	window->winGetScreenPosition(&winPosX, &winPosY);

	window->winGetSize(&winWidth, &winHeight);

	if ((x > winPosX && x < (winPosX + winWidth)) && (y > winPosY && y < (winPosY + winHeight)))
	{
		TheMouse->setCursorTooltip(TheGameText->fetch("TOOLTIP:GameAcceptance"), -1, NULL);
	}
}

// GenOnline @feature arcticdolphin 02/12/2026 The health of a slot is the worst link of its player to anyone in the lobby.
static const GenOnlineRealtime::PlayerHealth* connectionHealthOfSlot(GenOnlineGame* game, Int slotIdx)
{
	GenOnlineLobbyInterface* pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
	GenOnlineGameSlot* slot = game == nullptr ? nullptr : game->getGameSpySlot(slotIdx);
	if (pLobbyInterface == nullptr || slot == nullptr || !slot->isHuman())
		return nullptr;
	return GenOnlineLinkHealth::TheBoard().Find(pLobbyInterface->GetCurrentLobby().lobbyID, slot->m_userID);
}

// The service rates a link that is not reported yet as down, so a missing health stays connecting while the own mesh still settles.
static Bool localMeshSettling(GenOnlineGame* game)
{
	NetworkMesh* pMesh = GenOnlineServicesManager::GetNetworkMesh();
	if (game == nullptr || pMesh == nullptr)
		return FALSE;
	for (Int i = 0; i < GenOnlineSetupSlots(); ++i)
	{
		GenOnlineGameSlot* slot = game->getGameSpySlot(i);
		if (slot == nullptr || !slot->isHuman() || i == game->getLocalSlotNum())
			continue;
		PlayerConnection* pConnection = pMesh->GetConnectionForUser(slot->m_userID);
		if (pConnection == nullptr)
			return TRUE;
		const EConnectionState state = pConnection->GetState();
		if (state == EConnectionState::CONNECTION_FAILED || state == EConnectionState::CONNECTION_DISCONNECTED)
			continue;
		if (state != EConnectionState::CONNECTED_DIRECT || pConnection->ComputeConnectionRating() < 0)
			return TRUE;
	}
	return FALSE;
}

// The service rates a player as down while any link of the player is not up, which includes the links other players still form to a newcomer.
static const UnsignedInt LINK_SETTLE_MS = 20000;
struct LinkDown
{
	int64_t userID;
	UnsignedInt since;
};
static LinkDown s_linkDown[MAX_SLOTS];

// A player rated down stays connecting for LINK_SETTLE_MS, or while the own mesh still settles.
static Bool linkSettling(GenOnlineGame* game, Int slotIdx, const GenOnlineRealtime::PlayerHealth& health)
{
	LinkDown& down = s_linkDown[slotIdx];
	if (health.bars > 0)
	{
		down.since = 0;
		return FALSE;
	}
	const UnsignedInt now = timeGetTime();
	if (down.since == 0 || down.userID != health.user_id)
	{
		down.userID = health.user_id;
		down.since = now | 1;
	}
	return now - down.since < LINK_SETTLE_MS || localMeshSettling(game);
}

static const GenOnlineRealtime::PlayerHealth* settledHealthOfSlot(GenOnlineGame* game, Int slotIdx)
{
	const GenOnlineRealtime::PlayerHealth* health = connectionHealthOfSlot(game, slotIdx);
	if (health != nullptr && linkSettling(game, slotIdx, *health))
		return nullptr;
	return health;
}

static Bool appendConnectionHealth(GenOnlinePlayerCardInfo& info, GenOnlineGame* game, Int slotIdx)
{
	const GenOnlineRealtime::PlayerHealth* health = settledHealthOfSlot(game, slotIdx);
	if (health == nullptr)
		return FALSE;

	GenOnlineAuthInterface* pAuthInterface = GenOnlineServicesManager::GetInterface<GenOnlineAuthInterface>();
	const int64_t viewerID = pAuthInterface != nullptr ? pAuthInterface->GetUserID() : -1;

	GenOnlineLinkHealth::OwnLink own;
	NetworkMesh* pMesh = GenOnlineServicesManager::GetNetworkMesh();
	PlayerConnection* pConnection = pMesh != nullptr ? pMesh->GetConnectionForUser(health->user_id) : nullptr;
	GenOnlineRealtime::LinkReport report;
	if (pConnection != nullptr && !pMesh->IsRacing(health->user_id) && pConnection->ComputeConnectionRating() >= 0 && pConnection->MakeLinkReport(report))
	{
		own.known = true;
		own.connected = report.connected;
		own.rttMs = report.rtt_ms;
		own.lossPercent = report.loss_percent.has_value() ? static_cast<int>(*report.loss_percent + 0.5) : -1;
		own.transport = report.transport;
		own.bars = GenOnlineLinkHealth::Bars(report);
	}

	auto nameOf = [game](int64_t userID)
	{
		GenOnlineGameSlot* other = game->getGameSpySlot(game->getSlotOfUser(userID));
		return other != nullptr ? std::wstring(other->getName().str()) : std::wstring(L"?");
	};
	const std::vector<GenOnlineLinkHealth::CardLine> lines = GenOnlineLinkHealth::CardLines(*health, viewerID, std::wstring(game->getGameSpySlot(slotIdx)->getName().str()), own, nameOf);
	for (const GenOnlineLinkHealth::CardLine& line : lines)
	{
		GenOnlineProfileLine entry;
		entry.label.set(line.label.c_str());
		entry.value.set(line.value.c_str());
		entry.bars = line.bars;
		info.lines.push_back(entry);
	}
	return TRUE;
}

// Staff see the English text of a chat line in another language, and a line without one keeps the list tooltip empty.
static void chatTranslationTooltip(GameWindow *window, WinInstanceData *, UnsignedInt mouse)
{
	Int row = -1;
	Int column = -1;
	GadgetListBoxGetEntryBasedOnXY(window, LOLONGTOSHORT(mouse), HILONGTOSHORT(mouse), row, column);
	const uint32_t key = row >= 0 ? static_cast<uint32_t>(reinterpret_cast<uintptr_t>(GadgetListBoxGetItemData(window, row, 0))) : 0;
	GenOnlineLobbyInterface* pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
	std::string messageID;
	int64_t authorID = 0;
	if (key == 0 || pLobbyInterface == nullptr || !pLobbyInterface->FindChatMessage(key, messageID, authorID))
		return;
	const UnicodeString translation = ChatTranslationTooltipOfMessage(messageID);
	if (!translation.isEmpty())
		TheMouse->setCursorTooltip(translation, -1, nullptr);
}

void GenOnlinePingTooltip(GameWindow *window, WinInstanceData *instData, UnsignedInt mouse)
{
	Int x, y;
	x = LOLONGTOSHORT(mouse);
	y = HILONGTOSHORT(mouse);


	Int winPosX, winPosY, winWidth, winHeight;

	window->winGetScreenPosition(&winPosX, &winPosY);

	window->winGetSize(&winWidth, &winHeight);

	// GenOnline @feature arcticdolphin 22/11/2026 Cells without a connection to show give no tooltip.
	for (Int i = 0; i < GenOnlineSetupSlots(); ++i)
	{
		if (genericPingWindow[i] == window && connectionIndicatorState[i] == CONNECTION_INDICATOR_NONE)
		{
			return;
		}
	}

	// GenOnline @feature arcticdolphin 03/12/2026 The bars show the card of the player with every link of the player.
	for (Int i = 0; i < GenOnlineSetupSlots(); ++i)
	{
		if (genericPingWindow[i] != window)
			continue;
		const IconCellLayout layout = iconCellLayout(iconCellState[i], winPosX, winPosY, winHeight);
		if (x >= layout.barsLeft && x < layout.barsLeft + layout.barsSize && y > winPosY && y < winPosY + winHeight)
			showSlotCard(window, i);
		return;
	}
}

//external declarations of the Gadgets the callbacks can use
GameWindow *GenOnlineListboxGameSetupChat = NULL;
NameKeyType GenOnlineListboxGameSetupChatID = NAMEKEY_INVALID;

// A ready player who edits an own field is no longer ready, and the service hears it before the edit.
static void cancelReadyForEdit(GenOnlineLobbyInterface *lobby, GenOnlineGame *game)
{
	if (lobby->IsHost())
	{
		return;
	}
	GameSlot *localSlot = game->getSlot(game->getLocalSlotNum());
	if (localSlot != nullptr && localSlot->isAccepted())
	{
		localSlot->unAccept();
		lobby->ApplyLocalUserPropertiesToCurrentNetworkRoom();
	}
}

static void handleColorSelection(int index)
{
	GameWindow *combo = comboBoxColor[index];
	Int color, selIndex;
	GadgetComboBoxGetSelectedPos(combo, &selIndex);
	// An empty selection has no item data, which would read as colour 0.
	if (selIndex < 0)
		return;
	color = (Int)(intptr_t)GadgetComboBoxGetItemData(combo, selIndex);

	GenOnlineLobbyInterface* pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();

	GenOnlineGame* myGame = pLobbyInterface == nullptr ? nullptr : pLobbyInterface->GetCurrentGame();

	// Leaving the lobby resets the combo boxes, which must not send a colour.
	if (myGame && pLobbyInterface->IsInLobby())
	{
		GameSlot * slot = myGame->getSlot(index);
		if (color == slot->getColor())
			return;

		if (color >= -1 && color < TheMultiplayerSettings->getNumColors())
		{
			Bool colorAvailable = TRUE;
			if(color != -1 )
			{
				for(Int i=0; i <GenOnlineSetupSlots(); i++)
				{
					GameSlot *checkSlot = myGame->getSlot(i);
					if(color == checkSlot->getColor() && slot != checkSlot)
					{
						colorAvailable = FALSE;
						break;
					}
				}
			}

			// TODO_GENONLINE: Enforce this on the service too
			if(!colorAvailable)
				return;
		}

		// GenOnline: The lobby service sets this value, not the local slot.
		//slot->setColor(color);

		// GenOnline: Only a local change goes to the lobby, remote players arrive from the service.
		GenOnlineLobbyInterface* pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();

		if (index == myGame->getLocalSlotNum())
		{
			if (pLobbyInterface != nullptr)
			{
				cancelReadyForEdit(pLobbyInterface, myGame);
				pLobbyInterface->UpdateCurrentLobby_MyColor(color);
			}
			s_pendingColor.pending = TRUE;
			s_pendingColor.value = color;
		}
		else if (slot->getState() == SLOT_EASY_AI || slot->getState() == SLOT_MED_AI || slot->getState() == SLOT_BRUTAL_AI)
		{
			if (pLobbyInterface != nullptr)
			{
				pLobbyInterface->UpdateCurrentLobby_AIColor(index, color);
			}
		}
	}
}

static void handlePlayerTemplateSelection(int index, bool bInitialSetup = false)
{
	GameWindow *combo = comboBoxPlayerTemplate[index];
	Int playerTemplate, selIndex;
	GadgetComboBoxGetSelectedPos(combo, &selIndex);
	playerTemplate = (Int)(intptr_t)GadgetComboBoxGetItemData(combo, selIndex);

	if (!bInitialSetup)
	{
		GenOnlineLobbyInterface* pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
		GenOnlineGame* myGame = pLobbyInterface == nullptr ? nullptr : pLobbyInterface->GetCurrentGame();

		if (myGame)
		{
			GameSlot* slot = myGame->getSlot(index);
			if (playerTemplate == slot->getPlayerTemplate())
				return;

			// The slot keeps the army the service holds until the service confirms the new one, as it does for the colour.
			Int oldTemplate = slot->getPlayerTemplate();

			int updatedStartPos = slot->getStartPos();

			if (oldTemplate == PLAYERTEMPLATE_OBSERVER)
			{
				// was observer, so populate color & team with all, and enable
				GadgetComboBoxSetSelectedPos(comboBoxColor[index], 0);
				GadgetComboBoxSetSelectedPos(comboBoxTeam[index], 0);
				slot->setStartPos(-1);
				updatedStartPos = -1;
			}
			else if (playerTemplate == PLAYERTEMPLATE_OBSERVER)
			{
				// is becoming observer, so populate color & team with random only, and disable
				GadgetComboBoxSetSelectedPos(comboBoxColor[index], 0);
				GadgetComboBoxSetSelectedPos(comboBoxTeam[index], 0);
				slot->setStartPos(-1);
				updatedStartPos = -1;
			}

			// GenOnline: Only a local change goes to the lobby, remote players arrive from the service.
			if (index == myGame->getLocalSlotNum())
			{
				cancelReadyForEdit(pLobbyInterface, myGame);
				pLobbyInterface->UpdateCurrentLobby_MySide(playerTemplate, updatedStartPos);
				// The observer seat is saved like an army, and the next lobby restores it when it allows observers.
				s_pendingFaction.pending = TRUE;
				s_pendingFaction.value = playerTemplate;
			}
			else if (slot->getState() == SLOT_EASY_AI || slot->getState() == SLOT_MED_AI || slot->getState() == SLOT_BRUTAL_AI)
			{
				pLobbyInterface->UpdateCurrentLobby_AISide(index, playerTemplate, updatedStartPos);
			}
		}
	}
}


static void handleStartPositionSelection(Int player, int startPos)
{
	GenOnlineLobbyInterface* pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
	GenOnlineGame* myGame = pLobbyInterface == nullptr ? nullptr : pLobbyInterface->GetCurrentGame();

	if (myGame)
	{
		GenOnlineGameSlot * slot = myGame->getGameSpySlot(player);
		if (!slot)
			return;

		if (startPos == slot->getStartPos())
			return;
		// GenOnline @bugfix arcticdolphin 20/12/2026 A start position past the slots the lobby offers cannot be taken.
		if (startPos >= GenOnlineOfferedSlotCount(myGame))
			return;
		Bool skip = FALSE;
		if (startPos < 0)
		{
			skip = TRUE;
		}

		if(!skip)
		{
			Bool isAvailable = TRUE;
			for(Int i = 0; i < GenOnlineSetupSlots(); ++i)
			{
				if(i != player && myGame->getSlot(i)->getStartPos() == startPos)
				{
					isAvailable = FALSE;
					break;
				}
			}
			if( !isAvailable )
				return;
		}

		// GenOnline: The lobby service sets this value, not the local slot.
		//slot->setStartPos(startPos);

		// GenOnline: Only a local change goes to the lobby, remote players arrive from the service.
		//		 We also allow host to set AI here
		if (player == myGame->getLocalSlotNum())
		{
			cancelReadyForEdit(pLobbyInterface, myGame);
			pLobbyInterface->UpdateCurrentLobby_MyStartPos(startPos);
		}
		else if (myGame->amIHost() && slot->isAI()) // AI + Host
		{
			pLobbyInterface->UpdateCurrentLobby_AIStartPos(player, startPos);
		}
	}
}



static void handleTeamSelection(int index)
{
	GameWindow *combo = comboBoxTeam[index];
	Int team, selIndex;
	GadgetComboBoxGetSelectedPos(combo, &selIndex);
	team = (Int)(intptr_t)GadgetComboBoxGetItemData(combo, selIndex);

	GenOnlineLobbyInterface* pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
	GenOnlineGame* myGame = pLobbyInterface == nullptr ? nullptr : pLobbyInterface->GetCurrentGame();

	if (myGame)
	{
		GameSlot * slot = myGame->getSlot(index);
		if (team == slot->getTeamNumber())
			return;

		// GenOnline: The lobby service sets this value, not the local slot.
		//slot->setTeamNumber(team);

		// GenOnline: Only a local change goes to the lobby, remote players arrive from the service.
		if (index == myGame->getLocalSlotNum())
		{
			cancelReadyForEdit(pLobbyInterface, myGame);
			pLobbyInterface->UpdateCurrentLobby_MyTeam(team);
		}
		else if (slot->getState() == SLOT_EASY_AI || slot->getState() == SLOT_MED_AI || slot->getState() == SLOT_BRUTAL_AI)
		{
			pLobbyInterface->UpdateCurrentLobby_AITeam(index, team);
		}
	}
}

// The starting cash field holds a plain number, so the host can type any amount.
static void showStartingCash(UnsignedInt value)
{
	GenOnlineStartingCashShow(comboBoxStartingCash, value);
}

static void setupStartingCashField()
{
	GenOnlineStartingCashSetup(comboBoxStartingCash);
}

static void handleStartingCashSelection()
{
// update it on the service
	GenOnlineLobbyInterface* pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
	GenOnlineGame* game = pLobbyInterface == nullptr ? nullptr : pLobbyInterface->GetCurrentGame();
	const UnsignedInt current = game == nullptr ? 0 : game->getStartingCash().countMoney();
	UnsignedInt startingCashValue = GenOnlineStartingCashParse(GadgetComboBoxGetText(comboBoxStartingCash));
	if (startingCashValue == 0)
		startingCashValue = current;
	showStartingCash(startingCashValue);
	if (startingCashValue == 0 || startingCashValue == current)
		return;

	Money startingCash;
	startingCash.deposit(startingCashValue, FALSE);

	if (pLobbyInterface != nullptr)
	{
		// A new lobby starts with the host's last choice, as the other settings do.
		const Bool host = pLobbyInterface->CanChangeLobbySettings();
		Bool saved = FALSE;
		if (host)
		{
			CustomMatchPreferences pref;
			pref.setStartingCash(startingCash);
			saved = pref.write();
		}
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[GenOnline] Starting cash %u selected, host %d, saved %d", startingCashValue, (int)host, (int)saved);
		pLobbyInterface->UpdateCurrentLobby_StartingCash(startingCashValue);
	}
}

static void handleLimitSuperweaponsClick()
{

	// update it on the service
	bool bLimitSuperweapons = GadgetCheckBoxIsChecked(checkBoxLimitSuperweapons);

	GenOnlineLobbyInterface* pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
	if (pLobbyInterface != nullptr)
	{
		// A new lobby starts with the host's last choice, as the observers and the armies do.
		if (pLobbyInterface->CanChangeLobbySettings())
		{
			CustomMatchPreferences pref;
			pref.setSuperweaponRestricted(bLimitSuperweapons);
			pref.write();
		}
		pLobbyInterface->UpdateCurrentLobby_LimitSuperweapons(bLimitSuperweapons);
	}
}

static void WOLLockSettings()
{
	buttonBack->winEnable(false);
	checkBoxLimitSuperweapons->winEnable(false);
	comboBoxStartingCash->winEnable(false);
	checkBoxLimitArmies->winEnable(false);
	if (checkBoxAllowObservers != nullptr)
	{
		checkBoxAllowObservers->winEnable(false);
	}

	for (Int i = 0; i < GenOnlineSetupSlots(); ++i)
	{
		comboBoxPlayer[i]->winEnable(false);
		comboBoxColor[i]->winEnable(false);
		comboBoxPlayerTemplate[i]->winEnable(false);
		comboBoxTeam[i]->winEnable(false);
		buttonMapStartPosition[i]->winEnable(false);
	}
}

// lobby humans (the view of the service) the game has no human slot for
static Int CountLobbyHumansMissingFromGame(GenOnlineGame* game)
{
	GenOnlineLobbyInterface* pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
	if (pLobbyInterface == nullptr || game == nullptr)
	{
		return 0;
	}

	Int missing = 0;
	for (const LobbyMemberEntry& member : pLobbyInterface->GetCurrentLobby().members)
	{
		if (!member.IsHuman())
		{
			continue;
		}

		bool bInGame = false;
		for (Int i = 0; i < GenOnlineSetupSlots(); ++i)
		{
			GenOnlineGameSlot* slot = static_cast<GenOnlineGameSlot*>(game->getSlot(i));
			if (slot != nullptr && slot->isHuman() && slot->m_userID == member.user_id)
			{
				bInGame = true;
				break;
			}
		}

		if (!bInGame)
		{
			++missing;
		}
	}

	return missing;
}

static Bool AreAllHumansSlottedAndConnected(GenOnlineLobbyInterface* lobby)
{
	if (lobby == nullptr || lobby->GetCurrentGame() == nullptr)
	{
		return FALSE;
	}

	return CountLobbyHumansMissingFromGame(lobby->GetCurrentGame()) == 0 && lobby->AreLocalLobbyPeersConnected();
}

static const Int MAX_ROSTER_REFRESHES_BEFORE_START = 3;

static void StartMatchWhenRosterMatches(Int refreshesDone)
{
	GenOnlineLobbyInterface* pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
	GenOnlineGame* myGame = pLobbyInterface == nullptr ? nullptr : pLobbyInterface->GetCurrentGame();

	if (!TheGenOnlineGame)
	{
		return;
	}

	if (pLobbyInterface == nullptr || !myGame || !myGame->isInGame())
	{
		TheGenOnlineGame->SetStartPhase(EStartPhase::Idle);
		return;
	}

	const Int missingHumans = CountLobbyHumansMissingFromGame(myGame);
	if (missingHumans > 0)
	{
		if (refreshesDone < MAX_ROSTER_REFRESHES_BEFORE_START)
		{
			NetworkLog(ELogVerbosity::LOG_RELEASE, "[GenOnline] Start: the game is missing %d lobby player(s), refreshing the lobby (%d/%d)", missingHumans, refreshesDone + 1, MAX_ROSTER_REFRESHES_BEFORE_START);
			pLobbyInterface->UpdateRoomDataCache([refreshesDone](bool)
				{
					StartMatchWhenRosterMatches(refreshesDone + 1);
				});
			return;
		}

		// A client starts anyway because the service and the other players have already started.
		if (!pLobbyInterface->IsHost())
		{
			NetworkLog(ELogVerbosity::LOG_RELEASE, "[GenOnline] Start: the game is still missing %d lobby player(s), starting anyway", missingHumans);
		}
		else
		{
			NetworkLog(ELogVerbosity::LOG_RELEASE, "[GenOnline] Start: the game is still missing %d lobby player(s), not starting", missingHumans);
			TheGenOnlineGame->SetStartPhase(EStartPhase::Idle);
			GSMessageBoxOk(TheGameText->fetch("GUI:Error"), TheGameText->FETCH_OR_SUBSTITUTE("GO:StartPlayerListIncomplete", L"Start: The player list was incomplete, so the game did not start. Leave and rejoin the lobby."));
			GenOnlinePopBackToLobby();
			return;
		}
	}

	GameWindow* buttonBuddy = TheWindowManager->winGetWindowFromId(NULL, NAMEKEY("GameSpyGameOptionsMenu.wnd:ButtonCommunicator"));
	if (buttonBuddy)
		buttonBuddy->winEnable(FALSE);
	GameSpyCloseOverlay(GSOVERLAY_BUDDY);
	GameSpyCloseOverlay(GSOVERLAY_PLAYERINFO);

	*TheGenOnlineGame = *myGame;
	TheGenOnlineGame->startGame(0);
}

// A reason code with the GO: string key that shows it and the English text used when the key is missing.
struct ReasonText
{
	const char* code;
	const char* key;
	const WideChar* fallback;
};

static const ReasonText START_REJECTED_TEXTS[] =
{
	{ "lobby.not_host", "GO:StartRefusedNotOwner", L"Start: You are no longer the host." },
	{ "not_found", "GO:StartRefusedNoLobby", L"Start: This lobby has closed." },
	{ "lobby.not_member", "GO:StartRefusedNoLobby", L"Start: This lobby has closed." },
	{ "lobby.already_started", "GO:StartRefusedAlreadyStarted", L"Start: The game has already started." },
	{ "lobby.not_ready", "GO:StartRefusedNotReady", L"Start: Not every player is ready." },
	{ "lobby.mesh_incomplete", "GO:StartRefusedMeshIncomplete", L"Start: Not every player is connected yet." },
	{ nullptr, "GO:StartRefused", L"Start: The server could not start the game. Try again." }
};

static const ReasonText COUNTDOWN_CANCELLED_TEXTS[] =
{
	{ "member_left", "GO:StartStoppedMemberLeft", L"Start stopped: a player left." },
	{ "settings_changed", "GO:StartStoppedSettingsChanged", L"Start stopped: the settings changed." },
	{ "host_left", "GO:StartStoppedHostLeft", L"Start stopped: the host left." },
	{ "mesh_incomplete", "GO:StartStoppedMeshIncomplete", L"Start stopped: a player lost connection." },
	{ nullptr, "GO:StartStopped", L"Start stopped." }
};

// The last table entry is the text for an unknown code.
static UnicodeString GetReasonText(const ReasonText* texts, const std::string& strReason)
{
	while (texts->code != nullptr && strReason != texts->code)
	{
		++texts;
	}
	return TheGameText->fetchOrSubstitute(texts->key, texts->fallback);
}

static void ShowMissingLinks(const std::vector<std::pair<int64_t, int64_t>>& missingLinks)
{
	auto* lobby = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
	if (lobby == nullptr)
	{
		return;
	}

	auto displayName = [lobby](int64_t userID)
	{
		const LobbyMemberEntry member = lobby->GetRoomMemberFromID(userID);
		return UnicodeString(member.user_id != -1 ? from_utf8(member.display_name).c_str() : std::to_wstring(userID).c_str());
	};

	for (const auto& link : missingLinks)
	{
		UnicodeString text;
		text.format(TheGameText->fetchOrSubstitute("GO:PlayerNotConnectedTo", L"%s and %s are not connected yet."), displayName(link.first).str(), displayName(link.second).str());
		GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, text, GOUIColor(GOUICOLOR_NOTICE, GameMakeColor(255, 194, 15, 255)), -1, -1);
	}
}

static Int countdownShownSecond = 0;

static void ShowCountdownSecond(Int secondsRemaining)
{
	countdownShownSecond = secondsRemaining;

	UnicodeString strInform;
	if (secondsRemaining == 1)
	{
		// Lock all host controlled lobby settings last second of the match start countdown
		// to prevent late local changes not propagating to remote clients in time
		WOLLockSettings();

		strInform.format(TheGameText->fetch("LAN:GameStartTimerSingular"), secondsRemaining);
	}
	else
	{
		strInform.format(TheGameText->fetch("LAN:GameStartTimerPlural"), secondsRemaining);
	}
	GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, strInform, DetermineSystemNoticeColor(false, false), -1, -1);
}

static void OnLobbyEvent(const LobbyEvent& lobbyEvent)
{
	if (TheGenOnlineGame == nullptr || TheGenOnlineGame->isGameInProgress())
	{
		return;
	}

	if (lobbyEvent.event == "countdown_started")
	{
		if (TheGenOnlineGame->GetStartPhase() == EStartPhase::Starting)
		{
			return;
		}

		TheGenOnlineGame->StartCountdown(lobbyEvent.duration_ms);
		GameSpyCloseOverlay(GSOVERLAY_BUDDY);
		const Int seconds = lobbyEvent.duration_ms > 0 ? (Int)((lobbyEvent.duration_ms + 999) / 1000) : 0;
		if (seconds > 0)
		{
			ShowCountdownSecond(seconds);
		}
	}
	else if (lobbyEvent.event == "countdown_cancelled")
	{
		TheGenOnlineGame->AbortStart();
		GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, GetReasonText(COUNTDOWN_CANCELLED_TEXTS, lobbyEvent.reason), GOUIColor(GOUICOLOR_NOTICE, GameMakeColor(255, 194, 15, 255)), -1, -1);
		ShowMissingLinks(lobbyEvent.missingLinks);
	}
	else if (lobbyEvent.event == "host_wants_to_start")
	{
		auto* lobby = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
		if (lobby != nullptr && !lobby->IsHost())
		{
			GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, TheGameText->fetch("GUI:HostWantsToStart"), GameSpyColor[GSCOLOR_DEFAULT], -1, -1);
		}
	}
	else if (lobbyEvent.event == "ready_check_started")
	{
		UnicodeString text;
		text.format(TheGameText->fetchOrSubstitute("GO:ReadyCheckStarted", L"Ready: Everyone is marked ready in %d seconds."), (Int)((lobbyEvent.duration_ms + 999) / 1000));
		GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, text, DetermineSystemNoticeColor(false, false), -1, -1);
	}
	else if (lobbyEvent.event == "ready_check_complete")
	{
		GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, TheGameText->fetchOrSubstitute("GO:ReadyCheckComplete", L"Ready: Everyone is marked ready."), DetermineSystemNoticeColor(false, false), -1, -1);
	}
	else if (lobbyEvent.event == "camera_height")
	{
		// The settings sync reads every change of the host in the chat, the camera height included.
	}
	else if (lobbyEvent.event == "lobby_access")
	{
		UnicodeString text = lobbyEvent.friends_only
			? TheGameText->fetchOrSubstitute("GO:LobbyAccessFriendsOnly", L"Lobby access: Friends only.")
			: TheGameText->fetchOrSubstitute("GO:LobbyAccessAnyone", L"Lobby access: Anyone can join.");
		GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, text, DetermineSystemNoticeColor(false, false), -1, -1);
	}
	else if (lobbyEvent.event == "member_removed")
	{
		UnicodeString text;
		text.format(TheGameText->fetchOrSubstitute("GO:MemberRemoved", L"Lobby: The host removed %s."), UnicodeString(from_utf8(lobbyEvent.display_name).c_str()).str());
		GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, text, DetermineSystemNoticeColor(false, false), -1, -1);
	}
	else
	{
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[LOBBY] Ignoring unknown lobby event %s", lobbyEvent.event.c_str());
	}
}

static Bool RetryMissingLobbyPeerLinks()
{
	auto* lobby = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
	if (lobby == nullptr || lobby->GetCurrentLobby().lobby_type != ELobbyType::CustomGame || lobby->AreLocalLobbyPeersConnected())
	{
		return FALSE;
	}

	lobby->RetryFailedLobbyPeers();
	GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, TheGameText->FETCH_OR_SUBSTITUTE("GO:StartWaitingForConnections", L"Start: Waiting for every player to connect."), GOUIColor(GOUICOLOR_NOTICE, GameMakeColor(255, 194, 15, 255)), -1, -1);
	return TRUE;
}

// The host does not start while a member is not connected or has not exchanged keys with everyone.
static Bool WOLLobbyReadyToStart(void)
{
	GenOnlineLobbyInterface* pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
	NetworkMesh* pMesh = GenOnlineServicesManager::GetNetworkMesh();
	if (pLobbyInterface == nullptr || pMesh == nullptr)
	{
		return TRUE;
	}

	std::vector<NetworkMesh::LobbyStartBlocker> blockers;
	pMesh->GetLobbyStartBlockers(blockers);
	for (const NetworkMesh::LobbyStartBlocker& blocker : blockers)
	{
		const LobbyMemberEntry member = pLobbyInterface->GetRoomMemberFromID(blocker.userID);
		UnicodeString text;
		text.format(blocker.notConnected
			? TheGameText->FETCH_OR_SUBSTITUTE("GO:StartWaitingForPlayer", L"Start: Waiting for %s to connect.").str()
			: TheGameText->FETCH_OR_SUBSTITUTE("GO:StartWaitingForPlayerKeys", L"Start: Waiting for %s to finish connecting.").str(), from_utf8(member.display_name).c_str());
		GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, text, GOUIColor(GOUICOLOR_NOTICE, GameMakeColor(255, 194, 15, 255)), -1, -1);
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[START] Not starting, waiting for user %lld to %s", static_cast<long long>(blocker.userID), blocker.notConnected ? "connect" : "exchange keys");
	}
	return blockers.empty();
}

static void StartPressed()
{
	Bool isReady = TRUE;
	Bool allHaveMap = TRUE;
	Int playerCount = 0;
	Int humanCount = 0;

	GenOnlineLobbyInterface* pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
	GenOnlineAuthInterface* pAuthInterface = GenOnlineServicesManager::GetInterface<GenOnlineAuthInterface>();
	GenOnlineGame* myGame = pLobbyInterface == nullptr ? nullptr : pLobbyInterface->GetCurrentGame();

	if (pLobbyInterface == nullptr || !myGame || pAuthInterface == nullptr || myGame->GetStartPhase() != EStartPhase::Idle)
		return;

	if (RetryMissingLobbyPeerLinks())
	{
		return;
	}

	if (pLobbyInterface->GetCurrentLobby().lobby_type == ELobbyType::CustomGame && !AreAllHumansSlottedAndConnected(pLobbyInterface))
	{
		pLobbyInterface->UpdateRoomDataCache();
		GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, TheGameText->FETCH_OR_SUBSTITUTE("GO:StartWaitingForPlayerList", L"Start: Waiting for the player list."), GOUIColor(GOUICOLOR_NOTICE, GameMakeColor(255, 194, 15, 255)), -1, -1);
		return;
	}

	NetworkMesh* pMesh = GenOnlineServicesManager::GetNetworkMesh();
	if (pMesh == nullptr)
	{
		return;
	}

	int numHumanPlayers = 0;
	for(LobbyMemberEntry & member : pLobbyInterface->GetCurrentLobby().members)
	{
		if (member.IsHuman())
		{
			++numHumanPlayers;
		}
	}

	if (pMesh->GetAllConnections().size() < numHumanPlayers - 1)
	{
		UnicodeString text = TheGameText->FETCH_OR_SUBSTITUTE("GO:StartStillConnecting", L"Start: Some players are still connecting. Try again in a moment:");
		GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, text, GOUIColor(GOUICOLOR_NOTICE, GameMakeColor(255, 194, 15, 255)), -1, -1);

		
		int64_t myUserID = pAuthInterface->GetUserID();
		auto vecLobbyMembers = pLobbyInterface->GetCurrentLobby().members;
		const auto& allConnections = pMesh->GetAllConnections();

		for (LobbyMemberEntry& lobbyMember : vecLobbyMembers)
		{
			if (lobbyMember.IsHuman() && lobbyMember.user_id != myUserID) // dont show AI or self
			{
				bool bFoundLobbyMemberForConnection = false;

				if (allConnections.find(lobbyMember.user_id) != allConnections.end())
				{
					// we have a connection for this lobby member
					bFoundLobbyMemberForConnection = true;
				}
				
				if (!bFoundLobbyMemberForConnection)
				{
					UnicodeString strDisplayName(from_utf8(lobbyMember.display_name).c_str());
					GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, strDisplayName, GOUIColor(GOUICOLOR_NOTICE, GameMakeColor(255, 194, 15, 255)), -1, -1);
				}
			}
		}
		
		return;
	}

	if (!WOLLobbyReadyToStart())
	{
		return;
	}

	// see if everyone's accepted and count the number of players in the game
	UnicodeString mapDisplayName;
	const MapMetaData *mapData = TheMapCache->findMap( myGame->getMap() );
	Bool willTransfer = TRUE;
	if (mapData)
	{
		mapDisplayName.format(L"%ls", mapData->m_displayName.str());
		willTransfer = !mapData->m_isOfficial;
	}
	else
	{
		// GenOnline @bugfix arcticdolphin 09/11/2026 The map name hides the folders of the user.
		mapDisplayName = getMapNameFromPath(myGame->getMap());
		willTransfer = WouldMapTransfer(myGame->getMap());
	}
	for( int i = 0; i < GenOnlineSetupSlots(); i++ )
	{
		bool bIsAccepted = myGame->getSlot(i)->isAccepted();
		bool bIsHuman = myGame->getSlot(i)->isHuman();
		if ((bIsAccepted == FALSE) && (bIsHuman == TRUE))
		{
			isReady = FALSE;
			if (!myGame->getSlot(i)->hasMap() && !willTransfer)
			{
				UnicodeString msg;
				msg.format(TheGameText->fetch("GUI:PlayerNoMap"), myGame->getSlot(i)->getName().str(), mapDisplayName.str());
				GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, msg, GameSpyColor[GSCOLOR_DEFAULT], -1, -1);
				allHaveMap = FALSE;
			}
		}
		if(myGame->getSlot(i)->isOccupied() && myGame->getSlot(i)->getPlayerTemplate() != PLAYERTEMPLATE_OBSERVER)
		{
			if (myGame->getSlot(i)->isHuman())
				humanCount++;
			playerCount++;
		}
	}

	// Check for too many players
	const MapMetaData *md = TheMapCache->findMap( myGame->getMap() );
	if (!md || md->m_numPlayers < playerCount)
	{
		if (myGame->amIHost())
		{
			UnicodeString text;
			text.format(TheGameText->fetch("LAN:TooManyPlayers"), (md)?md->m_numPlayers:0);
			GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, text, GameSpyColor[GSCOLOR_DEFAULT], -1, -1);
		}
		return;
	}

	// Check for observer + AI players
	if (TheGlobalData->m_netMinPlayers && !humanCount)
	{
		if (myGame->amIHost())
		{
			UnicodeString text = TheGameText->fetch("GUI:NeedHumanPlayers");
			GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, text, GameSpyColor[GSCOLOR_DEFAULT], -1, -1);
		}
		return;
	}

	// Check for too few players
	if (playerCount < TheGlobalData->m_netMinPlayers)
	{
		if (myGame->amIHost())
		{
			UnicodeString text;
			text.format(TheGameText->fetch("LAN:NeedMorePlayers"),playerCount);
			GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, text, GameSpyColor[GSCOLOR_DEFAULT], -1, -1);
		}
		return;
	}

	// Check for too few teams
	int numRandom = 0;
	std::set<Int> teams;
	for (Int i=0; i<GenOnlineSetupSlots(); ++i)
	{
		GameSlot *slot = myGame->getSlot(i);
		if (slot && slot->isOccupied() && slot->getPlayerTemplate() != PLAYERTEMPLATE_OBSERVER)
		{
			if (slot->getTeamNumber() >= 0)
			{
				teams.insert(slot->getTeamNumber());
			}
			else
			{
				++numRandom;
			}
		}
	}
	if (numRandom + teams.size() < TheGlobalData->m_netMinPlayers)
	{
		if (myGame->amIHost())
		{
			UnicodeString text;
			text.format(TheGameText->fetch("LAN:NeedMoreTeams"));
			GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, text, GameSpyColor[GSCOLOR_DEFAULT], -1, -1);
		}
		return;
	}

	if (numRandom + teams.size() < 2)
	{
		UnicodeString text;
		text.format(TheGameText->fetch("GUI:SandboxMode"));
		GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, text, GameSpyColor[GSCOLOR_DEFAULT], -1, -1);
	}

	if(isReady)
	{
		// start full mesh connection check
		UnicodeString strInform = TheGameText->FETCH_OR_SUBSTITUTE("GO:StartChecking", L"Start: Checking everyone's connection\u2026");
		GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, strInform, GOUIColor(GOUICOLOR_NOTICE, GameMakeColor(255, 194, 15, 255)), -1, -1);

		std::shared_ptr<WebSocket>  pWS = GenOnlineServicesManager::GetWebSocket();
		if (pWS != nullptr)
		{
			TheGenOnlineGame->SetStartPhase(EStartPhase::StartRequested);
			pWS->SendData_StartGame();
		}
	}
	else if (allHaveMap)
	{
		static const int64_t START_NOTICE_INTERVAL_MS = 5000;
		static int64_t lastNotice = 0;
		const int64_t now = NowMs();
		std::shared_ptr<WebSocket> pWS = GenOnlineServicesManager::GetWebSocket();
		if (pWS != nullptr && now - lastNotice >= START_NOTICE_INTERVAL_MS)
		{
			lastNotice = now;
			// The announcement reaches the host as well, so its line in the chat shows that it was delivered.
			// The announcement carries a marker, so every client shows the line in its own language.
			UnicodeString notice(from_utf8(GenOnlineHostWantsToStartMarker()).c_str());
			pWS->SendData_LobbyChatMessage(notice, false, true, false);
		}
	}
}


static Bool syncingOptions = FALSE;

static GameWindow *buttonEditLobby = nullptr;
static GameWindow *staticTextGameName = nullptr;
// The observer setting the army lists were last filled for, or -1 before the first fill.
static Int s_armyListsObservers = -1;
// The lobby settings the last update showed, so a player who is not the host reads each change the host makes in the chat.
struct LobbySettingsSeen
{
	Bool valid;
	UnsignedInt startingCash;
	Bool limitSuperweapons;
	Bool limitArmies;
	Bool allowObservers;
	Int cameraHeight;
};
static LobbySettingsSeen s_settingsSeen = {};
static GameWindow *cameraHeightLabel = nullptr;
static GameWindow *textEntryCameraHeight = nullptr;
// Whether the camera height entry had the focus at the last update, so a typed height applies when the focus leaves.
static Bool s_cameraEntryFocused = FALSE;

// The slash commands and the edit popup change the lobby through the same functions. A null value keeps that setting.
Bool GenOnlineApplyLobbyDetails(const UnicodeString *newName, const Bool *friendsOnly)
{
	GenOnlineLobbyInterface *lobby = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
	if (lobby == nullptr || !lobby->IsInLobby() || !lobby->CanChangeLobbySettings())
	{
		return FALSE;
	}

	const bool friends = friendsOnly != nullptr && *friendsOnly;
	lobby->UpdateCurrentLobbyNameAndAccess(newName, friendsOnly != nullptr ? &friends : nullptr);
	return TRUE;
}

static Bool applyLobbyAccess(Bool friendsOnly)
{
	return GenOnlineApplyLobbyDetails(nullptr, &friendsOnly);
}

// The service refuses a lobby change once the start passed the last second of the countdown.
static bool lobbySettingsOpen()
{
	if (TheGenOnlineGame == nullptr)
	{
		return false;
	}
	const EStartPhase phase = TheGenOnlineGame->GetStartPhase();
	if (phase == EStartPhase::Countdown)
	{
		return TheGenOnlineGame->GetCountdownRemainingMs() > 1000;
	}
	return phase == EStartPhase::Idle;
}

static Bool applyMaxCameraHeight(Int height)
{
	GenOnlineLobbyInterface *lobby = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
	if (lobby == nullptr || !lobby->IsInLobby() || !lobby->IsHost() || !lobbySettingsOpen() || height < GENONLINE_MIN_LOBBY_CAMERA_ZOOM || height > GENONLINE_MAX_LOBBY_CAMERA_ZOOM)
	{
		return FALSE;
	}

	height = GenOnlineLobbyCameraHeightInRange(height);
	GenOnlineServicesManager::Settings.Save_Camera_MaxHeight_WhenLobbyHost((float)height);
	lobby->UpdateCurrentLobbyMaxCameraHeight((uint16_t)height);
	return TRUE;
}

// A null password removes it. The service validates the owner too, so the client check only picks the message.
LobbyPasswordResult GenOnlineChangeLobbyPassword(const UnicodeString *newPassword)
{
	GenOnlineLobbyInterface *lobby = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
	GenOnlineAuthInterface *auth = GenOnlineServicesManager::GetInterface<GenOnlineAuthInterface>();
	std::shared_ptr<WebSocket> ws = GenOnlineServicesManager::GetWebSocket();
	if (lobby == nullptr || auth == nullptr || ws == nullptr)
	{
		return LOBBY_PASSWORD_OFFLINE;
	}

	LobbyEntry &entry = lobby->GetCurrentLobby();
	if (entry.owner != auth->GetUserID())
	{
		return LOBBY_PASSWORD_NOT_HOST;
	}

	if (newPassword == nullptr)
	{
		if (!entry.passworded)
		{
			return LOBBY_PASSWORD_NONE_SET;
		}

		ws->SendData_RemoveLobbyPassword();
		return LOBBY_PASSWORD_APPLIED;
	}

	const std::wstring trimmed = GenOnlineTrimLobbyPassword(newPassword->str());
	if (trimmed.empty() || trimmed.size() > GENONLINE_LOBBY_MAX_PASSWORD_LENGTH)
	{
		return LOBBY_PASSWORD_BAD_LENGTH;
	}

	UnicodeString password(trimmed.c_str());
	ws->SendData_ChangeLobbyPassword(password);
	return LOBBY_PASSWORD_APPLIED;
}

// The edit button in the screen header draws the pencil button of the UI kit.
static void editLobbyButtonDraw(GameWindow *window, WinInstanceData *instData)
{
	Int x, y, width, height;
	window->winGetScreenPosition(&x, &y);
	window->winGetSize(&width, &height);

	const char *imageName = "GOEditLobbyEnabled";
	if (!BitIsSet(window->winGetStatus(), WIN_STATUS_ENABLED))
	{
		imageName = "GOEditLobbyDisabled";
	}
	else if (BitIsSet(instData->getState(), WIN_STATE_SELECTED))
	{
		imageName = "GOEditLobbyPushed";
	}
	else if (BitIsSet(instData->getState(), WIN_STATE_HILITED))
	{
		imageName = "GOEditLobbyHilite";
	}

	if (const Image *image = TheMappedImageCollection->findImageByName(imageName))
	{
		TheWindowManager->winDrawImage(image, x, y, x + width, y + height);
	}
}

static Int currentCameraHeight()
{
	GenOnlineLobbyInterface *lobby = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
	const Int height = lobby == nullptr ? 0 : lobby->GetCurrentLobby().max_cam_height;
	return height == 0 ? GENONLINE_DEFAULT_LOBBY_CAMERA_ZOOM : height;
}

static void showCameraHeight(Int height)
{
	UnicodeString text;
	text.format(L"%d", height);
	if (text.compare(GadgetTextEntryGetText(textEntryCameraHeight)) != 0)
	{
		GadgetTextEntrySetText(textEntryCameraHeight, text);
	}
}

// Shows the lobby camera height in the entry for everyone, unless the host is typing in it.
static void syncCameraHeight()
{
	if (textEntryCameraHeight == nullptr || TheWindowManager->winGetFocus() == textEntryCameraHeight)
	{
		return;
	}
	showCameraHeight(currentCameraHeight());
}

static UnicodeString cameraHeightSetByHostText(Int height)
{
	return TheGameText->FETCH_OR_SUBSTITUTE_FORMAT("GO:CameraHeightChanged", L"Camera height: The host set the limit to %d.", height);
}

// Names the new host when the lobby state already holds it.
static UnicodeString newHostText(GenOnlineLobbyInterface *pLobbyInterface, bool bTransferred)
{
	const LobbyMemberEntry host = pLobbyInterface->GetRoomMemberFromID(pLobbyInterface->GetCurrentLobby().owner);
	const std::wstring name = from_utf8(host.display_name);
	if (name.empty())
	{
		return bTransferred
			? TheGameText->FETCH_OR_SUBSTITUTE("GO:HostTransferred", L"Host: The host handed the game to another player.")
			: TheGameText->FETCH_OR_SUBSTITUTE("GO:HostLeftNewHost", L"Host: The host left. Another player is the new host.");
	}
	return bTransferred
		? TheGameText->FETCH_OR_SUBSTITUTE_FORMAT("GO:HostTransferredTo", L"Host: %ls is now the host.", name.c_str())
		: TheGameText->FETCH_OR_SUBSTITUTE_FORMAT("GO:HostLeftNewHostNamed", L"Host: The host left. %ls is the new host.", name.c_str());
}

static void addSettingNotice(const UnicodeString &text)
{
	GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, text, DetermineSystemNoticeColor(false, false), -1, -1);
}


static void noticeSettingChanges(GenOnlineGame *theGame, GenOnlineLobbyInterface *lobby)
{
	LobbySettingsSeen now = {};
	now.valid = TRUE;
	now.startingCash = theGame->getStartingCash().countMoney();
	now.limitSuperweapons = theGame->getSuperweaponRestriction() != 0;
	now.limitArmies = theGame->oldFactionsOnly();
	now.allowObservers = theGame->getAllowObservers();
	now.cameraHeight = currentCameraHeight();
	const LobbySettingsSeen before = s_settingsSeen;
	s_settingsSeen = now;
	if (!before.valid || lobby->IsHost() || GenOnlineListboxGameSetupChat == nullptr)
	{
		return;
	}
	if (now.startingCash != before.startingCash)
	{
		UnicodeString text;
		text.format(TheGameText->fetchOrSubstitute("GO:StartingCashChanged", L"Starting cash: The host set it to $%u."), now.startingCash);
		addSettingNotice(text);
	}
	if (now.limitSuperweapons != before.limitSuperweapons)
	{
		addSettingNotice(now.limitSuperweapons
			? TheGameText->fetchOrSubstitute("GO:LimitSuperweaponsOn", L"Limit Superweapons: The host turned it on.")
			: TheGameText->fetchOrSubstitute("GO:LimitSuperweaponsOff", L"Limit Superweapons: The host turned it off."));
	}
	if (now.limitArmies != before.limitArmies)
	{
		addSettingNotice(now.limitArmies
			? TheGameText->fetchOrSubstitute("GO:LimitArmiesOn", L"Limit Armies: The host turned it on.")
			: TheGameText->fetchOrSubstitute("GO:LimitArmiesOff", L"Limit Armies: The host turned it off."));
	}
	if (now.allowObservers != before.allowObservers)
	{
		addSettingNotice(now.allowObservers
			? TheGameText->fetchOrSubstitute("GO:AllowObserversOn", L"Observers: The host turned them on.")
			: TheGameText->fetchOrSubstitute("GO:AllowObserversOff", L"Observers: The host turned them off."));
	}
	if (now.cameraHeight != before.cameraHeight)
	{
		UnicodeString text;
		text = cameraHeightSetByHostText(now.cameraHeight);
		addSettingNotice(text);
	}
}

static void updateCameraHeightEnables(Bool canEdit)
{
	for (GameWindow *window : { cameraHeightLabel, textEntryCameraHeight })
	{
		if (window != nullptr)
		{
			window->winEnable(canEdit);
		}
	}
}

// A typed height outside the range moves to the nearest end of it. An empty entry keeps the current height.
static void commitCameraHeight()
{
	if (textEntryCameraHeight == nullptr)
	{
		return;
	}

	const UnicodeString typed = GadgetTextEntryGetText(textEntryCameraHeight);
	Int height = currentCameraHeight();
	if (!typed.isEmpty())
	{
		height = GenOnlineLobbyCameraHeightInRange(_wtoi(typed.str()));
		if (height != currentCameraHeight() && !applyMaxCameraHeight(height))
		{
			height = currentCameraHeight();
		}
	}
	showCameraHeight(height);
}

static void updateCameraHeightFocus()
{
	const Bool focused = textEntryCameraHeight != nullptr && TheWindowManager->winGetFocus() == textEntryCameraHeight;
	if (s_cameraEntryFocused && !focused)
	{
		commitCameraHeight();
	}
	s_cameraEntryFocused = focused;
}

// A typed starting cash applies when the field loses focus, as Enter does.
static void updateStartingCashFocus()
{
	static Bool s_cashEntryFocused = FALSE;
	if (GenOnlineStartingCashLeft(comboBoxStartingCash, s_cashEntryFocused) && !syncingOptions)
	{
		handleStartingCashSelection();
	}
}

// The host changes the observer seat and the army limit in the lobby. A new lobby starts with the last army limit and always allows observers.
static void handleObserversAndArmiesClick(GameWindow *checkBox)
{
	GenOnlineLobbyInterface *lobby = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
	if (lobby == nullptr || syncingOptions)
	{
		return;
	}

	const bool checked = GadgetCheckBoxIsChecked(checkBox) != FALSE;
	if (checkBox == checkBoxAllowObservers)
	{
		lobby->UpdateCurrentLobbyObserversAndArmies(&checked, nullptr);
		return;
	}
	CustomMatchPreferences pref;
	pref.setFactionsLimited(checked);
	lobby->UpdateCurrentLobbyObserversAndArmies(nullptr, &checked);
	pref.write();
}

static void initCameraHeight()
{
	auto find = [](const char *name)
	{
		AsciiString full;
		full.format("GameSpyGameOptionsMenu.wnd:%s", name);
		return TheWindowManager->winGetWindowFromId(parentWOLGameSetup, TheNameKeyGenerator->nameToKey(full));
	};
	buttonEditLobby = find("ButtonEditLobby");
	cameraHeightLabel = find("MaxCameraHeightLabel");
	textEntryCameraHeight = find("TextEntryMaxCameraHeight");
	checkBoxAllowObservers = find("CheckBoxAllowObservers");
	s_cameraEntryFocused = FALSE;

	// Layout text is a text label key, so plain label text is set here.
	if (buttonEditLobby != nullptr)
	{
		buttonEditLobby->winSetText(UnicodeString::TheEmptyString);
		buttonEditLobby->winSetDrawFunc(editLobbyButtonDraw);
		buttonEditLobby->winSetTooltip(TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlineEditLobbyTooltip", L"Edit the lobby name, access and password"));
		// Layout units are wider than tall on a wide screen, so the button takes the square pixel size of the top bar buttons on its right edge and centre.
		Int x, y, width, height;
		buttonEditLobby->winGetPosition(&x, &y);
		buttonEditLobby->winGetSize(&width, &height);
		const Int side = GameWindowManager::winScaleRounded(GENONLINE_TOP_BAR_BUTTON_SIZE, TheDisplay->getHeight(), 600);
		buttonEditLobby->winSetPosition(x + width - side, y + (height - side) / 2);
		buttonEditLobby->winSetSize(side, side);
	}
	if (cameraHeightLabel != nullptr)
	{
		GadgetStaticTextSetText(cameraHeightLabel, TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlineCameraHeight", L"Camera height"));
		GenOnlineMakeKitSectionLabel(cameraHeightLabel);
		// The label sits over the left edge of its field like the starting cash label.
		TextData *data = (TextData *)cameraHeightLabel->winGetUserData();
		if (data != nullptr)
		{
			data->centered = FALSE;
		}
	}

	if (textEntryCameraHeight != nullptr)
	{
		EntryData *entryData = (EntryData *)textEntryCameraHeight->winGetUserData();
		entryData->numericalOnly = TRUE;
		// The length counts the terminator, so the four digits of 1000 need five.
		entryData->maxTextLen = 5;
		textEntryCameraHeight->winSetTooltip(TheGameText->FETCH_OR_SUBSTITUTE("TOOLTIP:GenOnlineCameraHeight", L"The highest camera view, from 100 to 1000"));
	}
	if (checkBoxAllowObservers != nullptr)
	{
		GadgetCheckBoxSetText(checkBoxAllowObservers, TheGameText->FETCH_OR_SUBSTITUTE("GUI:AllowObservers", L"Allow Observers"));
	}
	syncCameraHeight();
}

//-------------------------------------------------------------------------------------------------
/** Update options on screen */
//-------------------------------------------------------------------------------------------------
void GenOnlineDisplayGameOptions()
{
	if (!parentWOLGameSetup)
		return;

	GenOnlineLobbyInterface* pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
	GenOnlineGame* theGame = pLobbyInterface == nullptr ? nullptr : pLobbyInterface->GetCurrentGame();

	if (pLobbyInterface == nullptr || theGame == nullptr)
	{
		return;
	}

	if (staticTextGameName != nullptr)
	{
		GadgetStaticTextSetText(staticTextGameName, theGame->getGameName());
	}

	const GameSlot *localSlot = NULL;
	if (theGame->getLocalSlotNum() >= 0)
		localSlot = theGame->getConstSlot(theGame->getLocalSlotNum());

	AsciiString map = theGame->getMap();
	const MapMetaData *md = TheMapCache->findMap(map);
	if (md && localSlot && localSlot->hasMap())
	{
		GadgetStaticTextSetText(textEntryMapDisplay, md->m_displayName);
	}
	else
	{
		AsciiString s = theGame->getMap();
		UnicodeString mapDisplay;
		mapDisplay.translate(AsciiString(getFileName(s.str())));
		GadgetStaticTextSetText(textEntryMapDisplay, mapDisplay);
	}
	GenOnlinePositionStartSpots();
	updateMapStartSpots(theGame, buttonMapStartPosition);

	Bool isUsingStats = TheGenOnlineGame->getUseStats();
  if (GadgetCheckBoxIsChecked(checkBoxUseStats) != isUsingStats)
  {
  	GadgetCheckBoxSetChecked(checkBoxUseStats, isUsingStats);
    checkBoxUseStats->winSetTooltip( GenOnlineUseStatsTooltip( isUsingStats ) );
    setStatsInfo(isUsingStats);
  }

  Bool oldFactionsOnly = theGame->oldFactionsOnly();
  const Bool factionsChanged = GadgetCheckBoxIsChecked(checkBoxLimitArmies) != oldFactionsOnly;
  const Bool observersChanged = s_armyListsObservers != (theGame->getAllowObservers() ? 1 : 0);
  // The army lists can already match a lobby that allows observers when the screen opens, so the check box follows the lobby on its own.
  if (checkBoxAllowObservers != nullptr && GadgetCheckBoxIsChecked(checkBoxAllowObservers) != theGame->getAllowObservers())
  {
    syncingOptions = TRUE;
    GadgetCheckBoxSetChecked(checkBoxAllowObservers, theGame->getAllowObservers());
    syncingOptions = FALSE;
  }
  if (factionsChanged || observersChanged)
  {
    syncingOptions = TRUE;
    GadgetCheckBoxSetChecked(checkBoxLimitArmies, oldFactionsOnly);
    if (checkBoxAllowObservers != nullptr)
    {
      GadgetCheckBoxSetChecked(checkBoxAllowObservers, theGame->getAllowObservers());
    }
    syncingOptions = FALSE;
    s_armyListsObservers = theGame->getAllowObservers() ? 1 : 0;
    // Repopulate the lists of available armies, since the old list is now wrong
    for (Int i = 0; i < GenOnlineSetupSlots(); i++)
    {
      PopulatePlayerTemplateComboBox(i, comboBoxPlayerTemplate, theGame, theGame->getAllowObservers() );

      // Make sure selections are up to date on all machines
      handlePlayerTemplateSelection(i) ;
    }
  }

  // Note: must check if checkbox is already correct to avoid infinite recursion
  Bool limitSuperweapons = (theGame->getSuperweaponRestriction() != 0);
  if ( limitSuperweapons != GadgetCheckBoxIsChecked(checkBoxLimitSuperweapons))
    GadgetCheckBoxSetChecked( checkBoxLimitSuperweapons, limitSuperweapons );

  // The host keeps the amount being typed until it is entered.
  if ( TheWindowManager->winGetFocus() != GadgetComboBoxGetEditBox(comboBoxStartingCash) )
    showStartingCash( theGame->getStartingCash().countMoney() );

  syncCameraHeight();
  noticeSettingChanges(theGame, pLobbyInterface);
}


static void WOLRefreshConnectionIndicators(void)
{
    GenOnlineLobbyInterface* pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
    GenOnlineGame* game = pLobbyInterface == nullptr ? nullptr : pLobbyInterface->GetCurrentGame();
    if (pLobbyInterface == nullptr || game == nullptr || !game->isInGame())
        return;

    NetworkMesh* pMesh = GenOnlineServicesManager::GetNetworkMesh();

    for (Int i = 0; i < GenOnlineSetupSlots(); ++i)
    {
        GenOnlineGameSlot* slot = game->getGameSpySlot(i);
        const Bool human = slot != nullptr && slot->isHuman();
        iconCellState[i].human = human;
        iconCellState[i].host = human && slot->m_userID == pLobbyInterface->GetCurrentLobby().owner;
        iconCellState[i].ready = human && slot->isAccepted();
        iconCellState[i].shield = human && iconCellShield != nullptr;

        // GenOnline @feature arcticdolphin 02/12/2026 One indicator per human slot shows the worst link of the player once the lobby sent the health.
        if (const GenOnlineRealtime::PlayerHealth* health = connectionHealthOfSlot(game, i))
        {
            if (health->bars > 0)
                connectionIndicatorState[i] = health->bars - 1;
            else
                connectionIndicatorState[i] = linkSettling(game, i, *health) ? CONNECTION_INDICATOR_CONNECTING : CONNECTION_INDICATOR_WARNING;
            continue;
        }

        if (!human || i == game->getLocalSlotNum())
        {
            connectionIndicatorState[i] = CONNECTION_INDICATOR_NONE;
            continue;
        }

        if (genericPingWindow[i] == nullptr)
            continue;

        EConnectionState connectionState = EConnectionState::NOT_CONNECTED;
        int connectionBars = -1;

        if (pMesh != nullptr)
        {
            PlayerConnection* pConnection = pMesh->GetConnectionForUser(slot->m_userID);
            if (pConnection != nullptr)
            {
                connectionState = pConnection->GetState();
                connectionBars = pConnection->ComputeConnectionRating();
            }
        }

        Int& state = connectionIndicatorState[i];
        if (connectionState == EConnectionState::CONNECTION_FAILED || connectionState == EConnectionState::CONNECTION_DISCONNECTED)
            state = CONNECTION_INDICATOR_WARNING;
        else if (connectionState != EConnectionState::CONNECTED_DIRECT || connectionBars < 0)
            state = CONNECTION_INDICATOR_CONNECTING;
        else
            state = connectionBars - 1; // the rating is 1..5 bars, the state is the level 0..4
    }
}

//-------------------------------------------------------------------------------------------------
/** Draws the connection indicator: a spinner while connecting, the kit warning icon on failure, else signal bars. */
//-------------------------------------------------------------------------------------------------
static void WOLConnectionIndicatorDraw(GameWindow *window, WinInstanceData *instData)
{
    Int slot = -1;
    for (Int i = 0; i < GenOnlineSetupSlots(); ++i)
    {
        if (genericPingWindow[i] == window)
        {
            slot = i;
            break;
        }
    }
    if (slot < 0)
        return;

    ScopedDisplayBatch batch;

    Int x, y, width, height;
    window->winGetScreenPosition(&x, &y);
    window->winGetSize(&width, &height);

    // GenOnline @feature arcticdolphin 02/12/2026 The status cell holds the framed accept box, the unframed shield and the unframed connection bars.
    const IconCellState &cell = iconCellState[slot];
    if (!cell.human)
        return;

    const IconCellLayout layout = iconCellLayout(cell, x, y, height);
    const Int box = layout.box;
    const Int boxLeft = x;
    const Int boxTop = layout.boxTop;
    GenOnlineDrawReadyBox(boxLeft, boxTop, box, cell.host, cell.ready);

    if (cell.shield)
    {
        const Int shieldTop = y + (height - layout.shieldSize) / 2;
        TheDisplay->drawImage(iconCellShield, layout.shieldLeft, shieldTop, layout.shieldLeft + layout.shieldSize, shieldTop + layout.shieldSize, 0xFFFFFFFF);
    }

    const Int size = layout.barsSize;
    const Int left = layout.barsLeft;
    const Int top = layout.barsTop;
    const Int state = connectionIndicatorState[slot];

    if (state == CONNECTION_INDICATOR_NONE)
        return;

    if (state == CONNECTION_INDICATOR_CONNECTING)
    {
        ConnectionRating::DrawSpinner(left, top, size);
    }
    else if (state == CONNECTION_INDICATOR_WARNING)
    {
        // The kit glyph is white, so it takes the notice colour of the theme.
        if (const Image *warning = TheMappedImageCollection->findImageByName("GOConnectionWarning"))
            TheDisplay->drawImage(warning, left, top, left + size, top + size, GOUIColor(GOUICOLOR_NOTICE, GameMakeColor(255, 190, 0, 255)));
    }
    else
    {
        ConnectionRating::DrawBars(left, top, size, state);
    }
}

// Remove and its remove options form one split button per row: the remove segment, and a narrow segment with the menu.
static void RowButtonTooltip(GameWindow *window, WinInstanceData *instData, UnsignedInt mouse)
{
	if (!BitIsSet(window->winGetStatus(), WIN_STATUS_ENABLED))
		return;
	for (Int i = 0; i < GenOnlineSetupSlots(); ++i)
	{
		if (kickButton[i] == window)
		{
			TheMouse->setCursorTooltip(TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOSetupRemoveTooltip", L"Remove player"), -1, NULL);
			return;
		}
		if (banButton[i] == window)
		{
			TheMouse->setCursorTooltip(TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOSetupRemoveOptionsTooltip", L"More options"), -1, NULL);
			return;
		}
	}
}

static void RowButtonDraw(GameWindow *window, WinInstanceData *instData)
{
	Bool isMenu = FALSE;
	for (Int i = 0; i < GenOnlineSetupSlots(); ++i)
	{
		if (banButton[i] == window)
			isMenu = TRUE;
	}

	ScopedDisplayBatch batch;

	Int x, y, width, height;
	window->winGetScreenPosition(&x, &y);
	window->winGetSize(&width, &height);

	const Bool enabled = BitIsSet(window->winGetStatus(), WIN_STATUS_ENABLED);
	const Bool hovered = enabled && BitIsSet(instData->getState(), WIN_STATE_HILITED);
	GenOnlineDrawKitButtonSegment(x, y, width, height, hovered, isMenu, !isMenu, !enabled);

	// The glyphs are the kit textures of the dock, so their edges stay clean at every scale. A disabled glyph is the enabled art faded.
	AsciiString imageName;
	imageName.format("%s%s", isMenu ? "GODockChevronDown" : "GODockClose", hovered ? "Hilite" : "Enabled");
	const Image *image = TheMappedImageCollection->findImageByName(imageName);
	if (image == nullptr)
		return;
	// The cross fills less than half of its texture, so it draws larger than the chevron to read at the same weight.
	const Int size = (std::min)(width, (std::max)(8, (Int)(height * (isMenu ? 0.5f : 0.85f))));
	const Int left = x + (width - size) / 2;
	const Int top = y + (height - size) / 2;
	TheDisplay->drawImage(image, left, top, left + size, top + size, enabled ? 0xFFFFFFFF : GameMakeColor(255, 255, 255, 90));
}

// The local slot and host flag the player combo boxes were last built for.
static Int playerCombosLocalSlot = -1;
static Bool playerCombosForHost = FALSE;

// A selection reaches the slot handler, which kicks a player from a slot set to anything else.
static void populatePlayerCombo(Int i, GenOnlineGame *game, Bool select)
{
	GadgetComboBoxReset(comboBoxPlayer[i]);
	if (game->getLocalSlotNum() != i)
	{
		GadgetComboBoxAddEntry(comboBoxPlayer[i], TheGameText->fetch("GUI:Open"), GameSpyColor[GSCOLOR_PLAYER_NORMAL]);
		GadgetComboBoxAddEntry(comboBoxPlayer[i], TheGameText->fetch("GUI:Closed"), GameSpyColor[GSCOLOR_PLAYER_NORMAL]);
		GadgetComboBoxAddEntry(comboBoxPlayer[i], TheGameText->fetch("GUI:EasyAI"), GameSpyColor[GSCOLOR_PLAYER_NORMAL]);
		GadgetComboBoxAddEntry(comboBoxPlayer[i], TheGameText->fetch("GUI:MediumAI"), GameSpyColor[GSCOLOR_PLAYER_NORMAL]);
		GadgetComboBoxAddEntry(comboBoxPlayer[i], TheGameText->fetch("GUI:HardAI"), GameSpyColor[GSCOLOR_PLAYER_NORMAL]);
		if (select)
			GadgetComboBoxSetSelectedPos(comboBoxPlayer[i], 0);
	}
	else
	{
		// Local player, so add the local player name
		GenOnlineGameSlot* slot = game->getGameSpySlot(i);
		if (slot)
		{
			GadgetComboBoxAddEntry(comboBoxPlayer[i], slot->getName(), GameSpyColor[GSCOLOR_PLAYER_NORMAL]);
			if (select)
				GadgetComboBoxSetSelectedPos(comboBoxPlayer[i], 0);
		}
	}
}

// Host migration and host transfer move the local player to another slot and change who may edit the slots.
static void refreshPlayerCombos(GenOnlineGame *game, Bool isHost)
{
	const Int localSlot = game->getLocalSlotNum();
	if (comboBoxPlayer[0] == nullptr || (localSlot == playerCombosLocalSlot && isHost == playerCombosForHost))
		return;

	playerCombosLocalSlot = localSlot;
	playerCombosForHost = isHost;
	// The service lets any host change the slots past the retail eight of a lobby whose maker held the permission, an older one asks it of each host.
	const Bool mayOpenExtraSlots = lobbyTwelveSlots().value_or(GenOnlineRealtimeBridge::HasPermission(GenOnlineRealtime::PERMISSION_LOBBY_TWELVE_SLOTS));
	for (Int i = 0; i < GenOnlineSetupSlots(); ++i)
	{
		populatePlayerCombo(i, game, FALSE);
		// The name label lies over the combo box and takes its clicks.
		staticTextPlayer[i]->winHide(isHost);
		comboBoxPlayer[i]->winEnable(isHost && i != localSlot && (i < GENONLINE_RETAIL_SLOTS || mayOpenExtraSlots));
		// The retail slot update never disables the AI controls a former host had, so they close here after the host changes.
		if (!isHost && i != localSlot)
		{
			comboBoxColor[i]->winEnable(FALSE);
			comboBoxPlayerTemplate[i]->winEnable(FALSE);
			comboBoxTeam[i]->winEnable(FALSE);
		}
	}
}

static void updateRowButtons(GenOnlineGame *game, Bool isHost)
{
	const Bool extraRows = GenOnlineIsWideSlotCount(GenOnlineOfferedSlotCount(game));
	for (Int i = 0; i < GenOnlineSetupSlots(); ++i)
	{
		GenOnlineGameSlot *slot = game->getGameSpySlot(i);
		// The host always sits in the first slot and nobody can remove the host, so that row has no buttons.
		const Bool hostRow = i == 0;
		// Every other row keeps its buttons so the column never leaves a gap, and only a row the host may act on enables them.
		const Bool usable = isHost && !hostRow && i != game->getLocalSlotNum() && slot != nullptr && slot->isHuman();
		// A button shown in a hidden extra row stays on screen until the next update hides it again.
		const Bool hidden = hostRow || (i >= GENONLINE_RETAIL_SLOTS && !extraRows);
		if (kickButton[i] != nullptr)
		{
			kickButton[i]->winHide(hidden);
			kickButton[i]->winEnable(usable);
		}
		if (banButton[i] != nullptr)
		{
			banButton[i]->winHide(hidden);
			banButton[i]->winEnable(usable);
		}
	}
}

// The 12 row layout is always loaded, the rows past the retail eight show only in a lobby made with 12 slots.
static const Int EXTRA_ROW_WINDOWS = 10;
static Bool s_extraRowsShown = TRUE;
static Bool s_extraRowHidden[MAX_SLOTS][EXTRA_ROW_WINDOWS];

static void resetExtraRows()
{
	s_extraRowsShown = TRUE;
	memset(s_extraRowHidden, 0, sizeof(s_extraRowHidden));
}

static void updateExtraRows(GenOnlineGame *game)
{
	if (game == nullptr || GenOnlineSetupSlots() <= GENONLINE_RETAIL_SLOTS)
	{
		return;
	}
	const Bool show = GenOnlineIsWideSlotCount(GenOnlineOfferedSlotCount(game));

	// Only windows this hid are shown again, so the slot state keeps deciding the rest.
	for (Int i = GENONLINE_RETAIL_SLOTS; i < GenOnlineSetupSlots(); ++i)
	{
		GameWindow *row[EXTRA_ROW_WINDOWS] = { comboBoxPlayer[i], staticTextPlayer[i], comboBoxColor[i], comboBoxPlayerTemplate[i],
			comboBoxTeam[i], genericPingWindow[i], kickButton[i], banButton[i], buttonAccept[i], buttonMapStartPosition[i] };
		for (Int w = 0; w < EXTRA_ROW_WINDOWS; ++w)
		{
			if (row[w] == nullptr)
			{
				continue;
			}
			if (!show && !row[w]->winIsHidden())
			{
				row[w]->winHide(TRUE);
				s_extraRowHidden[i][w] = TRUE;
			}
			else if (show && s_extraRowHidden[i][w])
			{
				row[w]->winHide(FALSE);
				s_extraRowHidden[i][w] = FALSE;
			}
		}
	}

	if (show == s_extraRowsShown || GenOnlineListboxGameSetupChat == nullptr || comboBoxPlayer[0] == nullptr || comboBoxPlayer[1] == nullptr)
	{
		return;
	}
	s_extraRowsShown = show;

	// The chat grows up over the hidden rows by their pitch and shrinks back under them.
	Int x0, y0, x1, y1;
	comboBoxPlayer[0]->winGetScreenPosition(&x0, &y0);
	comboBoxPlayer[1]->winGetScreenPosition(&x1, &y1);
	const Int grow = (y1 - y0) * (GenOnlineSetupSlots() - GENONLINE_RETAIL_SLOTS) * (show ? -1 : 1);
	Int x, y, width, height;
	GenOnlineListboxGameSetupChat->winGetPosition(&x, &y);
	GenOnlineListboxGameSetupChat->winGetSize(&width, &height);
	const Int lastEntry = GadgetListBoxGetNumEntries(GenOnlineListboxGameSetupChat) - 1;
	const Bool atEnd = lastEntry < 0 || GadgetListBoxGetBottomVisibleEntry(GenOnlineListboxGameSetupChat) >= lastEntry;
	GenOnlineListboxGameSetupChat->winSetPosition(x, y - grow);
	GenOnlineListboxGameSetupChat->winSetSize(width, height + grow);
	// The resize keeps the old top entry, so a reader at the end is moved back to the newest line.
	if (atEnd && lastEntry >= 0)
		GadgetListBoxSetBottomVisibleEntry(GenOnlineListboxGameSetupChat, lastEntry);
}

static void removeSlotPlayer(Int slotIndex, Bool ban)
{
	GenOnlineLobbyInterface *pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
	GenOnlineGame *game = pLobbyInterface == nullptr ? nullptr : pLobbyInterface->GetCurrentGame();
	if (game == nullptr || !pLobbyInterface->IsHost() || slotIndex == game->getLocalSlotNum())
		return;

	GenOnlineGameSlot *slot = game->getGameSpySlot(slotIndex);
	if (slot == nullptr || !slot->isHuman())
		return;

	if (ban)
		pLobbyInterface->UpdateCurrentLobby_BanUser(slot->m_userID, slot->getName());
	else
		pLobbyInterface->UpdateCurrentLobby_KickUser(slot->m_userID, slot->getName());
	pLobbyInterface->UpdateCurrentLobby_SetSlotState(slotIndex, SLOT_OPEN);
	slot->setState(SLOT_OPEN);
	game->resetAccepted();
	GenOnlineDisplaySlotList();
}

static void banConfirmed()
{
	GenOnlineLobbyInterface *pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
	GenOnlineGame *game = pLobbyInterface == nullptr ? nullptr : pLobbyInterface->GetCurrentGame();
	if (game == nullptr)
		return;

	for (Int i = 0; i < GenOnlineSetupSlots(); ++i)
	{
		GenOnlineGameSlot *slot = game->getGameSpySlot(i);
		if (slot != nullptr && slot->isHuman() && slot->m_userID == pendingBanUserID)
		{
			removeSlotPlayer(i, TRUE);
			return;
		}
	}
}

static void askKeepOut(Int slotIndex)
{
	GenOnlineLobbyInterface *pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
	GenOnlineGame *game = pLobbyInterface == nullptr ? nullptr : pLobbyInterface->GetCurrentGame();
	GenOnlineGameSlot *slot = game == nullptr ? nullptr : game->getGameSpySlot(slotIndex);
	if (slot == nullptr || !slot->isHuman())
		return;

	pendingBanUserID = slot->m_userID;
	UnicodeString body = TheGameText->FETCH_OR_SUBSTITUTE_FORMAT("GUI:GOSetupKeepOutConfirm", L"Remove %ls and keep them out of this game?", slot->getName().str());
	MessageBoxYesNo(TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOSetupKeepOutTitle", L"Remove and keep out"), body, banConfirmed, nullptr);
}

static int64_t pendingHostUserID = -1;

static void makeHostConfirmed()
{
	GenOnlineLobbyInterface *pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
	if (pLobbyInterface == nullptr || !pLobbyInterface->IsHost() || pendingHostUserID == -1)
		return;
	pLobbyInterface->UpdateCurrentLobby_TransferHost(pendingHostUserID);
	pendingHostUserID = -1;
}

static void askMakeHost(Int slotIndex)
{
	GenOnlineLobbyInterface *pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
	GenOnlineGame *game = pLobbyInterface == nullptr ? nullptr : pLobbyInterface->GetCurrentGame();
	GenOnlineGameSlot *slot = game == nullptr ? nullptr : game->getGameSpySlot(slotIndex);
	if (slot == nullptr || !slot->isHuman())
		return;

	pendingHostUserID = slot->m_userID;
	UnicodeString body = TheGameText->FETCH_OR_SUBSTITUTE_FORMAT("GUI:GOSetupMakeHostConfirm", L"Make %ls the host of this game? Only the new host can give it back.", slot->getName().str());
	MessageBoxYesNo(TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOSetupMakeHostTitle", L"Make Host"), body, makeHostConfirmed, nullptr);
}

static GameWindow *removeMenu = nullptr;
static Int removeMenuSlot = -1;

static void closeRemoveMenu()
{
	if (removeMenu == nullptr)
		return;
	WindowLayout *layout = removeMenu->winGetLayout();
	removeMenu = nullptr;
	removeMenuSlot = -1;
	if (layout != nullptr)
	{
		layout->destroyWindows();
		deleteInstance(layout);
	}
}

static WindowMsgHandledType removeMenuSystem(GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2)
{
	switch (msg)
	{
		case GWM_DESTROY:
			if (removeMenu == window)
			{
				removeMenu = nullptr;
				removeMenuSlot = -1;
			}
			return MSG_HANDLED;
		case GGM_CLOSE:
			closeRemoveMenu();
			return MSG_HANDLED;
		case GBM_SELECTED:
		{
			const Int controlID = ((GameWindow *)mData1)->winGetWindowId();
			const Int slot = removeMenuSlot;
			closeRemoveMenu();
			if (controlID == (Int)NAMEKEY("RCRemoveMenu.wnd:ButtonRemove"))
				removeSlotPlayer(slot, FALSE);
			else if (controlID == (Int)NAMEKEY("RCRemoveMenu.wnd:ButtonBan"))
				askKeepOut(slot);
			else if (controlID == (Int)NAMEKEY("RCRemoveMenu.wnd:ButtonMakeHost"))
				askMakeHost(slot);
			return MSG_HANDLED;
		}
	}
	return MSG_IGNORED;
}

Bool GenOnlineGameSetupRemoveMenuPlayer(GameWindow *menu, int64_t *user, UnicodeString *name)
{
	if (menu == nullptr || menu != removeMenu)
	{
		return FALSE;
	}
	GenOnlineLobbyInterface *pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
	GenOnlineGame *game = pLobbyInterface == nullptr ? nullptr : pLobbyInterface->GetCurrentGame();
	GenOnlineGameSlot *slot = game == nullptr ? nullptr : game->getGameSpySlot(removeMenuSlot);
	if (slot == nullptr || !slot->isHuman() || slot->m_userID <= 0)
	{
		return FALSE;
	}
	*user = slot->m_userID;
	*name = slot->getName();
	return TRUE;
}

// The menu of the remove options opens under the menu segment, its right edge on the right edge of the split button.
static void openRemoveMenu(Int slotIndex, Int right, Int top)
{
	closeRemoveMenu();
	WindowLayout *layout = TheWindowManager->winCreateLayout("Menus/GenOnlineRCRemoveMenu.wnd");
	if (layout == nullptr)
		return;
	GameWindow *menuWindow = layout->getFirstWindow();
	if (menuWindow == nullptr)
	{
		layout->destroyWindows();
		deleteInstance(layout);
		return;
	}
	menuWindow->winSetSystemFunc(removeMenuSystem);
	if (GameWindow *makeHost = TheWindowManager->winGetWindowFromId(menuWindow, NAMEKEY("RCRemoveMenu.wnd:ButtonMakeHost")))
		GadgetButtonSetText(makeHost, TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOSetupMakeHost", L"Make host"));
	if (GameWindow *remove = TheWindowManager->winGetWindowFromId(menuWindow, NAMEKEY("RCRemoveMenu.wnd:ButtonRemove")))
		GadgetButtonSetText(remove, TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOSetupRemove", L"Remove"));
	if (GameWindow *keepOut = TheWindowManager->winGetWindowFromId(menuWindow, NAMEKEY("RCRemoveMenu.wnd:ButtonBan")))
		GadgetButtonSetText(keepOut, TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOSetupRemoveKeepOut", L"Remove and keep out"));
	GenOnlineStyleContextMenu(menuWindow, UnicodeString::TheEmptyString);

	Int width, height;
	menuWindow->winGetSize(&width, &height);
	const Int left = (std::max)(0, (std::min)(right - width, (Int)TheDisplay->getWidth() - width));
	menuWindow->winSetPosition(left, (std::min)(top, (Int)TheDisplay->getHeight() - height));
	menuWindow->winBringToTop();
	menuWindow->winHide(FALSE);
	removeMenu = menuWindow;
	removeMenuSlot = slotIndex;
	TheWindowManager->winSetLoneWindow(menuWindow);
}

static Bool handleRowButton(Int controlID)
{
	for (Int i = 0; i < GenOnlineSetupSlots(); ++i)
	{
		if (controlID == kickButtonID[i])
		{
			removeSlotPlayer(i, FALSE);
			return TRUE;
		}
		if (controlID == banButtonID[i])
		{
			Int x, y, width, height;
			banButton[i]->winGetScreenPosition(&x, &y);
			banButton[i]->winGetSize(&width, &height);
			openRemoveMenu(i, x + width, y + height);
			return TRUE;
		}
	}
	return FALSE;
}

void GenOnlineDisplaySlotList(void)
{

    GenOnlineLobbyInterface* pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
    GenOnlineGame* game = pLobbyInterface == nullptr ? nullptr : pLobbyInterface->GetCurrentGame();
    if (pLobbyInterface == nullptr || game == nullptr || !game->isInGame())
        return;

    DEBUG_ASSERTCRASH(!game->getConstSlot(0)->isOpen(), ("Open host!"));

    refreshPlayerCombos(game, pLobbyInterface->IsHost());
    UpdateSlotList(game, comboBoxPlayer, comboBoxColor,
        comboBoxPlayerTemplate, comboBoxTeam, buttonAccept, buttonStart, buttonMapStartPosition);
    savePendingChoices(game, pLobbyInterface);

    // GenOnline @feature arcticdolphin 22/11/2026 The frame of the icon cell shows who is ready, so the accept markers stay hidden.
    for (Int i = 0; i < GenOnlineSetupSlots(); ++i)
    {
        if (buttonAccept[i] != nullptr)
        {
            buttonAccept[i]->winHide(TRUE);
        }
    }
    updateRowButtons(game, pLobbyInterface->IsHost());

    GenOnlineDisplayGameOptions();

    for (Int i = 0; i < GenOnlineSetupSlots(); ++i)
    {
        GenOnlineGameSlot* slot = game->getGameSpySlot(i);
        if (slot && slot->isHuman())
        {
            // Determine friends and blocked players in lobby setup and highlight them
            Color nameColor = GameSpyColor[GSCOLOR_PLAYER_NORMAL];
            GenOnlineSocialInterface* pSocialInterface = GenOnlineServicesManager::GetInterface<GenOnlineSocialInterface>();

            if (pSocialInterface != nullptr && pSocialInterface->IsUserFriend(slot->m_userID))
            {
                nameColor = GameSpyColor[GSCOLOR_PLAYER_BUDDY];
            }

            else if (pSocialInterface != nullptr && pSocialInterface->IsUserIgnored(slot->m_userID))
            {
                nameColor = GameSpyColor[GSCOLOR_PLAYER_IGNORED];
            }

            if (comboBoxPlayer[i])
            {
                GadgetTextEntrySetTextColor(GadgetComboBoxGetEditBox(comboBoxPlayer[i]), nameColor);

                // The slot name reads like the room list: the role box, the clan tag and the name.
                GenOnlineChatLineParts name;
                name.role = UnicodeString(from_utf8(GenOnlineRealtime::RoleTagText(GenOnlineRealtimeBridge::BadgeTag(GenOnlineRealtimeBridge::BadgesOf(slot->m_userID)))).c_str());
                name.roleColor = nameColor;
                GenOnlineRoleColor(slot->m_userID, &name.roleColor);
                name.clan = UnicodeString(from_utf8(GenOnlineRealtimeBridge::ClanTagOf(slot->m_userID)).c_str());
                name.name = slot->getName();
                name.nameColor = nameColor;
                // The name tag shows only when another player in the game has the same name.
                for (Int j = 0; j < GenOnlineSetupSlots(); ++j)
                {
                    GenOnlineGameSlot* other = game->getGameSpySlot(j);
                    if (j != i && other != nullptr && other->isHuman() && other->getName().compareNoCase(slot->getName()) == 0)
                    {
                        name.tag = GenOnlineTagText(slot->m_userID);
                        break;
                    }
                }
                name.dimColor = GOUIColor(GOUICOLOR_MUTED, GameMakeColor(154, 163, 199, 255));
                const UnicodeString styled = GenOnlineChatName(name);
                if (styled.compare(GadgetComboBoxGetText(comboBoxPlayer[i])) != 0)
                {
                    GadgetComboBoxSetText(comboBoxPlayer[i], styled);
                }
            }
        }
    }

    WOLRefreshConnectionIndicators();
}

//-------------------------------------------------------------------------------------------------
/** Initialize the Gadgets Options Menu */
//-------------------------------------------------------------------------------------------------
void GenOnlineInitGameGadgets()
{
	ClearGSMessageBoxes();

	GenOnlineLobbyInterface* pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
	GenOnlineGame* theGameInfo = pLobbyInterface == nullptr ? nullptr : pLobbyInterface->GetCurrentGame();

	if (theGameInfo == nullptr || pLobbyInterface == nullptr)
	{
		return;
	}

	for (Int i = 0; i < GenOnlineSetupSlots(); ++i)
		connectionIndicatorState[i] = CONNECTION_INDICATOR_CONNECTING;

	//Initialize the gadget IDs
	parentWOLGameSetupID = TheNameKeyGenerator->nameToKey( "GameSpyGameOptionsMenu.wnd:GameSpyGameOptionsMenuParent" );
	buttonBackID = TheNameKeyGenerator->nameToKey( "GameSpyGameOptionsMenu.wnd:ButtonBack" );
	buttonStartID = TheNameKeyGenerator->nameToKey( "GameSpyGameOptionsMenu.wnd:ButtonStart" );
	textEntryChatID = TheNameKeyGenerator->nameToKey( "GameSpyGameOptionsMenu.wnd:TextEntryChat" );
	textEntryMapDisplayID = TheNameKeyGenerator->nameToKey( "GameSpyGameOptionsMenu.wnd:TextEntryMapDisplay" );
	GenOnlineListboxGameSetupChatID = TheNameKeyGenerator->nameToKey( "GameSpyGameOptionsMenu.wnd:ListboxChatWindowGameSpyGameSetup" );
	buttonChatID = TheNameKeyGenerator->nameToKey( "GameSpyGameOptionsMenu.wnd:ButtonEmote" ); // TODO Rename ButtonEmote to ButtonChat in .wnd file
	buttonSelectMapID = TheNameKeyGenerator->nameToKey( "GameSpyGameOptionsMenu.wnd:ButtonSelectMap" );
	checkBoxUseStatsID = TheNameKeyGenerator->nameToKey( "GameSpyGameOptionsMenu.wnd:CheckBoxUseStats" );
	windowMapID = TheNameKeyGenerator->nameToKey( "GameSpyGameOptionsMenu.wnd:MapWindow" );
  checkBoxLimitSuperweaponsID = TheNameKeyGenerator->nameToKey("GameSpyGameOptionsMenu.wnd:CheckboxLimitSuperweapons");
  comboBoxStartingCashID = TheNameKeyGenerator->nameToKey("GameSpyGameOptionsMenu.wnd:ComboBoxStartingCash");
  checkBoxLimitArmiesID = TheNameKeyGenerator->nameToKey("GameSpyGameOptionsMenu.wnd:CheckBoxLimitArmies");
	windowMapSelectMapID = TheNameKeyGenerator->nameToKey("WOLMapSelectMenu.wnd:WinMapPreview");

	NameKeyType staticTextTitleID = NAMEKEY("GameSpyGameOptionsMenu.wnd:StaticTextGameName");

	// Initialize the pointers to our gadgets
	parentWOLGameSetup = TheWindowManager->winGetWindowFromId( nullptr, parentWOLGameSetupID );
	buttonChat = TheWindowManager->winGetWindowFromId( parentWOLGameSetup,buttonChatID  );
	buttonSelectMap = TheWindowManager->winGetWindowFromId( parentWOLGameSetup,buttonSelectMapID  );
	s_selectMapLabel = buttonSelectMap != nullptr ? buttonSelectMap->winGetText() : UnicodeString::TheEmptyString;
	s_shownSuggestSeconds = -1;
	checkBoxUseStats = TheWindowManager->winGetWindowFromId( parentWOLGameSetup, checkBoxUseStatsID );
	buttonStart = TheWindowManager->winGetWindowFromId( parentWOLGameSetup,buttonStartID  );
	if (buttonStart != nullptr)
		buttonStart->winSetTooltipFunc(StartButtonTooltip);
	// The ready button stays pressed while the client is ready, and the layout has no art for pressed without the mouse over it.
	if (buttonStart != nullptr)
	{
		GadgetButtonSetLeftEnabledSelectedImage(buttonStart, GadgetButtonGetLeftHiliteSelectedImage(buttonStart));
		GadgetButtonSetMiddleEnabledSelectedImage(buttonStart, GadgetButtonGetMiddleHiliteSelectedImage(buttonStart));
		GadgetButtonSetRightEnabledSelectedImage(buttonStart, GadgetButtonGetRightHiliteSelectedImage(buttonStart));
	}
	buttonBack = TheWindowManager->winGetWindowFromId( parentWOLGameSetup,  buttonBackID);
	GenOnlineListboxGameSetupChat = TheWindowManager->winGetWindowFromId( parentWOLGameSetup, GenOnlineListboxGameSetupChatID );
	resetExtraRows();
	textEntryChat = TheWindowManager->winGetWindowFromId( parentWOLGameSetup, textEntryChatID );
	textEntryMapDisplay = TheWindowManager->winGetWindowFromId( parentWOLGameSetup, textEntryMapDisplayID );
	windowMap = TheWindowManager->winGetWindowFromId( parentWOLGameSetup,windowMapID  );
	SetListBoxRowAnimMode(GenOnlineListboxGameSetupChat, LIST_ROW_ANIM_SLOT);
	if (GenOnlineListboxGameSetupChat != nullptr)
	{
		GenOnlineListboxGameSetupChat->winSetTooltipFunc(chatTranslationTooltip);
		if (GenOnlineListboxGameSetupChat->winGetDrawFunc() != drawSetupChat)
		{
			s_setupChatDraw = GenOnlineListboxGameSetupChat->winGetDrawFunc();
			GenOnlineListboxGameSetupChat->winSetDrawFunc(drawSetupChat);
		}
	}
  DEBUG_ASSERTCRASH(windowMap, ("Could not find the parentWOLGameSetup.wnd:MapWindow" ));

  checkBoxLimitSuperweapons = TheWindowManager->winGetWindowFromId( parentWOLGameSetup, checkBoxLimitSuperweaponsID );
  DEBUG_ASSERTCRASH(windowMap, ("Could not find the GameSpyGameOptionsMenu.wnd:CheckboxLimitSuperweapons" ));
  comboBoxStartingCash = TheWindowManager->winGetWindowFromId( parentWOLGameSetup, comboBoxStartingCashID );
  DEBUG_ASSERTCRASH(windowMap, ("Could not find the GameSpyGameOptionsMenu.wnd:ComboBoxStartingCash" ));

  checkBoxLimitArmies = TheWindowManager->winGetWindowFromId( parentWOLGameSetup, checkBoxLimitArmiesID );
  DEBUG_ASSERTCRASH(windowMap, ("Could not find the GameSpyGameOptionsMenu.wnd:CheckBoxLimitArmies" ));
  setupStartingCashField();
  showStartingCash(theGameInfo->getStartingCash().countMoney());
#if !RTS_ZEROHOUR
  // Generals has no superweapon limits or armies to limit, so these controls stay hidden. Its starting cash choices come from the GenOnline data.
  checkBoxLimitSuperweapons->winHide( TRUE );
  checkBoxLimitArmies->winHide( TRUE );
#endif

  // The host changes Limit Armies in the lobby, the enables follow the lobby state.
  checkBoxLimitArmies->winEnable( false );
  // Ditto use stats
  checkBoxUseStats->winEnable( false );
  checkBoxUseStats->winHide( TRUE );

  Int isUsingStats = theGameInfo->getUseStats();

	
  GadgetCheckBoxSetChecked(checkBoxUseStats, isUsingStats );
  GadgetCheckBoxSetText(checkBoxUseStats, TheGameText->FETCH_OR_SUBSTITUTE("GUI:UseStats", L"Record Stats"));
  checkBoxUseStats->winSetTooltip( GenOnlineUseStatsTooltip( isUsingStats ) );

  if (!pLobbyInterface->CanChangeLobbySettings())
  {
    checkBoxLimitSuperweapons->winEnable( false );
    comboBoxStartingCash->winEnable( false );
		NameKeyType labelID = TheNameKeyGenerator->nameToKey("GameSpyGameOptionsMenu.wnd:StartingCashLabel");
		TheWindowManager->winGetWindowFromId(parentWOLGameSetup, labelID)->winEnable( FALSE );
  }
  else
  {
	  checkBoxLimitSuperweapons->winEnable(true);
	  comboBoxStartingCash->winEnable(true);
  }


#if !defined(GENONLINE_ALLOW_ALL_SETTINGS_FOR_STATS_MATCHES)
	if (isUsingStats)
	{
		// Recorded stats games can never limit superweapons, limit armies, or have inflated starting cash.
		// This should probably be enforced at the gamespy level as well, to prevent expoits.
		checkBoxLimitSuperweapons->winEnable( FALSE );
		comboBoxStartingCash->winEnable( FALSE );
		checkBoxLimitArmies->winEnable( FALSE );
		NameKeyType labelID = TheNameKeyGenerator->nameToKey("GameSpyGameOptionsMenu.wnd:StartingCashLabel");
		TheWindowManager->winGetWindowFromId(parentWOLGameSetup, labelID)->winEnable( FALSE );
	}
#endif

	windowMap->winSetTooltipFunc(MapSelectorTooltip);
	if (windowMap->winGetDrawFunc() != drawSetupMapWindow)
	{
		s_setupMapWindowDraw = windowMap->winGetDrawFunc();
		windowMap->winSetDrawFunc(drawSetupMapWindow);
	}

	staticTextGameName = TheWindowManager->winGetWindowFromId( parentWOLGameSetup, staticTextTitleID );
	if (staticTextGameName)
	{
		GadgetStaticTextSetText(staticTextGameName, theGameInfo->getGameName());
	}

	// GenOnline @feature arcticdolphin 22/11/2026 The Game panel header and its info block replace the title shield.
	{
		const EAnticheatKind kind = ParseAnticheatKind(pLobbyInterface->GetCurrentLobby().anticheat);
		const Image *shieldImage = kind == EAnticheatKind::Eac ? TheMappedImageCollection->findImageByName(AnticheatKindImageName(kind, false)) : nullptr;
		iconCellShield = shieldImage;
		auto findInfo = [](const char *name)
		{
			AsciiString full;
			full.format("GameSpyGameOptionsMenu.wnd:%s", name);
			return TheWindowManager->winGetWindowFromId(parentWOLGameSetup, TheNameKeyGenerator->nameToKey(full));
		};
		auto setInfo = [](GameWindow *window, const UnicodeString &text)
		{
			if (window != nullptr)
			{
				GadgetStaticTextSetText(window, text);
			}
		};
		setInfo(findInfo("StaticTextMapPreview"), TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlineSetupGame", L"Game"));
		// The field labels take the heading style too, so every label on the screen reads alike.
		for (const char *heading : { "StaticTextPlayers", "StaticTextColor", "StaticTextFaction", "StaticTextTeam", "StaticTextMapPreview", "StartingCashLabel" })
		{
			GenOnlineMakeKitSectionLabel(findInfo(heading));
		}
		// The field labels sit over the left edge of their field like the other labels of the panel.
		GameWindow *startingCashLabel = findInfo("StartingCashLabel");
		TextData *startingCashData = startingCashLabel != nullptr ? (TextData *)startingCashLabel->winGetUserData() : nullptr;
		if (startingCashData != nullptr)
		{
			startingCashData->centered = FALSE;
		}
		listboxInfo = findInfo("ListboxInfo");
		if (listboxInfo != nullptr && GadgetListBoxGetNumEntries(listboxInfo) == 0)
		{
			const Color labelColor = GOUIColor(GOUICOLOR_MUTED, GameMakeColor(154, 163, 199, 255));
			const Color valueColor = GameMakeColor(254, 254, 254, 255);
			GadgetListBoxAddEntryText(listboxInfo, TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlineSetupStats", L"Stats"), labelColor, -1, INFO_COLUMN_LABEL);
			setStatsInfo(theGameInfo->getUseStats());
			const Int anticheatRow = GadgetListBoxAddEntryText(listboxInfo, TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlineSetupAnticheat", L"Anti-cheat"), labelColor, -1, INFO_COLUMN_LABEL);
			if (shieldImage != nullptr)
			{
				GadgetListBoxAddEntryImage(listboxInfo, shieldImage, anticheatRow, INFO_COLUMN_ICON, GameWindowManager::winScaleLayoutSize(INFO_ICON_EXTENT), GameWindowManager::winScaleLayoutSize(INFO_ICON_EXTENT));
			}
			setInfoCell(anticheatRow, INFO_COLUMN_VALUE, kind == EAnticheatKind::Eac ? AnticheatKindText(kind) : UnicodeString(L"Not required"), valueColor);
		}
	}

	initCameraHeight();

	if (!theGameInfo)
	{
		DEBUG_CRASH(("No staging room!"));
		return;
	}

	for (Int i = 0; i < GenOnlineSetupSlots(); i++)
	{
		AsciiString tmpString;
		tmpString.format("GameSpyGameOptionsMenu.wnd:ComboBoxPlayer%d", i);
		comboBoxPlayerID[i] = TheNameKeyGenerator->nameToKey( tmpString );
		comboBoxPlayer[i] = TheWindowManager->winGetWindowFromId( parentWOLGameSetup, comboBoxPlayerID[i] );
		GadgetComboBoxReset(comboBoxPlayer[i]);
		comboBoxPlayer[i]->winSetTooltipFunc(playerTooltip);
		// The host slot combo box is disabled and takes no input, so its parts carry the player card themselves.
		GadgetComboBoxGetEditBox(comboBoxPlayer[i])->winSetTooltipFunc(playerTooltip);
		GadgetComboBoxGetDropDownButton(comboBoxPlayer[i])->winSetTooltipFunc(playerTooltip);

		tmpString.format("GameSpyGameOptionsMenu.wnd:StaticTextPlayer%d", i);
		staticTextPlayerID[i] = TheNameKeyGenerator->nameToKey( tmpString );
		staticTextPlayer[i] = TheWindowManager->winGetWindowFromId( parentWOLGameSetup, staticTextPlayerID[i] );
		staticTextPlayer[i]->winSetTooltipFunc(playerTooltip);
		
		bool bIsHost = pLobbyInterface->IsHost();
		if (bIsHost)
			staticTextPlayer[i]->winHide(TRUE);

		populatePlayerCombo(i, theGameInfo, TRUE);

		tmpString.format("GameSpyGameOptionsMenu.wnd:ComboBoxColor%d", i);
		comboBoxColorID[i] = TheNameKeyGenerator->nameToKey( tmpString );
		comboBoxColor[i] = TheWindowManager->winGetWindowFromId( parentWOLGameSetup, comboBoxColorID[i] );
		DEBUG_ASSERTCRASH(comboBoxColor[i], ("Could not find the comboBoxColor[%d]",i ));

		PopulateColorComboBox(i, comboBoxColor, theGameInfo);
		GadgetComboBoxSetSelectedPos(comboBoxColor[i], 0);

		tmpString.format("GameSpyGameOptionsMenu.wnd:ComboBoxPlayerTemplate%d", i);
		comboBoxPlayerTemplateID[i] = TheNameKeyGenerator->nameToKey( tmpString );
		comboBoxPlayerTemplate[i] = TheWindowManager->winGetWindowFromId( parentWOLGameSetup, comboBoxPlayerTemplateID[i] );
		DEBUG_ASSERTCRASH(comboBoxPlayerTemplate[i], ("Could not find the comboBoxPlayerTemplate[%d]",i ));

		// add tooltips to the player template combobox and listbox
		comboBoxPlayerTemplate[i]->winSetTooltipFunc(playerTemplateComboBoxTooltip);
		GadgetComboBoxGetListBox(comboBoxPlayerTemplate[i])->winSetTooltipFunc(playerTemplateListBoxTooltip);

		tmpString.format("GameSpyGameOptionsMenu.wnd:ComboBoxTeam%d", i);
		comboBoxTeamID[i] = TheNameKeyGenerator->nameToKey( tmpString );
		comboBoxTeam[i] = TheWindowManager->winGetWindowFromId( parentWOLGameSetup, comboBoxTeamID[i] );
		DEBUG_ASSERTCRASH(comboBoxTeam[i], ("Could not find the comboBoxTeam[%d]",i ));

		PopulateTeamComboBox(i, comboBoxTeam, theGameInfo);

		tmpString.format("GameSpyGameOptionsMenu.wnd:ButtonAccept%d", i);
		buttonAcceptID[i] = TheNameKeyGenerator->nameToKey( tmpString );
		buttonAccept[i] = TheWindowManager->winGetWindowFromId( parentWOLGameSetup, buttonAcceptID[i] );
		DEBUG_ASSERTCRASH(buttonAccept[i], ("Could not find the buttonAccept[%d]",i ));
		buttonAccept[i]->winSetTooltipFunc(GenOnlineGameAcceptTooltip);

		tmpString.format("GameSpyGameOptionsMenu.wnd:GenericPing%d", i);
		genericPingWindowID[i] = TheNameKeyGenerator->nameToKey( tmpString );
		genericPingWindow[i] = TheWindowManager->winGetWindowFromId( parentWOLGameSetup, genericPingWindowID[i] );
		DEBUG_ASSERTCRASH(genericPingWindow[i], ("Could not find the genericPingWindow[%d]",i ));
		genericPingWindow[i]->winSetTooltipFunc(GenOnlinePingTooltip);
		genericPingWindow[i]->winSetDrawFunc(WOLConnectionIndicatorDraw);
		// The heading of the player column moves with the first row, so its text keeps the inset of the other headings.
		packIconCell(genericPingWindow[i], comboBoxPlayer[i], staticTextPlayer[i],
			i == 0 ? TheWindowManager->winGetWindowFromId(parentWOLGameSetup, TheNameKeyGenerator->nameToKey("GameSpyGameOptionsMenu.wnd:StaticTextPlayers")) : nullptr);

		tmpString.format("GameSpyGameOptionsMenu.wnd:ButtonKick%d", i);
		kickButtonID[i] = TheNameKeyGenerator->nameToKey( tmpString );
		kickButton[i] = TheWindowManager->winGetWindowFromId( parentWOLGameSetup, kickButtonID[i] );
		// A layout from an older or overriding data file can lack the row buttons, and the rows then work without them.
		if (kickButton[i] != nullptr)
		{
			kickButton[i]->winSetTooltipFunc(RowButtonTooltip);
			kickButton[i]->winSetDrawFunc(RowButtonDraw);
			kickButton[i]->winHide(TRUE);
		}

		tmpString.format("GameSpyGameOptionsMenu.wnd:ButtonBan%d", i);
		banButtonID[i] = TheNameKeyGenerator->nameToKey( tmpString );
		banButton[i] = TheWindowManager->winGetWindowFromId( parentWOLGameSetup, banButtonID[i] );
		// A layout from an older or overriding data file can lack the row buttons, and the rows then work without them.
		if (banButton[i] != nullptr)
		{
			banButton[i]->winSetTooltipFunc(RowButtonTooltip);
			banButton[i]->winSetDrawFunc(RowButtonDraw);
			banButton[i]->winHide(TRUE);
		}

		tmpString.format("GameSpyGameOptionsMenu.wnd:ButtonMapStartPosition%d", i);
		buttonMapStartPositionID[i] = TheNameKeyGenerator->nameToKey( tmpString );
		buttonMapStartPosition[i] = TheWindowManager->winGetWindowFromId( parentWOLGameSetup, buttonMapStartPositionID[i] );
		DEBUG_ASSERTCRASH(buttonMapStartPosition[i], ("Could not find the ButtonMapStartPosition[%d]",i ));

//		if (buttonStartPosition[i])
//			buttonStartPosition[i]->winHide(TRUE);

		if(i !=0 && buttonAccept[i])
			buttonAccept[i]->winHide(TRUE);
	}
	playerCombosLocalSlot = theGameInfo->getLocalSlotNum();
	playerCombosForHost = pLobbyInterface->IsHost();

	if( buttonAccept[0] )
		buttonAccept[0]->winEnable(TRUE);

	if (buttonBack != NULL)
	{
		buttonBack->winEnable(TRUE);
	}
		//GadgetButtonSetEnabledColor(buttonAccept[0], GameSpyColor[GSCOLOR_ACCEPT_TRUE]);

	for (Int i = 0; i < GenOnlineSetupSlots(); i++)
	{
		PopulatePlayerTemplateComboBox(i, comboBoxPlayerTemplate, theGameInfo, theGameInfo->getAllowObservers());

		// Make sure selections are up to date on all machines
		handlePlayerTemplateSelection(i, true);
	}
	s_armyListsObservers = theGameInfo->getAllowObservers() ? 1 : 0;
}

void GenOnlineDeinitGameGadgets()
{
	// The layout destroys these windows.
	listboxInfo = nullptr;
	iconCellShield = nullptr;
	buttonEditLobby = nullptr;
	staticTextGameName = nullptr;
	s_armyListsObservers = -1;
	s_settingsSeen.valid = FALSE;
	s_pendingColor.pending = FALSE;
	s_pendingFaction.pending = FALSE;
	s_observerRestoreDone = FALSE;
	s_pendingMap.clear();
	cameraHeightLabel = nullptr;
	textEntryCameraHeight = nullptr;
	checkBoxAllowObservers = nullptr;
	parentWOLGameSetup = nullptr;
	buttonChat = nullptr;
	buttonSelectMap = nullptr;
	buttonStart = nullptr;
	buttonBack = nullptr;
	GenOnlineListboxGameSetupChat = nullptr;
	textEntryChat = nullptr;
	textEntryMapDisplay = nullptr;
	if (windowMap)
	{
		windowMap->winSetUserData(NULL);
		windowMap = NULL;
	}
	checkBoxUseStats = NULL;
  checkBoxLimitSuperweapons = NULL;
  comboBoxStartingCash = NULL;

//	GameWindow *staticTextTitle = NULL;
	// The game is already reset to 8 slots here, so every row of a 12 row layout is cleared.
	for (Int i = 0; i < MAX_SLOTS; i++)
	{
		comboBoxPlayer[i] = NULL;
		staticTextPlayer[i] = NULL;
		comboBoxColor[i] = NULL;
		comboBoxPlayerTemplate[i] = NULL;
		comboBoxTeam[i] = NULL;
		buttonAccept[i] = NULL;
//		buttonStartPosition[i] = NULL;
		buttonMapStartPosition[i] = NULL;
		genericPingWindow[i] = NULL;
		kickButton[i] = NULL;
		banButton[i] = NULL;
	}
}

static Bool initDone = false;
UnsignedInt GenOnlineLastSlotlistTime = 0;
UnsignedInt GenOnlineGameSetupEnterTime = 0;
Bool GenOnlineInitialAcceptEnable = FALSE;

// A lobby chat line keeps its key as item data, so a MessageDelete can find it and show a placeholder.
static void AddLobbyChatMessageLine(UnicodeString strMessage, Color color, uint32_t key)
{
	// GenOnline @bugfix arcticdolphin 22/11/2026 A word wider than the chat list is broken so the line wraps fully.
	const Int row = GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, GenOnlineChatListText(GenOnlineListboxGameSetupChat, strMessage), color, -1, -1);
	if (row >= 0)
	{
		GadgetListBoxSetItemData(GenOnlineListboxGameSetupChat, reinterpret_cast<void*>(static_cast<uintptr_t>(key)), row, 0);
	}
}

static void ReplaceLobbyChatMessageLine(UnicodeString strMessage, Color color, uint32_t key)
{
	GenOnlineReplaceChatRow(GenOnlineListboxGameSetupChat, key, strMessage, color);
}

static void AddOlderLobbyChatLine(UnicodeString strMessage, Color color, uint32_t key, int row)
{
	GenOnlineInsertOlderChatRow(GenOnlineListboxGameSetupChat, strMessage, color, key, row);
}

//-------------------------------------------------------------------------------------------------
/** Initialize the Lan Game Options Menu */
//-------------------------------------------------------------------------------------------------
static Bool s_gameSetupMenuOpen = FALSE;

void GenOnlineGameSetupMenuInit( WindowLayout *layout, void *userData )
{
	s_gameSetupMenuOpen = TRUE;
	GenOnlineLobbyInterface* pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
	if (pLobbyInterface == nullptr)
	{
		return;
	}

	if (TheGenOnlineGame != nullptr)
	{
		TheGenOnlineGame->SetStartPhase(EStartPhase::Idle);
	}

	// register for chat events
	pLobbyInterface->RegisterForChatCallback([](UnicodeString strMessage, Color color)
		{
			GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, GenOnlineChatListText(GenOnlineListboxGameSetupChat, strMessage), color, -1, -1);
		});
	pLobbyInterface->RegisterForChatMessageCallbacks(AddLobbyChatMessageLine, ReplaceLobbyChatMessageLine, AddOlderLobbyChatLine);

	// cannot connect to the lobby we joined
	pLobbyInterface->RegisterForCannotConnectToLobbyCallback([](void)
		{
			auto* lobby = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
			if (lobby != nullptr && lobby->GetCurrentLobby().lobby_type == ELobbyType::CustomGame)
			{
				GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, TheGameText->FETCH_OR_SUBSTITUTE("GO:ConnectionFailedRetry", L"Could not connect to every player. Select Retry connections."), GOUIColor(GOUICOLOR_ERROR, GameMakeColor(255, 0, 0, 255)), -1, -1);
				return;
			}

			if (TheNetwork != NULL) {
				delete TheNetwork;
				TheNetwork = NULL;
			}
			GSMessageBoxOk(TheGameText->fetch("GUI:Error"), TheGameText->FETCH_OR_SUBSTITUTE("GO:ConnectionFailedLeft", L"Could not connect to every player, so you left the lobby."));

			GenOnlinePopBackToLobby();
		});

	// connection events (for debug really)
	NetworkMesh* pMesh = GenOnlineServicesManager::GetNetworkMesh();
	if (pMesh != nullptr)
	{
		pMesh->RegisterForConnectionEvents([](int64_t userID, std::wstring strDisplayName, PlayerConnection* connection)
			{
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
				if (connState == EConnectionState::CONNECTED_DIRECT || connState == EConnectionState::CONNECTION_DISCONNECTED)
				{
					//strConnectionMessage.format(L"Connection state to %s changed to: %hs (mechanism: %hs | protocol: %hs)", strDisplayName.c_str(), strState.c_str(), strConnectionType.c_str(), connection->IsIPV4() ? "IPv4" : "IPv6");
				}
				else
				{
#if !defined(_DEBUG)
					if (connState == EConnectionState::CONNECTION_FAILED)
					{
#endif
						if (connState == EConnectionState::CONNECTION_FAILED)
						{
							strConnectionMessage = TheGameText->FETCH_OR_SUBSTITUTE_FORMAT("GO:ConnectionToPlayerFailed", L"Connection: Could not connect to %ls. Select Retry connections if it stays that way.", strDisplayName.c_str());
						}
						else
						{
							strConnectionMessage.format(L"Connection: %ls is %hs.", strDisplayName.c_str(), strState.c_str());
						}
						const Color connectionColor = connState == EConnectionState::CONNECTION_FAILED
							? GOUIColor(GOUICOLOR_ERROR, GameMakeColor(255, 0, 0, 255))
							: GOUIColor(GOUICOLOR_MUTED, GameMakeColor(192, 192, 192, 255));
						GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, strConnectionMessage, connectionColor, -1, -1);

#if !defined(_DEBUG)
					}
#endif
				}

				// update UI
				GenOnlineDisplaySlotList();
			});
	}

	// player doesnt have map events
	pLobbyInterface->RegisterForPlayerDoesntHaveMapCallback([](LobbyMemberEntry lobbyMember)
		{
			// tell the host the user doesn't have the map
			UnicodeString mapDisplayName;
			const MapMetaData* mapData = TheMapCache->findMap(TheGenOnlineGame->getMap());
			Bool willTransfer = TRUE;
			if (mapData)
			{
				mapDisplayName.format(L"%ls", mapData->m_displayName.str());
				willTransfer = !mapData->m_isOfficial;
			}
			else
			{
				// GenOnline @bugfix arcticdolphin 09/11/2026 The map name hides the folders of the user.
				mapDisplayName = getMapNameFromPath(TheGenOnlineGame->getMap());
				willTransfer = WouldMapTransfer(TheGenOnlineGame->getMap());
			}

			UnicodeString strDisplayName(from_utf8(lobbyMember.display_name).c_str());

			UnicodeString text;
			if (willTransfer)
				text.format(TheGameText->fetch("GUI:PlayerNoMapWillTransfer"), strDisplayName.str(), mapDisplayName.str());
			else
				text.format(TheGameText->fetch("GUI:PlayerNoMap"), strDisplayName.str(), mapDisplayName.str());
			GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, text, GameSpyColor[GSCOLOR_DEFAULT], -1, -1);
		});

	

	// register for roster events
	pLobbyInterface->RegisterForRosterNeedsRefreshCallback([]()
		{
			GenOnlineDisplaySlotList();
			GenOnlineDisplayGameOptions();
		});

	pLobbyInterface->RegisterForGameStartPacket([]()
		{
			// A repeated start packet does not launch the match twice.
			if (TheGenOnlineGame == nullptr || TheGenOnlineGame->GetStartPhase() == EStartPhase::Starting)
			{
				return;
			}

			TheGenOnlineGame->SetStartPhase(EStartPhase::Starting);
			StartMatchWhenRosterMatches(0);
		});

	pLobbyInterface->RegisterForStartGameRejected([](const std::string& strReason, const std::vector<std::pair<int64_t, int64_t>>& missingLinks)
		{
			if (TheGenOnlineGame != nullptr)
			{
				TheGenOnlineGame->AbortStart();
			}

			GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, GetReasonText(START_REJECTED_TEXTS, strReason), GOUIColor(GOUICOLOR_NOTICE, GameMakeColor(255, 194, 15, 255)), -1, -1);
			ShowMissingLinks(missingLinks);
		});

	pLobbyInterface->RegisterForLobbyEvent(OnLobbyEvent);


	if (TheGenOnlineGame == nullptr || (TheGenOnlineGame && TheGenOnlineGame->isGameInProgress()))
	{
		if (TheGenOnlineGame != nullptr)
		{
			TheGenOnlineGame->setGameInProgress(FALSE);
		}

		pLobbyInterface->LeaveCurrentLobby();

		// check if we were disconnected

		// If we init while the game is in progress, we are really returning to the menu
		// after the game.  So, we pop the menu and go back to the lobby.  Whee!
		DEBUG_LOG(("WOLGameSetupMenuInit() - game was in progress, so pop immediate back to lobby"));
		TheShell->popImmediate();

		{
			DEBUG_LOG(("We're still connected, so pushing back on the lobby"));
			TheShell->push("Menus/GenOnlineCustomLobby.wnd", TRUE);
		}

		return;
	}


	delete TheNAT;
	TheNAT = NULL;

	nextScreen = NULL;
	buttonPushed = false;
	isShuttingDown = false;
	launchGameNext = FALSE;

	//initialize the gadgets
	EnableSlotListUpdates(FALSE);
	GenOnlineInitGameGadgets();
	EnableSlotListUpdates(TRUE);
	//The dialog needs to react differently depending on whether it's the host or not.
	TheMapCache->updateCache();

	GenOnlineGame* game = pLobbyInterface == nullptr ? nullptr : pLobbyInterface->GetCurrentGame();
	if (game == nullptr)
	{
		return;
	}

	GenOnlineGameSlot* hostSlot = game->getGameSpySlot(0);
	hostSlot->setAccept();

	bool bIsHost = pLobbyInterface->IsHost();

	if (bIsHost)
	{

		// The host slot keeps the colour and army of the lobby state that the create already applied.
		//hostSlot->setNATBehavior((FirewallHelperClass::FirewallBehaviorType)natPref.getFirewallBehavior());
		hostSlot->setPingString(UnicodeString::TheEmptyString);

		CustomMatchPreferences customPref;


	// Recorded stats games can never limit superweapons, limit armies, or have inflated starting cash.
		// This should probably be enforced at the gamespy level as well, to prevent expoits.
#if !defined(GENONLINE_ALLOW_ALL_SETTINGS_FOR_STATS_MATCHES)
		Int isUsingStats = game->getUseStats();
#endif

#if !defined(GENONLINE_ALLOW_ALL_SETTINGS_FOR_STATS_MATCHES)
		game->setStartingCash( isUsingStats? TheMultiplayerSettings->getDefaultStartingMoney() : customPref.getStartingCash() );
		game->setSuperweaponRestriction( isUsingStats? 0 : customPref.getSuperweaponRestricted() ? 1 : 0 );
		if (isUsingStats)
			game->setOldFactionsOnly( 0 );
#else
		game->setStartingCash(customPref.getStartingCash());
		game->setSuperweaponRestriction(customPref.getSuperweaponRestricted() ? 1 : 0);
#endif

		//game->setOldFactionsOnly( customPref.getFactionsLimited() );
    if ( game->oldFactionsOnly() )
    {
      // Make sure host follows the old factions only restrictions!
      const PlayerTemplate *fac = ThePlayerTemplateStore->getNthPlayerTemplate(hostSlot->getPlayerTemplate());

      if ( fac != NULL && !fac->isOldFaction() )
      {
        hostSlot->setPlayerTemplate( PLAYERTEMPLATE_RANDOM );
      }
    }


		for (Int i=1; i<GenOnlineSetupSlots(); ++i)
		{
			GenOnlineGameSlot *slot = game->getGameSpySlot(i);
			slot->setState( SLOT_OPEN );
		}

		AsciiString lowerMap = game->getMap();
		//AsciiString lowerMap = customPref.getPreferredMap();
		lowerMap.toLower();
		std::map<AsciiString, MapMetaData>::iterator it = TheMapCache->find(lowerMap);
		if (it != TheMapCache->end())
		{
			hostSlot->setMapAvailability(TRUE);
			game->setMapCRC( it->second.m_CRC );
			game->setMapSize( it->second.m_filesize );

			game->adjustSlotsForMap(); // BGC- adjust the slots for the new map.
		}


		GenOnlineDisplaySlotList();
		GenOnlineDisplayGameOptions();

		// TheSuperHackers @tweak disable the combo box for the host's player name
		comboBoxPlayer[0]->winEnable(FALSE);

		// A quick match host keeps the map the service chose.
		buttonSelectMap->winEnable(pLobbyInterface->CanChangeLobbySettings());
	}
	else
	{
		OptionPreferences natPref;
		CustomMatchPreferences customPref;
		AsciiString options;
		//PeerRequest req;
		UnicodeString uName = hostSlot->getName();
		AsciiString aName;
		aName.translate(uName);

		// TODO_GENONLINE: Do this on join? and map change
		AsciiString asciiMap = game->getMap();
		asciiMap.toLower();

		game->setMapCRC( game->getMapCRC() );		// force a recheck
		game->setMapSize( game->getMapSize() ); // of if we have the map

		for (Int i = 0; i < GenOnlineSetupSlots(); ++i)
		{
			//I'm a client, disable the controls I can't touch.
			comboBoxPlayer[i]->winEnable(FALSE);

			comboBoxColor[i]->winEnable(FALSE);
			comboBoxPlayerTemplate[i]->winEnable(FALSE);
			comboBoxTeam[i]->winEnable(FALSE);
//			buttonStartPosition[i]->winEnable(FALSE);
			buttonMapStartPosition[i]->winEnable(FALSE);

		}
		buttonStart->winSetText(TheGameText->fetch("GUI:Accept"));
		buttonStart->winEnable( FALSE );
		// GenOnline @feature arcticdolphin 02/12/2026 Players open the map selector to suggest a map in the chat.
		buttonSelectMap->winEnable( pLobbyInterface->CanSuggestMap() );
		if (pLobbyInterface->CanSuggestMap())
		{
			GadgetButtonSetText(buttonSelectMap, TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlineSuggestMap", L"Suggest map"));
			// Marks the suggestion label as shown, so the update puts the host's label back after a host change.
			s_shownSuggestSeconds = -2;
		}
		GenOnlineInitialAcceptEnable = FALSE;

		GenOnlineDisplaySlotList();
		GenOnlineDisplayGameOptions();
	}

	// Show the Menu
	layout->hide( FALSE );

	// Make sure the text fields are clear
	GadgetListBoxReset( GenOnlineListboxGameSetupChat );
	GadgetTextEntrySetText(textEntryChat, UnicodeString::TheEmptyString);
	GadgetTextEntrySetCompletionEnabled(textEntryChat, TRUE);
	s_gameSetupChatCycler.Reset();

	initDone = true;

	GenOnlinePositionStartSpots();

	GenOnlineLastSlotlistTime = 0;
	GenOnlineGameSetupEnterTime = timeGetTime();

	// Set Keyboard to chat entry
	raiseMessageBoxes = true;
	TheTransitionHandler->setGroup("GameSpyGameOptionsMenuFade");
	TheWindowManager->winSetFocus(textEntryChat);

	// if (pLobbyInterface->IsInLobby())
	{
		LobbyEntry& theLobby = pLobbyInterface->GetCurrentLobby();

		if (theLobby.max_cam_height != GENONLINE_DEFAULT_LOBBY_CAMERA_ZOOM)
		{


			if (!pLobbyInterface->IsHost())
			{
				UnicodeString strInform = cameraHeightSetByHostText((Int)theLobby.max_cam_height);
				GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, strInform, GOUIColor(GOUICOLOR_MUTED, GameMakeColor(192, 192, 192, 255)), -1, -1);
			}
			else
			{
				UnicodeString strInform = TheGameText->FETCH_OR_SUBSTITUTE_FORMAT("GO:CameraHeightHost", L"Camera height: The limit is %d (default %d). Hosts change it with /maxcameraheight.",
					(Int)theLobby.max_cam_height, (Int)GENONLINE_DEFAULT_LOBBY_CAMERA_ZOOM);
				GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, strInform, GOUIColor(GOUICOLOR_MUTED, GameMakeColor(192, 192, 192, 255)), -1, -1);
			}

		}
	}

    if (pLobbyInterface != nullptr)
    {
        if (pLobbyInterface->IsHost())
        {
			const Bool friendsOnly = pLobbyInterface->GetCurrentLobby().friends_only;
			GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, friendsOnly
				? UnicodeString(L"Lobby access: Friends only. Use /public to let anyone join.")
				: UnicodeString(L"Lobby access: Anyone can join. Use /friendsonly to limit the lobby to friends."), GOUIColor(GOUICOLOR_MUTED, GameMakeColor(192, 192, 192, 255)), -1, -1);
        }
    }
    
    if (TheGenOnlineGame != nullptr)
	{
		if (!TheGenOnlineGame->getAllowObservers())
		{
			GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, TheGameText->FETCH_OR_SUBSTITUTE("GO:AllowObserversOff", L"Observers: The host turned them off."), GOUIColor(GOUICOLOR_MUTED, GameMakeColor(192, 192, 192, 255)), -1, -1);
		}
	}

	// A player running Easy Anti-Cheat learns when the joined game lets in players without it.
	if (pLobbyInterface != nullptr && !pLobbyInterface->IsHost() && LocalAnticheatKind() == EAnticheatKind::Eac
		&& ParseAnticheatKind(pLobbyInterface->GetCurrentLobby().anticheat) != EAnticheatKind::Eac)
	{
		GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat,
			TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOEacNotRequired", L"Easy Anti-Cheat is not required in this game. Other players may not be running it."),
			GOUIColor(GOUICOLOR_NOTICE, GameMakeColor(255, 194, 15, 255)), -1, -1);
	}

	GenOnlineUserSectionShow(parentWOLGameSetup);

    // Update the communicator button anytime we get notifications
    GenOnlineSocialInterface* pSocialInterface = GenOnlineServicesManager::GetInterface<GenOnlineSocialInterface>();
    if (pSocialInterface != nullptr)
    {
        // notifiactions callback
        pSocialInterface->RegisterForCallback_OnNumberGlobalNotificationsChanged([](int numNotifications)
            {
                // update communicator button
                GameWindow* buttonBuddy = TheWindowManager->winGetWindowFromId(NULL, NAMEKEY("GameSpyGameOptionsMenu.wnd:ButtonCommunicator"));
                if (buttonBuddy != nullptr)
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
                    buttonBuddy->winSetText(buttonText);
                }
            });
    }

    // And also initialize it
    GameWindow* buttonBuddy = TheWindowManager->winGetWindowFromId(NULL, NAMEKEY("GameSpyGameOptionsMenu.wnd:ButtonCommunicator"));
    if (buttonBuddy != nullptr && pSocialInterface->GetNumTotalNotifications() > 0)
    {
        UnicodeString buttonText;
        buttonText.format(L"%s [%d]", TheGameText->fetch("GUI:Buddies").str(), pSocialInterface->GetNumTotalNotifications());
        buttonBuddy->winSetText(buttonText);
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
	TheShell->shutdownComplete( layout, (nextScreen != NULL) );

	if (nextScreen != NULL)
	{
		TheShell->push(nextScreen);
	}

	nextScreen = NULL;

}

//-------------------------------------------------------------------------------------------------
/** GameSpy Game Options menu shutdown method */
//-------------------------------------------------------------------------------------------------
void GenOnlineGameSetupMenuShutdown( WindowLayout *layout, void *userData )
{
	GenOnlineUserSectionHide();
	s_gameSetupMenuOpen = FALSE;
	GenOnlineCloseRightClickMenus();
	closeRemoveMenu();

	GenOnlineSocialInterface* pSocialInterface = GenOnlineServicesManager::GetInterface<GenOnlineSocialInterface>();
	if (pSocialInterface != nullptr)
	{
		pSocialInterface->RegisterForCallback_OnNumberGlobalNotificationsChanged(nullptr);
	}
	GenOnlineLobbyInterface* pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();

	if (pLobbyInterface != nullptr)
	{
		pLobbyInterface->DeregisterForChatCallback();
		pLobbyInterface->DeregisterForCannotConnectToLobbyCallback();
		pLobbyInterface->DeregisterForPlayerDoesntHaveMapCallback();
		pLobbyInterface->DeregisterForRosterNeedsRefreshCallback();
		pLobbyInterface->DeregisterForGameStartPacket();
		pLobbyInterface->DeregisterForStartGameRejected();
		pLobbyInterface->DeregisterForLobbyEvent();
	}
	
	NetworkMesh* pMesh = GenOnlineServicesManager::GetNetworkMesh();
	if (pMesh != nullptr)
	{
		pMesh->DeregisterForConnectionEvents();
	}


	if( GenOnlineMapSelectLayout )
	{
		GenOnlineMapSelectLayout->destroyWindows();
		deleteInstance(GenOnlineMapSelectLayout);
		GenOnlineMapSelectLayout = NULL;
	}
	parentWOLGameSetup = NULL;
	EnableSlotListUpdates(FALSE);
	GenOnlineDeinitGameGadgets();
	if (TheEstablishConnectionsMenu != NULL)
	{
		TheEstablishConnectionsMenu->endMenu();
	}
	initDone = false;
	if (TheGenOnlineGame != nullptr)
	{
		TheGenOnlineGame->SetStartPhase(EStartPhase::Idle);
	}

	isShuttingDown = true;

	// if we are shutting down for an immediate pop, skip the animations
	Bool popImmediate = *(Bool *)userData;
	if( popImmediate )
	{

		shutdownComplete( layout );
		return;

	}

	TheShell->reverseAnimatewindow();

	RaiseGSMessageBox();
	TheTransitionHandler->reverse("GameSpyGameOptionsMenuFade");
}

static void fillPlayerInfo(const PeerResponse *resp, PlayerInfo *info)
{
	info->m_name			= resp->nick.c_str();
	info->m_profileID	= resp->player.profileID;
	info->m_flags			= resp->player.flags;
	info->m_wins			= resp->player.wins;
	info->m_losses		= resp->player.losses;
	info->m_locale		= resp->locale.c_str();
	info->m_rankPoints= resp->player.rankPoints;
	info->m_side			= resp->player.side;
	info->m_preorder	= resp->player.preorder;
}

static const int64_t START_REQUEST_TIMEOUT_MS = 30000;

static void UpdateStartPhase()
{
	auto* lobby = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
	if (lobby == nullptr || TheGenOnlineGame == nullptr || TheGenOnlineGame->isGameInProgress())
	{
		return;
	}

	const EStartPhase phase = TheGenOnlineGame->GetStartPhase();
	if (phase == EStartPhase::Idle || phase == EStartPhase::Starting)
	{
		return;
	}

	if (phase == EStartPhase::StartRequested && !lobby->IsHost())
	{
		TheGenOnlineGame->SetStartPhase(EStartPhase::Idle);
		return;
	}

	// A start request outlives a socket drop and ends only on its own timeout.
	auto ws = GenOnlineServicesManager::GetWebSocket();
	const bool socketLost = ws == nullptr || !ws->IsConnected();
	const bool timedOut = NowMs() - TheGenOnlineGame->GetStartPhaseTime() > START_REQUEST_TIMEOUT_MS;
	if (phase == EStartPhase::StartRequested ? timedOut : socketLost)
	{
		TheGenOnlineGame->SetStartPhase(EStartPhase::Idle);
		GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, TheGameText->FETCH_OR_SUBSTITUTE("GO:StartDidNotGoThrough", L"Start: The game could not start. Try again."), GOUIColor(GOUICOLOR_NOTICE, GameMakeColor(255, 194, 15, 255)), -1, -1);
	}
}

// A player who left the last lobby as an observer starts the next custom lobby as one again when that lobby allows observers.
static void RestoreSavedObserver()
{
	auto* lobby = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
	if (s_observerRestoreDone || lobby == nullptr || TheGenOnlineGame == nullptr || lobby->GetCurrentLobby().lobby_type != ELobbyType::CustomGame
		|| TheGenOnlineGame->isGameInProgress() || TheGenOnlineGame->GetStartPhase() != EStartPhase::Idle)
	{
		return;
	}
	const Int localNum = TheGenOnlineGame->getLocalSlotNum();
	const GameSlot *localSlot = localNum >= 0 ? TheGenOnlineGame->getConstSlot(localNum) : nullptr;
	if (localSlot == nullptr || !localSlot->isHuman())
	{
		return;
	}
	s_observerRestoreDone = TRUE;
	CustomMatchPreferences pref;
	CustomMatchPreferences::const_iterator saved = pref.find("PlayerTemplate");
	if (saved == pref.end() || atoi(saved->second.str()) != PLAYERTEMPLATE_OBSERVER)
	{
		return;
	}
	// A lobby that keeps observers out leaves the army the service holds.
	if (!TheGenOnlineGame->getAllowObservers() || localSlot->getPlayerTemplate() == PLAYERTEMPLATE_OBSERVER || (localSlot->isAccepted() && !lobby->IsHost()))
	{
		return;
	}
	lobby->UpdateCurrentLobby_MySide(PLAYERTEMPLATE_OBSERVER, -1);
}

static void UpdateStartControls()
{
	auto* lobby = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
	if (lobby == nullptr || TheGenOnlineGame == nullptr || TheGenOnlineGame->isGameInProgress()
		|| buttonStart == nullptr || buttonBack == nullptr || buttonSelectMap == nullptr
		|| comboBoxStartingCash == nullptr || checkBoxLimitSuperweapons == nullptr)
	{
		return;
	}

	const EStartPhase phase = TheGenOnlineGame->GetStartPhase();
	static EStartPhase s_shownPhase = EStartPhase::Idle;
	if (phase != s_shownPhase)
	{
		s_shownPhase = phase;
		if (phase == EStartPhase::Idle)
		{
			GenOnlineDisplaySlotList();
		}
	}

	const bool isHost = lobby->IsHost();
	const bool peersConnected = lobby->AreLocalLobbyPeersConnected();
	const bool connected = AreAllHumansSlottedAndConnected(lobby);
	const bool failed = lobby->HasFailedLobbyPeers();

	// A client may accept once it sees itself slotted and connected.
	if (!isHost && connected)
	{
		GenOnlineInitialAcceptEnable = TRUE;
	}

	const bool settingsOpen = lobbySettingsOpen();

	// A client presses this button to be ready and stays pressed while ready. The own fields lock for 3 seconds, shown on the button, and an edit of a field then cancels the ready state.
	const GameSlot *localSlot = TheGenOnlineGame->getConstSlot(TheGenOnlineGame->getLocalSlotNum());
	const bool accepted = !isHost && localSlot != nullptr && localSlot->isAccepted();
	static Int s_shownLock = 0;
	// The lock follows the ready state on every frame, so a cancelled ready state starts the next lock from zero.
	const Int lockShown = GenOnlineReadyLockShown(accepted, GenOnlineReadyFieldLockMs(TheGenOnlineGame));
	if (lockShown != s_shownLock)
	{
		// The fields lock and unlock with the slot list, so it is drawn again on every change except a tick of the seconds.
		const bool tick = lockShown > 0 && s_shownLock > 0;
		s_shownLock = lockShown;
		if (!tick)
		{
			GenOnlineDisplaySlotList();
		}
	}
	UnicodeString readyLabel = TheGameText->fetch(isHost ? "GUI:Start" : "GUI:Accept");
	if (lockShown > 0)
	{
		readyLabel.format(L"%ls (%d)", TheGameText->fetch("GUI:Accept").str(), lockShown);
	}
	const UnicodeString startLabel = failed ? TheGameText->FETCH_OR_SUBSTITUTE("GUI:GORetryConnections", L"RETRY CONNECTIONS")
		: !peersConnected ? TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOConnecting", L"CONNECTING\u2026")
		: !connected ? TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOUpdatingPlayers", L"UPDATING PLAYERS\u2026") : readyLabel;
	// Each text change builds new glyph surfaces that a button never releases, so the label is only set when it differs.
	if (buttonStart->winGetText().compare(startLabel) != 0)
	{
		buttonStart->winSetText(startLabel);
	}
	const bool pressed = accepted && connected && !failed && phase == EStartPhase::Idle;
	if (pressed)
	{
		buttonStart->winSetStatus(WIN_STATUS_CHECK_LIKE);
		GadgetCheckLikeButtonSetVisualCheck(buttonStart, TRUE);
	}
	else if (BitIsSet(buttonStart->winGetStatus(), WIN_STATUS_CHECK_LIKE))
	{
		GadgetCheckLikeButtonSetVisualCheck(buttonStart, FALSE);
		buttonStart->winClearStatus(WIN_STATUS_CHECK_LIKE);
	}
	if (phase != EStartPhase::Idle)
	{
		buttonStart->winEnable(FALSE);
	}
	else if (!connected)
	{
		buttonStart->winEnable(failed);
	}
	else if (isHost)
	{
		// The tooltip names the players the start waits for, and a press before all of them accept tells them that the host wants to start.
		std::vector<std::wstring> waiting;
		for (Int i = 0; i < MAX_SLOTS; ++i)
		{
			GenOnlineGameSlot *slot = TheGenOnlineGame->getGameSpySlot(i);
			if (slot != nullptr && slot->isHuman() && slot->m_userID != lobby->GetCurrentLobby().owner && !slot->isAccepted())
				waiting.push_back(slot->getName().str());
		}
		s_startWaitingText.set(GenOnlineLinkHealth::WaitingForText(waiting).c_str());
		buttonStart->winEnable(TRUE);
	}
	else
	{
		buttonStart->winEnable(GenOnlineInitialAcceptEnable);
	}
	if (!isHost || !connected)
		s_startWaitingText.clear();

	buttonBack->winEnable(settingsOpen);
	const bool canChangeSettings = lobby->CanChangeLobbySettings();
	// A player waits out the map suggestion limit with the remaining seconds on the button.
	const int64_t suggestWaitMs = canChangeSettings || !lobby->CanSuggestMap() ? 0 : lobby->MapSuggestionWaitMs();
	buttonSelectMap->winEnable((canChangeSettings || lobby->CanSuggestMap()) && phase == EStartPhase::Idle && suggestWaitMs == 0);
	if (canChangeSettings)
	{
		// A player who became host gets the host's label back.
		if (s_shownSuggestSeconds != -1)
		{
			s_shownSuggestSeconds = -1;
			GadgetButtonSetText(buttonSelectMap, s_selectMapLabel);
		}
	}
	else if (lobby->CanSuggestMap())
	{
		const int64_t seconds = (suggestWaitMs + 999) / 1000;
		if (seconds != s_shownSuggestSeconds)
		{
			s_shownSuggestSeconds = seconds;
			UnicodeString label = TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlineSuggestMap", L"Suggest map");
			if (seconds > 0)
			{
				UnicodeString wait;
				wait.format(L" (%ds)", (Int)seconds);
				label.concat(wait);
			}
			GadgetButtonSetText(buttonSelectMap, label);
		}
	}
	// Recorded stats games never allow a starting cash or superweapon change.
	bool statsLocked = false;
#if !defined(GENONLINE_ALLOW_ALL_SETTINGS_FOR_STATS_MATCHES)
	statsLocked = TheGenOnlineGame->getUseStats();
#endif
	comboBoxStartingCash->winEnable(canChangeSettings && settingsOpen && !statsLocked);
	checkBoxLimitSuperweapons->winEnable(canChangeSettings && settingsOpen && !statsLocked);
	checkBoxLimitArmies->winEnable(canChangeSettings && settingsOpen && !statsLocked);
	if (checkBoxAllowObservers != nullptr)
	{
		checkBoxAllowObservers->winEnable(canChangeSettings && settingsOpen);
	}
	updateCameraHeightEnables(canChangeSettings && settingsOpen);
	if (buttonEditLobby != nullptr)
	{
		buttonEditLobby->winHide(!canChangeSettings);
		buttonEditLobby->winEnable(canChangeSettings && settingsOpen && phase == EStartPhase::Idle);
	}
}

//-------------------------------------------------------------------------------------------------
/** Lan Game Options menu update method */
//-------------------------------------------------------------------------------------------------
void GenOnlineGameSetupMenuUpdate( WindowLayout * layout, void *userData)
{
	// Refresh only the fast-changing connection indicators each frame.
	WOLRefreshConnectionIndicators();
	updateCameraHeightFocus();
	updateStartingCashFocus();
	// The bottom row has a free place left of Back.
	GenOnlineUpdateMenuFeedbackButton(buttonStart, buttonBack, 2, 3);

	// The map selector shows every row again when it closes, so the extra rows are checked each frame.
	GenOnlineLobbyInterface* pLobbyForRows = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
	if (pLobbyForRows != nullptr)
	{
		updateExtraRows(pLobbyForRows->GetCurrentGame());
	}

	GenOnlineLobbyInterface* pLobbyForOlderChat = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
	if (pLobbyForOlderChat != nullptr && pLobbyForOlderChat->CanLoadOlderChat() && GenOnlineChatListWantsOlder(GenOnlineListboxGameSetupChat))
	{
		pLobbyForOlderChat->LoadOlderChat();
	}

	// need to exit?
	if (GenOnlineServicesManager::GetInstance() != nullptr && GenOnlineServicesManager::GetInstance()->IsPendingFullTeardown())
	{
		// Only if not in game and not in anim
		if ((TheGenOnlineGame == nullptr || !TheGenOnlineGame->isGameInProgress()) && TheShell->isAnimFinished() && TheTransitionHandler->isFinished())
		{
			bool bForceShutdown = true;
			GenOnlineGameSetupMenuShutdown(layout, (void*)&bForceShutdown); // userdata is 'force shutdown'
			TearDownGenOnline();

			TheShell->pop();
			return;
		}
	}
	
	// We'll only be successful if we've requested to
	if(isShuttingDown && TheShell->isAnimFinished() && TheTransitionHandler->isFinished())
	{
		shutdownComplete(layout);
		return;
	}

	if (GenOnlinePluginHost::g_bPendingExitLobby)
	{
		GenOnlinePluginHost::g_bPendingExitLobby = false;

        GSMessageBoxOk(TheGameText->fetchOrSubstitute("GUI:ACErrorHeader", L"Anti-cheat"), TheGameText->fetchOrSubstitute("GUI:ACLobbyIntegrityError", L"Anti-cheat could not check this lobby, so you left it. Try another lobby."));

        GenOnlinePopBackToLobby();
	}

	if (GenOnlineServicesManager::GetInstance() != nullptr)
	{
		GenOnlineLobbyInterface* pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
		if (pLobbyInterface != nullptr)
		{
			ServiceConfig& serviceConf = GenOnlineServicesManager::GetInstance()->GetServiceConfig();
			bool bHostMigrationEnabledOnService = serviceConf.lobby.host_migration;

			if (bHostMigrationEnabledOnService || pLobbyInterface->m_bHostTransferred)
			{
				if (pLobbyInterface->m_bHostMigrated)
				{
					const bool bTransferred = pLobbyInterface->m_bHostTransferred;
					pLobbyInterface->m_bHostMigrated = false;
					pLobbyInterface->m_bHostTransferred = false;

					// If we are in-game, nothing to do here, the game handles it for us
					if (!TheGenOnlineGame->isGameInProgress()) // in progress is in game, ingame is just in lobby
					{
						// TODO_GENONLINE: Make sure a lobby get ran first.
						// did we become the host?
						bool bIsHost = pLobbyInterface->IsHost();

						if (bIsHost)
						{
							GenOnlineInitialAcceptEnable = TRUE;

							NetworkLog(ELogVerbosity::LOG_RELEASE, "Host left and server migrated the host to us...");

							const UnicodeString line = bTransferred
								? TheGameText->FETCH_OR_SUBSTITUTE("GO:HostTransferredToYou", L"Host: You are now the host.")
								: TheGameText->FETCH_OR_SUBSTITUTE("GO:HostLeftYouAreHost", L"Host: The host left, so you are now the host.");
							GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, line, GOUIColor(GOUICOLOR_MUTED, GameMakeColor(192, 192, 192, 255)), -1, -1);

							// NOTE: don't need to mark ourselves ready, the service did it for us upon migration
						}
						else
						{
							const UnicodeString line = newHostText(pLobbyInterface, bTransferred);
							GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, line, GOUIColor(GOUICOLOR_MUTED, GameMakeColor(192, 192, 192, 255)), -1, -1);
						}

						GameWindow* buttonBuddy = TheWindowManager->winGetWindowFromId(NULL, NAMEKEY("GameSpyGameOptionsMenu.wnd:ButtonCommunicator"));
						if (buttonBuddy != nullptr)
						{
							buttonBuddy->winEnable(FALSE);
						}
					}

					TheGenOnlineGame->UpdateSlotsFromCurrentLobby();

					GenOnlineDisplaySlotList();

					// Force a refresh to get latest lobby data
					GenOnlineLobbyInterface* pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
					if (pLobbyInterface != nullptr)
					{
						pLobbyInterface->UpdateRoomDataCache([](bool bSuccess)
							{

							});
					}
				}
			}

			if (pLobbyInterface->m_bPendingHostHasLeft || pLobbyInterface->m_bHostMigrated)
			{
				pLobbyInterface->m_bHostMigrated = false;
				pLobbyInterface->m_bPendingHostHasLeft = false;

				buttonPushed = true;
				DEBUG_LOG(("Host left lobby\n"));
				if (TheGenOnlineGame)
					TheGenOnlineGame->reset();

				GSMessageBoxOk(TheGameText->fetch("GUI:HostLeftTitle"), TheGameText->fetch("GUI:HostLeft"));

				GenOnlinePopBackToLobby();

				return;
			}
		}
	}

	auto* connectionLobby = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
	if (connectionLobby != nullptr && connectionLobby->GetCurrentLobby().lobby_type == ELobbyType::CustomGame
		&& TheGenOnlineGame != nullptr && !TheGenOnlineGame->isGameInProgress())
	{
		const bool peersConnected = connectionLobby->AreLocalLobbyPeersConnected();
		const bool connected = AreAllHumansSlottedAndConnected(connectionLobby);
		static UnsignedInt s_lastSlotRefreshTime = 0;
		if (peersConnected && !connected && timeGetTime() > s_lastSlotRefreshTime + 3000)
		{
			// peers are linked but the game lacks a slot for one, ask the service for the roster
			s_lastSlotRefreshTime = timeGetTime();
			connectionLobby->UpdateRoomDataCache();
		}
	}

	UpdateStartPhase();
	RestoreSavedObserver();
	UpdateStartControls();

	// is there a countdown in progress?
	if (TheGenOnlineGame != nullptr && TheGenOnlineGame->GetStartPhase() == EStartPhase::Countdown)
	{
		const int64_t remainingMs = TheGenOnlineGame->GetCountdownRemainingMs();
		const Int secondsRemaining = remainingMs > 0 ? (Int)((remainingMs + 999) / 1000) : 0;
		if (secondsRemaining > 0 && secondsRemaining < countdownShownSecond)
		{
			ShowCountdownSecond(secondsRemaining);
		}
	}

	if (raiseMessageBoxes)
	{
		RaiseGSMessageBox();
		raiseMessageBoxes = false;
	}

	GenOnlineHandleBuddyResponses();

}

//-------------------------------------------------------------------------------------------------
/** Lan Game Options menu input callback */
//-------------------------------------------------------------------------------------------------
WindowMsgHandledType GenOnlineGameSetupMenuInput( GameWindow *window, UnsignedInt msg,
																			 WindowMsgData mData1, WindowMsgData mData2 )
{
	return MSG_IGNORED;
}


// Slash commands -------------------------------------------------------------------------

Bool GenOnlineHandleGameSetupSlashCommands(UnicodeString uText);

Bool GenOnlineGameSetupMenuSubmitChatLine( UnicodeString text )
{
	text.trim();
	if (!s_gameSetupMenuOpen || text.isEmpty())
		return FALSE;

	if (GenOnlineHandleGameSetupSlashCommands(text))
		return TRUE;

	GenOnlineLobbyInterface* pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
	if (pLobbyInterface == nullptr)
		return FALSE;

	pLobbyInterface->SendChatMessageToCurrentLobby(text, false);
	return TRUE;
}

Bool GenOnlineHandleGameSetupSlashCommands(UnicodeString uText)
{
	AsciiString message;
	message.translate(uText);

	if (message.getCharAt(0) != '/')
	{
		return FALSE; // not a slash command
	}

	AsciiString remainder = message.str() + 1;
	AsciiString token;
	remainder.nextToken(&token);
	token.toLower();

	if (token == "me" && uText.getLength()>4)
	{
		UnicodeString msg = UnicodeString(uText.str() + 4); // skip the /me
		GenOnlineLobbyInterface* pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();

		if (pLobbyInterface != nullptr)
		{
			pLobbyInterface->SendChatMessageToCurrentLobby(msg, true);
		}
		return TRUE; // was a slash command
	}

	else if (token == "help" || token == "commands")
	{
		const Color helpColor = GOUIColor(GOUICOLOR_HELP, GameMakeColor(127, 127, 127, 255));
		GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, UnicodeString(L"/me <message> - Send an emote."), helpColor, -1, -1);
		GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, UnicodeString(L"/friendsonly - Let only friends join (host only)."), helpColor, -1, -1);
		GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, UnicodeString(L"/public - Let anyone join (host only)."), helpColor, -1, -1);
		GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, UnicodeString(L"/setpassword <password> - Set a lobby password (host only)."), helpColor, -1, -1);
		GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, UnicodeString(L"/removepassword - Remove the lobby password (host only)."), helpColor, -1, -1);
		GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, UnicodeString(L"/maxcameraheight <value> - Set the camera height limit (host only)."), helpColor, -1, -1);
		GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, UnicodeString(L"/net - Show how you reach each player. /net transport, /net relay, /net gns ice and /net reset change your settings."), helpColor, -1, -1);
		GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, UnicodeString(L"/support - Open the Generals Online Discord."), helpColor, -1, -1);
		GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, UnicodeString(L"/help - Show these commands. You can also use /commands."), helpColor, -1, -1);
		return TRUE; // was a slash command
	}
	else if (token == "support")
	{
		ShellExecuteA(NULL, "open", "https://discord.generals.online", NULL, NULL, SW_SHOWNORMAL);
		return TRUE;
	}
	else if (token == "net")
	{
		AsciiString subcommand;
		AsciiString value;
		remainder.nextToken(&subcommand);
		// The value is the rest of the line because /net gns ice takes two words.
		value = remainder;
		value.trim();
		subcommand.toLower();
		value.toLower();
		GenOnlineHandleNetSlashCommand(subcommand, value, GenOnlineListboxGameSetupChat);
		return TRUE; // was a slash command
	}
	else if (token == "friendsonly")
	{
		if (applyLobbyAccess(TRUE))
		{
			GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, UnicodeString(L"Lobby access: Friends only. Use /public to let anyone join."), GOUIColor(GOUICOLOR_SUCCESS, GameMakeColor(0, 255, 0, 255)), -1, -1);
		}
		return TRUE; // was a slash command
	}
	else if (token == "public")
	{
		if (applyLobbyAccess(FALSE))
		{
			GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, UnicodeString(L"Lobby access: Anyone can join. Use /friendsonly to limit the lobby to friends."), GOUIColor(GOUICOLOR_SUCCESS, GameMakeColor(0, 255, 0, 255)), -1, -1);
		}
		return TRUE; // was a slash command
	}
	else if (token == "maxcameraheight" && uText.getLength() > 17)
	{
		GenOnlineLobbyInterface* pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
		if (pLobbyInterface != nullptr && pLobbyInterface->IsInLobby())
		{
			if (!pLobbyInterface->IsHost())
			{
				GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, UnicodeString(L"Camera height: Only the host can change it."), GOUIColor(GOUICOLOR_ERROR, GameMakeColor(255, 0, 0, 255)), -1, -1);
				return TRUE; // was a slash command
			}
			if (!lobbySettingsOpen())
			{
				GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, UnicodeString(L"Camera height: The game is starting, so it cannot change now."), GOUIColor(GOUICOLOR_ERROR, GameMakeColor(255, 0, 0, 255)), -1, -1);
				return TRUE; // was a slash command
			}

			AsciiString asciiVal;
			asciiVal.translate(UnicodeString(uText.str() + 17)); // skip the command

			// The value stops growing past the maximum so a long digit string cannot overflow.
			Int newCameraHeight = 0;
			bool bIsNumber = true;
			for (int i = 0; i < asciiVal.getLength(); ++i)
			{
				const char thisChar = asciiVal.getCharAt(i);
				if (!std::isdigit((unsigned char)thisChar))
				{
					bIsNumber = false;
					break;
				}
				newCameraHeight = (std::min)(newCameraHeight * 10 + (thisChar - '0'), GENONLINE_MAX_LOBBY_CAMERA_ZOOM + 1);
			}

			if (!bIsNumber)
			{
				GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, UnicodeString(L"Camera height: Enter a number."), GOUIColor(GOUICOLOR_ERROR, GameMakeColor(255, 0, 0, 255)), -1, -1);
			}
			else if (!applyMaxCameraHeight(newCameraHeight))
			{
				UnicodeString msg;
				msg.format(L"Camera height: Enter a value from %d to %d.", GENONLINE_MIN_LOBBY_CAMERA_ZOOM, GENONLINE_MAX_LOBBY_CAMERA_ZOOM);
				GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, msg, GOUIColor(GOUICOLOR_ERROR, GameMakeColor(255, 0, 0, 255)), -1, -1);
			}
		}

		return TRUE; // was a slash command
	}
	else if (token == "steam" || token == "advnet")
	{
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[ADV NET STATS] Writing advanced networking stats:");

		std::map<int64_t, PlayerConnection>& connections = GenOnlineServicesManager::GetNetworkMesh()->GetAllConnections();
		for (auto& kvPair : connections)
		{
			PlayerConnection& conn = kvPair.second;

			NetworkLog(ELogVerbosity::LOG_RELEASE, "[ADV NET STATS] Connection to user %lld: %s", kvPair.first, conn.GetStats().c_str());
		}
		NetworkLog(ELogVerbosity::LOG_RELEASE, "[ADV NET STATS] Advanced networking stats dumped");
		GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, UnicodeString(L"Network debug: Statistics were written to the log file."), GOUIColor(GOUICOLOR_MUTED, GameMakeColor(192, 192, 192, 255)), -1, -1);

		return TRUE;
	}
	else if (token == "setpassword" && uText.getLength() > 13)
	{
		UnicodeString newPassword(uText.str() + 13); // skip the /setpassword and space
		const LobbyPasswordResult result = GenOnlineChangeLobbyPassword(&newPassword);
		if (result == LOBBY_PASSWORD_BAD_LENGTH)
		{
			UnicodeString errorMsg;
			errorMsg.format(L"Lobby password: Use 1 to %d characters.", GENONLINE_LOBBY_MAX_PASSWORD_LENGTH);
			GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, errorMsg, GOUIColor(GOUICOLOR_ERROR, GameMakeColor(255, 0, 0, 255)), -1, -1);
		}
		else if (result == LOBBY_PASSWORD_NOT_HOST)
		{
			GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, UnicodeString(L"Lobby password: Only the host can change it."), GOUIColor(GOUICOLOR_ERROR, GameMakeColor(255, 0, 0, 255)), -1, -1);
		}
		else if (result == LOBBY_PASSWORD_APPLIED)
		{
			GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, UnicodeString(L"Lobby password: Updated. Use /removepassword to remove it."), GOUIColor(GOUICOLOR_SUCCESS, GameMakeColor(0, 255, 0, 255)), -1, -1);
		}

		return TRUE; // was a slash command
	}
	else if (token == "removepassword" || token == "clearpassword" || token == "resetpassword")
	{
		const LobbyPasswordResult result = GenOnlineChangeLobbyPassword(nullptr);
		if (result == LOBBY_PASSWORD_NOT_HOST)
		{
			GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, UnicodeString(L"Lobby password: Only the host can change it."), GOUIColor(GOUICOLOR_ERROR, GameMakeColor(255, 0, 0, 255)), -1, -1);
		}
		else if (result == LOBBY_PASSWORD_NONE_SET)
		{
			GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, UnicodeString(L"Lobby password: No password is set. Use /setpassword <password> to add one."), GOUIColor(GOUICOLOR_MUTED, GameMakeColor(192, 192, 192, 255)), -1, -1);
		}
		else if (result == LOBBY_PASSWORD_APPLIED)
		{
			GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, UnicodeString(L"Lobby password: Removed. Use /setpassword <password> to add one."), GOUIColor(GOUICOLOR_SUCCESS, GameMakeColor(0, 255, 0, 255)), -1, -1);
		}

		return TRUE; // was a slash command
	}
#if defined(RTS_DEBUG)
	else if (token == "slots")
	{
		g_genOnlineDebugSlots = !g_genOnlineDebugSlots;
		return TRUE; // was a slash command
	}
#endif // defined(RTS_DEBUG)

	GadgetListBoxAddEntryText(GenOnlineListboxGameSetupChat, UnicodeString(L"Unknown command: Use /help to see all commands."), GameSpyColor[GSCOLOR_CHAT_NORMAL], -1, -1);
	return TRUE;
}

static Int getNextSelectablePlayer(Int start)
{
	GenOnlineLobbyInterface* pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
	if (pLobbyInterface == nullptr)
	{
		return -1;
	}

	GenOnlineGame* game = pLobbyInterface->GetCurrentGame();
	if (game == nullptr || !game->amIHost())
		return -1;
	for (Int j=start; j<GenOnlineSetupSlots(); ++j)
	{
		GenOnlineGameSlot *slot = game->getGameSpySlot(j);

		if (slot && slot->getStartPos() == -1 &&
			( (j==game->getLocalSlotNum() && game->getConstSlot(j)->getPlayerTemplate()!=PLAYERTEMPLATE_OBSERVER) ||
			slot->isAI()))
		{
			return j;
		}
	}
	return -1;
}

static Int getFirstSelectablePlayer(const GameInfo *game)
{
	const GameSlot *slot = game->getConstSlot(game->getLocalSlotNum());
	if (!game->amIHost() || slot && slot->getPlayerTemplate() != PLAYERTEMPLATE_OBSERVER)
		return game->getLocalSlotNum();

	for (Int i=0; i<GenOnlineSetupSlots(); ++i)
	{
		slot = game->getConstSlot(i);
		if (slot && slot->isAI())
			return i;
	}

	return game->getLocalSlotNum();
}

static void BuildGameSetupChatCompletionContext(ChatCompletionContext& context)
{
	static ChatCommandRegistry s_commands;
	static Bool s_commandsBuilt = FALSE;
	if (!s_commandsBuilt)
	{
		BuildGameSetupChatCommands(s_commands);
		s_commandsBuilt = TRUE;
	}
	context.commands = &s_commands;

	GenOnlineAuthInterface* pAuthInterface = GenOnlineServicesManager::GetInterface<GenOnlineAuthInterface>();
	GenOnlineLobbyInterface* pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
	if (pLobbyInterface == nullptr)
		return;

	const std::wstring self = (pAuthInterface != nullptr) ? pAuthInterface->GetDisplayNameW() : std::wstring();
	for (const LobbyMemberEntry& member : pLobbyInterface->GetCurrentLobby().members)
	{
		if (member.user_id != -1)
			AppendChatName(context.names, from_utf8(member.display_name), self);
	}
}

static void UpdateGameSetupChatCompletionHint()
{
	s_gameSetupChatCycler.Reset();
	ChatCompletionContext context;
	BuildGameSetupChatCompletionContext(context);
	const std::wstring text = GadgetTextEntryGetText(textEntryChat).str();
	GadgetTextEntrySetCompletionHint(textEntryChat, UnicodeString(ChatCompletionHint(text, context).c_str()));
}

static void CompleteGameSetupChat(Bool reverse)
{
	ChatCompletionContext context;
	BuildGameSetupChatCompletionContext(context);
	std::wstring text = GadgetTextEntryGetText(textEntryChat).str();
	if (!s_gameSetupChatCycler.Complete(text, context, reverse != FALSE))
		return;

	GadgetTextEntrySetText(textEntryChat, UnicodeString(text.c_str()));
	GadgetTextEntrySetCompletionHint(textEntryChat, UnicodeString(ChatCompletionHint(text, context).c_str()));
}

//-------------------------------------------------------------------------------------------------
/** WOL Game Options menu window system callback */
//-------------------------------------------------------------------------------------------------
WindowMsgHandledType GenOnlineGameSetupMenuSystem( GameWindow *window, UnsignedInt msg,
														 WindowMsgData mData1, WindowMsgData mData2 )
{
	UnicodeString txtInput;

	static int buttonCommunicatorID = NAMEKEY_INVALID;
	switch( msg )
	{
		//-------------------------------------------------------------------------------------------------
		case GWM_CREATE:
			{
				buttonCommunicatorID = NAMEKEY("GameSpyGameOptionsMenu.wnd:ButtonCommunicator");
				break;
			}
		//-------------------------------------------------------------------------------------------------
		case GWM_DESTROY:
			{
				if (windowMap)
					windowMap->winSetUserData(NULL);

				break;
			}
		//-------------------------------------------------------------------------------------------------
		case GLM_DOUBLE_CLICKED:
			{
				GameWindow *control = (GameWindow *)mData1;
				if (control == nullptr || control != GenOnlineListboxGameSetupChat)
					return MSG_IGNORED;
				GenOnlineLobbyInterface* pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
				if (pLobbyInterface == nullptr || !pLobbyInterface->CanChangeLobbySettings() || (Int)mData2 < 0)
					break;
				// The service posts a suggestion as the action "suggests <map name>", so the host takes the map from the line.
				const std::wstring line = GadgetListBoxGetText(control, (Int)mData2, 0).str();
				const std::wstring marker = L" suggests ";
				const size_t at = line.find(marker);
				if (at == std::wstring::npos)
					break;
				std::wstring name = line.substr(at + marker.size());
				name.erase(std::remove(name.begin(), name.end(), L'\n'), name.end());
				for (std::map<AsciiString, MapMetaData>::const_iterator it = TheMapCache->begin(); it != TheMapCache->end(); ++it)
				{
					if (name == it->second.m_displayName.str())
					{
						GenOnlineMapSelectMenuApplyMap(it->first);
						break;
					}
				}
				break;
			}
		//-------------------------------------------------------------------------------------------------
		case GLM_RIGHT_CLICKED:
			{
				GameWindow *control = (GameWindow *)mData1;
				if (control == nullptr || control != GenOnlineListboxGameSetupChat)
					return MSG_IGNORED;
				RightClickStruct *rc = (RightClickStruct *)mData2;
				GenOnlineLobbyInterface* pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
				if (rc->pos < 0 || pLobbyInterface == nullptr)
					break;
				const uint32_t key = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(GadgetListBoxGetItemData(control, rc->pos, 0)));
				std::string messageID;
				int64_t authorID = 0;
				pLobbyInterface->FindChatMessage(key, messageID, authorID);
				const LobbyMemberEntry author = pLobbyInterface->GetRoomMemberFromID(authorID);
				GenOnlineOpenMessageMenu(control, rc->pos, rc->mouseX, rc->mouseY, messageID.c_str(), authorID, author.display_name.c_str());
				break;
			}
		//-------------------------------------------------------------------------------------------------
		case GWM_INPUT_FOCUS:
			{
				// if we're givin the opportunity to take the keyboard focus we must say we want it
				if( mData1 == TRUE )
					*(Bool *)mData2 = TRUE;

				return MSG_HANDLED;
			}
		//-------------------------------------------------------------------------------------------------
		case GCM_SELECTED:
		{
			if (!initDone)
				break;
			if (buttonPushed)
				break;
			GameWindow* control = (GameWindow*)mData1;
			Int controlID = control->winGetWindowId();

			GenOnlineLobbyInterface* pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
			if (pLobbyInterface == nullptr)
			{
				break;
			}
			
			GenOnlineGame* myGame = pLobbyInterface->GetCurrentGame();

			if (myGame == nullptr)
			{
				break;
			}

			if (syncingOptions)
			{
				break;
			}

			if (controlID == comboBoxStartingCashID)
			{
				handleStartingCashSelection();
			}
			else
			{
				for (Int i = 0; i < GenOnlineSetupSlots(); i++)
				{
					if (controlID == comboBoxColorID[i])
					{
						handleColorSelection(i);
					}
					else if (controlID == comboBoxPlayerTemplateID[i])
					{
						handlePlayerTemplateSelection(i);
					}
					else if (controlID == comboBoxTeamID[i])
					{
						handleTeamSelection(i);
					}
					else if (controlID == comboBoxPlayerID[i] && pLobbyInterface->IsHost())
					{
						// We don't have anything that'll happen if we click on ourselves
						if (i == myGame->getLocalSlotNum())
							break;
						// Get
						Int pos = -1;
						GadgetComboBoxGetSelectedPos(comboBoxPlayer[i], &pos);
						if (pos != SLOT_PLAYER && pos >= 0)
						{
							if (myGame->getSlot(i)->getState() == SLOT_PLAYER)
							{

								UnicodeString name = myGame->getSlot(i)->getName();

								// NOTE: No host check here, service enforces it
								GenOnlineGameSlot* pSlot = (GenOnlineGameSlot*)myGame->getSlot(i);
								int64_t userBeingKicked = pSlot->m_userID;

								pLobbyInterface->UpdateCurrentLobby_KickUser(userBeingKicked, name);
								pLobbyInterface->UpdateCurrentLobby_SetSlotState(i, SlotState(pos));  // use what host selected
								myGame->getSlot(i)->setState(SlotState(pos));
								myGame->resetAccepted();

								GenOnlineDisplaySlotList();
								//TheLAN->OnPlayerLeave(name);
							}
							else if (myGame->getSlot(i)->getState() != pos)
							{
								Bool wasAI = (myGame->getSlot(i)->isAI());
								myGame->getSlot(i)->setState(SlotState(pos));
								Bool isAI = (myGame->getSlot(i)->isAI());
								myGame->resetAccepted();
								if (wasAI ^ isAI)
									PopulatePlayerTemplateComboBox(i, comboBoxPlayerTemplate, myGame, wasAI && myGame->getAllowObservers());

								// inform service
								GenOnlineLobbyInterface* pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
								if (pLobbyInterface != nullptr)
								{
									pLobbyInterface->UpdateCurrentLobby_SetSlotState(i, pos);
								}

								GenOnlineDisplaySlotList();
							}
						}
						break;
					}
				}
			}
			}
		//-------------------------------------------------------------------------------------------------
		case GBM_SELECTED:
			{
				if (buttonPushed)
					break;

				GameWindow *control = (GameWindow *)mData1;
				Int controlID = control->winGetWindowId();
				// Send feedback sits in a free place of the bottom row and opens the feedback screen.
				if (GenOnlineIsMenuFeedbackButton(control))
				{
					GenOnlineOpenFeedbackDialog();
					break;
				}
				static int buttonCommunicatorID = NAMEKEY("GameSpyGameOptionsMenu.wnd:ButtonCommunicator");

				if (control == buttonEditLobby)
				{
					GenOnlineOpenEditLobbyPopup();
					break;
				}

				if (handleRowButton(controlID))
					break;

				if ( controlID == buttonBackID )
				{
					savePlayerInfo();
					if( GenOnlineMapSelectLayout )
					{
						GenOnlineMapSelectLayout->destroyWindows();
						deleteInstance(GenOnlineMapSelectLayout);
						GenOnlineMapSelectLayout = NULL;
					}

					
					GenOnlinePopBackToLobby();

				}
				else if ( controlID == buttonCommunicatorID )
				{
					GameSpyToggleOverlay( GSOVERLAY_BUDDY );

				}
				else if ( controlID == buttonChatID )
				{
					// read the user's input
					txtInput.set(GadgetTextEntryGetText( textEntryChat ));
					// Clear the text entry line
					GadgetTextEntrySetText(textEntryChat, UnicodeString::TheEmptyString);
					s_gameSetupChatCycler.Reset();
					// Clean up the text (remove leading/trailing chars, etc)
					txtInput.trim();
					// Echo the user's input to the chat window
					if (!txtInput.isEmpty())
					{
						GenOnlineLobbyInterface* pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
						if (pLobbyInterface != nullptr)
						{
							pLobbyInterface->SendChatMessageToCurrentLobby(txtInput, false);
						}
					}
				}
				else if ( controlID == buttonSelectMapID )
				{
					GenOnlineLobbyInterface* pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
					if (pLobbyInterface == nullptr || (!pLobbyInterface->CanChangeLobbySettings() && !pLobbyInterface->CanSuggestMap()))
					{
						break;
					}

					GenOnlineMapSelectLayout = TheWindowManager->winCreateLayout( GenOnlineLayoutForSlots("Menus/GenOnlineMapSelectMenu.wnd", GenOnlineSetupSlots()) );
					GenOnlineMapSelectLayout->runInit();
					GenOnlineMapSelectLayout->hide( FALSE );
					GenOnlineMapSelectLayout->bringForward();
				}
				else if ( controlID == buttonStartID )
				{
					if (RetryMissingLobbyPeerLinks())
					{
						break;
					}
					savePlayerInfo();
					
					GenOnlineLobbyInterface* pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
					if (pLobbyInterface == nullptr)
					{
						break;
					}

					bool bIsHost = pLobbyInterface->IsHost();
					if (bIsHost)
					{
						StartPressed();
					}
					else
					{
						// A client click makes the client ready. A ready client cancels by editing an own field.
						auto game = pLobbyInterface->GetCurrentGame();
						if (game == nullptr)
						{
							break;
						}
						// The start countdown holds every client to its ready state.
						if (game->GetStartPhase() != EStartPhase::Idle)
						{
							break;
						}

						GameSlot *localSlot = game->getSlot(game->getLocalSlotNum());
						if (localSlot)
						{
							if (localSlot->isAccepted())
							{
								break;
							}
							localSlot->setAccept();
						}

						// force a refresh of our local lobby properties to sync to remote players
						pLobbyInterface->ApplyLocalUserPropertiesToCurrentNetworkRoom();

					}
				}
        else if ( controlID == checkBoxLimitSuperweaponsID )
        {
          handleLimitSuperweaponsClick();
        }
        else if ( controlID == checkBoxLimitArmiesID || (checkBoxAllowObservers != nullptr && control == checkBoxAllowObservers) )
        {
          handleObserversAndArmiesClick(control);
        }
				else
				{
					GenOnlineLobbyInterface* pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
					if (pLobbyInterface == nullptr)
					{
						break;
					}

					GenOnlineGame* game = pLobbyInterface->GetCurrentGame();
					if (game == nullptr)
					{
						break;
					}

					for (Int i = 0; i < GenOnlineSetupSlots() && i < GenOnlineOfferedSlotCount(game); i++)
					{
						if (controlID == buttonMapStartPositionID[i])
						{
							Int playerIdxInPos = -1;
							for (Int j=0; j<GenOnlineSetupSlots(); ++j)
							{
								GenOnlineGameSlot *slot = game->getGameSpySlot(j);
								if (slot && slot->getStartPos() == i)
								{
									playerIdxInPos = j;
									break;
								}
							}
							if (playerIdxInPos >= 0)
							{
								GenOnlineGameSlot *slot = game->getGameSpySlot(playerIdxInPos);
								if (playerIdxInPos == game->getLocalSlotNum() || (game->amIHost() && slot && slot->isAI()))
								{
									// it's one of my type.  Try to change it.
									Int nextPlayer = getNextSelectablePlayer(playerIdxInPos+1);
									handleStartPositionSelection(playerIdxInPos, -1);
									if (nextPlayer >= 0)
									{
										handleStartPositionSelection(nextPlayer, i);
									}
								}
							}
							else
							{
								// nobody in the slot - put us in
								Int nextPlayer = getNextSelectablePlayer(0);
								if (nextPlayer < 0)
									nextPlayer = getFirstSelectablePlayer(game);
								handleStartPositionSelection(nextPlayer, i);
							}
						}
					}
				}


				break;
			}
		//-------------------------------------------------------------------------------------------------
		case GBM_SELECTED_RIGHT:
   		{
   			if (buttonPushed)
   				break;

   			GameWindow *control = (GameWindow *)mData1;
				Int controlID = control->winGetWindowId();

				GenOnlineLobbyInterface* pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
				if (pLobbyInterface == nullptr)
				{
					break;
				}

				GenOnlineGame* game = pLobbyInterface->GetCurrentGame();
				if (game == nullptr)
				{
					break;
				}

				for (Int i = 0; i < GenOnlineSetupSlots(); i++)
				{
					if (controlID == buttonMapStartPositionID[i])
					{
						Int playerIdxInPos = -1;
						for (Int j=0; j<GenOnlineSetupSlots(); ++j)
						{
							GenOnlineGameSlot *slot = game->getGameSpySlot(j);
							if (slot && slot->getStartPos() == i)
							{
								playerIdxInPos = j;
								break;
							}
						}
						if (playerIdxInPos >= 0)
						{
							GenOnlineGameSlot *slot = game->getGameSpySlot(playerIdxInPos);
							if (playerIdxInPos == game->getLocalSlotNum() || (game->amIHost() && slot && slot->isAI()))
							{
								// it's one of my type.  Remove it.
								handleStartPositionSelection(playerIdxInPos, -1);
							}
						}
					}
				}
				break;
			}

		//-------------------------------------------------------------------------------------------------
		case GEM_UPDATE_TEXT:
			{
				if ((GameWindow *)mData1 != textEntryChat)
					return MSG_IGNORED;

				UpdateGameSetupChatCompletionHint();
				break;
			}
		//-------------------------------------------------------------------------------------------------
		case GEM_TAB_COMPLETE:
			{
				if ((GameWindow *)mData1 != textEntryChat)
					return MSG_IGNORED;

				CompleteGameSetupChat(mData2 != 0);
				break;
			}
		//-------------------------------------------------------------------------------------------------
		case GEM_EDIT_DONE:
			{
				GameWindow *control = (GameWindow *)mData1;
				Int controlID = control->winGetWindowId();
				// Take the user's input and echo it into the chat window as well as
				// send it to the other clients on the lan
				if ( control == textEntryCameraHeight )
				{
					commitCameraHeight();
				}
				else if ( controlID == textEntryChatID )
				{

					// read the user's input
					txtInput.set(GadgetTextEntryGetText( textEntryChat ));
					// Clear the text entry line
					GadgetTextEntrySetText(textEntryChat, UnicodeString::TheEmptyString);
					s_gameSetupChatCycler.Reset();
					// Clean up the text (remove leading/trailing chars, etc)
					txtInput.trim();
					// Echo the user's input to the chat window
					if (!txtInput.isEmpty())
					{
						if (!GenOnlineHandleGameSetupSlashCommands(txtInput))
						{
							GenOnlineLobbyInterface* pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
							if (pLobbyInterface != nullptr)
							{
								pLobbyInterface->SendChatMessageToCurrentLobby(txtInput, false);
							}
						}
					}

				}
				break;
			}
		//-------------------------------------------------------------------------------------------------
		default:
			return MSG_IGNORED;
	}
	return MSG_HANDLED;
}


void OnKickedFromLobby()
{
	// A kick during a match comes from staff, and that kick also ends the session, which leaves to the main menu after the match.
	if (TheGenOnlineGame != nullptr && TheGenOnlineGame->isGameInProgress())
	{
		NetworkLog(ELogVerbosity::LOG_RELEASE, "Kicked from the lobby during a match, the session teardown leaves to the main menu");
		return;
	}

	// can't see ourselves
	buttonPushed = true;

	if (TheGenOnlineGame != nullptr)
	{
		TheGenOnlineGame->reset();
	}

	GSMessageBoxOk(TheGameText->fetch("GUI:GSErrorTitle"), TheGameText->fetch("GUI:GSKicked"));
	nextScreen = "Menus/GenOnlineCustomLobby.wnd";
	TheShell->pop();
}

static void statsMoveStartPosition(Int slot, Int position)
{
	handleStartPositionSelection(slot, position);
}

Bool GenOnlineGameSetupMenuStatsLobby( StatsLobbyScreen& out )
{
	if (!s_gameSetupMenuOpen || !parentWOLGameSetup || !buttonStart)
		return FALSE;

	GenOnlineLobbyInterface* pLobbyInterface = GenOnlineServicesManager::GetInterface<GenOnlineLobbyInterface>();
	if (pLobbyInterface == nullptr || !pLobbyInterface->IsInLobby())
		return FALSE;

	out.game = pLobbyInterface->GetCurrentGame();
	if (out.game == nullptr)
		return FALSE;

	out.isHost = pLobbyInterface->IsHost();
	out.localSlot = out.game->getLocalSlotNum();
	if (buttonPushed)
		out.blocked = "the screen is leaving or starting the game";
	else if (GenOnlineMapSelectLayout)
		out.blocked = "the map selector is open";
	else if (!initDone)
		out.blocked = "the screen is still opening";
	out.comboPlayer = comboBoxPlayer;
	out.comboColor = comboBoxColor;
	out.comboTemplate = comboBoxPlayerTemplate;
	out.comboTeam = comboBoxTeam;
	out.buttonStartPosition = buttonMapStartPosition;
	out.comboStartingCash = comboBoxStartingCash;
	out.checkLimitSuperweapons = checkBoxLimitSuperweapons;
	out.buttonSelectMap = buttonSelectMap;
	out.buttonStart = buttonStart;
	out.moveStartPosition = statsMoveStartPosition;
	out.applyMap = GenOnlineMapSelectMenuApplyMap;
	return TRUE;
}

bool GenOnlineMapSelectOpen()
{
	return GenOnlineMapSelectLayout != nullptr;
}
