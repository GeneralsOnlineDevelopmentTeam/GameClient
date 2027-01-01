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
// FILE: LanGameOptionsMenu.cpp
// Author: Chris Huybregts, October 2001
// Description: Lan Game Options Menu
///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <algorithm>
#include <string>


#include "Common/PlayerTemplate.h"
#include "Common/GameEngine.h"
#include "Common/UserPreferences.h"
#include "Common/QuotedPrintable.h"
#include "GameClient/AnimateWindowManager.h"
#include "GameClient/WindowLayout.h"
#include "GameClient/Gadget.h"
#include "GameClient/Shell.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GadgetListBox.h"
#include "GameClient/GadgetComboBox.h"
#include "GameClient/GadgetTextEntry.h"
#include "GameClient/GadgetStaticText.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GadgetCheckBox.h"
#include "GameClient/MapUtil.h"
#include "GameClient/Mouse.h"
#include "GameClient/GameWindowTransitions.h"
#include "GameClient/ChallengeGenerals.h"
#include "GameNetwork/GameSpy/LobbyUtils.h"

#include "GameNetwork/FirewallHelper.h"
#include "GameNetwork/LANAPI.h"
#include "GameNetwork/IPEnumeration.h"
#include "GameNetwork/LANAPICallbacks.h"
#include "Common/MultiplayerSettings.h"
#include "GameClient/GameText.h"
#include "GameNetwork/GUIUtil.h"
#if defined(GENONLINE)
#include "GameClient/GenOnlineLanLobby.h"
#include "Common/PlayerTemplate.h"
#include "GameClient/GenOnlineStartingCash.h"
#include "GameNetwork/GenOnline/GenOnlineReadyLock.h"
#include "GameNetwork/GenOnline/GenOnlineDefines.h"
#endif
#if defined(GENONLINE)
#include "Common/LocalApiLobby.h"
#endif


extern char *LANnextScreen;
extern Bool LANisShuttingDown;
extern Bool LANbuttonPushed;
extern void MapSelectorTooltip(GameWindow *window, WinInstanceData *instData,	UnsignedInt mouse);
extern void gameAcceptTooltip(GameWindow *window, WinInstanceData *instData, UnsignedInt mouse);
Color white = GameMakeColor( 255, 255, 255, 255 );
static bool s_isIniting = FALSE;
// window ids ------------------------------------------------------------------------------
static NameKeyType parentLanGameOptionsID = NAMEKEY_INVALID;

// GenOnline @feature arcticdolphin 28/11/2026 The rows of the screen are the slots of the game, its layout has no rows past them.
static Int lanSlots()
{
#if defined(GENONLINE)
	return (TheLAN && TheLAN->GetMyGame()) ? TheLAN->GetMyGame()->getSlotCount() : GENONLINE_RETAIL_SLOTS;
#else
	return MAX_SLOTS;
#endif
}

static NameKeyType comboBoxPlayerID[MAX_SLOTS] = { NAMEKEY_INVALID,NAMEKEY_INVALID,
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

static NameKeyType textEntryChatID = NAMEKEY_INVALID;
static NameKeyType textEntryMapDisplayID = NAMEKEY_INVALID;
static NameKeyType buttonBackID = NAMEKEY_INVALID;
static NameKeyType buttonStartID = NAMEKEY_INVALID;
static NameKeyType buttonChatID = NAMEKEY_INVALID;
static NameKeyType buttonSelectMapID = NAMEKEY_INVALID;
static NameKeyType checkboxLimitSuperweaponsID = NAMEKEY_INVALID;
static NameKeyType comboBoxStartingCashID = NAMEKEY_INVALID;
static NameKeyType windowMapID = NAMEKEY_INVALID;
// Window Pointers ------------------------------------------------------------------------
static GameWindow *parentLanGameOptions = nullptr;
static GameWindow *buttonBack = nullptr;
static GameWindow *buttonStart = nullptr;
static GameWindow *buttonSelectMap = nullptr;
static GameWindow *buttonChat = nullptr;
static GameWindow *textEntryChat = nullptr;
static GameWindow *textEntryMapDisplay = nullptr;
static GameWindow *checkboxLimitSuperweapons = nullptr;
static GameWindow *comboBoxStartingCash = nullptr;
#if defined(GENONLINE)
static GameWindow *checkBoxLimitArmies = nullptr;
static Bool s_startingCashFocused = FALSE;
static GameWindow *cameraHeightLabel = nullptr;
static GameWindow *textEntryCameraHeight = nullptr;
static Bool s_cameraHeightFocused = FALSE;
static GameWindow *checkBoxAllowObservers = nullptr;
#endif
static GameWindow *windowMap = nullptr;

static GameWindow *comboBoxPlayer[MAX_SLOTS] = {0};
static GameWindow *buttonAccept[MAX_SLOTS] = {0};

static GameWindow *comboBoxColor[MAX_SLOTS] = {0};

static GameWindow *comboBoxPlayerTemplate[MAX_SLOTS] = {0};

static GameWindow *comboBoxTeam[MAX_SLOTS] = {0};

//static GameWindow *buttonStartPosition[MAX_SLOTS] = {0};
//
static GameWindow *buttonMapStartPosition[MAX_SLOTS] = {0};

//external declarations of the Gadgets the callbacks can use
GameWindow *listboxChatWindowLanGame = nullptr;
NameKeyType listboxChatWindowLanGameID = NAMEKEY_INVALID;
WindowLayout *mapSelectLayout = nullptr;

static Int getNextSelectablePlayer(Int start)
{
	LANGameInfo *game = TheLAN->GetMyGame();
	if (!game->amIHost())
		return -1;
	for (Int j=start; j<lanSlots(); ++j)
	{
		LANGameSlot *slot = game->getLANSlot(j);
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
	if (!game->amIHost() || (slot && slot->getPlayerTemplate() != PLAYERTEMPLATE_OBSERVER))
		return game->getLocalSlotNum();

	for (Int i=0; i<lanSlots(); ++i)
	{
		slot = game->getConstSlot(i);
		if (slot && slot->isAI())
			return i;
	}

	return game->getLocalSlotNum();
}

void updateMapStartSpots( GameInfo *myGame, GameWindow *buttonMapStartPositions[], Bool onLoadScreen = FALSE );
void positionStartSpots( GameInfo *myGame, GameWindow *buttonMapStartPositions[], GameWindow *mapWindow);
void LanPositionStartSpots()
{

	positionStartSpots( TheLAN->GetMyGame(), buttonMapStartPosition, windowMap);
}
static void playerTooltip(GameWindow *window,
													WinInstanceData *instData,
													UnsignedInt mouse)
{
	Int idx = -1;
	Int i=0;
	for (; i<lanSlots(); ++i)
	{
		if (window && window == GadgetComboBoxGetEditBox(comboBoxPlayer[i]))
		{
			idx = i;
			break;
		}
	}
	if (idx == -1)
		return;

	// TheSuperHackers @bugfix Okladnoj 17/10/2026 Check that the game still exists as it is deleted while the setup screen fades out after the host left.
	LANGameInfo *myGame = TheLAN->GetMyGame();
	if (!myGame)
		return;

#if defined(GENONLINE)
	LANGameSlot *slot = myGame->getLANSlot(idx);
#else
	LANGameSlot *slot = myGame->getLANSlot(i);
#endif
	if (!slot)
		return;

	LANPlayer *player = slot->getUser();
	if (!player)
	{
#if defined(GENONLINE)
		DEBUG_ASSERTCRASH(myGame->getIP(idx) == 0, ("No player info in listbox!"));
#else
		DEBUG_ASSERTCRASH(myGame->getIP(i) == 0, ("No player info in listbox!"));
#endif
		TheMouse->setCursorTooltip( UnicodeString::TheEmptyString );
		return;
	}

	setLANPlayerTooltip(player);
}

void StartPressed()
{
	LANGameInfo *myGame = TheLAN->GetMyGame();

	Bool isReady = true;
	Bool allHaveMap = true;
	Int playerCount = 0;
	if (!myGame)
	{
		return;
	}
	myGame->getLANSlot(0)->setAccept(); // cause we are, of course!

	int i;

	int numUsers = 0;
	int numHumans = 0;
	for (i=0; i<lanSlots(); ++i)
	{
		GameSlot *slot = myGame->getSlot(i);
		if (slot && slot->isOccupied() && slot->getPlayerTemplate() != PLAYERTEMPLATE_OBSERVER)
		{
			if (slot && slot->isHuman())
				numHumans++;
			numUsers++;
		}
	}

	// Check for too many players
	const MapMetaData *md = TheMapCache->findMap( myGame->getMap() );
	if (!md || md->m_numPlayers < numUsers)
	{
		if (TheLAN->AmIHost())
		{
			UnicodeString text;
			text.format(TheGameText->fetch("LAN:TooManyPlayers"), (md)?md->m_numPlayers:0);
			TheLAN->OnChat(L"SYSTEM", TheLAN->GetLocalIP(), text, LANAPI::LANCHAT_SYSTEM);
		}
		return;
	}

	// Check for observer + AI players
	if (TheGlobalData->m_netMinPlayers && !numHumans)
	{
		if (TheLAN->AmIHost())
		{
			UnicodeString text = TheGameText->fetch("GUI:NeedHumanPlayers");
			TheLAN->OnChat(L"SYSTEM", TheLAN->GetLocalIP(), text, LANAPI::LANCHAT_SYSTEM);
		}
		return;
	}

	// Check for too few players
	if (numUsers < TheGlobalData->m_netMinPlayers)
	{
		if (TheLAN->AmIHost())
		{
			UnicodeString text;
			text.format(TheGameText->fetch("LAN:NeedMorePlayers"),numUsers);
			TheLAN->OnChat(L"SYSTEM", TheLAN->GetLocalIP(), text, LANAPI::LANCHAT_SYSTEM);
		}
		return;
	}

	// Check for too few teams
	int numRandom = 0;
	std::set<Int> teams;
	for (i=0; i<lanSlots(); ++i)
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
		if (TheLAN->AmIHost())
		{
			UnicodeString text;
			text.format(TheGameText->fetch("LAN:NeedMoreTeams"));
			TheLAN->OnChat(L"SYSTEM", TheLAN->GetLocalIP(), text, LANAPI::LANCHAT_SYSTEM);
		}
		return;
	}

	if (numRandom + teams.size() < 2)
	{
		UnicodeString text;
		text.format(TheGameText->fetch("GUI:SandboxMode"));
			TheLAN->OnChat(L"SYSTEM", TheLAN->GetLocalIP(), text, LANAPI::LANCHAT_SYSTEM);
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
#if defined(GENONLINE)
		// GenOnline @bugfix arcticdolphin 09/11/2026 The map name hides the folders of the user.
		mapDisplayName = getMapNameFromPath(myGame->getMap());
#else
		mapDisplayName.format(L"%hs", myGame->getMap().str());
#endif
		willTransfer = WouldMapTransfer(myGame->getMap());
	}
	for( i = 0; i < lanSlots(); i++ )
	{
		LANGameSlot *slot = myGame->getLANSlot(i);
		if( slot->isHuman() && !slot->isAccepted())
		{
			isReady = false;
			if (!willTransfer)
			{
				if (!slot->hasMap())
				{
					UnicodeString msg;
					msg.format(TheGameText->fetch("GUI:PlayerNoMap"), slot->getName().str(), mapDisplayName.str());
					GadgetListBoxAddEntryText(listboxChatWindowLanGame, msg , chatSystemColor, -1, 0);
					allHaveMap = false;
				}
			}
		}
		if( slot->isHuman() && slot->getPlayerTemplate() != PLAYERTEMPLATE_OBSERVER )
			playerCount++;
	}

	if(isReady)
	{
		for( i = 0; i < lanSlots(); i++ )
		{
			LANGameSlot *slot = myGame->getLANSlot(i);
			if (slot && slot->isOpen())
			{
				slot->setState( SLOT_CLOSED );
				GadgetComboBoxSetSelectedPos(comboBoxPlayer[i], SLOT_CLOSED);
			}
		}
		Int seconds = TheMultiplayerSettings->getStartCountdownTimerSeconds();
		if (seconds)
			TheLAN->RequestGameStartTimer(seconds);
		else
			TheLAN->RequestGameStart();
		LANEnableStartButton(false);
	}
	else
	{
		// Does everyone have the map?
		if (allHaveMap)
		{
			GadgetListBoxAddEntryText(listboxChatWindowLanGame, TheGameText->fetch("GUI:NotifiedStartIntent") , chatSystemColor, -1, 0);
			TheLAN->RequestAccept();
		}
	}

}

void LANEnableStartButton(Bool enabled)
{
#if defined(GENONLINE)
	// GenOnline @bugfix arcticdolphin 15/12/2026 The LAN game resets its accepts while the options menu is closed, during map select among others.
	if (buttonStart == nullptr || buttonSelectMap == nullptr)
		return;
#endif
	buttonStart->winEnable(enabled);
	buttonSelectMap->winEnable(enabled);
}

#if defined(GENONLINE)
// GenOnline @feature arcticdolphin 20/12/2026 A ready client that edits an own field takes the ready state back before the edit goes to the host.
static void cancelReadyForEdit(LANGameInfo *game, Int slotNum)
{
	if (game->amIHost() || slotNum != game->getLocalSlotNum() || !AreSlotListUpdatesEnabled() || s_isIniting)
	{
		return;
	}
	LANGameSlot *slot = game->getLANSlot(slotNum);
	if (slot->isAccepted())
	{
		TheLAN->RequestAccept();
		slot->unAccept();
	}
}

// GenOnline @feature arcticdolphin 20/12/2026 A player who left the last LAN game as an observer starts the next game as an observer again when that game allows observers.
static Bool savedObserver(LANPreferences &pref)
{
	LANPreferences::const_iterator saved = pref.find("PlayerTemplate");
	return saved != pref.end() && atoi(saved->second.str()) == PLAYERTEMPLATE_OBSERVER;
}

static Bool localSlotAccepted(LANGameInfo *game)
{
	return game != nullptr && game->getLocalSlotNum() >= 0 && game->getLANSlot(game->getLocalSlotNum())->isAccepted();
}
#endif

static void handleColorSelection(int index)
{
	GameWindow *combo = comboBoxColor[index];
	Int color, selIndex;
	GadgetComboBoxGetSelectedPos(combo, &selIndex);
	color = (Int)(intptr_t)GadgetComboBoxGetItemData(combo, selIndex);

	LANGameInfo *myGame = TheLAN->GetMyGame();

	if (myGame)
	{
		LANGameSlot * slot = myGame->getLANSlot(index);
		if (color == slot->getColor())
			return;

		if (color >= -1 && color < TheMultiplayerSettings->getNumColors())
		{
			Bool colorAvailable = TRUE;
			if(color != -1 )
			{
				for(Int i=0; i <lanSlots(); i++)
				{
					LANGameSlot *checkSlot = myGame->getLANSlot(i);
					if(color == checkSlot->getColor() && slot != checkSlot)
					{
						colorAvailable = FALSE;
						break;
					}
				}
			}
			if(!colorAvailable)
				return;
		}

#if defined(GENONLINE)
		cancelReadyForEdit(myGame, index);
#endif
		slot->setColor(color);

		if (myGame->amIHost())
		{
			if (!s_isIniting)
			{
				// send around a new slotlist
				TheLAN->RequestGameOptions(GenerateGameOptionsString(), true);
				lanUpdateSlotList();
			}
		}
		else
		{
			// request the color from the host
			if (!slot->isLocalPlayer() || !AreSlotListUpdatesEnabled())
				return;

			AsciiString options;
			options.format("Color=%d", color);
			TheLAN->RequestGameOptions(options, true);
		}
	}
}

static void handlePlayerTemplateSelection(int index)
{
	GameWindow *combo = comboBoxPlayerTemplate[index];
	Int playerTemplate, selIndex;
	GadgetComboBoxGetSelectedPos(combo, &selIndex);
	playerTemplate = (Int)(intptr_t)GadgetComboBoxGetItemData(combo, selIndex);
	LANGameInfo *myGame = TheLAN->GetMyGame();

	if (myGame)
	{
		LANGameSlot * slot = myGame->getLANSlot(index);
		if (playerTemplate == slot->getPlayerTemplate())
			return;

		Int oldTemplate = slot->getPlayerTemplate();
#if defined(GENONLINE)
		cancelReadyForEdit(myGame, index);
#endif
		slot->setPlayerTemplate(playerTemplate);

		if (oldTemplate == PLAYERTEMPLATE_OBSERVER)
		{
			// was observer, so populate color & team with all, and enable
			GadgetComboBoxSetSelectedPos(comboBoxColor[index], 0);
			GadgetComboBoxSetSelectedPos(comboBoxTeam[index], 0);
			slot->setStartPos(-1);
		}
		else if (playerTemplate == PLAYERTEMPLATE_OBSERVER)
		{
			// is becoming observer, so populate color & team with random only, and disable
			GadgetComboBoxSetSelectedPos(comboBoxColor[index], 0);
			GadgetComboBoxSetSelectedPos(comboBoxTeam[index], 0);
			slot->setStartPos(-1);
		}

		myGame->resetAccepted();

		if (myGame->amIHost())
		{
			if (!s_isIniting)
			{
				// send around a new slotlist
				TheLAN->RequestGameOptions(GenerateGameOptionsString(), true);
				lanUpdateSlotList();
			}
		}
		else
		{
			// request the playerTemplate from the host
			if (AreSlotListUpdatesEnabled())
			{
				AsciiString options;
				options.format("PlayerTemplate=%d", playerTemplate);
				TheLAN->RequestGameOptions(options, true);
			}
		}
	}
}

static void handleStartPositionSelection(Int player, int startPos)
{
	LANGameInfo *myGame = TheLAN->GetMyGame();

	if (myGame)
	{
		LANGameSlot * slot = myGame->getLANSlot(player);
		if (startPos == slot->getStartPos())
			return;
		Bool skip = FALSE;
		if (startPos < 0)
		{
			skip = TRUE;
		}

		if(!skip)
		{
			Bool isAvailable = TRUE;
			for(Int i = 0; i < lanSlots(); ++i)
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
#if defined(GENONLINE)
		cancelReadyForEdit(myGame, player);
#endif
		slot->setStartPos(startPos);

		if (myGame->amIHost())
		{
			if (!s_isIniting)
			{
				// send around a new slotlist
				myGame->resetAccepted();
				TheLAN->RequestGameOptions(GenerateGameOptionsString(), true);
				lanUpdateSlotList();
			}
		}
		else
		{
			// request the color from the host
			if (AreSlotListUpdatesEnabled())
			{
				AsciiString options;
				options.format("StartPos=%d", slot->getStartPos());
				TheLAN->RequestGameOptions(options, true);
			}
		}
	}
}



static void handleTeamSelection(int index)
{
	GameWindow *combo = comboBoxTeam[index];
	Int team, selIndex;
	GadgetComboBoxGetSelectedPos(combo, &selIndex);
	team = (Int)(intptr_t)GadgetComboBoxGetItemData(combo, selIndex);
	LANGameInfo *myGame = TheLAN->GetMyGame();

	if (myGame)
	{
		LANGameSlot * slot = myGame->getLANSlot(index);
		if (team == slot->getTeamNumber())
			return;

#if defined(GENONLINE)
		cancelReadyForEdit(myGame, index);
#endif
		slot->setTeamNumber(team);
		myGame->resetAccepted();

		if (myGame->amIHost())
		{
			if (!s_isIniting)
			{
				// send around a new slotlist
				myGame->resetAccepted();
				TheLAN->RequestGameOptions(GenerateGameOptionsString(), true);
				lanUpdateSlotList();
			}
		}
		else
		{
			// request the team from the host
			if (AreSlotListUpdatesEnabled())
			{
				AsciiString options;
				options.format("Team=%d", team);
				TheLAN->RequestGameOptions(options, true);
			}
		}
	}
}

#if defined(GENONLINE)
static void populateArmies( GameInfo *myGame );

// Sends a host change of the camera limit or the observer seats like the other settings.
static void sendLanSetupChange( LANGameInfo *myGame )
{
  myGame->resetAccepted();
  if ( myGame->amIHost() && !s_isIniting )
  {
    TheLAN->RequestGameOptions( GenerateGameOptionsString(), true );
    lanUpdateSlotList();
  }
}

static void handleCameraHeightEntry()
{
  LANGameInfo *myGame = TheLAN ? TheLAN->GetMyGame() : nullptr;
  if ( myGame == nullptr || !myGame->amIHost() )
    return;
  const Int current = myGame->getMaxCameraHeight() > 0 ? myGame->getMaxCameraHeight() : GENONLINE_DEFAULT_LOBBY_CAMERA_ZOOM;
  const Int height = GenOnlineCameraFieldRead( textEntryCameraHeight, current );
  GenOnlineCameraFieldShow( textEntryCameraHeight, height );
  if ( height == current )
    return;
  myGame->setMaxCameraHeight( height );
  sendLanSetupChange( myGame );
}

// A slot on Observer goes to Random once the host stops allowing observers.
static void handleAllowObserversClick()
{
  LANGameInfo *myGame = TheLAN ? TheLAN->GetMyGame() : nullptr;
  if ( myGame == nullptr || checkBoxAllowObservers == nullptr || !myGame->amIHost() )
    return;
  myGame->setAllowObservers( GadgetCheckBoxIsChecked( checkBoxAllowObservers ) );
  for ( Int i = 0; i < lanSlots() && !myGame->getAllowObservers(); ++i )
  {
    GameSlot *slot = myGame->getSlot( i );
    if ( slot != nullptr && slot->getPlayerTemplate() == PLAYERTEMPLATE_OBSERVER )
      slot->setPlayerTemplate( PLAYERTEMPLATE_RANDOM );
  }
  populateArmies( myGame );
  sendLanSetupChange( myGame );
}
#endif

static void handleStartingCashSelection()
{
  LANGameInfo *myGame = TheLAN->GetMyGame();

  if (myGame)
  {
#if defined(GENONLINE)
    // the field takes a typed amount, an empty field keeps the current one
    UnsignedInt value = GenOnlineStartingCashParse(GadgetComboBoxGetText(comboBoxStartingCash));
    if (value == 0)
      value = myGame->getStartingCash().countMoney();
    GenOnlineStartingCashShow(comboBoxStartingCash, value);
    Money startingCash;
    startingCash.deposit( value, FALSE, FALSE );
#else
    Int selIndex;
    GadgetComboBoxGetSelectedPos(comboBoxStartingCash, &selIndex);

    Money startingCash;
    startingCash.deposit( (UnsignedInt)(uintptr_t)GadgetComboBoxGetItemData( comboBoxStartingCash, selIndex ), FALSE, FALSE );
#endif
    myGame->setStartingCash( startingCash );
    myGame->resetAccepted();

    if (myGame->amIHost())
    {
      if (!s_isIniting)
      {
        // send around the new data
        TheLAN->RequestGameOptions(GenerateGameOptionsString(), true);
        lanUpdateSlotList(); // Update the accepted button UI
      }
    }
  }
}

#if defined(GENONLINE)
// Lists only the armies the game allows, so Limit Armies leaves the three original armies.
static void populateArmies( GameInfo *myGame )
{
  for ( Int i = 0; i < lanSlots(); ++i )
  {
    PopulatePlayerTemplateComboBox( i, comboBoxPlayerTemplate, myGame, myGame->getAllowObservers() && !myGame->getConstSlot( i )->isAI() );
  }
}

// A slot on an army the limit leaves out goes to Random.
static void handleLimitArmiesClick()
{
  GameInfo *myGame = TheLAN ? TheLAN->GetMyGame() : nullptr;
  if ( myGame == nullptr || checkBoxLimitArmies == nullptr )
    return;

  myGame->setOldFactionsOnly( GadgetCheckBoxIsChecked( checkBoxLimitArmies ) );
  for ( Int i = 0; i < lanSlots(); ++i )
  {
    GameSlot *slot = myGame->getSlot( i );
    const PlayerTemplate *army = ( slot != nullptr && slot->getPlayerTemplate() >= 0 ) ? ThePlayerTemplateStore->getNthPlayerTemplate( slot->getPlayerTemplate() ) : nullptr;
    if ( myGame->oldFactionsOnly() && army != nullptr && !army->isOldFaction() )
      slot->setPlayerTemplate( PLAYERTEMPLATE_RANDOM );
  }
  populateArmies( myGame );
  LANGameInfo *lanGame = TheLAN->GetMyGame();
  lanGame->resetAccepted();
  if ( lanGame->amIHost() && !s_isIniting )
  {
    TheLAN->RequestGameOptions( GenerateGameOptionsString(), true );
    lanUpdateSlotList();
  }
}
#endif

static void handleLimitSuperweaponsClick()
{
  LANGameInfo *myGame = TheLAN->GetMyGame();

  if (myGame)
  {
    // At the moment, 1 and 0 are the only choices supported in the GUI, though the system could
    // support more.
    if ( GadgetCheckBoxIsChecked( checkboxLimitSuperweapons ) )
    {
      myGame->setSuperweaponRestriction( 1 );
    }
    else
    {
      myGame->setSuperweaponRestriction( 0 );
    }
    myGame->resetAccepted();

    if (myGame->amIHost())
    {
      if (!s_isIniting)
      {
        // send around a new slotlist
        TheLAN->RequestGameOptions(GenerateGameOptionsString(), true);
        lanUpdateSlotList(); // Update the accepted button UI
      }
    }
  }
}

#if defined(GENONLINE)
// GenOnline @feature arcticdolphin 11/12/2026 The host removes a player, keeps one out or hands the game over from the player's drop-down.
enum { LAN_PLAYER_MENU_KICK = 1, LAN_PLAYER_MENU_KEEP_OUT, LAN_PLAYER_MENU_MAKE_HOST };
static Bool s_playerMenuHuman[MAX_SLOTS];	///< whether the drop-down of a slot holds the entries for a human
static UnicodeString s_hostStartText;			///< the text of the start button for the host, as the layout has it
static UnicodeString s_hostMapText;				///< the text of the map button for the host, as the layout has it

// The host picks the map with the map button, a player suggests one with it.
static void applyMapButton()
{
	if (buttonSelectMap == nullptr || TheLAN == nullptr)
		return;
	buttonSelectMap->winEnable(TRUE);
	buttonSelectMap->winSetText(TheLAN->AmIHost() ? s_hostMapText : TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlineSuggestMap", L"Suggest map"));
}

// GenOnline @bugfix arcticdolphin 13/12/2026 Filling a drop-down selects its first entry, Open, which the host must not read as a choice that removes the player.
static Bool s_fillingPlayerMenu = FALSE;

static void populatePlayerMenu(Int i, Bool human)
{
	GadgetComboBoxReset(comboBoxPlayer[i]);
	s_playerMenuHuman[i] = human;
	LANGameInfo *game = TheLAN->GetMyGame();
	if (game == nullptr || i == game->getLocalSlotNum())
		return;
	static const char *const states[] = { "GUI:Open", "GUI:Closed", "GUI:EasyAI", "GUI:MediumAI", "GUI:HardAI" };
	for (const char *state : states)
		GadgetComboBoxAddEntry(comboBoxPlayer[i], TheGameText->fetch(state), white);
	if (human)
	{
		GadgetComboBoxSetItemData(comboBoxPlayer[i], GadgetComboBoxAddEntry(comboBoxPlayer[i], TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOSetupRemove", L"Remove"), white), (void *)LAN_PLAYER_MENU_KICK);
		GadgetComboBoxSetItemData(comboBoxPlayer[i], GadgetComboBoxAddEntry(comboBoxPlayer[i], TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOSetupRemoveKeepOut", L"Remove and keep out"), white), (void *)LAN_PLAYER_MENU_KEEP_OUT);
		GadgetComboBoxSetItemData(comboBoxPlayer[i], GadgetComboBoxAddEntry(comboBoxPlayer[i], TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOSetupMakeHost", L"Make host"), white), (void *)LAN_PLAYER_MENU_MAKE_HOST);
	}
	s_fillingPlayerMenu = TRUE;
	GadgetComboBoxSetSelectedPos(comboBoxPlayer[i], 0);
	s_fillingPlayerMenu = FALSE;
}

// The drop-downs follow who sits in a slot. Outside the handler of a selection, which may be the one of the drop-down that changes.
static void updatePlayerMenus()
{
	LANGameInfo *game = TheLAN != nullptr ? TheLAN->GetMyGame() : nullptr;
	if (game == nullptr || !game->isInGame() || buttonStart == nullptr || !TheLAN->AmIHost())
		return;
	Bool changed = FALSE;
	for (Int i = 0; i < lanSlots(); ++i)
	{
		const Bool human = i != game->getLocalSlotNum() && game->getLANSlot(i)->isHuman();
		if (comboBoxPlayer[i] != nullptr && human != s_playerMenuHuman[i])
		{
			populatePlayerMenu(i, human);
			changed = TRUE;
		}
	}
	if (changed)
		lanUpdateSlotList();
}

void lanApplyRole()
{
	LANGameInfo *game = TheLAN != nullptr ? TheLAN->GetMyGame() : nullptr;
	if (game == nullptr || buttonStart == nullptr)
		return;
	const Bool host = TheLAN->AmIHost();
	buttonStart->winSetText(host ? s_hostStartText : TheGameText->fetch("GUI:Accept"));
	applyMapButton();
	checkboxLimitSuperweapons->winEnable(host);
	if (checkBoxLimitArmies != nullptr)
		checkBoxLimitArmies->winEnable(host);
	comboBoxStartingCash->winEnable(host);
	if (textEntryCameraHeight != nullptr)
		textEntryCameraHeight->winEnable(host);
	if (checkBoxAllowObservers != nullptr)
		checkBoxAllowObservers->winEnable(host);
	for (Int i = 0; i < lanSlots(); ++i)
	{
		populatePlayerMenu(i, FALSE);
		comboBoxPlayer[i]->winEnable(host && i != game->getLocalSlotNum());
	}
	lanUpdateSlotList();
	updateGameOptions();
}
#endif

void lanUpdateSlotList()
{
	if(!AreSlotListUpdatesEnabled() || s_isIniting)
		return;
	UpdateSlotList( TheLAN->GetMyGame(), comboBoxPlayer, comboBoxColor,
		comboBoxPlayerTemplate, comboBoxTeam, buttonAccept, buttonStart, buttonMapStartPosition);
#if defined(GENONLINE)
	// GenOnline @feature arcticdolphin 20/12/2026 A ready player sees the seconds of the field lock on the button, and editing an own field after the lock cancels the ready state.
	LANGameInfo *game = TheLAN->GetMyGame();
	if (game != nullptr && buttonStart != nullptr && game->isInGame() && !game->amIHost() && game->getLocalSlotNum() >= 0)
	{
		UnicodeString label = TheGameText->fetch("GUI:Accept");
		const Int lockMs = GenOnlineReadyFieldLockMs(game);
		if (localSlotAccepted(game) && lockMs > 0)
		{
			label.format(L"%ls (%d)", TheGameText->fetch("GUI:Accept").str(), GenOnlineReadyLockSeconds(lockMs));
		}
		buttonStart->winSetText(label);
	}
#endif

	updateMapStartSpots(TheLAN->GetMyGame(), buttonMapStartPosition);
}

//-------------------------------------------------------------------------------------------------
/** Initialize the Gadgets Options Menu */
//-------------------------------------------------------------------------------------------------
void InitLanGameGadgets()
{
	//Initialize the gadget IDs
	parentLanGameOptionsID = TheNameKeyGenerator->nameToKey( "LanGameOptionsMenu.wnd:LanGameOptionsMenuParent" );
	buttonBackID = TheNameKeyGenerator->nameToKey( "LanGameOptionsMenu.wnd:ButtonBack" );
	buttonStartID = TheNameKeyGenerator->nameToKey( "LanGameOptionsMenu.wnd:ButtonStart" );
	textEntryChatID = TheNameKeyGenerator->nameToKey( "LanGameOptionsMenu.wnd:TextEntryChat" );
	textEntryMapDisplayID = TheNameKeyGenerator->nameToKey( "LanGameOptionsMenu.wnd:TextEntryMapDisplay" );
	listboxChatWindowLanGameID = TheNameKeyGenerator->nameToKey( "LanGameOptionsMenu.wnd:ListboxChatWindowLanGame" );
	buttonChatID = TheNameKeyGenerator->nameToKey( "LanGameOptionsMenu.wnd:ButtonEmote" ); // TODO Rename ButtonEmote to ButtonChat in .wnd file
	buttonSelectMapID = TheNameKeyGenerator->nameToKey( "LanGameOptionsMenu.wnd:ButtonSelectMap" );
  checkboxLimitSuperweaponsID = TheNameKeyGenerator->nameToKey( "LanGameOptionsMenu.wnd:CheckboxLimitSuperweapons" );
  comboBoxStartingCashID = TheNameKeyGenerator->nameToKey( "LanGameOptionsMenu.wnd:ComboBoxStartingCash" );
	windowMapID = TheNameKeyGenerator->nameToKey( "LanGameOptionsMenu.wnd:MapWindow" );

	// Initialize the pointers to our gadgets
	parentLanGameOptions = TheWindowManager->winGetWindowFromId( nullptr, parentLanGameOptionsID );
	DEBUG_ASSERTCRASH(parentLanGameOptions, ("Could not find the parentLanGameOptions"));
	buttonChat = TheWindowManager->winGetWindowFromId( parentLanGameOptions,buttonChatID  );
	DEBUG_ASSERTCRASH(buttonChat, ("Could not find the buttonChat"));
	buttonSelectMap = TheWindowManager->winGetWindowFromId( parentLanGameOptions,buttonSelectMapID  );
#if defined(GENONLINE)
	s_hostMapText = buttonSelectMap->winGetText();
#endif
	DEBUG_ASSERTCRASH(buttonSelectMap, ("Could not find the buttonSelectMap"));
	buttonStart = TheWindowManager->winGetWindowFromId( parentLanGameOptions,buttonStartID  );
#if defined(GENONLINE)
	s_hostStartText = buttonStart->winGetText();
	memset(s_playerMenuHuman, 0, sizeof(s_playerMenuHuman));
#endif
	DEBUG_ASSERTCRASH(buttonStart, ("Could not find the buttonStart"));
	buttonBack = TheWindowManager->winGetWindowFromId( parentLanGameOptions,  buttonBackID);
	DEBUG_ASSERTCRASH(buttonBack, ("Could not find the buttonBack"));
	listboxChatWindowLanGame = TheWindowManager->winGetWindowFromId( parentLanGameOptions, listboxChatWindowLanGameID );
	DEBUG_ASSERTCRASH(listboxChatWindowLanGame, ("Could not find the listboxChatWindowLanGame"));
	textEntryChat = TheWindowManager->winGetWindowFromId( parentLanGameOptions, textEntryChatID );
	DEBUG_ASSERTCRASH(textEntryChat, ("Could not find the textEntryChat"));
	textEntryMapDisplay = TheWindowManager->winGetWindowFromId( parentLanGameOptions, textEntryMapDisplayID );
	DEBUG_ASSERTCRASH(textEntryMapDisplay, ("Could not find the textEntryMapDisplay"));
  checkboxLimitSuperweapons = TheWindowManager->winGetWindowFromId( parentLanGameOptions, checkboxLimitSuperweaponsID );
  DEBUG_ASSERTCRASH(checkboxLimitSuperweapons, ("Could not find the checkboxLimitSuperweapons"));
  comboBoxStartingCash = TheWindowManager->winGetWindowFromId( parentLanGameOptions, comboBoxStartingCashID );
  DEBUG_ASSERTCRASH(comboBoxStartingCash, ("Could not find the comboBoxStartingCash"));
	PopulateStartingCashComboBox(comboBoxStartingCash, TheLAN->GetMyGame());
#if defined(GENONLINE)
	GenOnlineStartingCashSetup(comboBoxStartingCash);
	s_startingCashFocused = FALSE;
	cameraHeightLabel = TheWindowManager->winGetWindowFromId( parentLanGameOptions, TheNameKeyGenerator->nameToKey( "LanGameOptionsMenu.wnd:MaxCameraHeightLabel" ) );
	textEntryCameraHeight = TheWindowManager->winGetWindowFromId( parentLanGameOptions, TheNameKeyGenerator->nameToKey( "LanGameOptionsMenu.wnd:TextEntryMaxCameraHeight" ) );
	s_cameraHeightFocused = FALSE;
	GenOnlineCameraFieldSetup( cameraHeightLabel, textEntryCameraHeight );
	// GenOnline @bugfix arcticdolphin 15/12/2026 The column headings and the starting cash label take the look of the lobby section labels as on the skirmish and online setups.
	GenOnlineStyleSetupHeadings( parentLanGameOptions, "LanGameOptionsMenu.wnd" );
	GenOnlineCameraFieldShow( textEntryCameraHeight, TheLAN->GetMyGame()->getMaxCameraHeight() );
	checkBoxAllowObservers = TheWindowManager->winGetWindowFromId( parentLanGameOptions, TheNameKeyGenerator->nameToKey( "LanGameOptionsMenu.wnd:CheckBoxAllowObservers" ) );
	if ( checkBoxAllowObservers != nullptr )
	{
		GadgetCheckBoxSetText( checkBoxAllowObservers, TheGameText->FETCH_OR_SUBSTITUTE( "GUI:AllowObservers", L"Allow Observers" ) );
		GadgetCheckBoxSetChecked( checkBoxAllowObservers, TheLAN->GetMyGame()->getAllowObservers() );
	}
	checkBoxLimitArmies = TheWindowManager->winGetWindowFromId( parentLanGameOptions, TheNameKeyGenerator->nameToKey( "LanGameOptionsMenu.wnd:CheckBoxLimitArmies" ) );
#endif

	windowMap = TheWindowManager->winGetWindowFromId( parentLanGameOptions,windowMapID  );
	DEBUG_ASSERTCRASH(windowMap, ("Could not find the LanGameOptionsMenu.wnd:MapWindow" ));

	Int localSlotNum = TheLAN->GetMyGame()->getLocalSlotNum();
	DEBUG_ASSERTCRASH(localSlotNum >= 0, ("Bad slot number!"));

	//Tooltip function is being set for techBuildings, and supplyDocks
	windowMap->winSetTooltipFunc(MapSelectorTooltip);

	for (Int i = 0; i < lanSlots(); i++)
	{
		AsciiString tmpString;
		tmpString.format("LanGameOptionsMenu.wnd:ComboBoxPlayer%d", i);
		comboBoxPlayerID[i] = TheNameKeyGenerator->nameToKey( tmpString );
		comboBoxPlayer[i] = TheWindowManager->winGetWindowFromId( parentLanGameOptions, comboBoxPlayerID[i] );
		GadgetComboBoxReset(comboBoxPlayer[i]);
		GadgetComboBoxGetEditBox(comboBoxPlayer[i])->winSetTooltipFunc(playerTooltip);

		if(localSlotNum != i)
		{
			GadgetComboBoxAddEntry(comboBoxPlayer[i],TheGameText->fetch("GUI:Open"),white);
			GadgetComboBoxAddEntry(comboBoxPlayer[i],TheGameText->fetch("GUI:Closed"),white);
			GadgetComboBoxAddEntry(comboBoxPlayer[i],TheGameText->fetch("GUI:EasyAI"),white);
			GadgetComboBoxAddEntry(comboBoxPlayer[i],TheGameText->fetch("GUI:MediumAI"),white);
			GadgetComboBoxAddEntry(comboBoxPlayer[i],TheGameText->fetch("GUI:HardAI"),white);
			GadgetComboBoxSetSelectedPos(comboBoxPlayer[i],0);
		}
		/*
		if(i != 0)
		{
			TheLAN->GetMyGame()->getLANSlot(i)->setState(SLOT_OPEN);
		}
		*/

		tmpString.format("LanGameOptionsMenu.wnd:ComboBoxColor%d", i);
		comboBoxColorID[i] = TheNameKeyGenerator->nameToKey( tmpString );
		comboBoxColor[i] = TheWindowManager->winGetWindowFromId( parentLanGameOptions, comboBoxColorID[i] );
		DEBUG_ASSERTCRASH(comboBoxColor[i], ("Could not find the comboBoxColor[%d]",i ));
		PopulateColorComboBox(i, comboBoxColor, TheLAN->GetMyGame());
		GadgetComboBoxSetSelectedPos(comboBoxColor[i], 0);

		tmpString.format("LanGameOptionsMenu.wnd:ComboBoxPlayerTemplate%d", i);
		comboBoxPlayerTemplateID[i] = TheNameKeyGenerator->nameToKey( tmpString );
		comboBoxPlayerTemplate[i] = TheWindowManager->winGetWindowFromId( parentLanGameOptions, comboBoxPlayerTemplateID[i] );
		DEBUG_ASSERTCRASH(comboBoxPlayerTemplate[i], ("Could not find the comboBoxPlayerTemplate[%d]",i ));
		PopulatePlayerTemplateComboBox(i, comboBoxPlayerTemplate, TheLAN->GetMyGame(), TRUE);

		// add tooltips to the player template combobox and listbox
		comboBoxPlayerTemplate[i]->winSetTooltipFunc(playerTemplateComboBoxTooltip);
		GadgetComboBoxGetListBox(comboBoxPlayerTemplate[i])->winSetTooltipFunc(playerTemplateListBoxTooltip);

		tmpString.format("LanGameOptionsMenu.wnd:ComboBoxTeam%d", i);
		comboBoxTeamID[i] = TheNameKeyGenerator->nameToKey( tmpString );
		comboBoxTeam[i] = TheWindowManager->winGetWindowFromId( parentLanGameOptions, comboBoxTeamID[i] );
		DEBUG_ASSERTCRASH(comboBoxTeam[i], ("Could not find the comboBoxTeam[%d]",i ));
		PopulateTeamComboBox(i, comboBoxTeam, TheLAN->GetMyGame());

		tmpString.clear();
		tmpString.format("LanGameOptionsMenu.wnd:ButtonAccept%d", i);
		buttonAcceptID[i] = TheNameKeyGenerator->nameToKey( tmpString );
		buttonAccept[i] = TheWindowManager->winGetWindowFromId( parentLanGameOptions, buttonAcceptID[i] );
		DEBUG_ASSERTCRASH(buttonAccept[i], ("Could not find the buttonAccept[%d]",i ));
		buttonAccept[i]->winSetTooltipFunc(gameAcceptTooltip);
//
//		tmpString.format("LanGameOptionsMenu.wnd:ButtonStartPosition%d", i);
//		buttonStartPositionID[i] = TheNameKeyGenerator->nameToKey( tmpString );
//		buttonStartPosition[i] = TheWindowManager->winGetWindowFromId( parentLanGameOptions, buttonStartPositionID[i] );
//		DEBUG_ASSERTCRASH(buttonStartPosition[i], ("Could not find the ButtonStartPosition[%d]",i ));

		tmpString.format("LanGameOptionsMenu.wnd:ButtonMapStartPosition%d", i);
		buttonMapStartPositionID[i] = TheNameKeyGenerator->nameToKey( tmpString );
		buttonMapStartPosition[i] = TheWindowManager->winGetWindowFromId( parentLanGameOptions, buttonMapStartPositionID[i] );
		DEBUG_ASSERTCRASH(buttonMapStartPosition[i], ("Could not find the ButtonMapStartPosition[%d]",i ));

		if(i !=0 && buttonAccept[i])
			buttonAccept[i]->winHide(TRUE);
	}
	if( buttonAccept[0] )
		GadgetButtonSetEnabledColor(buttonAccept[0], acceptTrueColor );
#if defined(GENONLINE)
	GenOnlineLanReadyBoxes(buttonAccept, lanSlots());
#endif

}

void DeinitLanGameGadgets()
{
	parentLanGameOptions = nullptr;
	buttonChat = nullptr;
	buttonSelectMap = nullptr;
	buttonStart = nullptr;
	buttonBack = nullptr;
	listboxChatWindowLanGame = nullptr;
	textEntryChat = nullptr;
	textEntryMapDisplay = nullptr;
  checkboxLimitSuperweapons = nullptr;
  comboBoxStartingCash = nullptr;
#if defined(GENONLINE)
  checkBoxLimitArmies = nullptr;
#endif
	if (windowMap)
	{
		windowMap->winSetUserData(nullptr);
		windowMap = nullptr;
	}
	for (Int i = 0; i < lanSlots(); i++)
	{
		comboBoxPlayer[i] = nullptr;
		comboBoxColor[i] = nullptr;
		comboBoxPlayerTemplate[i] = nullptr;
		comboBoxTeam[i] = nullptr;
		buttonAccept[i] = nullptr;
//		buttonStartPosition[i] = nullptr;
		buttonMapStartPosition[i] = nullptr;
	}
}

//-------------------------------------------------------------------------------------------------
/** Initialize the Lan Game Options Menu */
//-------------------------------------------------------------------------------------------------
#if defined(GENONLINE)
static Bool s_lanGameOptionsMenuOpen = FALSE;

// The LAN game setup has no commands, so a trimmed non-empty line is sent.
Bool LanGameOptionsMenuSubmitChatLine( UnicodeString text )
{
	text.trim();
	if (!s_lanGameOptionsMenuOpen || TheLAN == nullptr || text.isEmpty())
		return FALSE;

	TheLAN->RequestChat(text, LANAPIInterface::LANCHAT_NORMAL);
	return TRUE;
}

#endif
void LanGameOptionsMenuInit( WindowLayout *layout, void *userData )
{
#if defined(GENONLINE)
	s_lanGameOptionsMenuOpen = TRUE;
#endif
	if (TheLAN->GetMyGame() && TheLAN->GetMyGame()->isGameInProgress())
	{
		// If we init while the game is in progress, we are really returning to the menu
		// after the game.  So, we pop the menu and go back to the lobby.  Whee!
		DEBUG_LOG(("Popping to lobby after a game!"));
		TheShell->popImmediate();
		return;
	}
	s_isIniting = TRUE;

	LANbuttonPushed = false;
	LANisShuttingDown = false;

	//initialize the gadgets
	EnableSlotListUpdates(FALSE);
	InitLanGameGadgets();
	EnableSlotListUpdates(TRUE);
	Int start = 0;

	// Make sure the text fields are clear
	GadgetListBoxReset( listboxChatWindowLanGame );
	GadgetTextEntrySetText(textEntryChat, UnicodeString::TheEmptyString);

	//The dialog needs to react differently depending on whether it's the host or not.
	TheMapCache->updateCache();
	if (TheLAN->AmIHost())
	{
		// read in some prefs
		LANGameInfo *game = TheLAN->GetMyGame();
		LANGameSlot *slot = game->getLANSlot(0);
		LANPreferences pref;
		slot->setColor( pref.getPreferredColor() );
		slot->setPlayerTemplate( pref.getPreferredFaction() );
#if defined(GENONLINE)
		if (game->getAllowObservers() && savedObserver(pref))
		{
			slot->setPlayerTemplate(PLAYERTEMPLATE_OBSERVER);
			slot->setColor(-1);
			slot->setStartPos(-1);
			slot->setTeamNumber(-1);
		}
#endif
		slot->setNATBehavior(FirewallHelperClass::FIREWALL_TYPE_SIMPLE);
		AsciiString mapName = pref.getPreferredMap();
		const MapMetaData *mapData = TheMapCache->findMap(mapName);
		if (mapData != nullptr)
		{
			mapName = mapData->m_fileName;
		}
		game->setMap(mapName);
    game->setStartingCash( pref.getStartingCash() );
    game->setSuperweaponRestriction( pref.getSuperweaponRestricted() ? 1 : 0 );
		if (mapData != nullptr)
		{
			TheLAN->GetMyGame()->getSlot(0)->setMapAvailability(true);
			TheLAN->GetMyGame()->setMapCRC( mapData->m_CRC );
			TheLAN->GetMyGame()->setMapSize( mapData->m_filesize );

			TheLAN->GetMyGame()->adjustSlotsForMap(); // BGC- adjust the slots for the selected map.
		}

		//GadgetTextEntrySetText(comboBoxPlayer[0], TheLAN->GetMyName());
		lanUpdateSlotList();
		updateGameOptions();
		start = 1; // leave my combo boxes usable

		// TheSuperHackers @tweak disable the combo box for the host's player name
		comboBoxPlayer[0]->winEnable(FALSE);
	}
	else
	{

		//DEBUG_LOG(("LanGameOptionsMenuInit(): map is %s", TheLAN->GetMyGame()->getMap().str()));
		buttonStart->winSetText(TheGameText->fetch("GUI:Accept"));
		buttonSelectMap->winEnable( FALSE );
    checkboxLimitSuperweapons->winEnable( FALSE ); // Can look but only host can touch
#if defined(GENONLINE)
    if ( checkBoxLimitArmies != nullptr )
      checkBoxLimitArmies->winEnable( FALSE );
#endif
    comboBoxStartingCash->winEnable( FALSE );      // Ditto
#if defined(GENONLINE)
    if ( textEntryCameraHeight != nullptr )
    	textEntryCameraHeight->winEnable( FALSE );
    if ( checkBoxAllowObservers != nullptr )
    	checkBoxAllowObservers->winEnable( FALSE );
#endif
		TheLAN->GetMyGame()->setMapCRC( TheLAN->GetMyGame()->getMapCRC() );		// force a recheck
		TheLAN->GetMyGame()->setMapSize( TheLAN->GetMyGame()->getMapSize() ); // of if we have the map
		TheLAN->RequestHasMap();
#if defined(GENONLINE)
		{
			LANPreferences pref;
			LANGameInfo *game = TheLAN->GetMyGame();
			const Int localNum = game->getLocalSlotNum();
			if (localNum >= 0 && game->getAllowObservers() && game->getLANSlot(localNum)->getPlayerTemplate() != PLAYERTEMPLATE_OBSERVER && savedObserver(pref))
			{
				AsciiString options;
				options.format("PlayerTemplate=%d", PLAYERTEMPLATE_OBSERVER);
				TheLAN->RequestGameOptions(options, true);
			}
		}
#endif
		lanUpdateSlotList();
		updateGameOptions();
	}
	for (Int i = start; i < lanSlots(); ++i)
	{
		//I'm a client, disable the controls I can't touch.
		if (!TheLAN->AmIHost())
			comboBoxPlayer[i]->winEnable(FALSE);

		comboBoxColor[i]->winEnable(FALSE);
		comboBoxPlayerTemplate[i]->winEnable(FALSE);
		comboBoxTeam[i]->winEnable(FALSE);
//		buttonStartPosition[i]->winEnable(FALSE);
	}

//	for (i = 0; i < lanSlots(); ++i)
//	{
//		if (buttonStartPosition[i])
//			buttonStartPosition[i]->winHide(TRUE); // not picking start spots this way any more
//	}
//
	// Show the Menu
	layout->hide( FALSE );

	// Set Keyboard to Main Parent
	TheWindowManager->winSetFocus( parentLanGameOptions );

	s_isIniting = FALSE;
#if defined(GENONLINE)
	applyMapButton();
#endif

	if (TheLAN->AmIHost())
	{
		TheLAN->RequestGameOptions(GenerateGameOptionsString(),true);
		TheLAN->RequestGameAnnounce();
	}
	lanUpdateSlotList();
	LanPositionStartSpots();
	TheTransitionHandler->setGroup("LanGameOptionsFade");

	// animate controls
	//TheShell->registerWithAnimateManager(buttonBack, WIN_ANIMATION_SLIDE_RIGHT, TRUE, 1);

}

//-------------------------------------------------------------------------------------------------
/** Update options on screen */
//-------------------------------------------------------------------------------------------------
void updateGameOptions()
{
	LANGameInfo *theGame = TheLAN->GetMyGame();
	UnicodeString mapDisplayName;
	if (theGame && AreSlotListUpdatesEnabled())
	{
		const GameSlot *localSlot = theGame->getConstSlot(theGame->getLocalSlotNum());
		const MapMetaData *mapData = TheMapCache->findMap( TheLAN->GetMyGame()->getMap() );
		if (mapData && localSlot && localSlot->hasMap())
		{
			mapDisplayName.format(L"%ls", mapData->m_displayName.str());
		}
		else
		{
#if defined(GENONLINE)
			// GenOnline @tweak arcticdolphin 09/11/2026 The map name without the .map extension.
			mapDisplayName = getMapNameFromPath(TheLAN->GetMyGame()->getMap());
#else
			mapDisplayName.format(L"%hs", getFileName(TheLAN->GetMyGame()->getMap().str()));
#endif
		}
		UnicodeString old = GadgetStaticTextGetText(textEntryMapDisplay);
		if(old.compare(mapDisplayName) != 0)
			LanPositionStartSpots();
		GadgetStaticTextSetText(textEntryMapDisplay, mapDisplayName);

    GadgetCheckBoxSetChecked( checkboxLimitSuperweapons, theGame->getSuperweaponRestriction() != 0 );
#if defined(GENONLINE)
		if ( TheWindowManager->winGetFocus() != GadgetComboBoxGetEditBox(comboBoxStartingCash) )
		  GenOnlineStartingCashShow( comboBoxStartingCash, theGame->getStartingCash().countMoney() );
		  if ( TheWindowManager->winGetFocus() != textEntryCameraHeight )
		  	GenOnlineCameraFieldShow( textEntryCameraHeight, theGame->getMaxCameraHeight() );
		  if ( checkBoxAllowObservers != nullptr && ( GadgetCheckBoxIsChecked( checkBoxAllowObservers ) != FALSE ) != ( theGame->getAllowObservers() != FALSE ) )
		  {
		  	GadgetCheckBoxSetChecked( checkBoxAllowObservers, theGame->getAllowObservers() );
		  	populateArmies( theGame );
		  }
		if ( checkBoxLimitArmies != nullptr && ( GadgetCheckBoxIsChecked( checkBoxLimitArmies ) != FALSE ) != ( theGame->oldFactionsOnly() != FALSE ) )
		{
		  GadgetCheckBoxSetChecked( checkBoxLimitArmies, theGame->oldFactionsOnly() );
		  populateArmies( theGame );
		}
#else
		Int itemCount = GadgetComboBoxGetLength(comboBoxStartingCash);
    Int index = 0;
    for ( ; index < itemCount; index++ )
    {
      Int value  = (Int)(intptr_t)GadgetComboBoxGetItemData(comboBoxStartingCash, index);
      if ( value == theGame->getStartingCash().countMoney() )
      {
        GadgetComboBoxSetSelectedPos(comboBoxStartingCash, index, TRUE);
        break;
      }
    }

    DEBUG_ASSERTCRASH( index < itemCount, ("Could not find new starting cash amount %d in list", theGame->getStartingCash().countMoney() ) );
#endif
	}
}


//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void setLANPlayerTooltip(LANPlayer* player)
{
	UnicodeString tooltip;

	if (!player->getLogin().isEmpty() || !player->getHost().isEmpty())
	{
		tooltip.format(TheGameText->fetch("TOOLTIP:LANPlayer"), player->getLogin().str(), player->getHost().str());
	}

#if defined(RTS_DEBUG)
	UnicodeString ip;
	ip.format(L" - %d.%d.%d.%d", PRINTF_IP_AS_4_INTS(player->getIP()));
	tooltip.concat(ip);
#endif

	if (!tooltip.isEmpty())
	{
		TheMouse->setCursorTooltip( tooltip );
	}
}


//-------------------------------------------------------------------------------------------------
/** This is called when a shutdown is complete for this menu */
//-------------------------------------------------------------------------------------------------
static void shutdownComplete( WindowLayout *layout )
{
	DeinitLanGameGadgets();
	textEntryMapDisplay = nullptr;
	LANisShuttingDown = false;

	// hide the layout
	layout->hide( TRUE );

	// our shutdown is complete
	TheShell->shutdownComplete( layout, (LANnextScreen != nullptr) );

	if (LANnextScreen != nullptr)
	{
		TheShell->push(LANnextScreen);
	}

	LANnextScreen = nullptr;

}

//-------------------------------------------------------------------------------------------------
/** Lan Game Options menu shutdown method */
//-------------------------------------------------------------------------------------------------
void LanGameOptionsMenuShutdown( WindowLayout *layout, void *userData )
{
#if defined(GENONLINE)
	s_lanGameOptionsMenuOpen = FALSE;
#endif
	TheMouse->setCursor(Mouse::ARROW);
	TheMouse->setMouseText(UnicodeString::TheEmptyString,nullptr,nullptr);
	EnableSlotListUpdates(FALSE);
	LANisShuttingDown = true;

	// if we are shutting down for an immediate pop, skip the animations
	Bool popImmediate = *(Bool *)userData;
	if( popImmediate )
	{

		shutdownComplete( layout );
		return;

	}

	TheShell->reverseAnimatewindow();
	TheTransitionHandler->reverse("LanGameOptionsFade");
	if (TheLAN)
		TheLAN->ResetGameStartTimer();

	/*
	// hide menu
	layout->hide( TRUE );

	// Reset the LAN singleton
//	TheLAN->reset();

	// our shutdown is complete
	TheShell->shutdownComplete( layout );
	*/
}

//-------------------------------------------------------------------------------------------------
/** Lan Game Options menu update method */
//-------------------------------------------------------------------------------------------------
void LanGameOptionsMenuUpdate( WindowLayout * layout, void *userData)
{
#if defined(GENONLINE)
	// GenOnline @feature arcticdolphin 20/12/2026 The slot list is drawn again when the ready lock changes, so the label counts down and the fields lock for the start countdown and unlock after it.
	static Int s_shownLock = 0;
	LANGameInfo *lockGame = TheLAN != nullptr ? TheLAN->GetMyGame() : nullptr;
	Int lockShown = 0;
	if (lockGame != nullptr && lockGame->isInGame() && !lockGame->amIHost())
	{
		lockShown = GenOnlineReadyLockShown(localSlotAccepted(lockGame), GenOnlineReadyFieldLockMs(lockGame));
	}
	if (lockShown != s_shownLock)
	{
		s_shownLock = lockShown;
		lanUpdateSlotList();
	}
	if (GenOnlineStartingCashLeft(comboBoxStartingCash, s_startingCashFocused))
		handleStartingCashSelection();
	if (GenOnlineFieldLeft(textEntryCameraHeight, s_cameraHeightFocused))
		handleCameraHeightEntry();
	updatePlayerMenus();
#endif
	if(LANisShuttingDown && TheShell->isAnimFinished() && TheTransitionHandler->isFinished())
		shutdownComplete(layout);
	//TheLAN->update(); // this is handled in the lobby
}

//-------------------------------------------------------------------------------------------------
/** Lan Game Options menu input callback */
//-------------------------------------------------------------------------------------------------
WindowMsgHandledType LanGameOptionsMenuInput( GameWindow *window, UnsignedInt msg,
																			 WindowMsgData mData1, WindowMsgData mData2 )
{
	switch( msg )
	{

		// --------------------------------------------------------------------------------------------
		case GWM_CHAR:
		{
			UnsignedByte key = mData1;
			UnsignedByte state = mData2;
			if (LANbuttonPushed)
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
/** Lan Game Options menu window system callback */
//-------------------------------------------------------------------------------------------------
WindowMsgHandledType LanGameOptionsMenuSystem( GameWindow *window, UnsignedInt msg,
														 WindowMsgData mData1, WindowMsgData mData2 )
{
	UnicodeString txtInput;
	switch( msg )
	{
		//-------------------------------------------------------------------------------------------------
		case GWM_CREATE:
			{
				break;
			}
		//-------------------------------------------------------------------------------------------------
		case GWM_DESTROY:
			{
				if (windowMap)
					windowMap->winSetUserData(nullptr);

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
#if defined(GENONLINE)
		// GenOnline @feature arcticdolphin 11/12/2026 The host takes a suggested map with a double click on its chat line.
		case GLM_DOUBLE_CLICKED:
			{
				GameWindow *control = (GameWindow *)mData1;
				if (control == nullptr || control != listboxChatWindowLanGame || !TheLAN->AmIHost() || (Int)mData2 < 0)
					break;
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
						LanMapSelectMenuApplyMap(it->first);
						break;
					}
				}
				break;
			}
#endif
		case GCM_SELECTED:
			{
				if (LANbuttonPushed)
					break;
				GameWindow *control = (GameWindow *)mData1;
				Int controlID = control->winGetWindowId();
				LANGameInfo *myGame = TheLAN->GetMyGame();

        if ( controlID == comboBoxStartingCashID )
        {
          handleStartingCashSelection();
        }
        else
        {
				  for (Int i = 0; i < lanSlots(); i++)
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
					  else if( controlID == comboBoxPlayerID[i] && myGame->amIHost() )
					  {
#if defined(GENONLINE)
					    if (s_fillingPlayerMenu)
					     break;
#endif
						  // We don't have anything that'll happen if we click on ourselves
						  if(i == myGame->getLocalSlotNum())
						   break;
						  // Get
						  Int pos = -1;
						  GadgetComboBoxGetSelectedPos(comboBoxPlayer[i], &pos);
#if defined(GENONLINE)
						  const Int choice = pos >= 0 ? (Int)(intptr_t)GadgetComboBoxGetItemData(comboBoxPlayer[i], pos) : 0;
						  if (choice != 0)
						  {
						  	if (choice == LAN_PLAYER_MENU_MAKE_HOST || !myGame->getLANSlot(i)->isHuman())
						  	{
						  		if (myGame->getLANSlot(i)->isHuman())
						  			TheLAN->MakeHost(i);
						  		else
						  			lanUpdateSlotList();
						  		break;
						  	}
						  	if (choice == LAN_PLAYER_MENU_KEEP_OUT)
						  		TheLAN->KeepOut(myGame->getIP(i));
						  	pos = SLOT_OPEN;
						  }
#endif
						  if( pos != SLOT_PLAYER && pos >= 0)
						  {
							  if( myGame->getLANSlot(i)->getState() == SLOT_PLAYER )
							  {
								  UnicodeString name = myGame->getPlayerName(i);
								  myGame->getLANSlot(i)->setState(SlotState(pos));
								  myGame->resetAccepted();
								  TheLAN->OnPlayerLeave(name);
							  }
							  else if( myGame->getLANSlot(i)->getState() != pos )
							  {
								  Bool wasAI = (myGame->getLANSlot(i)->isAI());
								  myGame->getLANSlot(i)->setState(SlotState(pos));
								  Bool isAI = (myGame->getLANSlot(i)->isAI());
								  if (wasAI || isAI)
									  myGame->resetAccepted();
								  if (wasAI ^ isAI)
#if defined(GENONLINE)
									  PopulatePlayerTemplateComboBox(i, comboBoxPlayerTemplate, myGame, wasAI && myGame->getAllowObservers());
#else
									  PopulatePlayerTemplateComboBox(i, comboBoxPlayerTemplate, myGame, wasAI);
#endif
								  if (!s_isIniting)
								  {
									  TheLAN->RequestGameOptions(GenerateGameOptionsString(), true);
									  lanUpdateSlotList();
								  }
							  }
						  }
              break;
            }
          }
				}
        break;
			}
		//-------------------------------------------------------------------------------------------------
		case GBM_SELECTED:
			{
				if (LANbuttonPushed)
					break;
				GameWindow *control = (GameWindow *)mData1;
				Int controlID = control->winGetWindowId();

#if defined(GENONLINE)
				if ( checkBoxAllowObservers != nullptr && controlID == checkBoxAllowObservers->winGetWindowId() )
				{
					handleAllowObserversClick();
					break;
				}
#endif
				if ( controlID == buttonBackID )
				{
					if( mapSelectLayout )
						{
							mapSelectLayout->destroyWindows();
							deleteInstance(mapSelectLayout);
							mapSelectLayout = nullptr;
						}
					TheLAN->RequestGameLeave();
					//TheShell->pop();

				}
				else if ( controlID == buttonChatID )
				{
					// read the user's input
					txtInput.set(GadgetTextEntryGetText( textEntryChat ));
					// Clear the text entry line
					GadgetTextEntrySetText(textEntryChat, UnicodeString::TheEmptyString);
					// Clean up the text (remove leading/trailing chars, etc)
					txtInput.trim();
					// Echo the user's input to the chat window
					if (!txtInput.isEmpty())
					{
						TheLAN->RequestPlayerChat(txtInput);
					}
				}
				else if ( controlID == buttonSelectMapID )
				{
					//buttonBack->winEnable( false );

#if defined(GENONLINE)
					// GenOnline @feature arcticdolphin 11/12/2026 A 12 slot game shows the 12 start positions of the 12 row layout.
					mapSelectLayout = TheWindowManager->winCreateLayout( GenOnlineLayoutForSlots("Menus/LanMapSelectMenu.wnd", lanSlots()) );
#else
					mapSelectLayout = TheWindowManager->winCreateLayout( "Menus/LanMapSelectMenu.wnd" );
#endif
					mapSelectLayout->runInit();
					mapSelectLayout->hide( FALSE );
					mapSelectLayout->bringForward();

				}
				else if ( controlID == buttonStartID )
				{
					if (TheLAN->AmIHost())
					{
						StartPressed();
						//TheLAN->RequestGameStart();
					}
					else
#if defined(GENONLINE)
					// GenOnline @feature arcticdolphin 20/12/2026 A ready client cancels by editing an own field, so the button only makes the client ready.
					if (!localSlotAccepted(TheLAN->GetMyGame()))
#endif
					{
						//I'm the Client... send an accept message to the host.
						TheLAN->RequestAccept();

						// Disable the accept button
						EnableAcceptControls(TRUE, TheLAN->GetMyGame(), comboBoxPlayer, comboBoxColor, comboBoxPlayerTemplate,
							comboBoxTeam, buttonAccept, buttonStart, buttonMapStartPosition);

					}
				}
#if defined(GENONLINE)
        else if ( checkBoxLimitArmies != nullptr && controlID == checkBoxLimitArmies->winGetWindowId() )
        {
          handleLimitArmiesClick();
        }
#endif
        else if ( controlID == checkboxLimitSuperweaponsID )
        {
          handleLimitSuperweaponsClick();
        }
				else
				{
					for (Int i = 0; i < lanSlots(); i++)
					{
						if (controlID == buttonMapStartPositionID[i])
						{
							LANGameInfo *game = TheLAN->GetMyGame();
#if defined(GENONLINE)
							// GenOnline @bugfix arcticdolphin 14/12/2026 A click on a start position after the player left the game has no game to read.
							if (game == nullptr)
								break;
#endif
							Int playerIdxInPos = -1;
							for (Int j=0; j<lanSlots(); ++j)
							{
								LANGameSlot *slot = game->getLANSlot(j);
								if (slot && slot->getStartPos() == i)
								{
									playerIdxInPos = j;
									break;
								}
							}
							if (playerIdxInPos >= 0)
							{
								LANGameSlot *slot = game->getLANSlot(playerIdxInPos);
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
			if (LANbuttonPushed)
				break;

			GameWindow *control = (GameWindow *)mData1;
			Int controlID = control->winGetWindowId();
			for (Int i = 0; i < lanSlots(); i++)
			{
				if (controlID == buttonMapStartPositionID[i])
				{
					LANGameInfo *game = TheLAN->GetMyGame();
#if defined(GENONLINE)
					// GenOnline @bugfix arcticdolphin 14/12/2026 A click on a start position after the player left the game has no game to read.
					if (game == nullptr)
						break;
#endif
					Int playerIdxInPos = -1;
					for (Int j=0; j<lanSlots(); ++j)
					{
						LANGameSlot *slot = game->getLANSlot(j);
						if (slot && slot->getStartPos() == i)
						{
							playerIdxInPos = j;
							break;
						}
					}
					if (playerIdxInPos >= 0)
					{
						LANGameSlot *slot = game->getLANSlot(playerIdxInPos);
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
		case GEM_EDIT_DONE:
			{
				if (LANbuttonPushed)
					break;
				GameWindow *control = (GameWindow *)mData1;
				Int controlID = control->winGetWindowId();

				// Take the user's input and echo it into the chat window as well as
				// send it to the other clients on the lan
				if ( controlID == textEntryChatID )
				{

					// read the user's input
					txtInput.set(GadgetTextEntryGetText( textEntryChat ));
					// Clear the text entry line
					GadgetTextEntrySetText(textEntryChat, UnicodeString::TheEmptyString);
					// Clean up the text (remove leading/trailing chars, etc)
					txtInput.trim();
					// Echo the user's input to the chat window
					if (!txtInput.isEmpty())
					{
						TheLAN->RequestPlayerChat(txtInput);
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

//-------------------------------------------------------------------------------------------------
/** Utility FUnction used as a bridge from other windows to this one */
//-------------------------------------------------------------------------------------------------
void PostToLanGameOptions( PostToLanGameType post )
{
	if (post >= POST_TO_LAN_GAME_TYPE_COUNT)
		return;
	LanPositionStartSpots();
	switch (post)
	{
			//-------------------------------------------------------------------------------------------------
		case SEND_GAME_OPTS:
		{
#if defined(GENONLINE)
			// a player who suggested a map changed nothing of the game
			if (!TheLAN->AmIHost())
				break;
#endif
			LANGameInfo *game = TheLAN->GetMyGame();
			game->resetAccepted();
			updateGameOptions();
			lanUpdateSlotList();

			//buttonBack->winEnable( true );

			for(Int i = 0; i < lanSlots(); ++i)
			{
				game->getSlot(i)->setStartPos(-1);
			}

			TheLAN->RequestGameOptions(GenerateGameOptionsString(), true);
			break;
		}
		case MAP_BACK:
		{
				//buttonBack->winEnable( true );
		}
		default:
			return;
	}
}
#if defined(GENONLINE)

static void statsMoveStartPosition(Int slot, Int position)
{
	handleStartPositionSelection(slot, position);
}

Bool LanGameOptionsMenuStatsLobby( StatsLobbyScreen& out )
{
	if (!parentLanGameOptions || !TheLAN || !TheLAN->GetMyGame() || !buttonStart)
		return FALSE;

	out.game = TheLAN->GetMyGame();
	out.isHost = TheLAN->AmIHost();
	out.localSlot = out.game->getLocalSlotNum();
	if (LANbuttonPushed)
		out.blocked = "the screen is leaving or starting the game";
	else if (mapSelectLayout)
		out.blocked = "the map selector is open";
	else if (!AreSlotListUpdatesEnabled() || s_isIniting)
		out.blocked = "the screen is still opening";
	out.comboPlayer = comboBoxPlayer;
	out.comboColor = comboBoxColor;
	out.comboTemplate = comboBoxPlayerTemplate;
	out.comboTeam = comboBoxTeam;
	out.buttonStartPosition = buttonMapStartPosition;
	out.comboStartingCash = comboBoxStartingCash;
	out.checkLimitSuperweapons = checkboxLimitSuperweapons;
	out.buttonSelectMap = buttonSelectMap;
	out.buttonStart = buttonStart;
	out.moveStartPosition = statsMoveStartPosition;
	out.applyMap = LanMapSelectMenuApplyMap;
	return TRUE;
}
#endif
