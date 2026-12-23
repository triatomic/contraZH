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

// FILE: WindField.cpp ////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameClient/WindField.h"
#include "Common/GlobalData.h"
#include "GameLogic/ScriptEngine.h"

#include <algorithm>

const Real WindField::FLUTTER_SECONDS = 1.2f;

// Gusts are this many times longer than the breeze's waves, and as much slower to pass.
static const Real GUST_LENGTH = 2.7f;

// How far a gust's front bows back and forth across the wind, in radians of its phase.
static const Real GUST_BOW = 1.5f;

static Real wrapPhase( Real phase )
{
	phase = (Real)fmod( phase, 2.0f * PI );
	return ( phase < 0.0f ) ? phase + 2.0f * PI : phase;
}

void WindSource::blend( Coord2D &tilt, Real x, Real y, Real weight )
{
	tilt.x += ( x - tilt.x ) * weight;
	tilt.y += ( y - tilt.y ) * weight;
}

WindField::WindField() :
	m_breezePhase( 0.0f ),
	m_gustPhase( 0.0f ),
	m_flutterPhase( 0.0f )
{
}

WindField &WindField::get()
{
	static WindField theInstance;
	return theInstance;
}

void WindField::registerSource( const WindSource *source )
{
	if( std::find( m_sources.begin(), m_sources.end(), source ) == m_sources.end() )
	{
		m_sources.push_back( source );
	}
}

void WindField::unregisterSource( const WindSource *source )
{
	m_sources.erase( std::remove( m_sources.begin(), m_sources.end(), source ), m_sources.end() );
}

void WindField::update( Real timeScale )
{
	const Real period = (Real)max( (Int)TheScriptEngine->getBreezeInfo().m_breezePeriod, 1 );
	const Real step = 2.0f * PI / period * timeScale;
	m_breezePhase = wrapPhase( m_breezePhase + step );
	m_gustPhase = wrapPhase( m_gustPhase + step / GUST_LENGTH );
	m_flutterPhase = wrapPhase( m_flutterPhase + 2.0f * PI / ( FLUTTER_SECONDS * LOGICFRAMES_PER_SECONDS_REAL ) * timeScale );
}

Real WindField::getWaveCount( Real x, Real y ) const
{
	const Real length = TheGlobalData->m_treeSwayWaveLength;
	if( length <= 0.0f )
	{
		return 0.0f;
	}

	// The breeze blows towards ( cos, sin ) of its direction, and directionVec holds ( sin, cos ).
	const Coord2D &dir = TheScriptEngine->getBreezeInfo().m_directionVec;
	return ( x * dir.y + y * dir.x ) / length;
}

Real WindField::getWavePhase( Real waveCount ) const
{
	return wrapPhase( m_breezePhase - waveCount * 2.0f * PI );
}

void WindField::getTilt( const Coord3D &pos, Real strengthJitter, Real phaseJitter, Coord2D &tilt ) const
{
	const BreezeInfo &info = TheScriptEngine->getBreezeInfo();
	const Real spread = info.m_randomness * 0.5f;
	const Real shift = phaseJitter * spread * PI;
	const Real waves = getWaveCount( pos.x, pos.y );

	Real bow = 0.0f;
	if( TheGlobalData->m_treeSwayWaveLength > 0.0f )
	{
		const Real across = pos.y * info.m_directionVec.y - pos.x * info.m_directionVec.x;
		bow = GUST_BOW * Sin( across * 2.0f * PI / ( GUST_LENGTH * TheGlobalData->m_treeSwayWaveLength ) );
	}

	Real amount = info.m_lean + info.m_intensity * Cos( m_breezePhase - waves * 2.0f * PI + shift );
	amount *= 1.0f + TheGlobalData->m_treeSwayGusts * Cos( m_gustPhase - waves * 2.0f * PI / GUST_LENGTH + bow );
	amount *= 1.0f + strengthJitter * spread;
	tilt.x = info.m_directionVec.y * amount;
	tilt.y = info.m_directionVec.x * amount;

	for( std::vector<const WindSource *>::const_iterator it = m_sources.begin(); it != m_sources.end(); ++it )
	{
		(*it)->applyWind( pos, m_flutterPhase + shift, tilt );
	}
}
