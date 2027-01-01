#include "GameNetwork/GenOnline/GenOnlineSlots.h"
#include "GameNetwork/GameInfo.h"
#include "Common/FileSystem.h"
#include "Common/MultiplayerSettings.h"
#include "GameNetwork/GenOnline/GenOnlineRealtimeBridge.h"

static int s_networkSlotCount = GENONLINE_RETAIL_SLOTS;

int GenOnlineNetworkSlotCount()
{
	return s_networkSlotCount;
}

void GenOnlineSetNetworkSlotCount(int slots)
{
	s_networkSlotCount = GenOnlineIsSlotCount(slots) ? slots : GENONLINE_RETAIL_SLOTS;
}

// Every online game runs 12 slots, but only a lobby whose maker held the twelve slot permission offers the four past the retail eight.
Int GenOnlineOfferedSlotCount(const GameInfo *game)
{
	if (game == nullptr || !GenOnlineIsWideSlotCount(game->getSlotCount()))
		return GENONLINE_RETAIL_SLOTS;
	Int offered = game->getTwelveSlotLobby();
	// shortcut: an older service does not say, so the host goes by the own permission and the others by a slot in use; drop this once every service sends twelve_slots
	if (offered < 0)
		offered = game->amIHost() ? GenOnlineRealtimeBridge::HasPermission(GenOnlineRealtime::PERMISSION_LOBBY_TWELVE_SLOTS)
			: GenOnlineIsWideSlotCount(GenOnlineShownSlotCount(game));
	return offered ? game->getSlotCount() : GENONLINE_RETAIL_SLOTS;
}

// Every online game runs 12 slots, the rows past the retail eight show only once one of them is used.
Int GenOnlineShownSlotCount(const GameInfo *game)
{
	if (game == nullptr || !GenOnlineIsWideSlotCount(game->getSlotCount()))
		return GENONLINE_RETAIL_SLOTS;
	for (Int i = GENONLINE_RETAIL_SLOTS; i < game->getSlotCount(); ++i)
	{
		const GameSlot *slot = game->getConstSlot(i);
		if (slot != nullptr && slot->getState() != SLOT_CLOSED)
			return game->getSlotCount();
	}
	return GENONLINE_RETAIL_SLOTS;
}

// The permission answers from the ticket of the last sign-in while signed out, so it also covers offline skirmish and LAN games.
Int GenOnlineHostSlotCount()
{
	return GenOnlineRealtimeBridge::HasPermission(GenOnlineRealtime::PERMISSION_LOBBY_TWELVE_SLOTS) ? GENONLINE_MAX_SLOTS : GENONLINE_RETAIL_SLOTS;
}

AsciiString GenOnlineLayoutForGame(const char *layout, const GameInfo *game)
{
	return GenOnlineLayoutForSlots(layout, GenOnlineShownSlotCount(game));
}

AsciiString GenOnlineLayoutForSlots(const char *layout, Int slots)
{
	char name[_MAX_PATH];
	if (!GenOnlineSlotLayoutName(name, sizeof(name), layout, slots) || strcmp(name, layout) == 0)
		return AsciiString(layout);

	// A screen without a 12 row variant keeps its layout and shows the rows it has.
	char path[_MAX_PATH + 8];
	snprintf(path, sizeof(path), "Window\\%s", name);
	for (char *c = path; *c != '\0'; ++c)
	{
		if (*c == '/')
			*c = '\\';
	}
	if (TheFileSystem == nullptr || !TheFileSystem->doesFileExist(path))
		return AsciiString(layout);
	return AsciiString(name);
}

// An 8 slot game offers the colours in front of the first one marked wide slots only, so the retail eight and every colour a mod adds stay available.
static Int NarrowColorCount()
{
	const Int colors = TheMultiplayerSettings->getNumColors();
	for (Int i = 0; i < colors; ++i)
	{
		const MultiplayerColorDefinition *color = TheMultiplayerSettings->getColor(i);
		if (color != nullptr && color->isWideSlotsOnly())
			return i;
	}
	return colors;
}

Int GenOnlineColorCount(const GameInfo *game, Bool afterClose)
{
	const Int colors = TheMultiplayerSettings->getNumColors();
	const Int narrow = NarrowColorCount();
	// Starting the game closes the open slots, so a prediction made before it sees only the occupied ones.
	if (afterClose && game != nullptr)
	{
		for (Int i = 0; i < game->getSlotCount(); ++i)
		{
			const GameSlot *slot = game->getConstSlot(i);
			if (slot != nullptr && slot->isOccupied() && (i >= GENONLINE_RETAIL_SLOTS || slot->getColor() >= narrow))
				return colors;
		}
		return narrow;
	}
	if (GenOnlineIsWideSlotCount(GenOnlineShownSlotCount(game)))
		return colors;

	// A colour past the narrow ones picked while the extra rows were open stays selectable after they close.
	if (game != nullptr)
	{
		for (Int i = 0; i < game->getSlotCount(); ++i)
		{
			const GameSlot *slot = game->getConstSlot(i);
			if (slot != nullptr && slot->getColor() >= narrow)
				return colors;
		}
	}
	return narrow;
}
