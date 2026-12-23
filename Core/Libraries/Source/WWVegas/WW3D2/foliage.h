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

class DX8VertexBufferClass;
class MeshModelClass;

// How far the wind moves each vertex of a tree mesh. A connected piece whose texture is partly see-through is a leaf
// card, which flutters. Every vertex bends by its distance from the trunk, so leaves stay on their branches.
class FoliageClass
{
public:

	// One per vertex, in the mesh's own units.
	struct FlexStruct
	{
		float		ReachX;		// out from the trunk, as long as the vertex travels per radian of bend
		float		ReachY;
		float		Flutter;		// most a leaf card's flutter moves the vertex
		float		Phase;		// radians the vertex's flutter lags
	};

	~FoliageClass();

	// Whether the textures the leaf search reads are all loaded.
	static bool					Is_Ready(MeshModelClass * model);

	// Null for a mesh with no leaf cards.
	static FoliageClass *	Create(MeshModelClass * model);

	DX8VertexBufferClass *	Peek_Vertex_Buffer() const { return VertexBuffer; }

private:

	FoliageClass(DX8VertexBufferClass * vertex_buffer) : VertexBuffer(vertex_buffer) {}
	FoliageClass(const FoliageClass &);
	FoliageClass & operator = (const FoliageClass &);

	DX8VertexBufferClass *	VertexBuffer;
};
