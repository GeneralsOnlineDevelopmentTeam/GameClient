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

#include "GameNetwork/GenOnline/GenOnlineCrashReports.h"

#include <sentry.h>

// The Sentry setup that the crash report adapters with a crash daemon share.
namespace GenOnlineCrashReportsSentry
{
inline sentry_options_t* NewOptions(const GenOnlineCrashReports::Settings& settings)
{
	sentry_options_t* options = sentry_options_new();
	sentry_options_set_dsn(options, settings.dsn);
	sentry_options_set_release(options, settings.release.c_str());
	sentry_options_set_environment(options, settings.environment);

	// The crash daemon waits this long for the crash report upload before it exits. The default two seconds is too short.
	sentry_options_set_shutdown_timeout(options, 15000);

	// The crash daemon walks the stacks itself and sends the event without a minidump. GlitchTip does not walk
	// the stacks of a minidump or keep the file.
	sentry_options_set_crash_reporting_mode(options, SENTRY_CRASH_REPORTING_MODE_NATIVE);

	return options;
}

// The crash daemon sends the scope as it stands when the crash reaches it, so the reason goes in first.
inline void TagReleaseCrash(const char* reason)
{
	sentry_set_tag("crash_kind", "release_crash");
	sentry_set_extra("release_crash_reason", sentry_value_new_string(reason != nullptr ? reason : ""));
}
}
