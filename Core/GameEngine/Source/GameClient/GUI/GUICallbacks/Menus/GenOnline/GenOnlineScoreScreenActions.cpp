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

#include "PreRTS.h"

#include "GameClient/GenOnlineScoreScreenActions.h"

#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Image.h"
#include "GameClient/Mouse.h"
#include "GameClient/GenOnlineMenus.h"
#include "GameClient/GenOnlineSanctionDialog.h"
#include "GameNetwork/GameInfo.h"
#include "GameNetwork/GenOnline/GenOnlineDefines.h"
#include "GameNetwork/GenOnline/GenOnlineGame.h"
#include "GameNetwork/GenOnline/GenOnlineLobbyInterface.h"
#include "GameNetwork/GenOnline/GenOnlineModeration.h"

namespace
{
struct Row
{
	int64_t user = 0;
	UnicodeString name;
	bool offered = false;
	GameWindow *report = nullptr;
	GameWindow *block = nullptr;
};

Row s_rows[MAX_SLOTS];
GameWinDrawFunc s_textDraw = nullptr;

GameWindow *rowButton(GameWindow *parent, const char *kind, Int row)
{
	AsciiString name;
	name.format("ScoreScreen.wnd:Button%s%d", kind, row);
	return TheWindowManager->winGetWindowFromId(parent, TheNameKeyGenerator->nameToKey(name));
}

void setLabel(GameWindow *button, const UnicodeString &text)
{
	// GenOnline @bugfix arcticdolphin 24/12/2026 Buttons store labels in capitals, and setting one every frame leaks.
	if (button->winGetText().compareNoCase(text) != 0)
	{
		GadgetButtonSetText(button, text);
	}
}

void showNotice(const std::wstring &text)
{
	GenOnlineShowNotificationBox(AsciiString::TheEmptyString, UnicodeString(text.c_str()), false);
}

// The buttons keep their label as text, which shows as the tooltip and as the button when the kit art is missing.
void iconTooltip(GameWindow *window, WinInstanceData *, UnsignedInt)
{
	TheMouse->setCursorTooltip(window->winGetText(), -1, nullptr);
}

void iconDraw(GameWindow *window, WinInstanceData *instData)
{
	Bool isReport = FALSE;
	Bool blocked = FALSE;
	for (const Row &row : s_rows)
	{
		isReport = isReport || row.report == window;
		blocked = blocked || (row.block == window && IsUserBlocked(row.user));
	}
	const Bool hovered = BitIsSet(instData->getState(), WIN_STATE_HILITED);
	// a block in effect shows as the white art in the colour of a block, see GenOnlineDrawDockIcon
	const char *imageName = isReport ? (hovered ? "GOReportHilite" : "GOReportEnabled") : (hovered && !blocked ? "GOBlockHilite" : "GOBlockEnabled");
	const Image *image = TheMappedImageCollection->findImageByName(imageName);
	if (image == nullptr)
	{
		if (s_textDraw != nullptr)
		{
			s_textDraw(window, instData);
		}
		return;
	}
	Int x, y, width, height;
	window->winGetScreenPosition(&x, &y);
	window->winGetSize(&width, &height);
	TheWindowManager->winDrawImage(image, x, y, x + width, y + height, blocked ? GenOnlineIconOnColor(hovered) : 0xFFFFFFFF);
}
}

void GenOnlineScoreActionsReset(GameWindow *parent)
{
	GenOnlineCloseMatchReportMenu();
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		s_rows[i] = Row();
		if (parent == nullptr)
		{
			continue;
		}
		s_rows[i].report = rowButton(parent, "Report", i);
		s_rows[i].block = rowButton(parent, "Block", i);
		for (GameWindow *button : { s_rows[i].report, s_rows[i].block })
		{
			if (button != nullptr)
			{
				button->winHide(TRUE);
				if (button->winGetDrawFunc() != iconDraw)
				{
					s_textDraw = button->winGetDrawFunc();
				}
				button->winSetDrawFunc(iconDraw);
				button->winSetTooltipFunc(iconTooltip);
			}
		}
	}
}

void GenOnlineScoreActionsSetRow(Int row, Player *player, Bool onlineMatch)
{
	if (row < 0 || row >= MAX_SLOTS || player == nullptr || TheGameInfo == nullptr)
	{
		return;
	}
	Int slot = -1;
	for (Int i = 0; i < MAX_SLOTS && slot < 0; ++i)
	{
		if (ThePlayerList->getPlayerFromSlotIndex(i) == player)
		{
			slot = i;
		}
	}
	const GameSlot *gameSlot = slot >= 0 ? TheGameInfo->getConstSlot(slot) : nullptr;
	if (gameSlot == nullptr)
	{
		return;
	}
	Row &entry = s_rows[row];
	entry.user = onlineMatch && TheGenOnlineGame != nullptr ? TheGenOnlineGame->getUserOfSlot(slot) : 0;
	entry.name = player->getPlayerDisplayName();
	entry.offered = GenOnlineRealtime::ShowsMatchBlock(onlineMatch, false, gameSlot->isHuman(), slot == TheGameInfo->getLocalSlotNum(), entry.user);
}

void GenOnlineScoreActionsUpdate()
{
	for (Row &row : s_rows)
	{
		if (row.report == nullptr || row.block == nullptr)
		{
			continue;
		}
		row.report->winHide(!row.offered || !CanReportMatchUser(row.user));
		setLabel(row.report, TheGameText->FETCH_OR_SUBSTITUTE("GUI:GOReportPlayer", L"Report"));
		row.block->winHide(!row.offered);
		const bool blocked = IsUserBlocked(row.user);
		setLabel(row.block, TheGameText->FETCH_OR_SUBSTITUTE(blocked ? "GUI:GOUnblock" : "GUI:GOBlock", GenOnlineRealtime::MatchBlockLabel(blocked)));
	}
}

Bool GenOnlineScoreActionsSelected(GameWindow *control)
{
	for (const Row &row : s_rows)
	{
		if (!row.offered || control == nullptr)
		{
			continue;
		}
		if (control == row.block)
		{
			ToggleUserBlock(row.user);
			return TRUE;
		}
		if (control == row.report)
		{
			Int x, y, width, height;
			control->winGetScreenPosition(&x, &y);
			control->winGetSize(&width, &height);
			GenOnlineOpenPlayerReportMenu(row.user, CanReportMatchUser(row.user), row.name, x, y + height, showNotice);
			return TRUE;
		}
	}
	return FALSE;
}
