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

#pragma once

#include "Common/FrameRateLimit.h"


// TheSuperHackers @todo Use unsigned integers for fps values
// TheSuperHackers @todo Consolidate the GlobalData::m_useFpsLimit and FramePacer::m_enableFpsLimit
// TheSuperHackers @todo Implement new fast forward in here
class FramePacer
{
public:

	typedef UnsignedInt LogicTimeQueryFlags;
	enum LogicTimeQueryFlags_ CPP_11(: LogicTimeQueryFlags)
	{
		IgnoreFrozenTime = 1<<0, ///< Ignore frozen time for the query
		IgnoreHaltedGame = 1<<1, ///< Ignore halted game for the query
	};

	FramePacer();
	~FramePacer();

	void update(); ///< Signal that the app/render update is done and wait for the fps limit if applicable.
	void reset(); ///< Move the frame timing anchor to now and predict the next update time from the target frame rate. Call after a long blocking operation so its duration does not leak into the next frame delta.
	void enablePerformanceLog(Bool enable); ///< Enable or disable one-second frame timing CSV output.

	void setFramesPerSecondLimit( Int fps ); ///< Set the update fps limit.
	Int  getFramesPerSecondLimit() const; ///< Get the update fps limit.
	void enableFramesPerSecondLimit( Bool enable ); ///< Enable or disable the update fps limit.
	Bool isFramesPerSecondLimitEnabled() const; ///< Returns whether the fps limit is enabled here.
	Bool isActualFramesPerSecondLimitEnabled() const; ///< Returns whether the fps limit is actually enabled when considering all game settings and setups.
	Int  getActualFramesPerSecondLimit() const; // Get the actual update fps limit.

	Real getUpdateTime() const; ///< Get the last update delta time in seconds.
	Real getUpdateFps() const; ///< Get the last update fps.
	Real getBaseOverUpdateFpsRatio(Real minUpdateFps = 5.0f); ///< Get the last engine base over update fps ratio. Used to scale user inputs to a frame rate independent speed.

	void setTimeFrozen(Bool frozen); ///< Set time frozen. Allows scripted camera movement.
	void setGameHalted(Bool halted); ///< Set game halted. Does not allow scripted camera movement.
	Bool isTimeFrozen() const;
	Bool isGameHalted() const;
	Bool isLogicFastForwarding() const; ///< Returns whether the fast forward mode is active. Does not consider whether the game is paused.

	void setLogicTimeScaleFps( Int fps ); ///< Set the logic time scale fps and therefore scale the simulation time. Is capped by the max render fps and does not apply to network matches.
	Int  getLogicTimeScaleFps() const; ///< Get the raw logic time scale fps value.
	void enableLogicTimeScale( Bool enable ); ///< Enable or disable the logic time scale setup. If disabled, the simulation time scale is bound to the render frame time or network update time.
	Bool isLogicTimeScaleEnabled() const; ///< Check whether the logic time scale setup is enabled.
#if defined(GENONLINE)
	void setGameSpeedFps( Int fps ); ///< Set the game speed of the next skirmish in logic frames per second. LOGICFRAMES_PER_SECOND is normal, 1000 and more is unlimited.
	void resetGameSpeed(); ///< Set the normal game speed for the next game.
	void beginGameSpeed(); ///< Run the logic time scale at the game speed and remember the player's own logic time scale.
	void endGameSpeed(); ///< Restore the player's own logic time scale.
	void setMatchFramesPerSecondLimit( Int fps ); ///< Apply the render limit of an online match and remember the player's own limit.
	void endMatchFramesPerSecondLimit(); ///< Restore the player's own render limit after an online match.
	Bool isFastForwardActive() const; ///< TRUE while the replay fast forward steps the logic once per drawn frame.
	void setCaughtUpLogicFrames( Int frames ); ///< Set how many logic frames the catch-up loop ran since the last drawn frame.
	Int getCaughtUpLogicFrames() const; ///< Get how many logic frames the catch-up loop ran since the last drawn frame.
	void keepPlayerFramesPerSecondLimit(); ///< Keep a render limit the player chose during an online match after the match.
	void keepPlayerLogicTimeScale(); ///< Keep a logic time scale the player chose during a game after the game.
#endif
	Int  getActualLogicTimeScaleFps(LogicTimeQueryFlags flags = 0) const; ///< Get the real logic time scale fps, depending on the max render fps, network state and enabled state.
	Real getActualLogicTimeScaleRatio(LogicTimeQueryFlags flags = 0) const; ///< Get the real logic time scale ratio, depending on the max render fps, network state and enabled state.
	Real getActualLogicTimeScaleOverFpsRatio(LogicTimeQueryFlags flags = 0) const; ///< Get the real logic time scale over render fps ratio, used to scale down steps in render updates to match logic updates.
	Real getLogicTimeStepSeconds(LogicTimeQueryFlags flags = 0) const; ///< Get the logic time step in seconds
	Real getLogicTimeStepMilliseconds(LogicTimeQueryFlags flags = 0) const; ///< Get the logic time step in milliseconds

	Real getLogicFramePhase() const; ///< Get how far the current render step reaches into the current logic frame, in [0,1]. Used to interpolate render updates between logic updates.

protected:

	void flushPerformanceLogWindow();
	void updatePerformanceLog();

	FrameRateLimit m_frameRateLimit;

#if defined(GENONLINE)
	Int getSituationCappedFramesPerSecondLimit(Int fps) const; ///< Cap rendering in the menus and on the shell map at 60 fps and without focus at the logic rate.
#endif
#if defined(GENONLINE)

#endif
	Int m_maxFPS; ///< Maximum frames per second for rendering
	Int m_logicTimeScaleFPS; ///< Maximum frames per second for logic time scale

	Real m_updateTime; ///< Last update delta time in seconds
	Real m_logicFramePhase; ///< How far the current render step reaches into the current logic frame, ranging 0 to 1.
	Real m_performanceLogElapsedSeconds;
	Real m_performanceLogWindowSeconds;
	Real m_performanceLogWindowMinMs;
	Real m_performanceLogWindowMaxMs;

	Bool m_enableFpsLimit;
	Bool m_enableLogicTimeScale;
	Bool m_isTimeFrozen;
	Bool m_isGameHalted;
#if defined(GENONLINE)

#endif
#if defined(GENONLINE)
	Int m_caughtUpLogicFrames; ///< Logic frames the catch-up loop ran since the last drawn frame.
	Int m_gameSpeedFps; ///< Game speed of the next skirmish in logic frames per second
	Int m_savedLogicTimeScaleFPS; ///< The player's own logic time scale fps while the game speed runs
	Bool m_savedEnableLogicTimeScale; ///< The player's own logic time scale state while the game speed runs
	Bool m_isGameSpeedActive;
	Int m_savedMaxFPS; ///< The player's own render limit while an online match applies its limit
	Bool m_isMatchFpsLimitActive;
#endif
	Bool m_enablePerformanceLog;
	UnsignedInt m_performanceLogFrameCount;
	UnsignedInt m_performanceLogWindowFrames;
};

extern FramePacer* TheFramePacer;
