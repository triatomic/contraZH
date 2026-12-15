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

// FILE: W3DSmaa.h /////////////////////////////////////////////////////////////////////////////

#pragma once

#include "Lib/BaseType.h"
#include "WW3D2/dx8compat.h"

class CameraClass;

// Smooths the edges of a view's finished 3D scene with SMAA 1x. It needs the Direct3D 9 build and shader model 3.
class W3DSmaa
{
public:
	W3DSmaa();
	~W3DSmaa();

	/// smooths the bound target inside the camera's viewport, before anything flat is drawn over the scene
	void render(CameraClass &camera);
	void ReleaseResources();	///< drops the textures and shaders before a device reset; render recreates them

private:
	enum Pass
	{
		PASS_EDGES,
		PASS_WEIGHTS,
		PASS_BLEND,
		PASS_COUNT
	};

	Bool loadResources();
	Bool acquireTargets(UnsignedInt width, UnsignedInt height);
	void releaseTargets();

	IDirect3DTexture8 *m_sceneCopy;
	IDirect3DTexture8 *m_target[PASS_BLEND];	///< what the edge and weight passes write
	IDirect3DSurface8 *m_targetSurface[PASS_BLEND];
	IDirect3DTexture8 *m_areaTable;		///< how much of a pixel each edge shape covers
	IDirect3DTexture8 *m_searchTable;	///< how far an edge runs on past the last step of a search
	DWORD m_vertexShader[PASS_COUNT];
	DWORD m_pixelShader[PASS_COUNT];
	Bool m_loaded;
};

extern W3DSmaa *TheW3DSmaa;
