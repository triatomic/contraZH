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

#pragma once

#include <vector>

class Vector2;
class Vector3;
class Vector3i16;

// How far the wind moves a vertex, in the mesh's own units. The vertex shaders read it as four floats.
struct FoliageFlexStruct
{
	float		ReachX;		// out from the trunk, as long as the vertex travels per radian of bend
	float		ReachY;
	float		Flutter;		// most a leaf card's flutter moves the vertex
	float		Phase;		// radians the vertex's flutter lags
};

// Which texels of a texture are see-through.
struct FoliageAlphaStruct
{
	int							Width;
	int							Height;
	std::vector<bool>		CutOut;
};

// Fills one flex per vertex. A polygon without a texture has a null alpha. False for a mesh with no leaf cards.
bool Find_Foliage_Flex(const Vector3 * vertices, const Vector2 * uvs, int vertex_count, const Vector3i16 * polygons,
	const FoliageAlphaStruct * const * polygon_alphas, int polygon_count, std::vector<FoliageFlexStruct> & flexes);
