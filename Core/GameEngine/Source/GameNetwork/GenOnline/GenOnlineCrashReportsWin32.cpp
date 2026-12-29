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
#include "GameNetwork/GenOnline/GenOnlineLogFile.h"

#include <windows.h>
#include <filesystem>

// Sentry takes each crash from the unhandled exception filter of the game, after the game wrote its own dumps.
namespace GenOnlineCrashReports
{
namespace
{
// The Sentry exception filter, called by the game filter after the game writes its own dumps
LPTOP_LEVEL_EXCEPTION_FILTER s_sentryCrashFilter = nullptr;
bool s_bStarted = false;

// The exception code of a release crash in Sentry: 0xE0 marks it as raised by the game, then the letters RCR.
const DWORD ReleaseCrashExceptionCode = 0xE0524352;

// game paths are in the process code page, sentry's char* API wants UTF-8, so hand it the wide path
void SetDatabasePath(sentry_options_t* options)
{
	const std::wstring strRootPath = GenOnlineClientFile::RootFolder();
	if (strRootPath.empty())
	{
		return;
	}

	const std::wstring strDumpPath = strRootPath + L"\\crashes\\";
	std::error_code ec;
	std::filesystem::create_directories(strDumpPath, ec);
	sentry_options_set_database_pathw(options, strDumpPath.c_str());
}

// The Sentry crash daemon ships as CrashReportHandler.exe beside the game. EAC lets a process whose name starts with CrashReport
// read the game after a crash.
void SetCrashDaemonPath(sentry_options_t* options)
{
	wchar_t exePath[MAX_PATH] = {};
	const DWORD exePathLen = GetModuleFileNameW(nullptr, exePath, MAX_PATH);
	if (exePathLen == 0 || exePathLen >= MAX_PATH)
	{
		return;
	}

	std::wstring strHandlerPath(exePath, exePathLen);
	const size_t slash = strHandlerPath.find_last_of(L"\\/");
	if (slash == std::wstring::npos)
	{
		return;
	}

	strHandlerPath.resize(slash + 1);
	strHandlerPath += L"CrashReportHandler.exe";
	sentry_options_set_handler_pathw(options, strHandlerPath.c_str());
}

void TagMemoryProtections()
{
	const MemoryProtections protections = GetMemoryProtections();
	sentry_set_tag("dep", protections.dep);
	sentry_set_tag("bottom_up_aslr", protections.bottomUpAslr);
	sentry_set_tag("cfg", protections.controlFlowGuard);
}

// Kept apart from the caller because a function with __try cannot hold objects that need unwinding.
void RaiseReleaseCrashForSentry(LPTOP_LEVEL_EXCEPTION_FILTER sentryCrashFilter)
{
	__try
	{
		RaiseException(ReleaseCrashExceptionCode, EXCEPTION_NONCONTINUABLE, 0, nullptr);
	}
	__except (sentryCrashFilter(GetExceptionInformation()), EXCEPTION_EXECUTE_HANDLER)
	{
	}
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

	// fails as a whole when CrashReportHandler.exe is missing or older than this client
	// sentry_init replaces the exception filter of the game, which writes the dumps and crash info
	const LPTOP_LEVEL_EXCEPTION_FILTER gameCrashFilter = SetUnhandledExceptionFilter(nullptr);
	SetUnhandledExceptionFilter(gameCrashFilter);
	const int sentryInitResult = sentry_init(options);
	s_bStarted = sentryInitResult == 0;

	// Put the game filter back on top so it hands each crash on to Sentry after writing its own dumps
	if (gameCrashFilter != nullptr)
	{
		const LPTOP_LEVEL_EXCEPTION_FILTER sentryCrashFilter = SetUnhandledExceptionFilter(gameCrashFilter);
		s_sentryCrashFilter = sentryCrashFilter != gameCrashFilter ? sentryCrashFilter : nullptr;
	}
	if (s_bStarted)
	{
		TagMemoryProtections();
	}
	return sentryInitResult;
}

const char* CrashHandlingForLog()
{
	return s_sentryCrashFilter != nullptr ? "game dumps, then Sentry" : "game dumps only";
}

void SetTag(const char* key, const char* value)
{
	sentry_set_tag(key, value);
}

bool ForwardException(struct _EXCEPTION_POINTERS* exceptionInfo, LONG* result)
{
	const LPTOP_LEVEL_EXCEPTION_FILTER sentryCrashFilter = s_sentryCrashFilter;
	if (sentryCrashFilter == nullptr)
	{
		return false;
	}

	*result = sentryCrashFilter(exceptionInfo);
	return true;
}

void ReportReleaseCrash(const char* reason)
{
	const LPTOP_LEVEL_EXCEPTION_FILTER sentryCrashFilter = s_sentryCrashFilter;
	if (sentryCrashFilter == nullptr)
	{
		return;
	}

	GenOnlineCrashReportsSentry::TagReleaseCrash(reason);
	RaiseReleaseCrashForSentry(sentryCrashFilter);
}

void Stop()
{
	// The Sentry filter must not run once its daemon is gone, so later crashes only get the game dumps
	s_sentryCrashFilter = nullptr;
	if (!s_bStarted)
	{
		return;
	}

	s_bStarted = false;
	sentry_close();
}
}
