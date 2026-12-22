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

// The pictures the simplified radar's layouts are made of, computed on the CPU without touching the renderer.

#pragma once

#include "Lib/BaseType.h"

#include <vector>

enum RadarLayout CPP_11(: Int);

/// One value per radar cell, row 0 at the south edge of the map.
struct RadarTerrainSamples
{
	Int width;
	Int height;
	Real cellWidth;											///< world size of a cell
	Real cellHeight;
	std::vector<RGBColor> color;				///< terrain texture color
	std::vector<Real> groundZ;
	std::vector<Real> waterDepth;				///< 0 on land
	std::vector<Real> road;							///< how much of the cell a road covers, 0 to 1
	std::vector<Real> bridge;						///< 1 under a standing bridge
	std::vector<Real> trees;						///< number of trees in the cell

	void resize( Int newWidth, Int newHeight );
	void addRoad( Real x1, Real y1, Real x2, Real y2 );	///< world coordinates
	void addTree( Real x, Real y );
};

void paintRadarTerrain( const RadarTerrainSamples &samples, RadarLayout layout, std::vector<RGBColor> &out );

enum
{
	RADAR_SHROUD_CLEAR = 0,
	RADAR_SHROUD_FOGGED = 1,
	RADAR_SHROUD_SHROUDED = 2,

	RADAR_SHROUD_SHADES = 16 * RADAR_SHROUD_SHROUDED + 1	///< values smoothRadarShroudRow can give
};

/// The shroud's ARGB color for every smoothed value. A null layout gives the plain black shroud.
void getRadarShroudShades( const RadarLayout *layout, UnsignedInt shades[ RADAR_SHROUD_SHADES ] );

/// Blend each cell of a row with its neighbours. The rows hold width + 2 cells, the first and last repeating the edge.
void smoothRadarShroudRow( const UnsignedByte *above, const UnsignedByte *row, const UnsignedByte *below, Int width, UnsignedByte *out );

enum RadarSprite CPP_11(: Int)
{
	RADAR_SPRITE_UNIT = 0,
	RADAR_SPRITE_STRUCTURE,
	RADAR_SPRITE_SUPPLY,
	RADAR_SPRITE_TECH,
	RADAR_SPRITE_HERO,

	RADAR_SPRITE_COUNT
};

enum
{
	RADAR_ATLAS_WIDTH = 256,
	RADAR_ATLAS_HEIGHT = 128,
	RADAR_SPRITE_SIZE = 16,							///< the shape is centred on pixel 7
	RADAR_RING_COUNT = 3								///< 128, 64 and 32 pixels, so a small ring is never shrunk far
};

struct RadarAtlasRect
{
	Int x;
	Int y;
	Int size;
};

RadarAtlasRect getRadarSpriteRect( RadarSprite sprite, Bool outline );
RadarAtlasRect getRadarHighlightRect();
RadarAtlasRect getRadarRingRect( Int ring );

/// Coverage of every sprite and ring, RADAR_ATLAS_WIDTH by RADAR_ATLAS_HEIGHT.
void paintRadarAtlas( Int unitSize, Int structureSize, std::vector<UnsignedByte> &alpha );
