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

// Bone mode of the 3D view, which shows the skeleton as solid bones and joints inside an x-ray of the
// mesh, and the picking and outlining of single meshes

#pragma once

#include <string>
#include <vector>

class CameraClass;
class RenderObjClass;

namespace BoneView
{
	enum Look
	{
		LOOK_MAX_BONES = 0,	// tapered bones in a see-through mesh
		LOOK_BIPED,				// blocks coloured by side in a glowing mesh
		LOOK_STICKS,			// sticks and axes in a wireframe mesh
		LOOK_COUNT
	};

	// Whether the object has a skeleton to show
	bool Can_Show(RenderObjClass *obj);

	// Draws the mesh and the skeleton inside the render bracket. The scene must leave the object out.
	// size is 1 for bones scaled to the model. selected is a pivot index, or -1.
	void Render(RenderObjClass *obj, const CameraClass &camera, int view_height, Look look, float size, int selected, const std::vector<std::string> &selected_meshes);

	// The pivot whose joint or bone is under the point, or -1. Coordinates are in pixels.
	int Pick(RenderObjClass *obj, const CameraClass &camera, POINT point, int view_width, int view_height, float size);

	// The name of a mesh without its "OBJECT." prefix. The rest can hold a dot of its own, so this must not
	// run on a short name.
	const char *Get_Part_Name(const char *full_name);

	// Whether name is one of the names, ignoring case
	bool Is_Named(const char *name, const std::vector<std::string> &names);

	// The pivot called name, or -1. Names in this file carry no "OBJECT." prefix.
	int Find_Pivot(RenderObjClass *obj, const char *name);

	// Whether a mesh or a part of a skin follows each pivot
	std::vector<bool> Find_Pivots_With_Mesh(RenderObjClass *obj);

	// The mesh under the point, without its "OBJECT." prefix, or an empty string. Coordinates are in pixels.
	// both_sides also takes the backs of one-sided meshes, for a view that draws them.
	CString Pick_Mesh(RenderObjClass *obj, const CameraClass &camera, POINT point, int view_width, int view_height, bool both_sides);

	// Draws the contours of the visible meshes with these names inside the render bracket, fainter where covered
	void Render_Mesh_Outline(RenderObjClass *obj, const CameraClass &camera, int view_height, const std::vector<std::string> &names);
}
