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

// Returns the frames that give the same percent complete at a new build time.
// Rounding to the nearest frame leaves the count unchanged while the build time stays the same.
inline int getFramesForProgress(float percentComplete, int totalFrames)
{
	// Finished production can sit above 100 percent, or at infinity for a build time of zero.
	const float progress = (percentComplete < 100.0f ? percentComplete : 100.0f) / 100.0f;
	return (int)(progress * totalFrames + 0.5f);
}
