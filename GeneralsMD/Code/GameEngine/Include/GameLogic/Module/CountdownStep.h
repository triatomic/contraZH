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

#pragma once

// Takes speed frames off the countdown and carries the part of a frame that is left over to the next call.
inline void advanceCountdown(unsigned int &frames, float &fraction, float speed)
{
	// Clamp before the conversion so a huge speed cannot overflow it.
	const float total = speed + fraction;
	const float advance = total < (float)frames ? total : (float)frames;
	const unsigned int wholeFrames = (unsigned int)advance;
	fraction = advance - wholeFrames;
	frames -= wholeFrames;
}
