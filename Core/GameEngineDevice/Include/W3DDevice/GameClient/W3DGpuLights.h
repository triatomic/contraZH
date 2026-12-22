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

// FILE: W3DGpuLights.h ////////////////////////////////////////////////////////////////////////

#pragma once

#include "Lib/BaseType.h"
#include "WW3D2/dx8compat.h"
#include "W3DDevice/GameClient/W3DShaderManager.h"
#include <vector>

class RenderInfoClass;

// The frame's pixel lights as textures a ps_3_0 shader walks: every light, a world xy grid of cells,
// and each cell's light indexes, lowest first.
class W3DGpuLights
{
public:
	W3DGpuLights();
	~W3DGpuLights();

	/// CONTRA_GPULIGHTS: 0 leaves lighting as it was, 1 builds the light textures and draws every lit mesh through the vertex shaders, 2 adds the debug heat map.
	static Int getMode();

	/// Bins and uploads W3DShaderManager's pixel lights, once a frame after setPixelLights.
	void update();

	/// Lays the debug heat map of lights per pixel over the opaque scene.
	void renderDebug(RenderInfoClass &rinfo);

	/// Binds the light textures on three stages from firstStage and gpulights.hlsli's four constants from
	/// constantRegister, for a pass walking the grid. Fails when this frame has no grid.
	Bool bindLights(Int firstStage, Int constantRegister);
	void unbindLights(Int firstStage);

	void ReleaseResources();	///< drops the textures and shaders before a device reset; the next update makes them again

private:
	Bool loadResources();
	void buildGrid();
	Bool upload();
	void logCells();
	Int column(Real x) const;
	Int row(Real y) const;
	Bool reachesCell(const W3DShaderManager::PixelLight &light, Int x, Int y) const;
	void gridConstants(Vector4 *constants) const;

	std::vector<Int> m_cellStarts;
	std::vector<float> m_texels;				///< scratch memory of the uploads
	std::vector<float> m_cellIndexes;
	Int m_lightCount;
	Int m_gridWidth;
	Int m_gridHeight;
	Real m_cell;
	Real m_minX;
	Real m_minY;
	Int m_lightRows;	///< rows the light texture was made with
	Int m_indexRows;	///< rows the index texture was made with
	Bool m_uploaded;
	Bool m_loaded;
	Bool m_failed;
	DWORD m_debugVertexShader;
	DWORD m_debugPixelShader;
	Int m_frames;	///< frames since the last log line
	double m_buildSeconds;	///< spent binning and uploading over those frames
};

extern W3DGpuLights *TheW3DGpuLights;
