/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// GameMain.cpp
// The main entry point for the game
// Author: Michael S. Booth, April 2001

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/FramePacer.h"
#include "Common/GameEngine.h"
#include "Common/ReplaySimulation.h"
#include "ICU/IcuLoader.h"
#if defined(GENONLINE)
#include "GameNetwork/GenOnline/GenOnlineBotRunner.h"
#include "GameNetwork/GenOnline/GenOnlineRelaunch.h"
#endif


/**
 * This is the entry point for the game system.
 */
Int GameMain()
{
	int exitcode = 0;
	// initialize the game engine using factory function
	TheFramePacer = new FramePacer();
	TheFramePacer->enableFramesPerSecondLimit(TRUE);
	TheGameEngine = CreateGameEngine();
	TheGameEngine->init();

#if defined(GENONLINE)
	// GenOnline @feature arcticdolphin 21/11/2026 -exportStats also records live games, only a headless run without a replay is an error
	if (TheGlobalData->m_exportStats && TheGlobalData->m_headless && TheGlobalData->m_simulateReplays.empty())
	{
		printf("ERROR: -exportStats with -headless requires a replay to simulate (-replay <file>).\n");
		fflush(stdout);
		exitcode = 1;
	}
	else if (!TheGlobalData->m_simulateReplays.empty())
#else
	if (!TheGlobalData->m_simulateReplays.empty())
#endif
	{
		exitcode = ReplaySimulation::simulateReplays(TheGlobalData->m_simulateReplays, TheGlobalData->m_simulateReplayJobs);
	}
	else
	{
		// run it
		TheGameEngine->execute();
		exitcode = TheGameEngine->getExitCode();
#if defined(RTS_DEBUG)
		if (TheGlobalData->m_saveAtFrame > 0)
		{
			DEBUG_LOG(("Command line save at frame %d did not happen", TheGlobalData->m_saveAtFrame));
			exitcode = 1;
		}
#endif
#if defined(GENONLINE)
		if (GenOnlineBotRunner::ExitCode() != 0)
		{
			exitcode = GenOnlineBotRunner::ExitCode();
		}
		// GenOnline @feature bobtista 21/12/2026 A renderer change in the options menu asks the launcher to start the game again.
		if (GenOnlineRelaunch::isRelaunchRequested())
		{
			exitcode = GenOnlineRelaunch::ExitCode;
		}
#endif
	}

	// since execute() returned, we are exiting the game
	delete TheFramePacer;
	TheFramePacer = nullptr;
	delete TheGameEngine;
	TheGameEngine = nullptr;

#if defined(RTS_ICU_DYNAMIC)
	// Unload icu.dll only after the engine and its threads that convert strings have shut down.
	IcuLoader::unload();
#endif

	return exitcode;
}

