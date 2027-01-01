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

// The frame's pixel lights as textures a ps_3_0 shader walks: every light, then for objects and for the ground
// a world xy grid of cells and each cell's light indexes, lowest first.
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

	enum GridType { GRID_OBJECTS, GRID_GROUND, GRID_COUNT };
	enum { LIGHT_STAGES = 3 };

	/// Binds the lights, cells and indexes of a grid on three stages and gpulights.hlsli's four constants from
	/// constantRegister, for a pass walking the grid. Fails when this frame has no such grid.
	Bool bindLights(GridType type, const Int *stages, Int constantRegister);
	void unbindLights(const Int *stages);

	/// Whether terrain and roads can draw the ground's grid this frame.
	Bool hasGround() const;
	Bool reachesGround(Real minX, Real minY, Real maxX, Real maxY) const;	///< whether a ground light's cell touches the rectangle
	DWORD getGroundVertexShader(Bool secondUV) const { return m_groundVertexShaders[secondUV ? 1 : 0]; }

	void ReleaseResources();	///< drops the textures and shaders before a device reset; the next update makes them again

private:
	struct Grid
	{
		Grid();
		std::vector<Bool> takes;	///< whether each light goes in
		std::vector<Int> cellStarts;
		std::vector<float> cellIndexes;
		Int width;
		Int height;
		Real cell;
		Real minX;
		Real minY;
		Int cellRows;	///< rows the cell texture was made with
		Int indexRows;	///< rows the index texture was made with
		Bool uploaded;
		IDirect3DTexture8 *cellTexture;
		IDirect3DTexture8 *indexTexture;
	};

	Bool loadResources();
	void buildGrid(GridType type);
	Bool uploadLights();
	Bool uploadGrid(Grid &grid);
	void logCells(GridType type);
	static Int column(const Grid &grid, Real x);
	static Int row(const Grid &grid, Real y);
	static Bool reachesCell(const Grid &grid, const W3DShaderManager::PixelLight &light, Int x, Int y);
	void gridConstants(const Grid &grid, Vector4 *constants) const;

	Grid m_grids[GRID_COUNT];
	std::vector<float> m_texels;				///< scratch memory of the uploads
	Int m_lightCount;
	Int m_lightRows;	///< rows the light texture was made with
	Bool m_loaded;
	Bool m_failed;
	DWORD m_debugVertexShader;
	DWORD m_debugPixelShader;
	DWORD m_groundVertexShaders[2];	///< roads, then terrain with its second UV set
	Int m_frames;	///< frames since the last log line
	double m_buildSeconds;	///< spent binning and uploading over those frames
};

extern W3DGpuLights *TheW3DGpuLights;
