/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 TheSuperHackers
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

#include "Lib/BaseType.h"

// How a ground decal moves while it is drawn. Times are in milliseconds, and a negative one runs backwards.
struct DecalAnimation
{
	DecalAnimation() :
		m_rotationTime(0),
		m_stillCenter(0.0f),
		m_sizeMin(1.0f),
		m_sizeMax(1.0f),
		m_sizeThrobTime(0),
		m_sweepTime(0),
		m_sweepRadius(0.9f)
	{
	}

	Bool isDefault() const
	{
		return m_rotationTime == 0 && m_sizeMin == 1.0f && m_sizeMax == 1.0f && m_sweepTime == 0;
	}

	Int		m_rotationTime;		// time per clockwise turn, 0 for none
	Real	m_stillCenter;		// share of the radius that keeps upright while the rest turns
	Real	m_sizeMin;
	Real	m_sizeMax;
	Int		m_sizeThrobTime;	// time per size pulse, 0 holds the maximum
	Int		m_sweepTime;		// time per clockwise turn of the sweep, 0 for none
	Real	m_sweepRadius;		// share of the radius the sweep fills
};
