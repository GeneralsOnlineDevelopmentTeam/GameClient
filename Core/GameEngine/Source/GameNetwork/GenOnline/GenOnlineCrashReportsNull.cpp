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

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameNetwork/GenOnline/GenOnlineCrashReports.h"

// The adapter of a platform without a crash daemon, which sends no crash reports.
namespace GenOnlineCrashReports
{
const char* UnsupportedReason()
{
	return "crash reports are not set up on this platform";
}

int Start(const Settings& settings)
{
	(void)settings;
	return -1;
}

const char* CrashHandlingForLog()
{
	return "none";
}

void SetTag(const char* key, const char* value)
{
	(void)key;
	(void)value;
}

bool ForwardException(struct _EXCEPTION_POINTERS* exceptionInfo, LONG* result)
{
	(void)exceptionInfo;
	(void)result;
	return false;
}

void ReportReleaseCrash(const char* reason)
{
	(void)reason;
}

void Stop()
{
}
}
