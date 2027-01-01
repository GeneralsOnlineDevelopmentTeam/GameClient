#pragma once

#include <string.h>

// Every GenOnline build holds GENONLINE_MAX_SLOTS slots, and each game uses either the retail 8 or all 12 of them.
// An 8 slot game keeps the retail wire format, game option strings and replays byte for byte.
enum
{
	GENONLINE_RETAIL_SLOTS = 8,
	GENONLINE_MAX_SLOTS = 12,
};

typedef unsigned short GenOnlineSlotMask;

inline bool GenOnlineIsSlotCount(int slots)
{
	return slots == GENONLINE_RETAIL_SLOTS || slots == GENONLINE_MAX_SLOTS;
}

// The service lists every slot of a lobby, so more than the retail 8 means a 12 slot game.
inline int GenOnlineSlotCountForListedSlots(size_t listed)
{
	return listed > GENONLINE_RETAIL_SLOTS ? GENONLINE_MAX_SLOTS : GENONLINE_RETAIL_SLOTS;
}

inline bool GenOnlineIsWideSlotCount(int slots)
{
	return slots > GENONLINE_RETAIL_SLOTS;
}

inline GenOnlineSlotMask GenOnlineAllSlotsMaskFor(int slots)
{
	return (GenOnlineSlotMask)((1u << slots) - 1u);
}

// A slot mask takes one byte on the wire in an 8 slot game and two little endian bytes in a 12 slot game.
inline size_t GenOnlineSlotMaskBytes(int slots)
{
	return GenOnlineIsWideSlotCount(slots) ? 2 : 1;
}

inline size_t GenOnlineWriteSlotMask(unsigned char *dest, GenOnlineSlotMask mask, int slots)
{
	dest[0] = (unsigned char)(mask & 0xFF);
	if (!GenOnlineIsWideSlotCount(slots))
		return 1;
	dest[1] = (unsigned char)(mask >> 8);
	return 2;
}

// Returns the bytes read, fewer than the mask takes when the buffer ends early.
inline size_t GenOnlineReadSlotMask(GenOnlineSlotMask &mask, const unsigned char *src, size_t srcLen, int slots)
{
	mask = 0;
	if (srcLen < 1)
		return 0;
	mask = src[0];
	if (!GenOnlineIsWideSlotCount(slots) || srcLen < 2)
		return 1;
	mask = (GenOnlineSlotMask)(mask | (src[1] << 8));
	return 2;
}

// 0xF00F marks packets with 16 bit slot masks so a peer in an 8 slot game drops them.
inline unsigned short GenOnlinePacketMagic(int slots)
{
	return GenOnlineIsWideSlotCount(slots) ? 0xF00F : 0xF00E;
}

// Both replay magics have the same length as the retail one so the header layout stays.
inline const char *GenOnlineReplayMagic(int slots)
{
	return GenOnlineIsWideSlotCount(slots) ? "GENR12" : "GENREP";
}

enum { GENONLINE_REPLAY_MAGIC_LENGTH = 6 };

// Returns the slot count of a replay magic, or 0 for an unknown one.
inline int GenOnlineReplaySlots(const char *magic)
{
	if (strncmp(magic, "GENREP", GENONLINE_REPLAY_MAGIC_LENGTH) == 0)
		return GENONLINE_RETAIL_SLOTS;
	if (strncmp(magic, "GENR12", GENONLINE_REPLAY_MAGIC_LENGTH) == 0)
		return GENONLINE_MAX_SLOTS;
	return 0;
}

// A map fits a game when it has no more start positions than the game has slots.
inline bool GenOnlineMapFitsSlots(int mapPlayers, int slots)
{
	return mapPlayers <= slots;
}

// The start position markers a map preview shows, never more than the game offers slots or the screen has markers.
inline int GenOnlineStartSpotCount(int mapPlayers, int offeredSlots)
{
	int shown = mapPlayers < offeredSlots ? mapPlayers : offeredSlots;
	if (shown > GENONLINE_MAX_SLOTS)
		shown = GENONLINE_MAX_SLOTS;
	return shown < 0 ? 0 : shown;
}

// The slots the online setup screen offers while it draws a map preview, 12 everywhere else.
int GenOnlineStartSpotLimit();

// The layout of a screen for the slot count, the 12 slot variant ends its file name in 12.
// Returns false when out is too small.
inline bool GenOnlineSlotLayoutName(char *out, size_t outLen, const char *layout, int slots)
{
	const size_t len = strlen(layout);
	const char *ext = strrchr(layout, '.');
	const size_t stem = ext ? (size_t)(ext - layout) : len;
	const char *suffix = GenOnlineIsWideSlotCount(slots) ? "12" : "";
	const size_t suffixLen = strlen(suffix);
	if (len + suffixLen + 1 > outLen)
		return false;
	memcpy(out, layout, stem);
	memcpy(out + stem, suffix, suffixLen);
	memcpy(out + stem + suffixLen, layout + stem, len - stem + 1);
	return true;
}

// The slot count a screen layout was made for, 12 for the variant whose file name ends in 12.
inline int GenOnlineLayoutSlotCount(const char *layout)
{
	const char *ext = strrchr(layout, '.');
	const size_t stem = ext ? (size_t)(ext - layout) : strlen(layout);
	return stem >= 2 && strncmp(layout + stem - 2, "12", 2) == 0 ? GENONLINE_MAX_SLOTS : GENONLINE_RETAIL_SLOTS;
}

// The slot count of the game the network runs, the retail 8 when no game runs.
int GenOnlineNetworkSlotCount();
void GenOnlineSetNetworkSlotCount(int slots);

namespace GenOnlineRealtime
{
// A role with this permission lets its holders host 12 slot lobbies.
inline constexpr const char* PERMISSION_LOBBY_TWELVE_SLOTS = "lobby.twelve_slots";
}
