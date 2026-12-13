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

// FILE: W3DWater.h ///////////////////////////////////////////////////

#pragma once

#include "WWLib/always.h"
#include "WW3D2/rendobj.h"
#include "WW3D2/w3d_file.h"
#include "WW3D2/dx8vertexbuffer.h"
#include "WW3D2/dx8indexbuffer.h"
#include "WW3D2/shader.h"
#include "WW3D2/vertmaterial.h"
#include "WW3D2/light.h"
#include "Common/GameType.h"
#include "Common/Snapshot.h"

#define INVALID_WATER_HEIGHT 0.0f	///water height guaranteed to be below all terrain.

#define NUM_BUMP_FRAMES 32	///number of animation frames in bump map
//Offsets in constant register file to Vertex shader constants
#define CV_ZERO 0
#define CV_ONE 1
#define CV_WORLDVIEWPROJ_0 2
#define CV_TEXPROJ_0 6
#define CV_PATCH_SCALE_OFFSET 10

class PolygonTrigger;
class RTS3DScene;
class WorldHeightMap;
class WaterTracksRenderSystem;
class Xfer;
/// Custom render object that draws mirrors, water, and skies.
/**
This render object handles drawing reflected W3D scenes.  It will only work
with rectangular planar surfaces and was tuned with an emphasis on water.
Since skies are only visible in reflections, this code will also
render clouds and sky bodies.
*/
class WaterRenderObjClass : public Snapshot,
														public RenderObjClass
{

public:

	enum WaterType
	{
		WATER_TYPE_0_TRANSLUCENT = 0,	//translucent water, no reflection
		WATER_TYPE_1_FB_REFLECTION,		//legacy frame buffer reflection (non translucent)
		WATER_TYPE_2_PVSHADER,		//pixel/vertex shader, texture reflection
		WATER_TYPE_3_GRIDMESH,		//3D Mesh based water
	};

	WaterRenderObjClass();
	virtual ~WaterRenderObjClass() override;

	/////////////////////////////////////////////////////////////////////////////
	// Render Object Interface (W3D methods)
	/////////////////////////////////////////////////////////////////////////////
	virtual RenderObjClass *	Clone() const override;
	virtual int						Class_ID() const override;
	virtual void					Render(RenderInfoClass & rinfo) override;
/// @todo: Add methods for collision detection with water surface
//	virtual Bool					Cast_Ray(RayCollisionTestClass & raytest);
//	virtual Bool					Cast_AABox(AABoxCollisionTestClass & boxtest);
//	virtual Bool					Cast_OBBox(OBBoxCollisionTestClass & boxtest);
//	virtual Bool					Intersect_AABox(AABoxIntersectionTestClass & boxtest);
//	virtual Bool					Intersect_OBBox(OBBoxIntersectionTestClass & boxtest);

	virtual void					Get_Obj_Space_Bounding_Sphere(SphereClass & sphere) const override;
    virtual void					Get_Obj_Space_Bounding_Box(AABoxClass & aabox) const override;
	// Get and set static sort level
	virtual int		Get_Sort_Level() const override { return m_sortLevel; }
  	virtual void	Set_Sort_Level(int level) override { m_sortLevel = level;}

	///allocate W3D resources needed to render water
	void renderWater();				///<draw the water surface (flat)
	Int init(Real waterLevel, Real dx, Real dy, SceneClass *parentScene, WaterType type);
	void reset();  ///< reset any resources we need to
	void load();	///< load/setup any map dependent features
	void update(); ///< update phase of the water
	void enableWaterGrid(Bool state);	///< used to active custom water for special maps. (i.e DAM).
	void updateMapOverrides();	///< used to update any map specific map overrides for water appearance.
	void setTimeOfDay(TimeOfDay tod); ///<change sky/water for time of day
	void toggleCloudLayer(Bool state)	{	m_useCloudLayer=state;}	///<enables/disables the cloud layer
	void updateRenderTargetTextures(CameraClass *cam);	///< renders into any required textures.
	void ReleaseResources();	///< Release all dx8 resources so the device can be reset.
	void ReAcquireResources();  ///< Reacquire all resources after device reset.
	Real getWaterHeight(Real x, Real y);	///<return water height at given point - for use by WB.
	void setGridHeightClamps(Real minz, Real maxz);	///<set min/max height values alllowed in grid
	void addVelocity( Real worldX, Real worldY, Real zVelocity, Real preferredHeight );	///< add velocity value
	void changeGridHeight(Real x, Real y, Real delta);	///<change height of grid at world point including neighbors within falloff.
	void setGridChangeAttenuationFactors(Real a, Real b, Real c, Real range);	///<adjust falloff parameters for grid change method.
	void setGridTransform(Real angle, Real x, Real y, Real z);	///<positoin/orientation of grid in space
	void setGridTransform(const Matrix3D *transform);	///< set transform by matrix
	void getGridTransform(Matrix3D *transform);	///< get grid transform matrix
	void setGridResolution(Real gridCellsX, Real gridCellsY, Real cellSize);	///<grid resolution and spacing
	void getGridResolution(Real *gridCellsX, Real *gridCellsY, Real *cellSize);  ///<get grid resolution params
	inline void setGridVertexHeight(Int x, Int y, Real value);
	void getGridVertexHeight(Int x, Int y, Real *value)
	{	if (m_meshData)	*value=m_meshData[(y+1)*(m_gridCellsX+1+2)+x+1].height+ Get_Position().Z;}
	inline Bool worldToGridSpace(Real worldX, Real worldY, Real &gridX, Real &gridY);	///<convert from world coordinates to grid's local coordinate system.

	void replaceSkyboxTexture(const AsciiString& oldTexName, const AsciiString& newTextName);

	void markHeightTextureDirty() { m_heightTextureDirty = TRUE; }	///< terrain heights changed under the shader water
	/// The terrain heights as high and low bytes in red and green, and the vertex normal's x and y in blue and
	/// alpha, brought up to date, or null. mapping takes world xy to its texture coordinates as xy scale and
	/// zw offset, and decode weighs the two bytes into a height.
	TextureClass *getTerrainHeightTexture(Vector4 &mapping, Vector4 &decode);
	/// The standing water mask brought up to date for the terrain under it, or null while the seabed's hex
	/// tiling is off. mapping takes world xy to its texture coordinates, and hex holds the hex cells' spacing,
	/// weight exponent, shift and turn as the water shaders take them.
	TextureClass *getSeabedMask(Vector4 &mapping, Vector4 &hex);
	/// Whether a height map point lies in flat standing water with ground under its surface, as of the last getSeabedMask.
	Bool isSeabedPoint(Int x, Int y) const;
	/// Changes whenever getSeabedMask refills the points isSeabedPoint reads.
	UnsignedInt getSeabedVersion() const { return m_seabedCellsVersion; }
	/// The hex cells as getSeabedMask gives them, for painted stochastic terrain, which keeps its cells with the water's tiling off.
	static Vector4 getStochasticHex();
	void renderPlanarReflection(CameraClass *cam);	///< mirrors the scene in the water under the view, before the views draw
	/// Whether a sphere can show in the water's own mirror pass: seen from the mirrored eye, its picture lands on water.
	/// True outside that pass.
	Bool canReflectOnWater(const SphereClass &sphere, const Vector3 &mirrorEye);
	static void drawReflectionCoverage(UnsignedInt width, UnsignedInt height);
	/// Sets mirror up as the view's reflection in the horizontal plane at planeZ, clipped below clipZ.
	static void reflectCamera(CameraClass *mirror, CameraClass *view, Real planeZ, Real clipZ);
	/// Draws the scene through mirror into the bound target as a planar mirror pass, then unbinds it and applies view again.
	static void renderMirroredScene(RTS3DScene *scene, CameraClass *mirror, CameraClass *view, Real planeZ, UnsignedInt width, UnsignedInt height);
	/// Narrows a mirror camera, set up as a copy of the view's, to the part of the view between lo and hi, 0 to 1 across it
	/// with v down. Every pixel keeps its place in the target, so only the frustum and the drawn area shrink.
	static void narrowReflectionCamera(CameraClass *mirror, CameraClass *view, const Vector2 &lo, const Vector2 &hi);
	/// Widens lo and hi, 0 to 1 across the view with v down, to take in a world point. False where it lies behind the camera.
	static Bool widenReadRect(CameraClass *camera, const Vector3 &point, Vector2 &lo, Vector2 &hi);
	TextureClass *peekSkyboxFace(Int face);	///< north, east, south, west or top, or null without a skybox
	void bindSkyboxFaces(Bool mipmapped);	///< binds the faces to the samplers from 8 on, white where there is no skybox, with a mip filter for a blurred read

protected:
	DX8IndexBufferClass			*m_indexBuffer;	///<indices defining quad
	SceneClass							*m_parentScene;	///<scene to be reflected
	ShaderClass m_shaderClass; ///<shader or rendering state for heightmap
	VertexMaterialClass	  		*m_vertexMaterialClass;	///<vertex lighting material
	VertexMaterialClass			*m_meshVertexMaterialClass; ///<vertex lighting marial for 3D water.
	LightClass					*m_meshLight;				///<light used for 3D Mesh Water.
	TextureClass *m_alphaClippingTexture;	///<used for faked clipping using alpha
	Real	m_dx;	///<x extent of water surface (offset from local center)
	Real	m_dy;	///<y extent of water surface (offset from local center)
	Vector3 m_planeNormal;		///<water plane normal
	Real		m_planeDistance;	///<water plane distance
	Real		m_level;			///<level of water (hack for water)
	Real		m_uOffset;			///<current texture offset on u axis
	Real		m_vOffset;			///<current texture offset on v axis
	Real		m_uScrollPerMs;		///<texels per/ms scroll rate in u direction
	Real		m_vScrollPerMs;		///<texels per/ms scroll rate in v direction
	Int			m_LastUpdateTime;	///<time of last cloud update
	Bool		m_useCloudLayer;	///<flag if clouds are on/off
	WaterType	m_waterType;		///<type of water being used
	Int			m_sortLevel;		///<sort order after main scene is rendered

	//Data used in GeForce3 bump-mapped water (uses direct D3D resources for better
	//performance and compatibility (most of these featues are not supported by W3D).
	struct SEA_PATCH_VERTEX	//vertex structure passed to D3D
	{
		float x,y,z;
		unsigned int c;
		float tu, tv;
	};

	LPDIRECT3DDEVICE8 m_pDev;						///<pointer to D3D Device
	LPDIRECT3DVERTEXBUFFER8 m_vertexBufferD3D;		///<D3D vertex buffer
	LPDIRECT3DINDEXBUFFER8	m_indexBufferD3D;	///<D3D index buffer
	Int						m_vertexBufferD3DOffset;	///<location to start writing vertices
	DWORD					m_dwWavePixelShader;	///<handle to D3D pixel shader
	DWORD					m_dwWaveVertexShader;	///<handle to D3D vertex shader
	Int	m_numVertices;				///<number of vertices in D3D vertex buffer
	Int m_numIndices;				///<number of indices in D3D index buffer
	LPDIRECT3DTEXTURE8 m_pBumpTexture[NUM_BUMP_FRAMES]; ///<animation frames
	LPDIRECT3DTEXTURE8 m_pBumpTexture2[NUM_BUMP_FRAMES]; ///<animation frames
	Real				m_fBumpFrame;	///<current animation frame
	Real				m_fBumpScale;	///<scales bump map uv perturbation
	TextureClass * m_pReflectionTexture;	///<render target for reflection
	RenderObjClass	*m_skyBox;		///<box around level
	WaterTracksRenderSystem *m_waterTrackSystem;	///<object responsible for rendering water wakes

	enum WaterMeshStatus
	{
		AT_REST = 0x00,
		IN_MOTION = 0x01
	};
	struct WaterMeshData
	{
		Real height;										///< height of the 3D mesh at this point
		Real velocity;									///< velocity in Z that this point is moving up and down
		UnsignedByte status;						///< status for this grid point
		UnsignedByte preferredHeight;		///< the hight we prefer to be
	};
	WaterMeshData *m_meshData;  ///< heightmap data for 3D Mesh based water.
	UnsignedInt m_meshDataSize;	///< size of m_meshData
	Bool m_meshInMotion;				///< TRUE once we've messed with velocities and are in motion
	Bool m_doWaterGrid;	///< allows/prevents water grid rendering.

	Vector2	m_gridDirectionX;			///<vector along water grid's x-axis (scaled to world-space)
	Vector2	m_gridDirectionY;			///<vector along water grid's y-axis (scaled to world-space)
	Vector2	m_gridOrigin;				///<unit vector along water grid's x-axis
	Real m_gridWidth;					///<object-space width of water grid
	Real m_gridHeight;					///<object-space width of water grid
	Real m_minGridHeight;				///<minimum height value allowed for water mesh
	Real m_maxGridHeight;				///<maximum height value allowed for water mesh
	Real m_gridChangeMaxRange;			///<maximum range of changeGridHeight() method
	Real m_gridChangeAtt0;
	Real m_gridChangeAtt1;
	Real m_gridChangeAtt2;
	Real m_gridCellSize;				///<world-space width/height of each cell.
	Int  m_gridCellsX;					///<number of cells along width
	Int  m_gridCellsY;					///<number of cells along height

	Real m_riverVOrigin;
	TextureClass *m_riverTexture;
	TextureClass *m_whiteTexture;		///< a texture containing only white used for null pixel shader stages.
	TextureClass *m_waterNoiseTexture;
	DWORD	m_waterPixelShader;		///<D3D handle to pixel shader.
	DWORD	m_riverWaterPixelShader;		///<D3D handle to pixel shader.
	DWORD	m_trapezoidWaterPixelShader;	///<handle to D3D vertex shader
	TextureClass *m_waterSparklesTexture;
	Real m_riverXOffset;
	Real m_riverYOffset;
	Bool m_drawingRiver;
	Bool m_disableRiver;
	TextureClass *m_riverAlphaEdge;

	TimeOfDay m_tod;	///<time of day setting for reflected cloud layer

	struct Setting
	{
		TextureClass	*skyTexture;
		TextureClass	*waterTexture;
		Int				waterRepeatCount;
		Real			skyTexelsPerUnit;	//texel density of sky plane (higher value repeats texture more).
		DWORD			vertex00Diffuse;
		DWORD			vertex10Diffuse;
		DWORD			vertex11Diffuse;
		DWORD			vertex01Diffuse;
		DWORD			waterDiffuse;
		DWORD			transparentWaterDiffuse;
		Real			uScrollPerMs;
		Real			vScrollPerMs;
	};

	Setting m_settings[ TIME_OF_DAY_COUNT ];	///< settings for each time of day
	void drawRiverWater(PolygonTrigger *pTrig);
	void drawTrapezoidWater(Vector3 points[4]);
	void loadSetting ( Setting *skySetting, TimeOfDay timeOfDay );	///<init sky/water settings from GDF
	void reloadEditedIni();	///< picks up Water.ini saved while the game runs, in cheat builds
	void renderSky();	///<draw the sky layer (clouds, stars, etc.)
	void testCurvedWater();	///<draw the sky layer (clouds, stars, etc.)
	void renderSkyBody(Matrix3D *mat);	///<draw the sky body (sun, moon, etc.)
	void renderWaterMesh();			///<draw the water surface mesh (deformed 3d mesh).
	HRESULT initBumpMap(LPDIRECT3DTEXTURE8 *pTex, TextureClass *pBumpSource);	///<copies data into bump-map format.
	void renderMirror(CameraClass *cam);	///< Draw reflected scene into texture
	void drawSea(RenderInfoClass & rinfo);	///< Draw the surface of the water
	///bounding box of frustum clipped polygon plane
	Bool getClippedWaterPlane(CameraClass *cam, AABoxClass *box);

	void setupFlatWaterShader();
	void setupJbaWaterShader();
	void cleanupJbaWaterShader();

	// Per-pixel water over a copy of the scene, on D3D9 with ps_2_a.
	// Indexed by whether the shadow map packs its depth into colour.
	DWORD m_shaderWaterPixelShader[2];
	DWORD m_shaderRiverPixelShader[2];
	TextureClass *m_heightTexture;		///< terrain heights as high and low bytes, then the normal's x and y
	TextureClass *m_normalTexture;		///< tiling wave slopes
	TextureClass *m_foamTexture;		///< tiling foam web
	IDirect3DTexture8 *m_refractionTexture;	///< the scene behind the water
	Bool m_heightTextureDirty;
	const WorldHeightMap *m_heightTextureMap;	///< map the height texture was built from
	Bool m_shaderWaterActive;			///< the water being drawn uses the shader path
	UnsignedInt m_refractionFrame;		///< frame the scene was last copied in
	CameraClass *m_renderCamera;		///< camera of the Render call in progress
	DWORD m_shaderWaterSwellVertexShader;	///< lifts standing water by a height texture
	DWORD m_shaderWaterSwellPixelShader[2];
	Bool m_shaderWaterSwellActive;		///< the standing water being drawn has vertex waves
	TextureClass *m_swellTexture;		///< <water texture>_hgt.dds, or null
	TextureClass *m_swellSource;		///< water texture m_swellTexture was looked up for
	TextureClass *m_foamFile;			///< <water texture>_foam.dds or WaterFoam.dds, or null
	TextureClass *m_foamSource;			///< water texture m_foamFile was looked up for
	IDirect3DTexture8 *m_reflectionTexture;	///< the scene mirrored in the water plane, alpha 1 where anything drew
	IDirect3DSurface8 *m_reflectionDepth;
	CameraClass *m_reflectionCamera;
	const CameraClass *m_reflectionSource;	///< camera the reflection mirrors, null when there is none
	UnsignedInt m_reflectionFrame;		///< frame the reflection was rendered in
	Real m_reflectionPlaneZ;
	DX8VertexBufferClass *m_radialVertices;	///< square lattice of cell indices, drawn once per camera-centred level
	DX8IndexBufferClass *m_radialIndices[5];	///< the whole lattice, then four rings with the middle left out at each offset
	Int m_radialVertexCount;
	Int m_radialFullTriangles;
	Int m_radialRingTriangles;
	DWORD m_shaderWaterRadialVertexShader;	///< lays the levels under the camera and lifts them by the swell
	DWORD m_shaderWaterRadialPixelShader[2];
	DWORD m_shaderWaterFlatVertexShader;	///< passes flat water and rivers unlifted to the ps_3_0 shaders
	DWORD m_shaderWaterRichPixelShader[2];
	DWORD m_shaderRiverRichPixelShader[2];
	Bool m_shaderWaterRichActive;		///< flat water and rivers use the ps_3_0 shaders
	TextureClass *m_waterMaskTexture;	///< flat standing water per map cell, coverage in alpha and level in red and green
	UnsignedInt m_waterMaskSignature;	///< hash of the water polygons the mask was built from
	const WorldHeightMap *m_waterMaskMap;
	UnsignedInt *m_waterMaskCells;		///< the mask kept on the CPU as the texture stores it, nonzero per standing water point
	UnsignedByte *m_seabedCells;		///< 1 per mask point whose ground dips under its water
	Bool m_seabedCellsStale;			///< the mask or the terrain heights changed since m_seabedCells was filled
	UnsignedInt m_seabedCellsVersion;	///< counts fills of m_seabedCells
	UnsignedInt *m_waterCells;			///< the mask's water before growing, flat water as the texture stores it and 1 for other water
	TextureClass *m_openWaterTexture;	///< each map cell's distance to dry ground, in cells
	UnsignedInt m_openWaterSignature;	///< mask signature the distances were measured from
	const WorldHeightMap *m_openWaterMap;
	UnsignedInt m_openWaterHeightVersion;	///< height texture version the distances were measured on
	Real m_deepestWater;				///< depth of the map's deepest flat standing water, 0 without any
	UnsignedInt m_deepestWaterSignature;	///< mask signature the depth was measured from
	const WorldHeightMap *m_deepestWaterMap;
	UnsignedInt m_deepestWaterHeightVersion;	///< height texture version the depth was measured on
	UnsignedInt m_heightTextureVersion;	///< counts rebuilds of the height texture
	Bool m_vertexTextureFetch;			///< vertex shaders can read A8R8G8B8 textures
	Int m_waterMaskCellsWidth;
	Int m_waterMaskCellsHeight;
	Bool m_drawingRadial;				///< the standing water being drawn is the camera-centred grid
	Real m_radialPlaneZ;
	Int64 m_iniTimestamp;				///< Water.ini's last write time, 0 until first seen
	UnsignedInt m_iniCheckTime;			///< when Water.ini was last looked at, in ms
	Real m_animationPendingStep;		///< water movement held back by WaterAnimationFps
	Real m_animationPendingTime;		///< seconds since the water last moved under WaterAnimationFps
	UnsignedInt *m_mirrorWaterSums;		///< water map cells, rivers included, summed from the map's corner
	Int m_mirrorWaterWidth;
	Int m_mirrorWaterHeight;
	UnsignedInt m_mirrorWaterSignature;	///< hash of the water polygons the sums were built from
	const WorldHeightMap *m_mirrorWaterMap;
	Bool m_mirrorCulling;				///< the water's own mirror pass is drawing
	Real m_mirrorCullingPlaneZ;
	Int m_mirrorCullingTested;			///< spheres tested, dropped and kept for running past the map's edge, for the render log
	Int m_mirrorCullingDropped;
	Int m_mirrorCullingPastEdge;

	Bool useShaderWater() const;
	Bool isWaterVisible(PolygonTrigger *pTrig) const;
	Bool isWaterVisible(PolygonTrigger *pTrig, CameraClass *camera) const;
	Bool pickReflectionPlane(CameraClass *camera, Real &planeZ) const;
	Bool getMirrorReadRect(CameraClass *camera, Vector2 &lo, Vector2 &hi) const;
	Bool ensureReflectionTargets(UnsignedInt width, UnsignedInt height);
	Int standingWaterDiffuse() const;
	Bool buildRadialGrid();
	void updateWaterMask();
	void updateSeabedCells();
	Bool updateMirrorWaterSums();
	TextureClass *updateOpenWater();
	Real getDeepestWater();
	void setupOpenWater(Bool river);
	void drawRadialWater(Real planeZ);
	void createNormalTexture();
	void createFoamTexture();
	void updateHeightTexture();
	void grabRefraction();
	void setupShaderWater(Bool river);
	void setupSwell(const D3DMATRIX &clip);
	TextureClass *findSwellTexture();
	TextureClass *findFoamTexture();
	void cleanupShaderWater();

	//Methods used for GeForce3 specific water
	HRESULT generateIndexBuffer(int sizeX, int sizeY);	///<Generate static index buufer
	HRESULT generateVertexBuffer( Int sizeX, Int sizeY, Int vertexSize, Bool doFill);///<Generate static vertex buffer

	// snapshot methods for save/load
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

};

//Public inline function declarations
inline Bool WaterRenderObjClass::worldToGridSpace(Real worldX, Real worldY, Real &gridX, Real &gridY)
{
	Real dx,dy;
	Real ooGridCellSize = 1.0f/m_gridCellSize;

	dx=worldX - m_gridOrigin.X;
	dy=worldY - m_gridOrigin.Y;
	gridX = ooGridCellSize * (dx * m_gridDirectionX.X + dy * m_gridDirectionX.Y);
	gridY = ooGridCellSize * (dx * m_gridDirectionY.X + dy * m_gridDirectionY.Y);

	if (gridX < 0)
		return FALSE;
	if (gridX > m_gridCellsX-1 )
		return FALSE;
	if (gridY < 0)
		return FALSE;
	if (gridY > m_gridCellsY-1 )
		return FALSE;

	return TRUE;
}

extern WaterRenderObjClass *TheWaterRenderObj; ///<global water rendering object
