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

// FILE: WindField.h //////////////////////////////////////////////////////////////////////////////
// The wind that sways shrubbery: the map's breeze rolling over it in waves, with storms and
// tornadoes on top. Presentation-only; not part of the deterministic sim.
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#include "Lib/BaseType.h"
#include "Common/STLTypedefs.h"

/// Something that bends shrubbery near it. Tilts are radians a plant leans toward the world's x and y.
class WindSource
{
public:
	virtual ~WindSource() {}

	/// Blends this source's wind at a position into the tilt; flutter is a running phase in radians.
	virtual void applyWind( const Coord3D &pos, Real flutter, Coord2D &tilt ) const = 0;

protected:
	static void blend( Coord2D &tilt, Real x, Real y, Real weight );
};

class WindField
{
public:
	static const Real FLUTTER_SECONDS;	///< time the flutter phase takes to come round

	static WindField &get();

	void registerSource( const WindSource *source );
	void unregisterSource( const WindSource *source );

	void update( Real timeScale );	///< timeScale is the logic frames this render frame covers

	/// How many breeze waves lie between the map's origin and this position.
	Real getWaveCount( Real x, Real y ) const;

	/// The breeze's phase that many waves downwind, from 0 to 2 PI.
	Real getWavePhase( Real waveCount ) const;

	/// The running phase of anything that flutters, from 0 to 2 PI.
	Real getFlutterPhase() const { return m_flutterPhase; }

	/// The tilt at a position. The jitters, -1 to 1, tell plants apart by the breeze's randomness.
	void getTilt( const Coord3D &pos, Real strengthJitter, Real phaseJitter, Coord2D &tilt ) const;

private:
	WindField();

	std::vector<const WindSource *> m_sources;
	Real m_breezePhase;
	Real m_gustPhase;
	Real m_flutterPhase;
};
