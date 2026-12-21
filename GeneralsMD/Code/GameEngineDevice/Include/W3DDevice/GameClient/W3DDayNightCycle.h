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
// Options.ini DayNightCycle: the local view runs the map through whole days. The sun crosses the sky
// on a real path, a full moon lights the night, and the light fades between the map's four time of
// day lightings through the global lighting modifier. The simulation never sees any of it.
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

/// Advances the cycle; call once per client frame.
void W3DDayNightCycleUpdate();

/// Puts the map's own lighting back and forgets the map.
void W3DDayNightCycleReset();
