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

// FILE: W3DDayNightCycle.h ////////////////////////////////////////////////////////////////////////
// The Dynamic Time lobby rule runs the map through whole days. The sun crosses the sky on a real
// path, a full moon lights the night, and the light fades between the map's four time of day
// lightings through the global lighting modifier. The map's time of day follows the hour, which
// swaps the sky, clouds, team colours and night models; the simulation reads some of those, so the
// switch happens only between logic frames.
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

/// Moves the light; call once per client frame.
void W3DDayNightCycleUpdate();

/// Starts the cycle and switches the time of day; call after every logic frame.
void W3DDayNightCycleStep();

/// Puts the map's own lighting back and forgets the map.
void W3DDayNightCycleReset();

/// The hour of the running day, 0 to 24, and whether it looks like night and a power forces that. Returns FALSE when the map has no moving day.
Bool W3DDayNightCycleGetHour( Real *hour, Bool *isNight, Bool *isForced );
