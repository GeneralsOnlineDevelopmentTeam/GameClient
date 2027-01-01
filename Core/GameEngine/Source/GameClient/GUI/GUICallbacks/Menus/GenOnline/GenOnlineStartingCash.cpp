#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameClient/GenOnlineStartingCash.h"

#include <algorithm>

#include "Common/MultiplayerSettings.h"
#include "Common/NameKeyGenerator.h"
#include "GameClient/GadgetComboBox.h"
#include "GameClient/GadgetTextEntry.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GadgetStaticText.h"
#include "GameClient/GenOnlineUIKit.h"
#include "GameNetwork/GenOnline/GenOnlineSlotValidation.h"

void GenOnlineStartingCashSetup(GameWindow *combo)
{
	if (combo == nullptr)
	{
		return;
	}
	GadgetComboBoxSetIsEditable(combo, TRUE);
	GameWindow *editBox = GadgetComboBoxGetEditBox(combo);
	// The editable helper only ORs status flags in, so the NO_INPUT flag from the layout stays set unless it is cleared here.
	if (editBox != nullptr)
	{
		editBox->winClearStatus(WIN_STATUS_NO_INPUT);
	}
	EntryData *entry = editBox ? (EntryData *)editBox->winGetUserData() : nullptr;
	if (entry != nullptr)
	{
		entry->numericalOnly = TRUE;
		// The length counts the terminator, so the seven digits of 1000000 need eight.
		entry->maxTextLen = 8;
		GadgetTextEntrySetPrefixText(editBox, UnicodeString(L"$"));
	}

	GadgetComboBoxReset(combo);
	MultiplayerStartingMoneyList amounts = TheMultiplayerSettings->getStartingMoneyList();
	std::sort(amounts.begin(), amounts.end(), [](const Money &a, const Money &b) { return a.countMoney() < b.countMoney(); });
	amounts.erase(std::unique(amounts.begin(), amounts.end(), [](const Money &a, const Money &b) { return a.amountEqual(b); }), amounts.end());
	for (const Money &amount : amounts)
	{
		const UnsignedInt value = amount.countMoney();
		UnicodeString text;
		text.format(TheGameText->fetch("GUI:StartingMoneyFormat"), value);
		const Int index = GadgetComboBoxAddEntry(combo, text, combo->winGetEnabledTextColor());
		GadgetComboBoxSetItemData(combo, index, (void *)(uintptr_t)value);
	}
}

void GenOnlineStartingCashShow(GameWindow *combo, UnsignedInt value)
{
	if (combo == nullptr)
	{
		return;
	}
	UnicodeString text;
	text.format(L"%u", value);
	if (wcscmp(GadgetComboBoxGetText(combo).str(), text.str()) != 0)
	{
		GadgetComboBoxSetText(combo, text);
	}
}

UnsignedInt GenOnlineStartingCashParse(const UnicodeString &text)
{
	UnsignedInt value = 0;
	for (const WideChar *c = text.str(); *c != 0; ++c)
	{
		if (*c >= L'0' && *c <= L'9' && value < 100000000)
		{
			value = value * 10 + (UnsignedInt)(*c - L'0');
		}
	}
	return ((value + 2500) / 5000) * 5000;
}

Bool GenOnlineStartingCashLeft(GameWindow *combo, Bool &focused)
{
	return GenOnlineFieldLeft(combo != nullptr ? GadgetComboBoxGetEditBox(combo) : nullptr, focused);
}

Bool GenOnlineFieldLeft(GameWindow *field, Bool &focused)
{
	const Bool now = field != nullptr && TheWindowManager->winGetFocus() == field;
	const Bool left = focused && !now;
	focused = now;
	return left;
}

void GenOnlineCameraFieldSetup(GameWindow *label, GameWindow *entry)
{
	if (label != nullptr)
	{
		GadgetStaticTextSetText(label, TheGameText->FETCH_OR_SUBSTITUTE("GUI:GenOnlineCameraHeight", L"Camera height"));
		GenOnlineMakeKitSectionLabel(label);
		// the label sits over the left edge of its field like the column headings
		if (TextData *data = (TextData *)label->winGetUserData())
		{
			data->centered = FALSE;
		}
	}
	if (entry != nullptr)
	{
		EntryData *data = (EntryData *)entry->winGetUserData();
		data->numericalOnly = TRUE;
		// the length counts the terminator, so the four digits of 1000 need five
		data->maxTextLen = 5;
		entry->winSetTooltip(TheGameText->FETCH_OR_SUBSTITUTE("TOOLTIP:GenOnlineCameraHeight", L"The highest camera view, from 100 to 1000"));
	}
}

void GenOnlineCameraFieldShow(GameWindow *entry, Int height)
{
	if (entry == nullptr)
	{
		return;
	}
	UnicodeString text;
	text.format(L"%d", height > 0 ? height : GENONLINE_DEFAULT_LOBBY_CAMERA_ZOOM);
	if (text.compare(GadgetTextEntryGetText(entry)) != 0)
	{
		GadgetTextEntrySetText(entry, text);
	}
}

Int GenOnlineCameraFieldRead(GameWindow *entry, Int current)
{
	const UnicodeString typed = entry != nullptr ? GadgetTextEntryGetText(entry) : UnicodeString::TheEmptyString;
	return typed.isEmpty() ? current : GenOnlineLobbyCameraHeightInRange(_wtoi(typed.str()));
}

// The static text under a window that shows the given text.
static GameWindow *findLabelByText(GameWindow *window, const UnicodeString &text)
{
	for (GameWindow *child = window->winGetChild(); child != nullptr; child = child->winGetNext())
	{
		if (BitIsSet(child->winGetStyle(), GWS_STATIC_TEXT) && text.compare(GadgetStaticTextGetText(child)) == 0)
		{
			return child;
		}
		if (GameWindow *found = findLabelByText(child, text))
		{
			return found;
		}
	}
	return nullptr;
}

void GenOnlineStyleSetupHeadings(GameWindow *parent, const char *layoutName)
{
	if (parent == nullptr)
	{
		return;
	}
	for (const char *heading : { "StaticTextPlayers", "StaticTextColor", "StaticTextFaction", "StaticTextTeam", "StaticTextMapPreview" })
	{
		AsciiString name;
		name.format("%s:%s", layoutName, heading);
		GenOnlineMakeKitSectionLabel(TheWindowManager->winGetWindowFromId(parent, TheNameKeyGenerator->nameToKey(name)));
	}
	GameWindow *cashLabel = findLabelByText(parent, TheGameText->fetch("GUI:StartingMoney"));
	GenOnlineMakeKitSectionLabel(cashLabel);
	// the retail layout centres the starting cash label, the headings and the camera height label sit on the left of their fields
	if (cashLabel != nullptr)
	{
		if (TextData *data = (TextData *)cashLabel->winGetUserData())
		{
			data->centered = FALSE;
		}
	}
}
