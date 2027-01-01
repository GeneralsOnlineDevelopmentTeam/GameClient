#pragma once

#include <stdint.h>
#include <string.h>

// A player who pressed ready keeps the own fields locked for this long, so a ready and edit toggle cannot be used to annoy the lobby.
enum { GENONLINE_READY_LOCK_MS = 3000 };

// Follows the ready state of the local player and tells how long the fields stay locked.
struct GenOnlineReadyLock
{
	int64_t since = -1;

	// Returns the milliseconds the fields stay locked, 0 once they are editable.
	int64_t Update(bool ready, int64_t nowMs)
	{
		if (!ready)
		{
			since = -1;
			return 0;
		}
		if (since < 0)
			since = nowMs;
		const int64_t left = GENONLINE_READY_LOCK_MS - (nowMs - since);
		return left > 0 ? left : 0;
	}
};

inline int GenOnlineReadyLockSeconds(int64_t leftMs)
{
	return leftMs > 0 ? (int)((leftMs + 999) / 1000) : 0;
}

// The lock state a screen shows: the seconds left, -1 while the start countdown holds the fields and 0 when they are editable.
inline int GenOnlineReadyLockShown(bool ready, int64_t lockMs)
{
	if (!ready)
		return 0;
	return lockMs < 0 ? -1 : GenOnlineReadyLockSeconds(lockMs);
}

// A start timer message locks the fields for the seconds it announces and a margin for the start message. The seconds come from the network, so they are limited.
inline int GenOnlineStartTimerLockMs(int seconds)
{
	const int limited = seconds < 0 ? 0 : seconds > 60 ? 60 : seconds;
	return limited * 1000 + 1500;
}

// The announcement text of the host is a marker that every client turns into a line of its own language.
inline const char *GenOnlineHostWantsToStartMarker()
{
	return "@@go:host_wants_to_start";
}

inline bool GenOnlineIsHostWantsToStartMarker(const char *content)
{
	return content != nullptr && strcmp(content, GenOnlineHostWantsToStartMarker()) == 0;
}
