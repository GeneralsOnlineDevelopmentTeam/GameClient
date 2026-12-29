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
#include "GameNetwork/GenOnline/GenOnlineCrashReportsSentry.h"
#include "GameNetwork/GenOnline/GenOnlineClientFile.h"
#include "GameNetwork/GenOnline/Provider/GenOnlinePluginPlatform.h"

#include <csignal>

// Sentry catches the crash signals itself and hands each crash to its crash daemon, which sends the report and ends the
// process. The game has no signal handlers of its own, so nothing runs before Sentry.
namespace GenOnlineCrashReports
{
namespace
{
// The crash daemon ships beside the game under its Windows name without the .exe, see zerohour-main.cmake.
const char* const CrashDaemonFileName = "CrashReportHandler";

bool s_bStarted = false;

void SetDatabasePath(sentry_options_t* options)
{
	const std::string folder = GenOnlineClientFile::CrashDumpParentFolder();
	if (folder.empty())
	{
		return;
	}

	sentry_options_set_database_path(options, folder.c_str());
}

void SetCrashDaemonPath(sentry_options_t* options)
{
	std::string executableFolder;
	if (!GenOnlinePluginPlatform::GetExecutableFolder(executableFolder))
	{
		return;
	}

	const std::string daemonPath = GenOnlinePluginPlatform::JoinPath(executableFolder, CrashDaemonFileName);
	sentry_options_set_handler_path(options, daemonPath.c_str());
}
}

const char* UnsupportedReason()
{
	return nullptr;
}

int Start(const Settings& settings)
{
	sentry_options_t* options = GenOnlineCrashReportsSentry::NewOptions(settings);
	SetDatabasePath(options);
	SetCrashDaemonPath(options);

	// fails as a whole when CrashReportHandler is missing or older than this client
	const int sentryInitResult = sentry_init(options);
	s_bStarted = sentryInitResult == 0;
	return sentryInitResult;
}

const char* CrashHandlingForLog()
{
	return s_bStarted ? "Sentry signal handlers" : "none";
}

void SetTag(const char* key, const char* value)
{
	sentry_set_tag(key, value);
}

bool ForwardException(struct _EXCEPTION_POINTERS* exceptionInfo, LONG* result)
{
	(void)exceptionInfo;
	(void)result;
	return false;
}

// A process that ends itself raises SIGABRT. The Sentry handler of it sends the report and ends the process.
void ReportReleaseCrash(const char* reason)
{
	if (!s_bStarted)
	{
		return;
	}

	GenOnlineCrashReportsSentry::TagReleaseCrash(reason);
	raise(SIGABRT);
}

void Stop()
{
	if (!s_bStarted)
	{
		return;
	}

	s_bStarted = false;
	sentry_close();
}
}
