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

	void setFramesPerSecondLimit( Int fps ); ///< Set the update fps limit.
	Int  getFramesPerSecondLimit() const; ///< Get the update fps limit.
	void enableFramesPerSecondLimit( Bool enable ); ///< Enable or disable the update fps limit.
	Bool isFramesPerSecondLimitEnabled() const; ///< Returns whether the fps limit is enabled here.
	Bool isFastForwardAvailable() const;
	Bool isActualFramesPerSecondLimitEnabled() const; ///< Returns whether the fps limit is actually enabled when considering all game settings and setups.
	Int  getActualFramesPerSecondLimit() const; // Get the actual update fps limit.
#if RTS_ZEROHOUR
	void setRenderFPSLimit(Int fps);
	Int getRenderFPSLimit() const { return m_renderFpsLimit; }
#endif

	Real getUpdateTime() const; ///< Get the last update delta time in seconds.
	Real getUpdateFps() const; ///< Get the last update fps.
	Real getBaseOverUpdateFpsRatio(Real minUpdateFps = 5.0f); ///< Get the last engine base over update fps ratio. Used to scale user inputs to a frame rate independent speed.

	void setTimeFrozen(Bool frozen); ///< Set time frozen. Allows scripted camera movement.
	void setGameHalted(Bool halted); ///< Set game halted. Does not allow scripted camera movement.
	Bool isTimeFrozen() const;
	Bool isGameHalted() const;

	void setLogicTimeScaleFps( Int fps ); ///< Set the logic time scale fps and therefore scale the simulation time. Is capped by the max render fps and does not apply to network matches.
	Int  getLogicTimeScaleFps() const; ///< Get the raw logic time scale fps value.
	void enableLogicTimeScale( Bool enable ); ///< Enable or disable the logic time scale setup. If disabled, the simulation time scale is bound to the render frame time or network update time.
	Bool isLogicTimeScaleEnabled() const; ///< Check whether the logic time scale setup is enabled.
#if defined(GENONLINE)
	Bool isFastForwardActive() const; ///< TRUE while the replay fast forward steps the logic once per drawn frame.
	void setCaughtUpLogicFrames( Int frames ); ///< Set how many logic frames the catch-up loop ran since the last drawn frame.
	Int getCaughtUpLogicFrames() const; ///< Get how many logic frames the catch-up loop ran since the last drawn frame.
#endif
	Int  getActualLogicTimeScaleFps(LogicTimeQueryFlags flags = 0) const; ///< Get the real logic time scale fps, depending on the max render fps, network state and enabled state.
	Real getActualLogicTimeScaleRatio(LogicTimeQueryFlags flags = 0) const; ///< Get the real logic time scale ratio, depending on the max render fps, network state and enabled state.
	Real getActualLogicTimeScaleOverFpsRatio(LogicTimeQueryFlags flags = 0) const; ///< Get the real logic time scale over render fps ratio, used to scale down steps in render updates to match logic updates.
	Real getLogicTimeStepSeconds(LogicTimeQueryFlags flags = 0) const; ///< Get the logic time step in seconds
	Real getLogicTimeStepMilliseconds(LogicTimeQueryFlags flags = 0) const; ///< Get the logic time step in milliseconds

	Real getLogicFramePhase() const; ///< Get how far the current render step reaches into the current logic frame, in [0,1]. Used to interpolate render updates between logic updates.

	void setDefaultGameSpeed( Int speed ); ///< Set the speed an offline game starts at and apply it.
	void setGameSpeed( Int speed ); ///< Step logic at this speed in BaseFps units and render up to the GameData limit. 0 restores the default speed.
	Int  getGameSpeed() const; ///< Get the game speed in BaseFps units: the logic rate when the time scale is on, else the render limit.

protected:

	FrameRateLimit m_frameRateLimit;

#if defined(GENONLINE)
#if defined(GENONLINE)
	Int getSituationCappedFramesPerSecondLimit(Int fps) const; ///< Cap rendering in the menus and on the shell map at 60 fps and without focus at the logic rate.
#endif

#endif
	Int m_maxFPS; ///< Maximum frames per second for rendering
#if RTS_ZEROHOUR
	Int m_renderFpsLimit;
#endif
	Int m_logicTimeScaleFPS; ///< Maximum frames per second for logic time scale
	Int m_defaultGameSpeed; ///< Speed the current offline game started at, in BaseFps units

	Real m_updateTime; ///< Last update delta time in seconds
	Real m_logicFramePhase; ///< How far the current render step reaches into the current logic frame, ranging 0 to 1.

	Bool m_enableFpsLimit;
	Bool m_enableLogicTimeScale;
	Bool m_isTimeFrozen;
	Bool m_isGameHalted;
#if defined(GENONLINE)

	Int m_caughtUpLogicFrames; ///< Logic frames the catch-up loop ran since the last drawn frame.
#endif
};

extern FramePacer* TheFramePacer;
#if defined(GENONLINE)

// Returns the logic time still owed after a lock step drawn frame ran its one logic frame, bounded by the catch-up frames so a slow machine does not spiral.
inline Real getLockStepLogicBacklog(Real backlog, Real drawnFrameSeconds, Real logicFrameSeconds, Int catchUpFrames)
{
	return clamp(-logicFrameSeconds, backlog + drawnFrameSeconds - logicFrameSeconds, logicFrameSeconds * catchUpFrames);
}
#endif
