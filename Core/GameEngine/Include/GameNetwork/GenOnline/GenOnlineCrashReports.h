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

#include <string>

struct _EXCEPTION_POINTERS;

// Sends the crashes of the process to the crash report service through the Sentry crash daemon beside the game.
namespace GenOnlineCrashReports
{
struct Settings
{
	const char* dsn = "";
	std::string release;
	const char* environment = "";
};

// Why this platform sends no crash reports, nullptr when it sends them.
const char* UnsupportedReason();

// Starts the crash daemon and hands it the crashes of the process. Returns the sentry_init result, 0 on success.
int Start(const Settings& settings);

// How a crash travels after Start, for the log.
const char* CrashHandlingForLog();

// Puts the tag on every crash report sent after it.
void SetTag(const char* key, const char* value);

// Hands a crash that the unhandled exception filter of the game caught on to the crash daemon and sets result to the
// answer of the Sentry filter. Returns false when the daemon does not take crashes from that filter.
bool ForwardException(struct _EXCEPTION_POINTERS* exceptionInfo, LONG* result);

// Sends a release crash with its reason. Returns once the crash daemon sent the report, or the daemon ends the process
// after sending it. Returns at once when no daemon takes crashes.
void ReportReleaseCrash(const char* reason);

// Stops the crash daemon, so a later crash only gets the crash handling of the game.
void Stop();
}
