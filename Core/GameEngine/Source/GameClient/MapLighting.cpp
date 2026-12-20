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

#include "PreRTS.h"

#include "GameClient/MapLighting.h"
#include "GameClient/Display.h"

namespace
{
	MapLightingAdjust s_adjust;

	Bool isNeutral()
	{
		return s_adjust.brightness == 1.0f && s_adjust.shadowFill == 0.0f && s_adjust.mapColor == 1.0f;
	}

	void blendToLuminance(RGBColor& color, Real keep)
	{
		const Real luminance = 0.299f * color.red + 0.587f * color.green + 0.114f * color.blue;
		color.red = luminance + keep * (color.red - luminance);
		color.green = luminance + keep * (color.green - luminance);
		color.blue = luminance + keep * (color.blue - luminance);
	}

	void scale(RGBColor& color, Real factor)
	{
		color.red *= factor;
		color.green *= factor;
		color.blue *= factor;
	}
}

const MapLightingAdjust& MapLightingGet()
{
	return s_adjust;
}

void MapLightingSet(const MapLightingAdjust& adjust)
{
	s_adjust = adjust;
	// The terrain arrays in GlobalData are the current time of day's copy, so recopying them applies the adjustment to the terrain readers.
	if (TheWritableGlobalData != nullptr && TheWritableGlobalData->setTimeOfDay(TheGlobalData->m_timeOfDay) && TheDisplay != nullptr)
	{
		TheDisplay->setTimeOfDay(TheGlobalData->m_timeOfDay);
	}
}

void MapLightingApply(const GlobalData::TerrainLighting* in, GlobalData::TerrainLighting* out, Int count)
{
	for (Int i = 0; i < count; ++i)
	{
		out[i] = in[i];
	}
	if (isNeutral())
	{
		return;
	}
	for (Int i = 0; i < count; ++i)
	{
		blendToLuminance(out[i].ambient, s_adjust.mapColor);
		blendToLuminance(out[i].diffuse, s_adjust.mapColor);
	}
	if (count > 0)
	{
		// The first light is the sun, the only one whose ambient the renderer uses.
		const Real fill = 0.5f * s_adjust.shadowFill;
		out[0].ambient.red += fill * out[0].diffuse.red;
		out[0].ambient.green += fill * out[0].diffuse.green;
		out[0].ambient.blue += fill * out[0].diffuse.blue;
	}
	for (Int i = 0; i < count; ++i)
	{
		scale(out[i].ambient, s_adjust.brightness);
		scale(out[i].diffuse, s_adjust.brightness);
	}
}

const GlobalData::TerrainLighting* MapLightingObjects(TimeOfDay tod)
{
	static GlobalData::TerrainLighting s_objects[MAX_GLOBAL_LIGHTS];
	MapLightingApply(TheGlobalData->m_terrainObjectsLighting[tod], s_objects, MAX_GLOBAL_LIGHTS);
	return s_objects;
}
