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

// FILE: GlobalLightingModifier.cpp //////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameClient/GlobalLightingModifier.h"

#if defined(RTS_ZEROHOUR)
//-------------------------------------------------------------------------------------------------
static Real luminance( Real red, Real green, Real blue )
{
	return 0.299f * red + 0.587f * green + 0.114f * blue;
}

//-------------------------------------------------------------------------------------------------
/** Matches the terrain bake: the first light's ambient plus every light's diffuse, saturated. */
//-------------------------------------------------------------------------------------------------
static RGBColor groundLight( const GlobalData::TerrainLighting lights[MAX_GLOBAL_LIGHTS] )
{
	RGBColor c = lights[0].ambient;
	for( Int i = 0; i < TheGlobalData->m_numGlobalLights; ++i )
	{
		const Coord3D &pos = lights[i].lightPos;
		const Real length = (Real)sqrt( pos.x * pos.x + pos.y * pos.y + pos.z * pos.z );
		if( length > 0.0001f && pos.z < 0.0f )
		{
			const Real shade = -pos.z / length;
			c.red += shade * lights[i].diffuse.red;
			c.green += shade * lights[i].diffuse.green;
			c.blue += shade * lights[i].diffuse.blue;
		}
	}
	c.red = __min( c.red, 1.0f );
	c.green = __min( c.green, 1.0f );
	c.blue = __min( c.blue, 1.0f );
	return c;
}

//-------------------------------------------------------------------------------------------------
/*static*/ Real GlobalLightingModifierManager::groundBrightness( const GlobalData::TerrainLighting lights[MAX_GLOBAL_LIGHTS] )
{
	const RGBColor c = groundLight( lights );
	return luminance( c.red, c.green, c.blue );
}

//-------------------------------------------------------------------------------------------------
/** The terrain overlay cannot multiply above one, so neither does this. */
//-------------------------------------------------------------------------------------------------
static Real modifiedBrightness( const RGBColor& ground, const RGBColor& mul, const RGBColor& add )
{
	return luminance(
		ground.red * __min( mul.red, 1.0f ) + add.red,
		ground.green * __min( mul.green, 1.0f ) + add.green,
		ground.blue * __min( mul.blue, 1.0f ) + add.blue );
}

//-------------------------------------------------------------------------------------------------
static void scaleModifier( RGBColor& mul, RGBColor& add, Real scale )
{
	mul.red *= scale;
	mul.green *= scale;
	mul.blue *= scale;
	add.red *= scale;
	add.green *= scale;
	add.blue *= scale;
}

//-------------------------------------------------------------------------------------------------
/** The map's own brightness always lies inside the limits, so an idle modifier changes nothing. */
//-------------------------------------------------------------------------------------------------
void GlobalLightingModifierManager::clampBrightness( RGBColor& mul, RGBColor& add ) const
{
	const TimeOfDay tod = TheGlobalData->m_timeOfDay;
	if( tod < TIME_OF_DAY_FIRST || tod >= TIME_OF_DAY_COUNT )
	{
		return;
	}

	const RGBColor ground = groundLight( TheGlobalData->m_terrainLighting[tod] );
	const Real unmodified = luminance( ground.red, ground.green, ground.blue );
	const Real own = m_mapBrightness > 0.0f ? m_mapBrightness : unmodified;
	const Real darkest = __min( TheGlobalData->m_mapBrightnessMin, own );
	const Real brightest = __max( TheGlobalData->m_mapBrightnessMax, own );

	Real level = modifiedBrightness( ground, mul, add );

	if( level < darkest )
	{
		// Scaling keeps the night's tint, up to the terrain overlay's limit of one.
		const Real strongest = __max( mul.red, __max( mul.green, mul.blue ) );
		if( level > 0.0001f && strongest > 0.0001f && strongest < 1.0f )
		{
			scaleModifier( mul, add, __min( darkest / level, 1.0f / strongest ) );
			level = modifiedBrightness( ground, mul, add );
		}

		// Grey light covers what is left, such as a modifier that turns the map black.
		if( level < darkest && unmodified > 0.0001f )
		{
			const Real lift = ( darkest - level ) / unmodified;
			mul.red += lift;
			mul.green += lift;
			mul.blue += lift;
		}
	}
	else if( level > brightest )
	{
		scaleModifier( mul, add, brightest / level );
	}
}
#endif

//-------------------------------------------------------------------------------------------------
/*static*/ GlobalLightingModifierManager& GlobalLightingModifierManager::get( void )
{
	static GlobalLightingModifierManager theInstance;
	return theInstance;
}

//-------------------------------------------------------------------------------------------------
void GlobalLightingModifierManager::registerContributor( const LightingModifierContributor* c )
{
	if( c == nullptr )
		return;
	// avoid duplicate registration
	for( std::vector<const LightingModifierContributor*>::const_iterator it = m_contributors.begin();
			it != m_contributors.end(); ++it )
	{
		if( *it == c )
			return;
	}
	m_contributors.push_back( c );
}

//-------------------------------------------------------------------------------------------------
void GlobalLightingModifierManager::unregisterContributor( const LightingModifierContributor* c )
{
	for( std::vector<const LightingModifierContributor*>::iterator it = m_contributors.begin();
			it != m_contributors.end(); ++it )
	{
		if( *it == c )
		{
			m_contributors.erase( it );
			return;
		}
	}
}

//-------------------------------------------------------------------------------------------------
void GlobalLightingModifierManager::computeCombined( RGBColor& outMul, RGBColor& outAdd ) const
{
	outMul.red = outMul.green = outMul.blue = 1.0f;	// identity multiply
	outAdd.red = outAdd.green = outAdd.blue = 0.0f;	// identity add

	for( std::vector<const LightingModifierContributor*>::const_iterator it = m_contributors.begin();
			it != m_contributors.end(); ++it )
	{
		RGBColor mul, add;
		mul.red = mul.green = mul.blue = 1.0f;
		add.red = add.green = add.blue = 0.0f;
		(*it)->getLightingContribution( mul, add );

		// multiplies compound (darker stacks darker), additives sum (brighten/colorize stack)
		outMul.red   *= mul.red;
		outMul.green *= mul.green;
		outMul.blue  *= mul.blue;
		outAdd.red   += add.red;
		outAdd.green += add.green;
		outAdd.blue  += add.blue;
	}

#if defined(RTS_ZEROHOUR)
	if( hasActiveContributors() )
	{
		clampBrightness( outMul, outAdd );
	}
#endif
}
