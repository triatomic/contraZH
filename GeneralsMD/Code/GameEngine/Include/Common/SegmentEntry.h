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

#include <math.h>

// Each function returns where a segment enters a shape standing on the origin, as a fraction of the segment.
// A segment that starts inside never enters.

// Turns an offset or direction in the world into the axes of a shape that faces the angle.
inline void rotateToShape(float x, float y, float cosAngle, float sinAngle, float shape[3])
{
	shape[0] = x * cosAngle + y * sinAngle;
	shape[1] = y * cosAngle - x * sinAngle;
}

inline bool clipSegmentToSlab(float from, float delta, float low, float high, float& enter, float& leave)
{
	if (delta == 0.0f)
	{
		return from >= low && from <= high;
	}
	const float toLow = (low - from) / delta;
	const float toHigh = (high - from) / delta;
	const float first = toLow < toHigh ? toLow : toHigh;
	const float last = toLow < toHigh ? toHigh : toLow;
	enter = first > enter ? first : enter;
	leave = last < leave ? last : leave;
	return enter <= leave;
}

// Narrows the segment to where a * t^2 + 2 * halfB * t + c is not positive.
inline bool clipSegmentToRound(float a, float halfB, float c, float& enter, float& leave)
{
	if (a == 0.0f)
	{
		return c <= 0.0f;
	}
	const float discriminant = halfB * halfB - a * c;
	if (discriminant < 0.0f)
	{
		return false;
	}
	const float root = sqrtf(discriminant);
	const float first = (-halfB - root) / a;
	const float last = (-halfB + root) / a;
	enter = first > enter ? first : enter;
	leave = last < leave ? last : leave;
	return enter <= leave;
}

inline bool findBoxEntry(const float from[3], const float delta[3], float halfX, float halfY, float height, float& entry)
{
	float leave = 1.0f;
	entry = 0.0f;
	return clipSegmentToSlab(from[0], delta[0], -halfX, halfX, entry, leave)
		&& clipSegmentToSlab(from[1], delta[1], -halfY, halfY, entry, leave)
		&& clipSegmentToSlab(from[2], delta[2], 0.0f, height, entry, leave)
		&& entry > 0.0f;
}

inline bool findCylinderEntry(const float from[3], const float delta[3], float radius, float height, float& entry)
{
	float leave = 1.0f;
	entry = 0.0f;
	return clipSegmentToRound(delta[0] * delta[0] + delta[1] * delta[1],
			from[0] * delta[0] + from[1] * delta[1],
			from[0] * from[0] + from[1] * from[1] - radius * radius, entry, leave)
		&& clipSegmentToSlab(from[2], delta[2], 0.0f, height, entry, leave)
		&& entry > 0.0f;
}

// The sphere is centred on the origin.
inline bool findSphereEntry(const float from[3], const float delta[3], float radius, float& entry)
{
	float leave = 1.0f;
	entry = 0.0f;
	return clipSegmentToRound(delta[0] * delta[0] + delta[1] * delta[1] + delta[2] * delta[2],
			from[0] * delta[0] + from[1] * delta[1] + from[2] * delta[2],
			from[0] * from[0] + from[1] * from[1] + from[2] * from[2] - radius * radius, entry, leave)
		&& entry > 0.0f;
}
