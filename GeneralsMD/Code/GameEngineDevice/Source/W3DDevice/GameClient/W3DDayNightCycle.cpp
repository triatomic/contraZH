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

// FILE: W3DDayNightCycle.cpp //////////////////////////////////////////////////////////////////////
// The sun follows the sky path of a spring day at 35 degrees north. The path is turned and its
// height scaled so that it passes through the map's own sun at the cycle's starting hour, which
// makes the first frame look exactly like the map.
//
// The time of day follows the hour: night while the sun is down, then morning, afternoon and
// evening between the colour keys. While the cycle runs, the lighting tables of the current time of
// day hold the brightest of the map's four lightings with the moving sun, and the modifier dims
// that toward the hour's lighting. The modifier only darkens the terrain, so the tables keep the
// brightest set.
///////////////////////////////////////////////////////////////////////////////////////////////////

#include <math.h>

#include "Common/GameCommon.h"
#include "Common/GlobalData.h"
#include "GameClient/Display.h"
#include "GameClient/GameClient.h"
#include "GameClient/GlobalLightingModifier.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/TimeOfDayOverrideUpdate.h"
#include "W3DDevice/GameClient/W3DDayNightCycle.h"
#include "W3DDevice/GameClient/W3DShadow.h"

namespace
{
	const Real LATITUDE = DEG_TO_RADF( 35.0f );
	const Real DECLINATION = DEG_TO_RADF( 10.0f );
	const Real TWILIGHT = DEG_TO_RADF( 6.0f );				///< the light leaves the sun this far above the horizon and reaches the moon as far below
	const Real NIGHT_BELOW = DEG_TO_RADF( -4.0f );			///< the time of day turns to night when the sun sinks this far
	const Real MIN_ELEVATION = DEG_TO_RADF( 12.0f );		///< a lower light makes endless shadows and black slopes
	const Real RELIGHT_ANGLE = DEG_TO_RADF( 1.0f );
	const Real SHADOW_VOLUME_ANGLE = DEG_TO_RADF( 0.25f );	///< just above the turn that makes a shadow volume rebuild
	const Real HOUR_STEP = 0.05f;

	enum ColorKey
	{
		KEY_DAWN,
		KEY_MORNING,
		KEY_AFTERNOON,
		KEY_EVENING,
		KEY_DUSK,
		KEY_COUNT
	};

	const Real DefaultKeyHours[KEY_COUNT] = { 4.5f, 8.0f, 13.0f, 17.5f, 20.5f };
	const TimeOfDay KeyTimeOfDay[KEY_COUNT] = { TIME_OF_DAY_NIGHT, TIME_OF_DAY_MORNING, TIME_OF_DAY_AFTERNOON, TIME_OF_DAY_EVENING, TIME_OF_DAY_NIGHT };

	Real wrapHour( Real hour )
	{
		hour = fmod( hour, 24.0f );
		return hour < 0.0f ? hour + 24.0f : hour;
	}

	Real elevationOf( const Coord3D& v )
	{
		return (Real)atan2( v.z, sqrt( v.x * v.x + v.y * v.y ) );
	}

	void normalize( Coord3D& v )
	{
		const Real len = (Real)sqrt( v.x * v.x + v.y * v.y + v.z * v.z );
		if( len > 0.0001f )
		{
			v.x /= len;
			v.y /= len;
			v.z /= len;
		}
	}

	Real angleBetween( const Coord3D& a, const Coord3D& b )
	{
		const Real dot = a.x * b.x + a.y * b.y + a.z * b.z;
		return (Real)acos( __min( __max( dot, -1.0f ), 1.0f ) );
	}

	/// Unit vector toward the sun at a solar hour, x east, y north, z up.
	Coord3D sunAt( Real hour )
	{
		const Real h = DEG_TO_RADF( ( hour - 12.0f ) * 15.0f );
		Coord3D s;
		s.x = -(Real)( cos( DECLINATION ) * sin( h ) );
		s.y = (Real)( cos( LATITUDE ) * sin( DECLINATION ) - sin( LATITUDE ) * cos( DECLINATION ) * cos( h ) );
		s.z = (Real)( sin( LATITUDE ) * sin( DECLINATION ) + cos( LATITUDE ) * cos( DECLINATION ) * cos( h ) );
		return s;
	}

	/// Toward whatever lights the map: the sun by day, the full moon opposite it by night, and in twilight a swing over the zenith from one to the other.
	Coord3D lightAt( Real hour )
	{
		const Coord3D sun = sunAt( hour );
		const Real elevation = elevationOf( sun );

		if( elevation >= TWILIGHT )
		{
			return sun;
		}

		Coord3D moon;
		moon.x = -sun.x;
		moon.y = -sun.y;
		moon.z = -sun.z;

		if( elevation <= -TWILIGHT )
		{
			return moon;
		}

		const Real t = ( TWILIGHT - elevation ) / ( 2.0f * TWILIGHT );
		const Coord3D &from = t < 0.5f ? sun : moon;
		const Real w = t < 0.5f ? 2.0f * t : 2.0f - 2.0f * t;
		Coord3D v;
		v.x = from.x * ( 1.0f - w );
		v.y = from.y * ( 1.0f - w );
		v.z = from.z * ( 1.0f - w ) + w;
		normalize( v );
		return v;
	}

	/// The global copy feeds the terrain bake, the display the scene lights, and shadows keep a sun of their own.
	void relight( TimeOfDay tod )
	{
		TheWritableGlobalData->setTimeOfDay( tod );
		if( TheDisplay )
		{
			TheDisplay->setTimeOfDay( tod );
		}
		if( TheW3DShadowManager )
		{
			TheW3DShadowManager->setTimeOfDay( tod );
			TheW3DShadowManager->invalidateCachedLightPositions();
		}
	}

	RGBColor lightSum( const GlobalData::TerrainLighting& light )
	{
		RGBColor c;
		c.red = light.ambient.red + light.diffuse.red;
		c.green = light.ambient.green + light.diffuse.green;
		c.blue = light.ambient.blue + light.diffuse.blue;
		return c;
	}

	Real ratio( Real to, Real from )
	{
		if( from < 0.01f )
		{
			return 1.0f;
		}
		return __min( __max( to / from, 0.0f ), 2.0f );
	}

	//-------------------------------------------------------------------------------------------------
	class DayNightCycle : public LightingModifierContributor
	{
	public:
		DayNightCycle() : m_running( FALSE )
		{
			m_mul.red = m_mul.green = m_mul.blue = 1.0f;
		}

		void update();
		void step();
		void reset();
		Bool getHour( Real *hour, Bool *isNight, Bool *isForced ) const;

		virtual void getLightingContribution( RGBColor& outMul, RGBColor& outAdd ) const override;

	private:
		Bool wanted() const;
		void start();
		void stop( Bool restoreTables );
		void pickStartHour();
		Coord3D mapLightAt( Real hour ) const;
		void bakeLight( const Coord3D& toLight );
		void moveShadows( const Coord3D& toLight );
		void holdBase( TimeOfDay tod );
		void restoreSaved( TimeOfDay tod );
		void moveTo( TimeOfDay tod );
		void writeSun( const Coord3D& toLight );
		TimeOfDay timeOfDayAt( Real hour ) const;
		RGBColor lightAtHour( Real hour ) const;
		Real hourAtFrame( UnsignedInt frame ) const;

		Bool m_running;
		TimeOfDay m_mapTimeOfDay;
		TimeOfDay m_timeOfDay;																	///< the time of day the cycle last set, whose tables it drives
		GlobalData::TerrainLighting m_savedTerrain[TIME_OF_DAY_COUNT][MAX_GLOBAL_LIGHTS];
		GlobalData::TerrainLighting m_savedObjects[TIME_OF_DAY_COUNT][MAX_GLOBAL_LIGHTS];
		TimeOfDay m_baseSet;																		///< the brightest lighting, held in the tables
		RGBColor m_setLight[TIME_OF_DAY_COUNT];
		Real m_keyHours[KEY_COUNT];
		Real m_startHour;															///< the hour of logic frame 0
		Real m_hour;
		UnsignedInt m_lastBakeFrame;
		UnsignedInt m_lastShadowFrame;
		Coord3D m_bakedLight;
		Coord3D m_shadowLight;																	///< the shadows' own sun, which moves between bakes
		Real m_rotation;																				///< turns the sky path onto the map's compass
		Real m_heightScale;																			///< scales the path's height to the map's sun
		Real m_minElevation;
		RGBColor m_mul;
	};

	DayNightCycle s_cycle;

	//-------------------------------------------------------------------------------------------------
	Bool DayNightCycle::wanted() const
	{
		return TheGlobalData->m_dayNightCycleMinutes > 0
			&& TheGameLogic != nullptr
			&& TheGameLogic->isDayNight()
			&& TheGameLogic->isInGame()
			&& !TheGameLogic->isInShellGame()
			&& !TheGameLogic->isLoadingMap()
			&& !TheGameLogic->isLoadingSave();
	}

	//-------------------------------------------------------------------------------------------------
	void DayNightCycle::update()
	{
		if( !m_running )
		{
			return;
		}

		if( !wanted() )
		{
			stop( TRUE );
			return;
		}

		const UnsignedInt frame = TheGameLogic->getFrame();
		m_hour = hourAtFrame( frame );

		// A script or power that really switches the time of day takes over until it switches back.
		if( TheGlobalData->m_timeOfDay != m_timeOfDay )
		{
			GlobalLightingModifierManager::get().unregisterContributor( this );
			return;
		}

		GlobalLightingModifierManager::get().registerContributor( this );

		const RGBColor target = lightAtHour( m_hour );
		const RGBColor &base = m_setLight[ m_baseSet ];
		m_mul.red = ratio( target.red, base.red );
		m_mul.green = ratio( target.green, base.green );
		m_mul.blue = ratio( target.blue, base.blue );

		// Each bake relights the terrain, trees and roads, so the baked sun steps a little at a time.
		const Coord3D toLight = mapLightAt( m_hour );
		if( angleBetween( toLight, m_bakedLight ) >= RELIGHT_ANGLE && frame >= m_lastBakeFrame + LOGICFRAMES_PER_SECOND / 2 )
		{
			bakeLight( toLight );
			m_lastBakeFrame = frame;
		}

		// The shadow map is redrawn every frame anyway, but each move rebuilds the shadow volumes.
		if( IsShadowMapActive()
			|| ( angleBetween( toLight, m_shadowLight ) >= SHADOW_VOLUME_ANGLE && frame >= m_lastShadowFrame + LOGICFRAMES_PER_SECOND / 4 ) )
		{
			moveShadows( toLight );
			m_lastShadowFrame = frame;
		}
	}

	//-------------------------------------------------------------------------------------------------
	void DayNightCycle::start()
	{
		// A loaded save can bring an override back before the cycle starts, so the map file says where the day starts.
		m_mapTimeOfDay = TheGlobalData->m_mapTimeOfDay;
		m_timeOfDay = m_mapTimeOfDay;

		m_baseSet = m_timeOfDay;
		Real brightest = -1.0f;
		for( Int tod = TIME_OF_DAY_FIRST; tod < TIME_OF_DAY_COUNT; ++tod )
		{
			for( Int i = 0; i < MAX_GLOBAL_LIGHTS; ++i )
			{
				m_savedTerrain[tod][i] = TheGlobalData->m_terrainLighting[tod][i];
				m_savedObjects[tod][i] = TheGlobalData->m_terrainObjectsLighting[tod][i];
			}
			m_setLight[tod] = lightSum( TheGlobalData->m_terrainLighting[tod][0] );
			const Real luminance = 0.299f * m_setLight[tod].red + 0.587f * m_setLight[tod].green + 0.114f * m_setLight[tod].blue;
			if( luminance > brightest )
			{
				brightest = luminance;
				m_baseSet = (TimeOfDay)tod;
			}
		}

		GlobalLightingModifierManager::get().setMapBrightness( GlobalLightingModifierManager::groundBrightness( m_savedTerrain[ m_mapTimeOfDay ] ) );

		pickStartHour();
		holdBase( m_timeOfDay );

		// Every player and a loaded save see the hour the match has reached.
		m_startHour = m_hour;
		m_hour = hourAtFrame( TheGameLogic->getFrame() );

		m_running = TRUE;
		m_lastBakeFrame = TheGameLogic->getFrame();
		m_lastShadowFrame = m_lastBakeFrame;
		bakeLight( mapLightAt( m_hour ) );
		update();
	}

	//-------------------------------------------------------------------------------------------------
	void DayNightCycle::stop( Bool restoreTables )
	{
		GlobalLightingModifierManager::get().unregisterContributor( this );
		GlobalLightingModifierManager::get().setMapBrightness( 0.0f );
		m_running = FALSE;

		if( !restoreTables || TheWritableGlobalData == nullptr )
		{
			return;
		}

		restoreSaved( m_timeOfDay );
		if( TheGlobalData->m_timeOfDay == m_timeOfDay )
		{
			relight( m_timeOfDay );
		}
	}

	//-------------------------------------------------------------------------------------------------
	/** The tables take the brightest lighting with the cycle's sun. */
	//-------------------------------------------------------------------------------------------------
	void DayNightCycle::holdBase( TimeOfDay tod )
	{
		for( Int i = 0; i < MAX_GLOBAL_LIGHTS; ++i )
		{
			TheWritableGlobalData->m_terrainLighting[tod][i] = m_savedTerrain[ m_baseSet ][i];
			TheWritableGlobalData->m_terrainObjectsLighting[tod][i] = m_savedObjects[ m_baseSet ][i];
		}
	}

	//-------------------------------------------------------------------------------------------------
	void DayNightCycle::restoreSaved( TimeOfDay tod )
	{
		for( Int i = 0; i < MAX_GLOBAL_LIGHTS; ++i )
		{
			TheWritableGlobalData->m_terrainLighting[tod][i] = m_savedTerrain[tod][i];
			TheWritableGlobalData->m_terrainObjectsLighting[tod][i] = m_savedObjects[tod][i];
		}
	}

	//-------------------------------------------------------------------------------------------------
	/** The cycle's light moves from the tables of the old time of day to those of the new one. */
	//-------------------------------------------------------------------------------------------------
	void DayNightCycle::moveTo( TimeOfDay tod )
	{
		restoreSaved( m_timeOfDay );
		m_timeOfDay = tod;
		holdBase( m_timeOfDay );
		writeSun( m_bakedLight );
	}

	//-------------------------------------------------------------------------------------------------
	void DayNightCycle::writeSun( const Coord3D& toLight )
	{
		Coord3D lightPos;
		lightPos.x = -toLight.x;
		lightPos.y = -toLight.y;
		lightPos.z = -toLight.z;
		TheWritableGlobalData->m_terrainLighting[ m_timeOfDay ][0].lightPos = lightPos;
		TheWritableGlobalData->m_terrainObjectsLighting[ m_timeOfDay ][0].lightPos = lightPos;
	}

	//-------------------------------------------------------------------------------------------------
	TimeOfDay DayNightCycle::timeOfDayAt( Real hour ) const
	{
		if( elevationOf( sunAt( hour ) ) < NIGHT_BELOW )
		{
			return TIME_OF_DAY_NIGHT;
		}
		if( hour < ( m_keyHours[KEY_MORNING] + m_keyHours[KEY_AFTERNOON] ) * 0.5f )
		{
			return TIME_OF_DAY_MORNING;
		}
		if( hour < ( m_keyHours[KEY_AFTERNOON] + m_keyHours[KEY_EVENING] ) * 0.5f )
		{
			return TIME_OF_DAY_AFTERNOON;
		}
		return TIME_OF_DAY_EVENING;
	}

	//-------------------------------------------------------------------------------------------------
	/** Every machine runs this after the same logic frames, catch-up frames included, so the time of
		* day, which picks the night models weapons fire from, changes on the same frame everywhere. */
	//-------------------------------------------------------------------------------------------------
	void DayNightCycle::step()
	{
		if( !m_running && wanted() && TheGlobalData->m_timeOfDay >= TIME_OF_DAY_FIRST && TheGlobalData->m_timeOfDay < TIME_OF_DAY_COUNT )
		{
			start();
		}
		if( !m_running )
		{
			return;
		}

		// An override holding the world pauses the cycle; anything else that moved it, the cycle takes back.
		// The check walks every object, so it runs once a second.
		const UnsignedInt frame = TheGameLogic->getFrame();
		if( TheGlobalData->m_timeOfDay != m_timeOfDay )
		{
			if( frame % LOGICFRAMES_PER_SECOND != 0 || TimeOfDayOverrideUpdate::isHoldingTimeOfDay() )
			{
				return;
			}
			moveTo( TheGlobalData->m_timeOfDay );
			relight( m_timeOfDay );
			moveShadows( m_shadowLight );
		}

		const TimeOfDay tod = timeOfDayAt( hourAtFrame( frame ) );
		if( tod == m_timeOfDay )
		{
			return;
		}
		moveTo( tod );

		// This relights everything, swaps the sky and water, and refreshes night models and team colours.
		TheGameClient->switchTimeOfDay( m_timeOfDay );
		if( TheW3DShadowManager )
		{
			TheW3DShadowManager->invalidateCachedLightPositions();
		}
		moveShadows( m_shadowLight );
	}

	//-------------------------------------------------------------------------------------------------
	void DayNightCycle::reset()
	{
		if( m_running )
		{
			stop( TRUE );
		}
	}

	//-------------------------------------------------------------------------------------------------
	Bool DayNightCycle::getHour( Real *hour, Bool *isNight, Bool *isForced ) const
	{
		if( !m_running )
		{
			return FALSE;
		}
		*hour = m_hour;
		const TimeOfDay forced = TimeOfDayOverrideUpdate::getRunningTarget();
		*isForced = forced != TIME_OF_DAY_INVALID || TheGlobalData->m_timeOfDay != m_timeOfDay;
		*isNight = ( forced != TIME_OF_DAY_INVALID ? forced : TheGlobalData->m_timeOfDay ) == TIME_OF_DAY_NIGHT;
		return TRUE;
	}

	//-------------------------------------------------------------------------------------------------
	/** Starts the day on the side of noon (or midnight) that the map's time of day names, at the hour
		* whose light stands as high as the map's sun, and fits the path's compass and height to it. */
	//-------------------------------------------------------------------------------------------------
	void DayNightCycle::pickStartHour()
	{
		Coord3D mapLight;
		mapLight.x = -m_savedTerrain[ m_mapTimeOfDay ][0].lightPos.x;
		mapLight.y = -m_savedTerrain[ m_mapTimeOfDay ][0].lightPos.y;
		mapLight.z = -m_savedTerrain[ m_mapTimeOfDay ][0].lightPos.z;
		normalize( mapLight );
		const Real mapElevation = elevationOf( mapLight );

		Real from = 5.0f;
		Real to = 12.0f;
		if( m_timeOfDay == TIME_OF_DAY_AFTERNOON )
		{
			from = 12.0f;
			to = 17.0f;
		}
		else if( m_timeOfDay == TIME_OF_DAY_EVENING )
		{
			from = 14.0f;
			to = 20.0f;
		}
		else if( m_timeOfDay == TIME_OF_DAY_NIGHT )
		{
			from = 20.5f;
			to = 24.0f;
		}

		const Bool night = m_timeOfDay == TIME_OF_DAY_NIGHT;
		Real bestHour = from;
		Real bestError = 1000.0f;
		for( Real hour = from; hour <= to; hour += HOUR_STEP )
		{
			const Real sunElevation = elevationOf( sunAt( hour ) );
			if( night ? sunElevation > -TWILIGHT : sunElevation < TWILIGHT )
			{
				continue;
			}
			const Real error = (Real)fabs( elevationOf( lightAt( hour ) ) - mapElevation );
			if( error < bestError )
			{
				bestError = error;
				bestHour = hour;
			}
		}
		m_hour = wrapHour( bestHour );

		const Coord3D pathLight = lightAt( m_hour );
		const Real pathElevation = elevationOf( pathLight );
		m_heightScale = 1.0f;
		if( pathElevation > 0.01f && mapElevation > 0.01f )
		{
			m_heightScale = __min( __max( (Real)( tan( mapElevation ) / tan( pathElevation ) ), 0.5f ), 2.0f );
		}
		m_rotation = (Real)( atan2( mapLight.x, mapLight.y ) - atan2( pathLight.x, pathLight.y ) );
		m_minElevation = __max( __min( MIN_ELEVATION, mapElevation ), DEG_TO_RADF( 3.0f ) );

		for( Int i = 0; i < KEY_COUNT; ++i )
		{
			m_keyHours[i] = DefaultKeyHours[i];
		}
		if( m_timeOfDay == TIME_OF_DAY_MORNING )
		{
			m_keyHours[KEY_MORNING] = __min( __max( m_hour, m_keyHours[KEY_DAWN] + 0.5f ), m_keyHours[KEY_AFTERNOON] - 0.5f );
		}
		else if( m_timeOfDay == TIME_OF_DAY_AFTERNOON )
		{
			m_keyHours[KEY_AFTERNOON] = __min( __max( m_hour, m_keyHours[KEY_MORNING] + 0.5f ), m_keyHours[KEY_EVENING] - 0.5f );
		}
		else if( m_timeOfDay == TIME_OF_DAY_EVENING )
		{
			m_keyHours[KEY_EVENING] = __min( __max( m_hour, m_keyHours[KEY_AFTERNOON] + 0.5f ), m_keyHours[KEY_DUSK] - 0.5f );
		}
	}

	//-------------------------------------------------------------------------------------------------
	Coord3D DayNightCycle::mapLightAt( Real hour ) const
	{
		Coord3D v = lightAt( hour );
		v.z *= m_heightScale;
		normalize( v );

		const Real c = (Real)cos( m_rotation );
		const Real s = (Real)sin( m_rotation );
		Coord3D turned;
		turned.x = v.x * c + v.y * s;
		turned.y = -v.x * s + v.y * c;
		turned.z = v.z;

		if( elevationOf( turned ) < m_minElevation )
		{
			const Real horizontal = (Real)sqrt( turned.x * turned.x + turned.y * turned.y );
			const Real keep = horizontal > 0.0001f ? (Real)cos( m_minElevation ) / horizontal : 0.0f;
			turned.x *= keep;
			turned.y *= keep;
			turned.z = (Real)sin( m_minElevation );
		}
		return turned;
	}

	//-------------------------------------------------------------------------------------------------
	void DayNightCycle::bakeLight( const Coord3D& toLight )
	{
		m_bakedLight = toLight;
		m_shadowLight = toLight;
		writeSun( toLight );
		if( TheGlobalData->m_timeOfDay == m_timeOfDay )
		{
			relight( m_timeOfDay );
		}
	}

	//-------------------------------------------------------------------------------------------------
	/** Relighting puts the shadows' sun back on the baked one, so call this after it. */
	//-------------------------------------------------------------------------------------------------
	void DayNightCycle::moveShadows( const Coord3D& toLight )
	{
		m_shadowLight = toLight;
		if( TheW3DShadowManager )
		{
			TheW3DShadowManager->setLightDirection( Vector3( toLight.x, toLight.y, toLight.z ) );
		}
	}

	//-------------------------------------------------------------------------------------------------
	Real DayNightCycle::hourAtFrame( UnsignedInt frame ) const
	{
		const Real framesPerDay = (Real)TheGlobalData->m_dayNightCycleMinutes * 60.0f * (Real)LOGICFRAMES_PER_SECOND;
		return wrapHour( m_startHour + 24.0f * (Real)( frame % (UnsignedInt)framesPerDay ) / framesPerDay );
	}

	//-------------------------------------------------------------------------------------------------
	RGBColor DayNightCycle::lightAtHour( Real hour ) const
	{
		if( hour <= m_keyHours[KEY_DAWN] || hour >= m_keyHours[KEY_DUSK] )
		{
			return m_setLight[ TIME_OF_DAY_NIGHT ];
		}

		Int key = KEY_DAWN;
		while( key + 1 < KEY_DUSK && hour > m_keyHours[ key + 1 ] )
		{
			++key;
		}

		const RGBColor &a = m_setLight[ KeyTimeOfDay[key] ];
		const RGBColor &b = m_setLight[ KeyTimeOfDay[ key + 1 ] ];
		const Real t = ( hour - m_keyHours[key] ) / ( m_keyHours[ key + 1 ] - m_keyHours[key] );
		RGBColor c;
		c.red = a.red + ( b.red - a.red ) * t;
		c.green = a.green + ( b.green - a.green ) * t;
		c.blue = a.blue + ( b.blue - a.blue ) * t;
		return c;
	}

	//-------------------------------------------------------------------------------------------------
	void DayNightCycle::getLightingContribution( RGBColor& outMul, RGBColor& outAdd ) const
	{
		// A fading TimeOfDayOverrideUpdate dims from the tables toward its own target, so the cycle yields to it.
		const Real yield = TimeOfDayOverrideUpdate::getStrongestLightWeight();
		outMul.red = m_mul.red + ( 1.0f - m_mul.red ) * yield;
		outMul.green = m_mul.green + ( 1.0f - m_mul.green ) * yield;
		outMul.blue = m_mul.blue + ( 1.0f - m_mul.blue ) * yield;
		outAdd.red = outAdd.green = outAdd.blue = 0.0f;
	}
}

//-------------------------------------------------------------------------------------------------
void W3DDayNightCycleUpdate()
{
	s_cycle.update();
}

//-------------------------------------------------------------------------------------------------
void W3DDayNightCycleStep()
{
	s_cycle.step();
}

//-------------------------------------------------------------------------------------------------
void W3DDayNightCycleReset()
{
	s_cycle.reset();
}

//-------------------------------------------------------------------------------------------------
Bool W3DDayNightCycleGetHour( Real *hour, Bool *isNight, Bool *isForced )
{
	return s_cycle.getHour( hour, isNight, isForced );
}
