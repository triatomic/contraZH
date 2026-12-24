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

// Returns the angle about the left axis that raises a pod by the lift. The reach runs from the arm's hinge to the pod's pivot.
inline float getTreadArmAngle(float reachForward, float reachUp, float lift)
{
	const float length = sqrtf(reachForward * reachForward + reachUp * reachUp);
	if (length <= 0.0f)
	{
		return 0.0f;
	}

	// An arm that cannot reach the lift stops upright.
	float raised = (reachUp + lift) / length;
	raised = raised < -1.0f ? -1.0f : raised > 1.0f ? 1.0f : raised;
	const float angle = atan2f(reachUp, fabsf(reachForward)) - asinf(raised);
	return reachForward < 0.0f ? -angle : angle;
}

// The same for a tilted hull and a lift in world space. The reach is along the hull's axes, and the rises
// are how far its forward and up axes climb in world space. The lift limits are along the hull's up axis,
// which keeps the arm from swinging too far on steep ground.
inline float getTiltedTreadArmAngle(float reachForward, float reachUp, float forwardRise, float upRise,
	float lift, float lowestLift, float highestLift)
{
	const float angle = getTreadArmAngle(reachForward * upRise - reachUp * forwardRise,
		reachForward * forwardRise + reachUp * upRise, lift);
	const float lowest = getTreadArmAngle(reachForward, reachUp, lowestLift);
	const float highest = getTreadArmAngle(reachForward, reachUp, highestLift);
	const float least = lowest < highest ? lowest : highest;
	const float most = lowest < highest ? highest : lowest;
	return angle < least ? least : angle > most ? most : angle;
}
