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

// Bone mode of the 3D view: the skeleton as solid bones and joints inside an x-ray of the mesh

#pragma once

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
	void Render(RenderObjClass *obj, const CameraClass &camera, int view_height, Look look, float size, int selected);

	// The pivot whose joint or bone is under the point, or -1. Coordinates are in pixels.
	int Pick(RenderObjClass *obj, const CameraClass &camera, POINT point, int view_width, int view_height, float size);

	// The pivot called name, which may carry an "OBJECT." prefix, or -1
	int Find_Pivot(RenderObjClass *obj, const char *name);
}
