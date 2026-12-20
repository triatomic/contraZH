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

// The local view's adjustment of the map lighting. It changes the light colors the renderer reads and never the map's own lighting
// in GlobalData, so the simulation, scripts, replays and the other clients never see it. It lasts until the process exits.
#pragma once

#include "Common/GlobalData.h"

struct MapLightingAdjust
{
	Real brightness;	///< scales every map light, 1 keeps the map's own
	Real shadowFill;	///< adds this share of half the sun light to the ambient light, 0 keeps the map's own
	Real mapColor;		///< how much of the map's light color stays, 0 gives neutral light of the same luminance

	MapLightingAdjust() : brightness(1.0f), shadowFill(0.0f), mapColor(1.0f) {}
};

const Real MAP_LIGHTING_BRIGHTNESS_MIN = 0.5f;
const Real MAP_LIGHTING_BRIGHTNESS_MAX = 1.5f;

const MapLightingAdjust& MapLightingGet();

/// Stores the adjustment, which must be in range, and relights the current map.
void MapLightingSet(const MapLightingAdjust& adjust);

/// Writes the adjusted copy of `count` lights to `out`, an exact copy while the adjustment is neutral.
void MapLightingApply(const GlobalData::TerrainLighting* in, GlobalData::TerrainLighting* out, Int count);

/// The adjusted object lights of a time of day, valid until the next call.
const GlobalData::TerrainLighting* MapLightingObjects(TimeOfDay tod);
