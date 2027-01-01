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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

#pragma once

#include "WWLib/always.h"
#include "WW3D2/rendobj.h"
#include "WW3D2/w3d_file.h"
#include "WW3D2/dx8vertexbuffer.h"
#include "WW3D2/dx8indexbuffer.h"
#include "WW3D2/dx8wrapper.h"
#include "WW3D2/shader.h"
#include "WW3D2/vertmaterial.h"
#include "Lib/BaseType.h"
#include "Common/GameType.h"
#include "W3DDevice/GameClient/WorldHeightMap.h"
#include "W3DDevice/GameClient/BaseHeightMap.h"
#include "WWMath/aabox.h"
#include <vector>


// Adjust the triangles to make cliff sides most attractive.  jba.
#define FLIP_TRIANGLES 1


/// Custom render object that draws the heightmap and handles intersection tests.
/**
Custom W3D render object that's used to process the terrain.  It handles
virtually everything to do with the terrain, including: drawing, lighting,
scorchmarks and intersection tests.

TheSuperHackers @performance xezon 13/01/2026
Class now stores the vertex buffer backup as one big array for optimal data locality.
*/
class HeightMapRenderObjClass : public BaseHeightMapRenderObjClass
{

public:

	HeightMapRenderObjClass();
	virtual ~HeightMapRenderObjClass() override;

	// DX8_CleanupHook methods
	virtual void ReleaseResources() override;	///< Release all dx8 resources so the device can be reset.
	virtual void ReAcquireResources() override;  ///< Reacquire all resources after device reset.


	/////////////////////////////////////////////////////////////////////////////
	// Render Object Interface (W3D methods)
	/////////////////////////////////////////////////////////////////////////////
	virtual void					Render(RenderInfoClass & rinfo) override;
	virtual void					On_Frame_Update() override;

	///allocate resources needed to render heightmap
	virtual int initHeightData(Int width, Int height, WorldHeightMap *pMap, RefRenderObjListIterator *pLightsIterator, Bool updateExtraPassTiles=TRUE) override;
	virtual Int freeMapResources() override;	///< free resources used to render heightmap
	virtual void updateCenter(CameraClass *camera, const Vector3 *cameraPivot, RefRenderObjListIterator *pLightsIterator, const Vector2 *drawCenter = nullptr) override;

	virtual void staticLightingChanged() override;
	virtual	void adjustTerrainLOD(Int adj) override;
	virtual void reset() override;
	virtual void doPartialUpdate(const IRegion2D &partialRange, WorldHeightMap *htMap, RefRenderObjListIterator *pLightsIterator) override;

	virtual void oversizeTerrain(Int tilesToOversize) override; ///< Oversize the visible terrain area.
	virtual void renderShadowMapCaster(const FrustumClass &frustum) override;
	virtual Bool isCellCulled(Int x, Int y) const override;
	virtual void setTerrainDrawSize(Int width, Int height) override; ///< Resize the visible terrain area. Always defaults to oversize dimensions when oversize is set.

	virtual int updateBlock(Int x0, Int y0, Int x1, Int y1, WorldHeightMap *pMap, RefRenderObjListIterator *pLightsIterator) override;

protected:
	Int *m_extraBlendTilePositions;	///<array holding x,y tile positions of all extra blend tiles. (used for 3 textures per tile).
	Int m_numExtraBlendTiles;		///<number of blend tiles in m_extraBlendTilePositions.
	Int	m_numVisibleExtraBlendTiles; ///<number rendered last frame.
	Int m_extraBlendTilePositionsSize; //<total size of array including unused memory.
	DX8VertexBufferClass **m_vertexBufferTiles; ///<collection of smaller vertex buffers that make up 1 heightmap
	VERTEX_FORMAT *m_vertexBufferBackup; ///< In memory copy of the vertex buffer data for quick update of dynamic lighting.
	Int m_originX; ///<  Origin point in the grid.  Slides around.
	Int m_originY; ///< Origin point in the grid.  Slides around.
	Int m_desiredDrawWidth; // Regular draw width requested by the view system.
	Int m_desiredDrawHeight; // Regular draw height requested by the view system.
	Int m_oversizeDrawWidth; // Oversize draw width required by mission scripts for cinematic sequences.
	Int m_oversizeDrawHeight; // Oversize draw height required by mission scripts for cinematic sequences.
	DX8IndexBufferClass			*m_indexBuffer;	///<indices defining triangles in a VB tile.
	Int	m_numVBTilesX;	///<dimensions of array containing all the vertex buffers
	Int	m_numVBTilesY;	///<dimensions of array containing all the vertex buffers
	Int m_numVertexBufferTiles;	///<number of vertex buffers needed to store this heightmap
	Int	m_numBlockColumnsInLastVB;///<a VB tile may be partially filled, this indicates how many 2x2 vertex blocks are filled.
	Int	m_numBlockRowsInLastVB;///<a VB tile may be partially filled, this indicates how many 2x2 vertex blocks are filled.
	std::vector<std::vector<Int> > m_tilePixelLights;	///<each VB tile's per-pixel lights
	Bool m_tileLightsOnDemand;	///<whether this frame's tiles list their lights only when a draw asks
	std::vector<Int> m_tilePixelLightCounts;	///<how many of its slots each VB tile fills
	std::vector<Bool> m_tileSeabed;	///<whether each VB tile has standing water, so it draws through the seabed shaders
	/// What m_tileSeabed was worked out from; it is worked out again only when one of these changes.
	struct SeabedTileInputs
	{
		Int drawOriginX;
		Int drawOriginY;
		Int originX;
		Int originY;
		UnsignedInt waterVersion;	///<0 without standing water
		UnsignedInt paintVersion;	///<0 without stochastic paint

		Bool operator==(const SeabedTileInputs &other) const
		{
			return drawOriginX == other.drawOriginX && drawOriginY == other.drawOriginY &&
				originX == other.originX && originY == other.originY &&
				waterVersion == other.waterVersion && paintVersion == other.paintVersion;
		}
	};
	SeabedTileInputs m_seabedTileInputs;
	Bool m_seabedTilesValid;	///<m_tileSeabed holds for m_seabedTileInputs
	std::vector<AABoxClass> m_tileBounds;	///<each VB tile's world bounds, for culling it
	std::vector<Bool> m_tileBoundsStale;	///<whether each VB tile's vertices changed since its bounds were taken
	std::vector<Bool> m_tileCulled;	///<whether the render under way leaves each VB tile out
	Bool m_cullingTiles;	///<m_tileCulled holds for the render under way
	Int m_numCulledTiles;	///<tiles the render under way leaves out, for the render log

	DX8VertexBufferClass *getVertexBufferTile(Int x, Int y);
	void cullTiles(const FrustumClass &frustum);
	Bool isTileCulled(Int x, Int y) const { return m_cullingTiles && m_tileCulled[y*m_numVBTilesX+x]; }
	VERTEX_FORMAT *getVertexBufferBackup(Int x, Int y);
	UnsignedInt doTheDynamicLight(VERTEX_FORMAT *vb, VERTEX_FORMAT *vbMirror, Vector3*light, Vector3*normal, W3DDynamicLight *pLights[], Int numLights);
	Int getXWithOrigin(Int x);
	Int getYWithOrigin(Int x);
	Int getTileColumn(Int x) const;	///<the VB tile column holding a column of cells, counted from the drawn area's edge
	Int getTileRow(Int y) const;	///<the VB tile row holding a row of cells, counted from the drawn area's edge
	void assignPixelLights(RefRenderObjListIterator &lights);	///<hands the terrain shader the lights each VB tile has room for
	void setTilePixelLights(Int tile);	///<lights the draws that follow with one VB tile's lights
	void prepareSeabed();	///<hands the terrain shader this frame's seabed and marks the VB tiles with standing water
	void prepareGlint();	///<hands the ground shaders the normals the sun's glint reads
	///update vertex diffuse color for dynamic lights inside given rectangle
	Int updateVBForLight(DX8VertexBufferClass *pVB, VERTEX_FORMAT *data, Int x0, Int y0, Int x1, Int y1, Int originX, Int originY, W3DDynamicLight *pLights[], Int numLights);
	Int updateVBForLightOptimized(DX8VertexBufferClass	*pVB, VERTEX_FORMAT *data, Int x0, Int y0, Int x1, Int y1, Int originX, Int originY, W3DDynamicLight *pLights[], Int numLights);
	///update vertex buffer vertices inside given rectangle
	Int updateVB(DX8VertexBufferClass	*pVB, VERTEX_FORMAT *data, Int x0, Int y0, Int x1, Int y1, Int originX, Int originY, WorldHeightMap *pMap, RefRenderObjListIterator *pLightsIterator);
	///update vertex buffers associated with the given rectangle
	void initDestAlphaLUT();	///<initialize water depth LUT stored in m_destAlphaTexture
	void renderTerrainPass(CameraClass *pCamera);	///< renders additional terrain pass.
	void renderLightingModifierOverlay(void);	///< adds the lighting modifier's extra light over the terrain footprint (no re-bake).
	virtual Int	getNumExtraBlendTiles(Bool visible) override { return visible?m_numVisibleExtraBlendTiles:m_numExtraBlendTiles;}
	void freeIndexVertexBuffers();
	void renderExtraBlendTiles();	///< render 3-way blend tiles that have blend of 3 textures.
};
