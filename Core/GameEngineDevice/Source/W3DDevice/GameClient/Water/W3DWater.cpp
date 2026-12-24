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

// FILE: W3DWater.cpp /////////////////////////////////////////////////////////////////////////////
// Created:   Mark Wilczynski, June 2001
// Desc:      Draw reflective water surface.  Also handles drawing of waves/ripples
//			  on the surface.
///////////////////////////////////////////////////////////////////////////////////////////////////

#define SCROLL_UV

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////

#include "W3DDevice/GameClient/W3DWater.h"
#include "W3DDevice/GameClient/HeightMap.h"
#include "W3DDevice/GameClient/W3DShroud.h"
#include "W3DDevice/GameClient/W3DWaterTracks.h"
#include "W3DDevice/GameClient/W3DAssetManager.h"
#include "WW3D2/texture.h"
#include "WW3D2/assetmgr.h"
#include "WW3D2/rinfo.h"
#include "WW3D2/camera.h"
#include "WW3D2/scene.h"
#include "WW3D2/dx8wrapper.h"
#include "WW3D2/Renderer.h"
#include "WW3D2/light.h"
#include "WWLib/simplevec.h"
#include "WW3D2/mesh.h"
#include "WW3D2/matinfo.h"

#include "Common/FramePacer.h"
#include "Common/GameState.h"
#include "Common/GlobalData.h"
#include "Common/PerfTimer.h"
#include "Common/StartupTiming.h"
#include "Common/Xfer.h"
#include "Common/GameLOD.h"
#include "Common/FileSystem.h"
#include "Common/LocalFileSystem.h"

#include "GameClient/Color.h"
#include "GameClient/Water.h"
#include "GameClient/GlobalLightingModifier.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/PolygonTrigger.h"
#include "GameLogic/ScriptEngine.h"
#include "W3DDevice/GameClient/W3DShaderManager.h"
#include "W3DDevice/GameClient/W3DDisplay.h"
#include "W3DDevice/GameClient/W3DPoly.h"
#include "W3DDevice/GameClient/W3DScene.h"
#include "W3DDevice/GameClient/W3DCustomScene.h"
#include "WW3D2/formconv.h"
#include "WWMath/colmath.h"
#include "WWLib/ffactory.h"
#include "W3DDevice/GameClient/W3DShadowMap.h"
#include "W3DDevice/GameClient/W3DView.h"
#include "WW3D2/dx8renderer.h"
#include "WW3D2/vramtracker.h"



#define MIPMAP_BUMP_TEXTURE

// DEFINES ////////////////////////////////////////////////////////////////////////////////////////
#define SKYPLANE_SIZE	(384.0f*MAP_XY_FACTOR)
#define SKYPLANE_HEIGHT	(30.0f)

#define SKYBODY_TEXTURE	"TSMoonLarg.tga"
#define SKYBODY_SIZE	45.0f		//extent or radius of sky body

#define SKYBODY_X	150.0f	//location of skybody
#define SKYBODY_Y	550.0f	//location of skybody

/* in the bay
#define SKYBODY_X	120.0f			//location of skybody
#define SKYBODY_Y	75.0f			//location of skybody
*/

#define SKYBODY_HEIGHT	SKYPLANE_HEIGHT	//altitude of sky body (z-buffer disabled, so can equal sky height).

//GeForce3 water system defines
#define PATCH_SIZE 15		//number of vertices on patch edge.  Large patches may waste vertices off edge of screen.
#define PATCH_UV_TILES	42	//number of times the bump map texture is tiled across patch (must be integer!).
#define PATCH_SCALE (4.0f * MAP_XY_FACTOR)	//horizontal scale factor. Adjust this and size to get desired vertex density.
#define SEA_REFLECTION_SIZE 256		//dimensions of reflection texture

#define SEA_BUMP_SCALE		(0.06f)		//scales the du/dv offsets stored in bump map (~ amount to perturb)
#define BUMP_SIZE (50.f)
#define REFLECTION_FACTOR 0.1f

#define PATCH_WIDTH (PATCH_SIZE-1)	//internal defines
#define PATCH_UV_SCALE	((Real)PATCH_UV_TILES/(Real)PATCH_WIDTH)

//3D Grid Mesh Water defines.
#define WATER_MESH_OPACITY		0.5f
#define WATER_MESH_X_VERTICES	128
#define WATER_MESH_Y_VERTICES	128
#define WATER_MESH_SPACING	MAP_XY_FACTOR	//same as terrain

#ifdef USE_MESH_NORMALS
#define WATER_MESH_FVF	DX8_FVF_XYZNDUV2
typedef VertexFormatXYZNDUV2 MaterMeshVertexFormat;
#else
#define WATER_MESH_FVF	DX8_FVF_XYZDUV2
typedef VertexFormatXYZDUV2 MaterMeshVertexFormat;
#endif

#define DRAW_WATER_WAKES
/// @todo: Fix clipping of objects that intersect the mirror surface
//#define CLIP_GEOMETRY_TO_PLANE	// this enables clipping of objects that intersect the mirror surfaces

// Some shader combinations that can be useful in rendering water:

// Modulate stage0 with stage1 texture.  Also modulate stage 0 with vertex color.
#define SC_DETAIL_BLEND ( SHADE_CNST(ShaderClass::PASS_LEQUAL, ShaderClass::DEPTH_WRITE_ENABLE, ShaderClass::COLOR_WRITE_ENABLE,\
	ShaderClass::SRCBLEND_SRC_ALPHA,ShaderClass::DSTBLEND_ONE_MINUS_SRC_ALPHA, ShaderClass::FOG_DISABLE, ShaderClass::GRADIENT_MODULATE, ShaderClass::SECONDARY_GRADIENT_DISABLE, \
	ShaderClass::TEXTURING_ENABLE, 	ShaderClass::ALPHATEST_DISABLE, ShaderClass::CULL_MODE_ENABLE, ShaderClass::DETAILCOLOR_DETAILBLEND, ShaderClass::DETAILALPHA_DISABLE) )

// Just a z-buffer fill, nothing is written to the color buffer.
#define SC_ZFILL_BLEND ( SHADE_CNST(ShaderClass::PASS_LEQUAL, ShaderClass::DEPTH_WRITE_ENABLE, ShaderClass::COLOR_WRITE_DISABLE, ShaderClass::SRCBLEND_ZERO, \
	ShaderClass::DSTBLEND_ONE, ShaderClass::FOG_DISABLE, ShaderClass::GRADIENT_MODULATE, ShaderClass::SECONDARY_GRADIENT_DISABLE, ShaderClass::TEXTURING_ENABLE, \
	ShaderClass::DETAILCOLOR_SCALE, ShaderClass::DETAILALPHA_DISABLE, ShaderClass::ALPHATEST_DISABLE, ShaderClass::CULL_MODE_ENABLE, \
	ShaderClass::DETAILCOLOR_SCALE, ShaderClass::DETAILALPHA_DISABLE) )

// No texturing, just vertex color with vertex alpha
#define SC_ZFILL_BLENDx ( SHADE_CNST(ShaderClass::PASS_LEQUAL, ShaderClass::DEPTH_WRITE_ENABLE, ShaderClass::COLOR_WRITE_ENABLE, \
	ShaderClass::SRCBLEND_ZERO, ShaderClass::DSTBLEND_SRC_COLOR, ShaderClass::FOG_DISABLE, ShaderClass::GRADIENT_MODULATE, ShaderClass::SECONDARY_GRADIENT_DISABLE, \
	ShaderClass::TEXTURING_DISABLE, ShaderClass::DETAILCOLOR_DISABLE, ShaderClass::DETAILALPHA_DISABLE, ShaderClass::ALPHATEST_DISABLE, ShaderClass::CULL_MODE_ENABLE, \
	ShaderClass::DETAILCOLOR_DISABLE, ShaderClass::DETAILALPHA_DISABLE) )

// Modulate blended with vertex alpha modulation
#define SC_ZFILL_MODULATE_TEX ( SHADE_CNST(ShaderClass::PASS_LEQUAL, ShaderClass::DEPTH_WRITE_ENABLE, ShaderClass::COLOR_WRITE_ENABLE,\
	ShaderClass::SRCBLEND_ZERO, ShaderClass::DSTBLEND_SRC_COLOR, ShaderClass::FOG_DISABLE, ShaderClass::GRADIENT_MODULATE, ShaderClass::SECONDARY_GRADIENT_DISABLE, \
	ShaderClass::TEXTURING_ENABLE, ShaderClass::ALPHATEST_DISABLE, ShaderClass::CULL_MODE_DISABLE, ShaderClass::DETAILCOLOR_DISABLE, ShaderClass::DETAILALPHA_DISABLE) )

// Alpha blended with vertex alpha modulation
#define SC_ZFILL_ALPHA_TEX ( SHADE_CNST(ShaderClass::PASS_LEQUAL, ShaderClass::DEPTH_WRITE_ENABLE, ShaderClass::COLOR_WRITE_ENABLE,\
	ShaderClass::SRCBLEND_SRC_ALPHA, ShaderClass::DSTBLEND_ONE_MINUS_SRC_ALPHA, ShaderClass::FOG_DISABLE, ShaderClass::GRADIENT_DISABLE, ShaderClass::SECONDARY_GRADIENT_DISABLE, \
	ShaderClass::TEXTURING_ENABLE, ShaderClass::ALPHATEST_DISABLE, ShaderClass::CULL_MODE_DISABLE, ShaderClass::DETAILCOLOR_DISABLE, ShaderClass::DETAILALPHA_DISABLE) )

// Alpha blended with vertex alpha modulation
#define SC_OPAQUE_TEXONLY ( SHADE_CNST(ShaderClass::PASS_LEQUAL, ShaderClass::DEPTH_WRITE_ENABLE, ShaderClass::COLOR_WRITE_ENABLE,\
	ShaderClass::SRCBLEND_ONE, ShaderClass::DSTBLEND_ZERO, ShaderClass::FOG_DISABLE, ShaderClass::GRADIENT_DISABLE, ShaderClass::SECONDARY_GRADIENT_DISABLE, \
	ShaderClass::TEXTURING_ENABLE, ShaderClass::ALPHATEST_DISABLE, ShaderClass::CULL_MODE_DISABLE, ShaderClass::DETAILCOLOR_DISABLE, ShaderClass::DETAILALPHA_DISABLE) )

// Alpha blended with vertex alpha modulation
#define SC_ZFILL_BLEND3 ( SHADE_CNST(ShaderClass::PASS_LEQUAL, ShaderClass::DEPTH_WRITE_ENABLE, ShaderClass::COLOR_WRITE_ENABLE,\
	ShaderClass::SRCBLEND_SRC_ALPHA, ShaderClass::DSTBLEND_ONE_MINUS_SRC_ALPHA, ShaderClass::FOG_DISABLE, ShaderClass::GRADIENT_MODULATE, ShaderClass::SECONDARY_GRADIENT_DISABLE, \
	ShaderClass::TEXTURING_ENABLE, ShaderClass::ALPHATEST_DISABLE, ShaderClass::CULL_MODE_DISABLE, ShaderClass::DETAILCOLOR_DISABLE, ShaderClass::DETAILALPHA_DISABLE) )

static ShaderClass zFillAlphaShader(SC_ZFILL_BLEND3);
static ShaderClass blendStagesShader(SC_DETAIL_BLEND);

// Blending off, because the shader water composites the scene copy itself.
#define SC_SHADER_WATER ( SHADE_CNST(ShaderClass::PASS_LEQUAL, ShaderClass::DEPTH_WRITE_DISABLE, ShaderClass::COLOR_WRITE_ENABLE,\
	ShaderClass::SRCBLEND_ONE, ShaderClass::DSTBLEND_ZERO, ShaderClass::FOG_DISABLE, ShaderClass::GRADIENT_MODULATE, ShaderClass::SECONDARY_GRADIENT_DISABLE, \
	ShaderClass::TEXTURING_ENABLE, ShaderClass::ALPHATEST_DISABLE, ShaderClass::CULL_MODE_DISABLE, ShaderClass::DETAILCOLOR_DISABLE, ShaderClass::DETAILALPHA_DISABLE) )

static ShaderClass shaderWaterShader(SC_SHADER_WATER);

#define NORMAL_TEXTURE_SIZE 256
#define WATER_SHADOW_STAGE 6
#define WATER_SKYBOX_SAMPLER 8
#define SKYBOX_FACE_COUNT 5
#define SWELL_CELL_SIZE (4*MAP_XY_FACTOR)	// two opposite sides summed, so the grid spacing is half this
#define NORMAL_WAVE_COUNT 96
#define NORMAL_RIPPLE_COUNT 200
#define FOAM_TEXTURE_SIZE 256
#define FOAM_CELLS 12
#define FOAM_CLUMPS 4
#define WATER_REFLECTION_SAMPLER 13
#define WATER_MASK_SAMPLER 14
#define WATER_SWELL_SAMPLER 15
#define OPEN_WATER_CHAMFER 3		// distance field step along a row, with 4 on the diagonal

// Water tunings with no Water.ini key.
#define WATER_HEX_SHARPNESS 3.0f		// weight exponent of the hex cell blend
#define WATER_HEX_TURN 85.0f			// half the widest turn of a hex cell, in degrees
#define WATER_FOAM_REACH 15.0f			// world units from land within which water foams as at the shore
#define WATER_FOAM_SCALE 150.0f			// world units one foam pattern covers up close
#define WATER_PLANAR_FADE 4.0f			// height difference over which other water fades from the mirror to the skybox
#define WATER_SPARKLE_POWER 600.0f		// specular power of the sparkles
#define WATER_ZOOM_REFERENCE 0.3f		// world units a pixel covers at the zoom where the waves keep their ShaderWaterWaveScale size
#define WATER_WIND_WAVES 12				// waves the ps_3_0 water sums per pixel, WAVE_COUNT in shaderwater.hlsl
#define WATER_WIND_HEADING 60.0f		// degrees from the world's x axis the wind waves travel towards
#define WATER_WIND_SPREAD 1.1f			// radians the waves' headings spread either side of the wind
#define WATER_WIND_CHOP 0.25f			// how far each wave drags the ones after it, which sharpens the crests
#define WATER_WIND_HEIGHT 0.0184f		// wave height per unit of ShaderWaterWaveStrength, as a share of ShaderWaterWaveScale
#define WATER_WIND_LONGEST 0.56f		// the longest wave's length, as a share of ShaderWaterWaveScale
#define WATER_WIND_GRAVITY 16.0f		// world units a second squared, sets each wave's speed by its length
#define WATER_WIND_STRAY 0.9f			// radians the slow fields shift the longest wave along its heading, which breaks up rows of crests
#define WATER_FRESNEL_EXPONENT 2.6f		// below the physical 5, so a steep camera still sees the waves in the reflection
#define WATER_CAUSTIC_CONTRAST 2.6f		// how far the caustic map's lines brighten the seabed at ShaderWaterCaustics 1
#define CLIPMAP_CELLS 64			// cells along each side of one level, a multiple of 4
#define CLIPMAP_FINEST_CELL 8.0f	// world units per cell of the finest level
#define CLIPMAP_REACH 8000.0f		// world units the coarsest level reaches from the camera
#define CLIPMAP_FOLD_CELLS 8		// cells over which a level's edge folds onto the next
static_assert(CLIPMAP_CELLS % 4 == 0 && CLIPMAP_CELLS * CLIPMAP_CELLS * 6 <= 65535, "clipmap index counts must fit 16 bits");
#define RADIAL_LEVEL_COUNT 8

#if defined(BUILD_WITH_D3D9)
// CONTRA_WATER picks 0 legacy, 1 ps_2_a shader water, 2 ps_3_0 water with vertex waves per polygon, or 3 vertex waves on a polar grid.
static Int Get_Shader_Water_Mode()
{
	const char *value = getenv("CONTRA_WATER");
	return (value != nullptr) ? atoi(value) : 3;
}
static const Int ShaderWaterMode = Get_Shader_Water_Mode();

// Vertex texture fetch support varies by format even on shader model 3 cards.
static Bool Supports_Vertex_Texture(D3DFORMAT format)
{
	IDirect3DDevice8 *device = DX8Wrapper::_Get_D3D_Device8();
	IDirect3D9 *d3d = nullptr;
	if (device == nullptr || FAILED(device->GetDirect3D(&d3d)))
	{
		return FALSE;
	}
	D3DDEVICE_CREATION_PARAMETERS params;
	D3DDISPLAYMODE mode;
	Bool supported = FALSE;
	if (SUCCEEDED(device->GetCreationParameters(&params)) && SUCCEEDED(d3d->GetAdapterDisplayMode(params.AdapterOrdinal, &mode)))
	{
		supported = SUCCEEDED(d3d->CheckDeviceFormat(params.AdapterOrdinal, params.DeviceType, mode.Format,
			D3DUSAGE_QUERY_VERTEXTEXTURE, D3DRTYPE_TEXTURE, format));
	}
	d3d->Release();
	return supported;
}

static const GUID TextureMeanGuid = { 0x3c8f6b52, 0x91d4, 0x4e07, { 0xa5, 0x2b, 0x6d, 0x18, 0xf0, 0x47, 0xc9, 0x3e } };

// The average colour of a texture. The texture keeps it, so a reloaded texture is measured again.
static Vector4 Get_Texture_Mean(IDirect3DTexture8 *texture)
{
	Vector4 mean(0.5f, 0.5f, 0.5f, 1.0f);
	DWORD size = sizeof(mean);
	if (texture == nullptr || SUCCEEDED(texture->GetPrivateData(TextureMeanGuid, &mean, &size)))
	{
		return mean;
	}

	// The smallest level averages the texture but may still be 4x4 texels, so the copy to one texel averages those.
	IDirect3DTexture8 *lockable = DX8Wrapper::_Peek_Lockable_Texture(texture);
	IDirect3DSurface8 *smallest = nullptr;
	IDirect3DSurface8 *texel = nullptr;
	D3DLOCKED_RECT locked;
	if (SUCCEEDED(lockable->GetSurfaceLevel(lockable->GetLevelCount() - 1, &smallest)) &&
		SUCCEEDED(DX8Wrapper::_Get_D3D_Device8()->CreateOffscreenPlainSurface(1, 1, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &texel, nullptr)) &&
		SUCCEEDED(Load_Surface_From_Surface(texel, nullptr, smallest, nullptr)) &&
		SUCCEEDED(texel->LockRect(&locked, nullptr, D3DLOCK_READONLY)))
	{
		const UnsignedByte *bgra = (const UnsignedByte *)locked.pBits;
		mean.Set(bgra[2] / 255.0f, bgra[1] / 255.0f, bgra[0] / 255.0f, bgra[3] / 255.0f);
		texel->UnlockRect();
	}
	else
	{
		DEBUG_LOG(("Get_Texture_Mean: could not read a water texture, its average stays grey"));
	}
	if (texel != nullptr)
	{
		texel->Release();
	}
	if (smallest != nullptr)
	{
		smallest->Release();
	}
	texture->SetPrivateData(TextureMeanGuid, &mean, sizeof(mean), 0);
	return mean;
}

// Decodes a DXT _hgt.dds for vertex fetch, taking height from DXT5 alpha where it varies and green otherwise.
static TextureClass *Load_Swell_Texture(const char *name)
{
	if (!Supports_Vertex_Texture(D3DFMT_A8R8G8B8))
	{
		return nullptr;
	}
	file_auto_ptr file(_TheFileFactory, name);
	if (!file->Is_Available() || !file->Open())
	{
		return nullptr;
	}
	const Int fileSize = file->Size();
	UnsignedByte *data = NEW UnsignedByte[max(fileSize, 1)];
	const Bool read = file->Read(data, fileSize) == fileSize;
	file->Close();

	const Int headerSize = 128;
	Int width = 0;
	Int height = 0;
	Int blockBytes = 0;
	Bool alphaBlocks = FALSE;
	if (read && fileSize >= headerSize && memcmp(data, "DDS ", 4) == 0)
	{
		height = *(const Int *)(data + 12);
		width = *(const Int *)(data + 16);
		if (memcmp(data + 84, "DXT1", 4) == 0)
		{
			blockBytes = 8;
		}
		else if (memcmp(data + 84, "DXT3", 4) == 0 || memcmp(data + 84, "DXT5", 4) == 0)
		{
			blockBytes = 16;
			alphaBlocks = (data[87] == '5');
		}
	}
	const Int blocksX = (width + 3) / 4;
	const Int blocksY = (height + 3) / 4;
	if (blockBytes == 0 || width <= 0 || height <= 0 || headerSize + blocksX * blocksY * blockBytes > fileSize)
	{
		delete [] data;
		return nullptr;
	}

	Real *heights = NEW Real[width * height];
	Real *alphas = alphaBlocks ? NEW Real[width * height] : nullptr;
	UnsignedByte alphaLow = 255;
	UnsignedByte alphaHigh = 0;
	for (Int by=0; by<blocksY; by++)
	{
		for (Int bx=0; bx<blocksX; bx++)
		{
			if (alphas != nullptr)
			{
				const UnsignedByte *alphaBlock = data + headerSize + (by * blocksX + bx) * blockBytes;
				const Real alpha0 = (Real)alphaBlock[0] / 255.0f;
				const Real alpha1 = (Real)alphaBlock[1] / 255.0f;
				Real levels[8];
				levels[0] = alpha0;
				levels[1] = alpha1;
				if (alphaBlock[0] > alphaBlock[1])
				{
					for (Int k=1; k<7; k++)
					{
						levels[k + 1] = ((7 - k) * alpha0 + k * alpha1) / 7.0f;
					}
				}
				else
				{
					for (Int k=1; k<5; k++)
					{
						levels[k + 1] = ((5 - k) * alpha0 + k * alpha1) / 5.0f;
					}
					levels[6] = 0.0f;
					levels[7] = 1.0f;
				}
				alphaLow = min(alphaLow, min(alphaBlock[0], alphaBlock[1]));
				alphaHigh = max(alphaHigh, max(alphaBlock[0], alphaBlock[1]));
				UnsignedInt64 bits = 0;
				for (Int b=0; b<6; b++)
				{
					bits |= (UnsignedInt64)alphaBlock[2 + b] << (8 * b);
				}
				for (Int i=0; i<16; i++)
				{
					const Int x = bx * 4 + (i & 3);
					const Int y = by * 4 + (i >> 2);
					if (x < width && y < height)
					{
						alphas[y * width + x] = levels[(bits >> (3 * i)) & 7];
					}
				}
			}

			// The colour block comes last, after DXT3 and DXT5's alpha block.
			const UnsignedByte *block = data + headerSize + (by * blocksX + bx) * blockBytes + blockBytes - 8;
			const UnsignedInt color0 = block[0] | (block[1] << 8);
			const UnsignedInt color1 = block[2] | (block[3] << 8);
			Real greens[4];
			greens[0] = (Real)((color0 >> 5) & 63) / 63.0f;
			greens[1] = (Real)((color1 >> 5) & 63) / 63.0f;
			if (color0 > color1 || blockBytes == 16)
			{
				greens[2] = (2.0f * greens[0] + greens[1]) / 3.0f;
				greens[3] = (greens[0] + 2.0f * greens[1]) / 3.0f;
			}
			else
			{
				greens[2] = 0.5f * (greens[0] + greens[1]);
				greens[3] = 0.0f;
			}
			const UnsignedInt indices = block[4] | (block[5] << 8) | (block[6] << 16) | ((UnsignedInt)block[7] << 24);
			for (Int i=0; i<16; i++)
			{
				const Int x = bx * 4 + (i & 3);
				const Int y = by * 4 + (i >> 2);
				if (x < width && y < height)
				{
					heights[y * width + x] = greens[(indices >> (2 * i)) & 3];
				}
			}
		}
	}
	delete [] data;
	if (alphas != nullptr)
	{
		if (alphaHigh > alphaLow)
		{
			delete [] heights;
			heights = alphas;
		}
		else
		{
			delete [] alphas;
		}
	}

	TextureClass *texture = MSGNEW("TextureClass") TextureClass(width, height, WW3D_FORMAT_A8R8G8B8, MIP_LEVELS_ALL, TextureClass::POOL_MANAGED, false, false);
	D3DSURFACE_DESC desc;
	if (texture->Peek_D3D_Texture() == nullptr || FAILED(texture->Peek_D3D_Texture()->GetLevelDesc(0, &desc)) ||
		(Int)desc.Width != width || (Int)desc.Height != height)
	{
		delete [] heights;
		REF_PTR_RELEASE(texture);
		return nullptr;
	}

	const Int levels = texture->Peek_D3D_Texture()->GetLevelCount();
	Int levelWidth = width;
	Int levelHeight = height;
	for (Int level=0; level<levels; level++)
	{
		SurfaceClass *surface = texture->Get_Surface_Level(level);
		int pitch;
		UnsignedByte *bits = (UnsignedByte *)surface->Lock(&pitch);
		if (bits != nullptr)
		{
			for (Int y=0; y<levelHeight; y++)
			{
				UnsignedInt *row = (UnsignedInt *)(bits + y * pitch);
				for (Int x=0; x<levelWidth; x++)
				{
					const UnsignedInt value = (UnsignedInt)(WWMath::Clamp(heights[y * levelWidth + x], 0.0f, 1.0f) * 255.0f + 0.5f);
					row[x] = value * 0x01010101;
				}
			}
			surface->Unlock();
		}
		REF_PTR_RELEASE(surface);

		// Each smaller level averages 2x2 texels of the one above. Writes never pass the reads.
		const Int nextWidth = max(levelWidth / 2, 1);
		const Int nextHeight = max(levelHeight / 2, 1);
		for (Int y=0; y<nextHeight; y++)
		{
			const Int y0 = min(2 * y, levelHeight - 1) * levelWidth;
			const Int y1 = min(2 * y + 1, levelHeight - 1) * levelWidth;
			for (Int x=0; x<nextWidth; x++)
			{
				const Int x0 = min(2 * x, levelWidth - 1);
				const Int x1 = min(2 * x + 1, levelWidth - 1);
				heights[y * nextWidth + x] = 0.25f * (heights[y0 + x0] + heights[y0 + x1] + heights[y1 + x0] + heights[y1 + x1]);
			}
		}
		levelWidth = nextWidth;
		levelHeight = nextHeight;
	}
	delete [] heights;
	DX8Wrapper::_Upload_Lockable_Texture(texture->Peek_D3D_Texture());
	return texture;
}
#endif

// Standing water whose points lie within a unit of each other can share the polar grid at one level.
static Bool Get_Flat_Water_Level(const PolygonTrigger *pTrig, Real &level)
{
	Real low = pTrig->getSurfaceHeight(0);
	Real high = low;
	for (Int i=1; i<pTrig->getNumPoints(); i++)
	{
		low = min(low, pTrig->getSurfaceHeight(i));
		high = max(high, pTrig->getSurfaceHeight(i));
	}
	level = low;
	return high - low <= 1.0f;
}

// Sorted x of the polygon's edges on a row. A point with an odd number of them at or past it is inside, as in pointInTrigger.
static void Get_Row_Crossings(const PolygonTrigger *pTrig, Int y, std::vector<Real> &crossings)
{
	crossings.clear();
	const Int count = pTrig->getNumPoints();
	for (Int i=0; i<count; i++)
	{
		const ICoord3D *pt1 = pTrig->getPoint(i);
		const ICoord3D *pt2 = pTrig->getPoint((i + 1) % count);
		if ((pt1->y < y) != (pt2->y < y))
		{
			crossings.push_back(pt1->x + ((pt2->x - pt1->x) * (y - pt1->y)) / (Real)(pt2->y - pt1->y));
		}
	}
	std::sort(crossings.begin(), crossings.end());
}

WaterRenderObjClass *TheWaterRenderObj=nullptr; ///<global water rendering object

static Int getRiverVertexDiffuse(W3DShroud *shroud, Real x, Real y, Real shadeR, Real shadeG, Real shadeB, Int diffuse)
{
	if (!shroud)
		return diffuse;

	Int cellX = (Int)(x / shroud->getCellWidth());
	Int cellY = (Int)(y / shroud->getCellHeight());
	W3DShroudLevel level = shroud->getShroudLevel(cellX, cellY);
	Real shroudScale = (Real)level / 255.0f;
	return GameMakeColor(
		(Int)(shadeR * shroudScale),
		(Int)(shadeG * shroudScale),
		(Int)(shadeB * shroudScale),
		((diffuse >> 24) & 0xff) * shroudScale);
}

void doSkyBoxSet(Bool startDraw)
{
	if (TheWritableGlobalData)
		TheWritableGlobalData->m_drawSkyBox = startDraw;
}


#define DONUT_SIDES	90
#define INNER_RADIUS 200.0f
#define OUTER_RADIUS 250.0f
#define TEXTURE_REPEAT_COUNT 16
#define DONUT_HEIGHT	15.0f
//#define DO_FLAT_DONUT
#define AMP_SCALE	(30.0f/120.0f)
#define WAVE_FREQ	0.3f
#define AMP_SCALE2	(10.0f/120.0f)
#define NOISE_FREQ	(2.0f*PI/WAVE_FREQ)

#define NOISE_REPEAT_FACTOR ((float)(1.0f/(16.0f)))


static Bool wireframeForDebug = 0;

void WaterRenderObjClass::setupJbaWaterShader()
{
	if (!TheWaterTransparency->m_additiveBlend)
		Renderer::Set_Shader(ShaderClass::_PresetAlphaShader);
	else
		Renderer::Set_Shader(ShaderClass::_PresetAdditiveShader);

	VertexMaterialClass *vmat=VertexMaterialClass::Get_Preset(VertexMaterialClass::PRELIT_DIFFUSE);
	Renderer::Set_Material(vmat);
	REF_PTR_RELEASE(vmat);
	m_riverTexture->Get_Filter().Set_Mag_Filter(TextureFilterClass::FILTER_TYPE_BEST);
	m_riverTexture->Get_Filter().Set_Min_Filter(TextureFilterClass::FILTER_TYPE_BEST);
	m_riverTexture->Get_Filter().Set_Mip_Mapping(TextureFilterClass::FILTER_TYPE_BEST);


//	Setting *setting=&m_settings[m_tod];


	Renderer::Apply_Render_State_Changes();	//force update of view and projection matrices
	DX8Wrapper::Set_DX8_Texture_Stage_State( 0, D3DTSS_ALPHAOP,   D3DTOP_ADD );
	if (!m_riverAlphaEdge->Is_Initialized())
		m_riverAlphaEdge->Init();
	DX8Wrapper::_Get_D3D_Device8()->SetTexture(3,m_riverAlphaEdge->Peek_D3D_Texture());
	DX8Wrapper::Set_DX8_Texture_Stage_State(3,  D3DTSS_ADDRESSU, D3DTADDRESS_WRAP);
	DX8Wrapper::Set_DX8_Texture_Stage_State(3,  D3DTSS_ADDRESSV, D3DTADDRESS_WRAP);
	DX8Wrapper::Set_DX8_Texture_Stage_State(0,  D3DTSS_TEXCOORDINDEX, 0);
	DX8Wrapper::Set_DX8_Texture_Stage_State(1,  D3DTSS_TEXCOORDINDEX, 0);
	DX8Wrapper::Set_DX8_Texture_Stage_State(3,  D3DTSS_TEXCOORDINDEX, 1);

	Bool doSparkles = true;

	if (m_riverWaterPixelShader && doSparkles) {
		if (!m_waterSparklesTexture->Is_Initialized())
			m_waterSparklesTexture->Init();
		DX8Wrapper::_Get_D3D_Device8()->SetTexture(1,m_waterSparklesTexture->Peek_D3D_Texture());

		if (!m_waterNoiseTexture->Is_Initialized())
			m_waterNoiseTexture->Init();
		DX8Wrapper::_Get_D3D_Device8()->SetTexture(2,m_waterNoiseTexture->Peek_D3D_Texture());

		DX8Wrapper::Set_DX8_Texture_Stage_State(1,  D3DTSS_ADDRESSU, D3DTADDRESS_WRAP);
		DX8Wrapper::Set_DX8_Texture_Stage_State(1,  D3DTSS_ADDRESSV, D3DTADDRESS_WRAP);

		DX8Wrapper::Set_DX8_Texture_Stage_State(2,  D3DTSS_TEXCOORDINDEX, D3DTSS_TCI_CAMERASPACEPOSITION);
		// Two output coordinates are used.
		DX8Wrapper::Set_DX8_Texture_Stage_State(2,  D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_COUNT2);
		DX8Wrapper::Set_DX8_Texture_Stage_State(2,  D3DTSS_ADDRESSU, D3DTADDRESS_WRAP);
		DX8Wrapper::Set_DX8_Texture_Stage_State(2,  D3DTSS_ADDRESSV, D3DTADDRESS_WRAP);

		D3DMATRIX curView;
		DX8Wrapper::_Get_DX8_Transform(D3DTS_VIEW, curView);
		D3DMATRIX inv;
		float det;
		Invert_D3DMATRIX(inv, &det, curView);
		D3DMATRIX scale;
		Set_D3DMATRIX_Scaling(scale, NOISE_REPEAT_FACTOR, NOISE_REPEAT_FACTOR,1);
		D3DMATRIX destMatrix = inv * scale;
		Set_D3DMATRIX_Translation(scale, m_riverVOrigin, m_riverVOrigin,0);
		destMatrix = destMatrix*scale;
		DX8Wrapper::_Set_DX8_Transform(D3DTS_TEXTURE2, destMatrix);

	}
	DX8Wrapper::Set_DX8_Texture_Stage_State( 0, D3DTSS_MINFILTER, D3DTEXF_LINEAR );
	DX8Wrapper::Set_DX8_Texture_Stage_State( 0, D3DTSS_MAGFILTER, D3DTEXF_LINEAR );
	DX8Wrapper::Set_DX8_Texture_Stage_State( 1, D3DTSS_MINFILTER, D3DTEXF_LINEAR );
	DX8Wrapper::Set_DX8_Texture_Stage_State( 1, D3DTSS_MAGFILTER, D3DTEXF_LINEAR );
	DX8Wrapper::Set_DX8_Texture_Stage_State( 2, D3DTSS_MINFILTER, D3DTEXF_LINEAR );
	DX8Wrapper::Set_DX8_Texture_Stage_State( 2, D3DTSS_MAGFILTER, D3DTEXF_LINEAR );
	DX8Wrapper::Set_DX8_Texture_Stage_State( 3, D3DTSS_MINFILTER, D3DTEXF_LINEAR );
	DX8Wrapper::Set_DX8_Texture_Stage_State( 3, D3DTSS_MAGFILTER, D3DTEXF_LINEAR );
	if (m_riverWaterPixelShader){
		const Vector4 reflection_factor(REFLECTION_FACTOR, REFLECTION_FACTOR, REFLECTION_FACTOR, 1.0f);
		DX8Wrapper::Set_Pixel_Shader_Constant(0, &reflection_factor, 1);
		DX8Wrapper::Set_Pixel_Shader(m_riverWaterPixelShader);
	}
}

Bool WaterRenderObjClass::useShaderWater() const
{
#if defined(BUILD_WITH_D3D9)
	return ShaderWaterMode != 0 && m_shaderWaterPixelShader[0] != 0 && m_shaderWaterPixelShader[1] != 0 &&
		m_shaderRiverPixelShader[0] != 0 && m_shaderRiverPixelShader[1] != 0 &&
		m_normalTexture != nullptr && TheTerrainRenderObject != nullptr &&
		TheGlobalData->m_showSoftWaterEdge && !TheWaterTransparency->m_additiveBlend && TheWaterTransparency->m_isWater;
#else
	return FALSE;
#endif
}

Bool WaterRenderObjClass::isWaterVisible(PolygonTrigger *pTrig) const
{
	return (m_renderCamera == nullptr) || isWaterVisible(pTrig, m_renderCamera);
}

Bool WaterRenderObjClass::isWaterVisible(PolygonTrigger *pTrig, CameraClass *camera) const
{
	const ICoord3D *first = pTrig->getPoint(0);
	Vector3 minCorner((Real)first->x, (Real)first->y, pTrig->getSurfaceHeight(0));
	Vector3 maxCorner(minCorner);
	for (Int i=1; i<pTrig->getNumPoints(); i++)
	{
		const ICoord3D *point = pTrig->getPoint(i);
		Vector3 corner((Real)point->x, (Real)point->y, pTrig->getSurfaceHeight(i));
		minCorner.Update_Min(corner);
		maxCorner.Update_Max(corner);
	}

	// Feathered and wavy water sits a few units off the polygon's own height.
	const Real swell = TheWaterTransparency->m_shaderWaterSwellHeight;
	minCorner.Z -= 2.0f + swell;
	maxCorner.Z += 4.0f + swell;

	AABoxClass box;
	box.Init_Min_Max(minCorner, maxCorner);
	return CollisionMath::Overlap_Test(camera->Get_Frustum(), box) != CollisionMath::OUTSIDE;
}

// The flat water under the middle of the view sets the mirror plane, or else the flat water nearest it.
Bool WaterRenderObjClass::pickReflectionPlane(CameraClass *camera, Real &planeZ) const
{
	const Matrix3D &transform = camera->Get_Transform();
	const Vector3 eye = transform.Get_Translation();
	const Vector3 forward = -transform.Get_Z_Vector();
	if (forward.Z >= 0.0f)
	{
		return FALSE;
	}

	Bool found = FALSE;
	Real bestDistance = 0.0f;
	for (PolygonTrigger *pTrig=PolygonTrigger::getFirstPolygonTrigger(); pTrig; pTrig = pTrig->getNext())
	{
		Real level;
		if (!pTrig->isWaterArea() || pTrig->getNumPoints() < 3 || !Get_Flat_Water_Level(pTrig, level) ||
			eye.Z <= level + 1.0f || !isWaterVisible(pTrig, camera))
		{
			continue;
		}

		const ICoord3D *first = pTrig->getPoint(0);
		Real minX = (Real)first->x;
		Real maxX = minX;
		Real minY = (Real)first->y;
		Real maxY = minY;
		for (Int i=1; i<pTrig->getNumPoints(); i++)
		{
			const ICoord3D *point = pTrig->getPoint(i);
			minX = min(minX, (Real)point->x);
			maxX = max(maxX, (Real)point->x);
			minY = min(minY, (Real)point->y);
			maxY = max(maxY, (Real)point->y);
		}

		const Real along = (level - eye.Z) / forward.Z;
		const Real hitX = eye.X + forward.X * along;
		const Real hitY = eye.Y + forward.Y * along;
		const Real dx = max(max(minX - hitX, hitX - maxX), 0.0f);
		const Real dy = max(max(minY - hitY, hitY - maxY), 0.0f);
		const Real distance = dx * dx + dy * dy;
		if (!found || distance < bestDistance)
		{
			found = TRUE;
			bestDistance = distance;
			planeZ = level;
		}
	}
	return found;
}

// Integer wave vectors keep a sum of waves tiling. Frequencies bunch towards the low end, headings spread
// about the wind both ways, and amplitude falls as frequency to the given power.
static void Make_Tiling_Waves(UnsignedInt seed, Int count, Real lowest, Real highest, Real spread, Real falloff,
	Real *waveX, Real *waveY, Real *amplitude, Real *phase)
{
	for (Int w=0; w<count; w++)
	{
		Int kx;
		Int ky;
		do
		{
			seed = seed * 1664525 + 1013904223;
			const Real frequency = lowest + (highest - lowest) * powf((Real)(seed >> 8) / 16777216.0f, 2.0f);
			seed = seed * 1664525 + 1013904223;
			const Real turn = ((Real)(seed >> 8) / 16777216.0f - 0.5f) * spread;
			seed = seed * 1664525 + 1013904223;
			const Real heading = 0.6f + turn + (((seed >> 8) & 1) ? PI : 0.0f);
			// Truncating would put many waves on the axes, where they stack into straight lines across the sea.
			kx = REAL_TO_INT(floorf(frequency * cosf(heading) + 0.5f));
			ky = REAL_TO_INT(floorf(frequency * sinf(heading) + 0.5f));
		}
		while (kx == 0 && ky == 0);

		seed = seed * 1664525 + 1013904223;
		waveX[w] = (Real)kx;
		waveY[w] = (Real)ky;
		amplitude[w] = powf((Real)(kx*kx + ky*ky), -0.5f * falloff);
		phase[w] = (Real)(seed >> 8) * (2.0f * PI / 16777216.0f);
	}
}

// A tiling web of caustic lines, 0 to 1, after joltz0r's water turbulence.
static Real Caustic_Texel(Real u, Real v)
{
	const Real px = 2.0f * PI * u;
	const Real py = 2.0f * PI * v;
	Real ix = px;
	Real iy = py;
	Real sum = 1.0f;
	for (Int n=0; n<4; n++)
	{
		const Real t = 3.0f * (1.0f - 3.5f / (Real)(n + 1));
		const Real nextX = px + cosf(t - ix) + sinf(t + iy);
		iy = py + sinf(t - iy) + cosf(t + ix);
		ix = nextX;
		const Real sx = sinf(ix + t) / 1.235f;
		const Real sy = cosf(iy + t) / 1.235f;
		sum += sqrtf(sx * sx * sy * sy / max(sx * sx + sy * sy, 0.000001f));
	}
	const Real line = 1.17f - powf(sum / 4.0f, 1.4f);
	return min(powf(fabsf(line), 8.0f), 1.0f);
}

void WaterRenderObjClass::createNormalTexture()
{
#if defined(BUILD_WITH_D3D9)
	REF_PTR_RELEASE(m_normalTexture);
	m_normalTexture = MSGNEW("TextureClass") TextureClass(NORMAL_TEXTURE_SIZE, NORMAL_TEXTURE_SIZE, WW3D_FORMAT_A8R8G8B8, MIP_LEVELS_ALL, TextureClass::POOL_MANAGED, false, false);
	VramTrackerClass::Set_Label(m_normalTexture->Peek_D3D_Texture(), "water normals");
	if (m_normalTexture->Peek_D3D_Texture() == nullptr)
	{
		REF_PTR_RELEASE(m_normalTexture);
		return;
	}

	// Smooth waves give the height the vertex waves read, and height falls with frequency squared.
	// Sharp-crested ripples in every direction give the slopes, so the sun catches them in small specks.
	Real waveX[NORMAL_WAVE_COUNT];
	Real waveY[NORMAL_WAVE_COUNT];
	Real waveAmplitude[NORMAL_WAVE_COUNT];
	Real wavePhase[NORMAL_WAVE_COUNT];
	Make_Tiling_Waves(0x2545F491, NORMAL_WAVE_COUNT, 2.0f, 24.0f, 1.8f, 2.0f, waveX, waveY, waveAmplitude, wavePhase);
	Real rippleX[NORMAL_RIPPLE_COUNT];
	Real rippleY[NORMAL_RIPPLE_COUNT];
	Real rippleAmplitude[NORMAL_RIPPLE_COUNT];
	Real ripplePhase[NORMAL_RIPPLE_COUNT];
	Make_Tiling_Waves(0x9E3779B9, NORMAL_RIPPLE_COUNT, 3.0f, 36.0f, 3.0f, 1.2f, rippleX, rippleY, rippleAmplitude, ripplePhase);

	// Each wave's sine splits into a row and a column factor, so no pixel calls a trigonometric function.
	const Int size = NORMAL_TEXTURE_SIZE;
	Real *texels = NEW Real[size * size * 3];
	Real *sinU = NEW Real[size];
	Real *cosU = NEW Real[size];
	Real *sinV = NEW Real[size];
	Real *cosV = NEW Real[size];
	for (Int i=0; i<size * size * 3; i++)
	{
		texels[i] = 0.0f;
	}
	for (Int w=0; w<NORMAL_WAVE_COUNT + NORMAL_RIPPLE_COUNT; w++)
	{
		const Bool ripple = w >= NORMAL_WAVE_COUNT;
		const Int index = ripple ? w - NORMAL_WAVE_COUNT : w;
		const Real kx = ripple ? rippleX[index] : waveX[index];
		const Real ky = ripple ? rippleY[index] : waveY[index];
		const Real amplitude = ripple ? rippleAmplitude[index] : waveAmplitude[index];
		const Real phase = ripple ? ripplePhase[index] : wavePhase[index];
		for (Int i=0; i<size; i++)
		{
			const Real along = 2.0f * PI * (Real)i / (Real)size;
			sinU[i] = sinf(kx * along);
			cosU[i] = cosf(kx * along);
			sinV[i] = sinf(ky * along + phase);
			cosV[i] = cosf(ky * along + phase);
		}
		for (Int y=0; y<size; y++)
		{
			for (Int x=0; x<size; x++)
			{
				Real *texel = texels + (y * size + x) * 3;
				const Real sine = sinU[x] * cosV[y] + cosU[x] * sinV[y];
				if (!ripple)
				{
					texel[2] += amplitude * sine;
					continue;
				}
				// A ripple's profile is ((1 + sin) / 2) ^ 3, whose slope is 1.5 ((1 + sin) / 2) ^ 2 cos.
				const Real cosine = cosU[x] * cosV[y] - sinU[x] * sinV[y];
				const Real base = 0.5f + 0.5f * sine;
				const Real slope = amplitude * 1.5f * base * base * cosine;
				texel[0] -= slope * kx;
				texel[1] -= slope * ky;
			}
		}
	}
	delete [] sinU;
	delete [] cosU;
	delete [] sinV;
	delete [] cosV;

	Real slopeSquares = 0.0f;
	Real heightSquares = 0.0f;
	for (Int i=0; i<size * size; i++)
	{
		slopeSquares += texels[i * 3] * texels[i * 3] + texels[i * 3 + 1] * texels[i * 3 + 1];
		heightSquares += texels[i * 3 + 2] * texels[i * 3 + 2];
	}

	// Two and a half deviations fill the texel range.
	const Real slopeScale = 1.0f / (2.5f * sqrtf(slopeSquares / (Real)(size * size)));
	const Real heightScale = 1.0f / (2.5f * sqrtf(heightSquares / (Real)(size * size)));
	for (Int i=0; i<size * size; i++)
	{
		texels[i * 3] = WWMath::Clamp(texels[i * 3] * slopeScale, -1.0f, 1.0f);
		texels[i * 3 + 1] = WWMath::Clamp(texels[i * 3 + 1] * slopeScale, -1.0f, 1.0f);
		texels[i * 3 + 2] = WWMath::Clamp(texels[i * 3 + 2] * heightScale, -1.0f, 1.0f);
	}

	// The ps_3_0 water reads its seabed caustics from the blue channel.
	Real *caustics = NEW Real[size * size];
	for (Int y=0; y<size; y++)
	{
		for (Int x=0; x<size; x++)
		{
			caustics[y * size + x] = Caustic_Texel((Real)x / (Real)size, (Real)y / (Real)size);
		}
	}

	const Int levels = m_normalTexture->Peek_D3D_Texture()->GetLevelCount();
	Int levelSize = size;
	for (Int level=0; level<levels; level++)
	{
		SurfaceClass *surface = m_normalTexture->Get_Surface_Level(level);
		int pitch;
		UnsignedByte *bits = (UnsignedByte *)surface->Lock(&pitch);
		if (bits != nullptr)
		{
			for (Int y=0; y<levelSize; y++)
			{
				UnsignedInt *row = (UnsignedInt *)(bits + y * pitch);
				for (Int x=0; x<levelSize; x++)
				{
					const Real *texel = texels + (y * levelSize + x) * 3;
					const UnsignedInt r = (UnsignedInt)REAL_TO_INT((texel[0] * 0.5f + 0.5f) * 255.0f);
					const UnsignedInt g = (UnsignedInt)REAL_TO_INT((texel[1] * 0.5f + 0.5f) * 255.0f);
					const UnsignedInt a = (UnsignedInt)REAL_TO_INT((texel[2] * 0.5f + 0.5f) * 255.0f);
					const UnsignedInt b = (UnsignedInt)REAL_TO_INT(caustics[y * levelSize + x] * 255.0f);
					row[x] = b | (a << 24) | (r << 16) | (g << 8);
				}
			}
			surface->Unlock();
		}
		REF_PTR_RELEASE(surface);

		// Each smaller level averages 2x2 texels of the one above. Writes never pass the reads.
		if (levelSize > 1)
		{
			const Int half = levelSize / 2;
			for (Int y=0; y<half; y++)
			{
				for (Int x=0; x<half; x++)
				{
					for (Int c=0; c<3; c++)
					{
						const Int src = (2 * y * levelSize + 2 * x) * 3 + c;
						texels[(y * half + x) * 3 + c] = 0.25f * (texels[src] + texels[src + 3] + texels[src + levelSize * 3] + texels[src + levelSize * 3 + 3]);
					}
					const Int causticSrc = 2 * y * levelSize + 2 * x;
					caustics[y * half + x] = 0.25f * (caustics[causticSrc] + caustics[causticSrc + 1] + caustics[causticSrc + levelSize] + caustics[causticSrc + levelSize + 1]);
				}
			}
			levelSize = half;
		}
	}

	delete [] texels;
	delete [] caustics;
	DX8Wrapper::_Upload_Lockable_Texture(m_normalTexture->Peek_D3D_Texture());

	m_normalTexture->Get_Filter().Set_U_Addr_Mode(TextureFilterClass::TEXTURE_ADDRESS_REPEAT);
	m_normalTexture->Get_Filter().Set_V_Addr_Mode(TextureFilterClass::TEXTURE_ADDRESS_REPEAT);
#endif
}

// Mods often blank the old sparkle texture, so the foam draws from its own web of cell edges, clumped by a coarser noise.
void WaterRenderObjClass::createFoamTexture()
{
#if defined(BUILD_WITH_D3D9)
	REF_PTR_RELEASE(m_foamTexture);
	m_foamTexture = MSGNEW("TextureClass") TextureClass(FOAM_TEXTURE_SIZE, FOAM_TEXTURE_SIZE, WW3D_FORMAT_A8R8G8B8, MIP_LEVELS_ALL, TextureClass::POOL_MANAGED, false, false);
	VramTrackerClass::Set_Label(m_foamTexture->Peek_D3D_Texture(), "water foam");
	if (m_foamTexture->Peek_D3D_Texture() == nullptr)
	{
		REF_PTR_RELEASE(m_foamTexture);
		return;
	}

	Real cellX[FOAM_CELLS][FOAM_CELLS];
	Real cellY[FOAM_CELLS][FOAM_CELLS];
	Real clump[FOAM_CLUMPS][FOAM_CLUMPS];
	UnsignedInt seed = 0x5EED1234;
	for (Int j=0; j<FOAM_CELLS; j++)
	{
		for (Int i=0; i<FOAM_CELLS; i++)
		{
			seed = seed * 1664525 + 1013904223;
			cellX[j][i] = (Real)i + (Real)(seed >> 8) / 16777216.0f;
			seed = seed * 1664525 + 1013904223;
			cellY[j][i] = (Real)j + (Real)(seed >> 8) / 16777216.0f;
		}
	}
	for (Int j=0; j<FOAM_CLUMPS; j++)
	{
		for (Int i=0; i<FOAM_CLUMPS; i++)
		{
			seed = seed * 1664525 + 1013904223;
			clump[j][i] = (Real)(seed >> 8) / 16777216.0f;
		}
	}

	// Brightness falls with the gap between the nearest two cell centres, which is zero along the cell walls.
	const Int size = FOAM_TEXTURE_SIZE;
	Real *texels = NEW Real[size * size];
	for (Int y=0; y<size; y++)
	{
		for (Int x=0; x<size; x++)
		{
			const Real px = (Real)x * FOAM_CELLS / (Real)size;
			const Real py = (Real)y * FOAM_CELLS / (Real)size;
			const Int baseX = (Int)px;
			const Int baseY = (Int)py;
			Real nearest = 1000.0f;
			Real second = 1000.0f;
			for (Int oy=-1; oy<=1; oy++)
			{
				for (Int ox=-1; ox<=1; ox++)
				{
					const Int i = (baseX + ox + FOAM_CELLS) % FOAM_CELLS;
					const Int j = (baseY + oy + FOAM_CELLS) % FOAM_CELLS;
					const Real dx = cellX[j][i] + (Real)(baseX + ox - i) - px;
					const Real dy = cellY[j][i] + (Real)(baseY + oy - j) - py;
					const Real distance = sqrtf(dx * dx + dy * dy);
					if (distance < nearest)
					{
						second = nearest;
						nearest = distance;
					}
					else if (distance < second)
					{
						second = distance;
					}
				}
			}
			const Real wall = WWMath::Clamp(1.0f - (second - nearest) / 0.45f, 0.0f, 1.0f);

			const Real cx = (Real)x * FOAM_CLUMPS / (Real)size;
			const Real cy = (Real)y * FOAM_CLUMPS / (Real)size;
			const Int i0 = (Int)cx;
			const Int j0 = (Int)cy;
			const Int i1 = (i0 + 1) % FOAM_CLUMPS;
			const Int j1 = (j0 + 1) % FOAM_CLUMPS;
			Real fx = cx - (Real)i0;
			Real fy = cy - (Real)j0;
			fx = fx * fx * (3.0f - 2.0f * fx);
			fy = fy * fy * (3.0f - 2.0f * fy);
			const Real top = clump[j0][i0] + (clump[j0][i1] - clump[j0][i0]) * fx;
			const Real bottom = clump[j1][i0] + (clump[j1][i1] - clump[j1][i0]) * fx;
			texels[y * size + x] = wall * sqrtf(wall) * (0.3f + 0.7f * (top + (bottom - top) * fy));
		}
	}

	const Int levels = m_foamTexture->Peek_D3D_Texture()->GetLevelCount();
	Int levelSize = size;
	for (Int level=0; level<levels; level++)
	{
		SurfaceClass *surface = m_foamTexture->Get_Surface_Level(level);
		int pitch;
		UnsignedByte *bits = (UnsignedByte *)surface->Lock(&pitch);
		if (bits != nullptr)
		{
			for (Int y=0; y<levelSize; y++)
			{
				UnsignedInt *row = (UnsignedInt *)(bits + y * pitch);
				for (Int x=0; x<levelSize; x++)
				{
					const UnsignedInt grey = (UnsignedInt)REAL_TO_INT(texels[y * levelSize + x] * 255.0f);
					row[x] = 0xff000000 | (grey << 16) | (grey << 8) | grey;
				}
			}
			surface->Unlock();
		}
		REF_PTR_RELEASE(surface);

		// Each smaller level averages 2x2 texels of the one above. Writes never pass the reads.
		if (levelSize > 1)
		{
			const Int half = levelSize / 2;
			for (Int y=0; y<half; y++)
			{
				for (Int x=0; x<half; x++)
				{
					const Int src = 2 * y * levelSize + 2 * x;
					texels[y * half + x] = 0.25f * (texels[src] + texels[src + 1] + texels[src + levelSize] + texels[src + levelSize + 1]);
				}
			}
			levelSize = half;
		}
	}

	delete [] texels;
	DX8Wrapper::_Upload_Lockable_Texture(m_foamTexture->Peek_D3D_Texture());

	m_foamTexture->Get_Filter().Set_U_Addr_Mode(TextureFilterClass::TEXTURE_ADDRESS_REPEAT);
	m_foamTexture->Get_Filter().Set_V_Addr_Mode(TextureFilterClass::TEXTURE_ADDRESS_REPEAT);
#endif
}

void WaterRenderObjClass::updateHeightTexture()
{
#if defined(BUILD_WITH_D3D9)
	WorldHeightMap *map = TheTerrainRenderObject->getMap();
	if (map == nullptr)
	{
		return;
	}
	if (m_heightTexture != nullptr && !m_heightTextureDirty && m_heightTextureMap == map)
	{
		return;
	}

	if (m_heightTextureMap != map)
	{
		REF_PTR_RELEASE(m_heightTexture);
	}

	const Int width = map->getXExtent();
	const Int height = map->getYExtent();
	if (m_heightTexture == nullptr)
	{
		m_heightTexture = MSGNEW("TextureClass") TextureClass(width, height, WW3D_FORMAT_A8R8G8B8, MIP_LEVELS_1, TextureClass::POOL_MANAGED, false, false);
		if (m_heightTexture->Peek_D3D_Texture() == nullptr)
		{
			REF_PTR_RELEASE(m_heightTexture);
			return;
		}
	}

	// A texture padded out to a power of two repeats the map's last row and column.
	SurfaceClass *surface = m_heightTexture->Get_Surface_Level(0);
	SurfaceClass::SurfaceDescription desc;
	surface->Get_Description(desc);
	int pitch;
	UnsignedByte *bits = (UnsignedByte *)surface->Lock(&pitch);
	if (bits != nullptr)
	{
		for (Int j=0; j<(Int)desc.Height; j++)
		{
			UnsignedInt *row = (UnsignedInt *)(bits + j * pitch);
			const Int y = min(j, height - 1);
			for (Int i=0; i<(Int)desc.Width; i++)
			{
				const Int x = min(i, width - 1);
				const UnsignedInt h = map->getHeight(x, y);

				// The normal the vertex lighting takes, from the heights on either side, as updateVB does.
				const Real dx = MAP_HEIGHT_SCALE * ((Int)map->getHeight(min(x + 1, width - 1), y) - (Int)map->getHeight(max(x - 1, 0), y));
				const Real dy = MAP_HEIGHT_SCALE * ((Int)map->getHeight(x, min(y + 1, height - 1)) - (Int)map->getHeight(x, max(y - 1, 0)));
				Vector3 normal(-dx, -dy, 2.0f * MAP_XY_FACTOR);
				normal.Normalize();
				const UnsignedInt nx = (UnsignedInt)WWMath::Clamp(normal.X * 127.5f + 127.5f, 0.0f, 255.0f);
				const UnsignedInt ny = (UnsignedInt)WWMath::Clamp(normal.Y * 127.5f + 127.5f, 0.0f, 255.0f);
				row[i] = ny << 24 | ((h >> 8) & 0xff) << 16 | (h & 0xff) << 8 | nx;
			}
		}
		surface->Unlock();
	}
	REF_PTR_RELEASE(surface);

	m_heightTextureMap = map;
	m_heightTextureDirty = FALSE;
	m_heightTextureVersion++;
	m_seabedCellsStale = TRUE;
#endif
}

TextureClass *WaterRenderObjClass::getTerrainHeightTexture(Vector4 &mapping, Vector4 &decode)
{
	if (TheTerrainRenderObject == nullptr || TheTerrainRenderObject->getMap() == nullptr)
	{
		return nullptr;
	}
	updateHeightTexture();
	if (m_heightTexture == nullptr)
	{
		return nullptr;
	}

	SurfaceClass::SurfaceDescription heightDesc;
	m_heightTexture->Get_Level_Description(heightDesc);
	const Real border = (Real)TheTerrainRenderObject->getMap()->getBorderSizeInline() + 0.5f;
	mapping.Set(1.0f / (MAP_XY_FACTOR * heightDesc.Width), 1.0f / (MAP_XY_FACTOR * heightDesc.Height),
		border / heightDesc.Width, border / heightDesc.Height);
	decode.Set(255.0f * 256.0f * MAP_HEIGHT_SCALE, 255.0f * MAP_HEIGHT_SCALE, 0.0f, 0.0f);
	return m_heightTexture;
}

// The terrain's lighting tint is drawn before the water, so the water scales its own light.
static RGBColor Get_Lighting_Modifier_Scale()
{
	RGBColor mul, add;
	GlobalLightingModifierManager::get().computeCombined(mul, add);
	return mul;
}

// The hex cells' 1 / spacing, weight exponent, shift and twice the tangent of half the widest turn, 170 degrees, as the shaders take them.
static Vector4 Get_Hex_Params()
{
	const Real size = TheWaterTransparency->m_shaderWaterStochasticSize;
	return Vector4((size > 0.0f) ? 1.0f / size : 0.0f, WATER_HEX_SHARPNESS, (size > 0.0f) ? 1.0f : 0.0f, 2.0f * tanf(DEG_TO_RADF(WATER_HEX_TURN)));
}

// Spacing the painted cells take when the water's tiling is off.
#define STOCHASTIC_DEFAULT_SIZE 100.0f

Vector4 WaterRenderObjClass::getStochasticHex()
{
	Vector4 hex = Get_Hex_Params();
	if (hex.X <= 0.0f)
	{
		hex.X = 1.0f / STOCHASTIC_DEFAULT_SIZE;
		hex.Z = 1.0f;
	}
	return hex;
}

TextureClass *WaterRenderObjClass::getSeabedMask(Vector4 &mapping, Vector4 &hex)
{
#if defined(BUILD_WITH_D3D9)
	hex = Get_Hex_Params();
	Vector4 decode;
	if (!TheWaterTransparency->m_shaderWaterStochasticSeabed || hex.X <= 0.0f || !useShaderWater() ||
		getTerrainHeightTexture(mapping, decode) == nullptr)
	{
		return nullptr;
	}
	updateWaterMask();
	updateSeabedCells();
	return (m_waterMaskCells != nullptr) ? m_waterMaskTexture : nullptr;
#else
	(void)mapping;
	(void)hex;
	return nullptr;
#endif
}

Bool WaterRenderObjClass::isSeabedPoint(Int x, Int y) const
{
	if (m_seabedCells == nullptr || x < 0 || y < 0 || x >= m_waterMaskCellsWidth || y >= m_waterMaskCellsHeight)
	{
		return FALSE;
	}
	return m_seabedCells[y * m_waterMaskCellsWidth + x] != 0;
}

// A mask point shades the cells around it, so it counts when the highest water there stands over their lowest corner.
void WaterRenderObjClass::updateSeabedCells()
{
#if defined(BUILD_WITH_D3D9)
	WorldHeightMap *map = TheTerrainRenderObject->getMap();
	if (!m_seabedCellsStale || m_waterMaskCells == nullptr || m_seabedCells == nullptr || map == nullptr)
	{
		return;
	}

	const Int width = m_waterMaskCellsWidth;
	const Int height = m_waterMaskCellsHeight;
	const Int lastX = map->getXExtent() - 1;
	const Int lastY = map->getYExtent() - 1;
	for (Int y=0; y<height; y++)
	{
		for (Int x=0; x<width; x++)
		{
			UnsignedInt level = 0;
			UnsignedInt ground = 0xffffffff;
			for (Int ny=max(y - 1, 0); ny<=min(y + 1, height - 1); ny++)
			{
				for (Int nx=max(x - 1, 0); nx<=min(x + 1, width - 1); nx++)
				{
					level = max(level, (m_waterMaskCells[ny * width + nx] >> 8) & 0xffff);
					ground = min(ground, (UnsignedInt)map->getHeight(min(nx, lastX), min(ny, lastY)));
				}
			}
			const Bool under = m_waterMaskCells[y * width + x] != 0 && ground * MAP_HEIGHT_SCALE < level / 16.0f;
			m_seabedCells[y * width + x] = under ? 1 : 0;
		}
	}
	m_seabedCellsStale = FALSE;
	m_seabedCellsVersion++;
#endif
}

void WaterRenderObjClass::grabRefraction()
{
#if defined(BUILD_WITH_D3D9)
	if (m_refractionTexture != nullptr && m_refractionFrame == WW3D::Get_Frame_Count())
	{
		return;
	}

	// The murk blurs the seabed from the copy's lower mip levels.
	const Bool murky = (m_shaderWaterRichActive || m_shaderWaterSwellActive) && TheWaterTransparency->m_shaderWaterMurk > 0.0f;
	if (W3DShaderManager::copyRenderTarget(m_refractionTexture, nullptr, murky))
	{
		m_refractionFrame = WW3D::Get_Frame_Count();
	}
#endif
}

void WaterRenderObjClass::setupShaderWater(Bool river)
{
#if defined(BUILD_WITH_D3D9)
	updateHeightTexture();

	DX8Wrapper::Set_Shader(shaderWaterShader);
	VertexMaterialClass *vmat=VertexMaterialClass::Get_Preset(VertexMaterialClass::PRELIT_DIFFUSE);
	DX8Wrapper::Set_Material(vmat);
	REF_PTR_RELEASE(vmat);
	m_riverTexture->Get_Filter().Set_Mag_Filter(TextureFilterClass::FILTER_TYPE_BEST);
	m_riverTexture->Get_Filter().Set_Min_Filter(TextureFilterClass::FILTER_TYPE_BEST);
	m_riverTexture->Get_Filter().Set_Mip_Mapping(TextureFilterClass::FILTER_TYPE_BEST);
	DX8Wrapper::Set_Texture(0, m_riverTexture);
	DX8Wrapper::Set_Texture(1, river ? m_riverAlphaEdge : m_whiteTexture);
	DX8Wrapper::Apply_Render_State_Changes();

	IDirect3DDevice8 *device = DX8Wrapper::_Get_D3D_Device8();
	W3DShroud *shroud = TheTerrainRenderObject->getShroud();
	TextureClass *shroudTexture = (shroud != nullptr) ? shroud->getShroudTexture() : nullptr;

	// The shadow map binds through the wrapper, which applies pending state, so it goes first.
	D3DMATRIX worldToShadow;
	Set_D3DMATRIX_Identity(worldToShadow);
	const Bool shadowed = TheW3DShadowMap != nullptr && TheW3DShadowMap->bindWorldReceiver(WATER_SHADOW_STAGE, worldToShadow);
	const Int packed = (TheW3DShadowMap != nullptr && TheW3DShadowMap->getDepthMode() == W3DShadowMap::DEPTH_MODE_PACKED) ? 1 : 0;
	if (!shadowed)
	{
		DX8Wrapper::Set_Texture(WATER_SHADOW_STAGE, nullptr);
		DX8Wrapper::Apply_Render_State_Changes();
	}
	// The water never reads the receiver's cloud switch in z, so the foam's world to texcoord scale rides there.
	Vector4 shadowParams = shadowed ? TheW3DShadowMap->getReceiverParams() : Vector4(1.0f, 0.0f, 0.0f, 1.0f);
	shadowParams.Z = 1.0f / WATER_FOAM_SCALE;
	const Vector4 shadowColor = shadowed ? TheW3DShadowMap->getReceiverColor() : Vector4(1.0f, 1.0f, 1.0f, 1.0f);

	// A <water texture>_nrm.dds replaces the generated waves.
	TextureClass *normalMap = W3DShaderManager::findNormalMap(m_riverTexture);

	// Stages 2 to 7 bar the shadow map. The scene copy on stage 5 is a bare D3D texture.
	TextureClass *stageTextures[6] =
	{
		(normalMap != nullptr) ? normalMap : m_normalTexture,
		(shroudTexture != nullptr) ? shroudTexture : m_whiteTexture,
		m_heightTexture,
		nullptr,
		nullptr,
		findFoamTexture()
	};
	const Bool repeat[6] = { TRUE, FALSE, FALSE, FALSE, FALSE, TRUE };
	// The ps_3_0 builds draw rivers always, and standing water unless the swell takes it. Their murk reads the scene copy's mip levels.
	const Bool rich = m_shaderWaterRichActive || (!river && m_shaderWaterSwellActive);
	const Bool mipmapped[6] = { TRUE, FALSE, FALSE, rich, FALSE, TRUE };
	for (Int i=0; i<6; i++)
	{
		const Int stage = i + 2;
		if (stage == WATER_SHADOW_STAGE)
		{
			continue;
		}
		TextureClass *texture = stageTextures[i];
		if (texture != nullptr && !texture->Is_Initialized())
		{
			texture->Init();
		}
		if (stage == 5)
		{
			device->SetTexture(stage, m_refractionTexture);
		}
		else
		{
			device->SetTexture(stage, (texture != nullptr) ? texture->Peek_D3D_Texture() : nullptr);
		}
		const DWORD address = repeat[i] ? D3DTADDRESS_WRAP : D3DTADDRESS_CLAMP;
		DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_ADDRESSU, address);
		DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_ADDRESSV, address);
		DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
		DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
		DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_MIPFILTER, mipmapped[i] ? D3DTEXF_LINEAR : D3DTEXF_NONE);
		DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_TEXCOORDINDEX, 0);
		DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
	}

	bindSkyboxFaces(rich);

	DX8Wrapper::Set_DX8_Texture_Stage_State(0, D3DTSS_TEXCOORDINDEX, 0);
	DX8Wrapper::Set_DX8_Texture_Stage_State(0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
	DX8Wrapper::Set_DX8_Texture_Stage_State(1, D3DTSS_TEXCOORDINDEX, 1);
	DX8Wrapper::Set_DX8_Texture_Stage_State(1, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);

	// Stages 1 and 2 stay enabled so their texcoords reach TEXCOORD1 and TEXCOORD2.
	for (Int stage=1; stage<3; stage++)
	{
		DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_COLOROP, D3DTOP_SELECTARG2);
		DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_COLORARG2, D3DTA_CURRENT);
		DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_ALPHAOP, D3DTOP_SELECTARG2);
		DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_ALPHAARG2, D3DTA_CURRENT);
	}

	// World position is camera space taken back through the view, on stage 2's texcoords.
	D3DMATRIX view;
	D3DMATRIX projection;
	D3DMATRIX inverseView;
	float det;
	DX8Wrapper::_Get_DX8_Transform(D3DTS_VIEW, view);
	DX8Wrapper::_Get_DX8_Transform(D3DTS_PROJECTION, projection);
	Invert_D3DMATRIX(inverseView, &det, view);
	DX8Wrapper::_Set_DX8_Transform(D3DTS_TEXTURE2, inverseView);
	DX8Wrapper::Set_DX8_Texture_Stage_State(2, D3DTSS_TEXCOORDINDEX, D3DTSS_TCI_CAMERASPACEPOSITION);
	DX8Wrapper::Set_DX8_Texture_Stage_State(2, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_COUNT3);

	// World to scene-copy texcoords: clip space, then the viewport's place in the copy, at texel centres.
	D3DVIEWPORT9 viewport;
	DX8Wrapper::Get_Viewport(viewport);
	D3DSURFACE_DESC copyDesc;
	m_refractionTexture->GetLevelDesc(0, &copyDesc);
	const D3DMATRIX clip = view * projection;
	const Real scaleU = 0.5f * viewport.Width / copyDesc.Width;
	const Real offsetU = (viewport.X + 0.5f * viewport.Width + 0.5f) / copyDesc.Width;
	const Real scaleV = -0.5f * viewport.Height / copyDesc.Height;
	const Real offsetV = (viewport.Y + 0.5f * viewport.Height + 0.5f) / copyDesc.Height;
	float screen[3][4];
	for (Int row=0; row<4; row++)
	{
		screen[0][row] = clip.m[row][0] * scaleU + clip.m[row][3] * offsetU;
		screen[1][row] = clip.m[row][1] * scaleV + clip.m[row][3] * offsetV;
		screen[2][row] = clip.m[row][3];
	}

	// The water clock ticks 0.06 a second.
	const Vector4 camera(inverseView._41, inverseView._42, inverseView._43, m_riverVOrigin / 0.06f);

	const Coord3D &lightPos = TheGlobalData->m_terrainLightPos[0];
	Vector3 toSun(-lightPos.x, -lightPos.y, -lightPos.z);
	toSun.Normalize();

	// The virtual sun keeps the real one's height but sits ahead of the camera, where clip-space w grows.
	const Real forwardLength = sqrtf(clip.m[0][3] * clip.m[0][3] + clip.m[1][3] * clip.m[1][3]);
	if (TheWaterTransparency->m_shaderWaterVirtualSun && forwardLength > 0.001f)
	{
		const Real sunCos = sqrtf(max(1.0f - toSun.Z * toSun.Z, 0.0f));
		toSun.Set(clip.m[0][3] / forwardLength * sunCos, clip.m[1][3] / forwardLength * sunCos, toSun.Z);
	}
	const Vector4 sunDirection(toSun.X, toSun.Y, toSun.Z, 256.0f / max(TheWaterTransparency->m_shaderWaterSpecularSpread, 0.1f));
	// The map's whole light colours the glint, sparkles and skybox, since some maps light mostly by ambient and tint a dim sun.
	const RGBColor &sunDiffuse = TheGlobalData->m_terrainDiffuse[0];
	const RGBColor &ambient = TheGlobalData->m_terrainAmbient[0];
	const RGBColor lightScale = Get_Lighting_Modifier_Scale();
	const Vector3 sceneLight(WWMath::Clamp((ambient.red + sunDiffuse.red) * lightScale.red), WWMath::Clamp((ambient.green + sunDiffuse.green) * lightScale.green), WWMath::Clamp((ambient.blue + sunDiffuse.blue) * lightScale.blue));
	const Real specular = TheWaterTransparency->m_shaderWaterSpecular;
	const Vector4 sunColor(sceneLight.X * specular, sceneLight.Y * specular, sceneLight.Z * specular, WATER_FOAM_REACH);
	// Their gentler Fresnel curve reflects more at the same strength, so the strength comes down to match.
	const Vector4 skyTint(sceneLight.X, sceneLight.Y, sceneLight.Z, TheWaterTransparency->m_shaderWaterReflection * (rich ? 0.733f : 1.0f));

	Vector4 heightMapping(0.0f, 0.0f, 0.0f, 0.0f);
	if (m_heightTexture != nullptr)
	{
		SurfaceClass::SurfaceDescription heightDesc;
		m_heightTexture->Get_Level_Description(heightDesc);
		const Real border = (Real)TheTerrainRenderObject->getMap()->getBorderSizeInline() + 0.5f;
		heightMapping.Set(1.0f / (MAP_XY_FACTOR * heightDesc.Width), 1.0f / (MAP_XY_FACTOR * heightDesc.Height),
			border / heightDesc.Width, border / heightDesc.Height);
	}

	const Real waveScale = max(TheWaterTransparency->m_shaderWaterWaveScale, 1.0f);
	const Vector4 heightDecode(255.0f * 256.0f * MAP_HEIGHT_SCALE, 255.0f * MAP_HEIGHT_SCALE, 1.0f / waveScale, TheWaterTransparency->m_shaderWaterWaveStrength);

	// Reaches 95% of the deep opacity where the legacy linear ramp reached all of it.
	const Real deepOpacity = (TheWaterTransparency->m_shaderWaterOpacity > 0.0f) ? TheWaterTransparency->m_shaderWaterOpacity : TheWaterTransparency->m_minWaterOpacity;
	const Real clearDepth = max(TheWaterTransparency->m_transparentWaterDepth * TheWaterTransparency->m_shaderWaterClarity * deepOpacity, 0.01f);
	const Real foamDepth = TheWaterTransparency->m_shaderWaterFoamDepth;
	const Vector4 waterParams(3.0f / clearDepth, deepOpacity, (foamDepth > 0.01f) ? 1.0f / foamDepth : 10000.0f, TheWaterTransparency->m_shaderWaterRefraction);
	// The ps_3_0 water is far clearer and loses red much sooner, which turns the shallows turquoise.
	const Vector4 absorption(rich ? 0.114f : 1.5f, rich ? 0.0333f : 1.0f, rich ? 0.0267f : 0.8f, shadowed ? 1.0f : 0.0f);

	Vector4 shroudMapping(0.0f, 0.0f, 0.0f, 0.0f);
	if (shroud != nullptr)
	{
		const Real cellWidth = shroud->getCellWidth();
		const Real cellHeight = shroud->getCellHeight();
		const Real scaleX = 1.0f / (cellWidth * shroud->getTextureWidth());
		const Real scaleY = 1.0f / (cellHeight * shroud->getTextureHeight());
		shroudMapping.Set(scaleX, scaleY, (cellWidth - (Real)shroud->getDrawOriginX()) * scaleX, (cellHeight - (Real)shroud->getDrawOriginY()) * scaleY);
	}

	float shadowColumns[4][4];
	for (Int column=0; column<4; column++)
	{
		for (Int row=0; row<4; row++)
		{
			shadowColumns[column][row] = worldToShadow.m[row][column];
		}
	}

	// c0 and c4 are the shadow receiver's, where shadowreceive.hlsli reads them.
	DX8Wrapper::Set_Pixel_Shader_Constant(0, &shadowParams, 1);
	DX8Wrapper::Set_Pixel_Shader_Constant(1, screen, 3);
	DX8Wrapper::Set_Pixel_Shader_Constant(4, &shadowColor, 1);
	DX8Wrapper::Set_Pixel_Shader_Constant(5, &camera, 1);
	DX8Wrapper::Set_Pixel_Shader_Constant(6, &sunDirection, 1);
	DX8Wrapper::Set_Pixel_Shader_Constant(7, &sunColor, 1);
	DX8Wrapper::Set_Pixel_Shader_Constant(8, &skyTint, 1);
	DX8Wrapper::Set_Pixel_Shader_Constant(9, &heightMapping, 1);
	DX8Wrapper::Set_Pixel_Shader_Constant(10, &heightDecode, 1);
	DX8Wrapper::Set_Pixel_Shader_Constant(11, &waterParams, 1);
	DX8Wrapper::Set_Pixel_Shader_Constant(12, &absorption, 1);
	DX8Wrapper::Set_Pixel_Shader_Constant(13, &shroudMapping, 1);
	DX8Wrapper::Set_Pixel_Shader_Constant(14, shadowColumns, 4);

	// The mirror belongs to one camera and frame, and water drawn for any other gets the skybox alone.
	const Bool mirrored = m_reflectionTexture != nullptr && m_reflectionSource == m_renderCamera && m_reflectionFrame == WW3D::Get_Frame_Count();
	// Without a mirror the plane sits far below all water, so no pixel is on it, and w carries the foam strength.
	const Real foamStrength = max(TheWaterTransparency->m_shaderWaterFoamStrength, 0.0f);
	Vector4 planar(-100000.0f, 1.0f, 0.0f, foamStrength);
	Vector4 planarMapping(0.0f, 0.0f, 0.0f, 0.0f);
	if (mirrored)
	{
		// The mirror is a scaled-down copy of the scene, so only the texel centre moves.
		D3DSURFACE_DESC reflectionDesc;
		m_reflectionTexture->GetLevelDesc(0, &reflectionDesc);
		planar.Set(m_reflectionPlaneZ, 1.0f / WATER_PLANAR_FADE, TheWaterTransparency->m_shaderWaterPlanarDistortion, foamStrength);
		planarMapping.Set(0.5f / reflectionDesc.Width - 0.5f / copyDesc.Width, 0.5f / reflectionDesc.Height - 0.5f / copyDesc.Height,
			TheWaterTransparency->m_shaderWaterSwellHeight + 1.0f, TheWaterTransparency->m_shaderWaterPlanarStrength);
	}
	device->SetTexture(WATER_REFLECTION_SAMPLER, mirrored ? m_reflectionTexture : m_whiteTexture->Peek_D3D_Texture());
	device->SetSamplerState(WATER_REFLECTION_SAMPLER, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
	device->SetSamplerState(WATER_REFLECTION_SAMPLER, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
	device->SetSamplerState(WATER_REFLECTION_SAMPLER, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
	device->SetSamplerState(WATER_REFLECTION_SAMPLER, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
	device->SetSamplerState(WATER_REFLECTION_SAMPLER, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
	DX8Wrapper::Set_Pixel_Shader_Constant(18, &planar, 1);
	DX8Wrapper::Set_Pixel_Shader_Constant(19, &planarMapping, 1);

	// TransparentWaterDepth sets the soft edge's width, 0 turns it off as for the legacy water, and the hex tiling shares its constant.
	const Real softEdgeDepth = TheWaterTransparency->m_transparentWaterDepth;
	const Vector4 hex = Get_Hex_Params();
	const Vector4 surface((softEdgeDepth > 0.0f) ? 1.0f / softEdgeDepth : 10000.0f, hex.X, hex.Y, hex.Z);
	DX8Wrapper::Set_Pixel_Shader_Constant(21, &surface, 1);

	// The ps_3_0 water's colours, caustics, texture pattern, wave shading and sparkles. A negative colour takes the lagoon's.
	const RGBColor &deepColor = TheWaterTransparency->m_shaderWaterDeepColor;
	const RGBColor &shallowColor = TheWaterTransparency->m_shaderWaterShallowColor;
	const Real sparkle = max(TheWaterTransparency->m_shaderWaterSparkle, 0.0f);
	const Bool deepSet = deepColor.red >= 0.0f;
	const Bool shallowSet = shallowColor.red >= 0.0f;
	// Only the generated wave texture holds caustics; a normal map's blue channel holds its own data.
	const Vector4 richDeep(deepSet ? deepColor.red : 7.0f / 255.0f, deepSet ? deepColor.green : 62.0f / 255.0f, deepSet ? deepColor.blue : 107.0f / 255.0f,
		(normalMap != nullptr) ? 0.0f : max(TheWaterTransparency->m_shaderWaterCaustics, 0.0f) * WATER_CAUSTIC_CONTRAST);
	const Vector4 richShallow(shallowSet ? shallowColor.red : 30.0f / 255.0f, shallowSet ? shallowColor.green : 199.0f / 255.0f, shallowSet ? shallowColor.blue : 192.0f / 255.0f,
		WATER_FRESNEL_EXPONENT);
	const Vector4 waveShading(max(TheWaterTransparency->m_shaderWaterWaveShading, 0.0f) * 4.5f, max(TheWaterTransparency->m_shaderWaterCrestGlow, 0.0f),
		max(TheWaterTransparency->m_shaderWaterWhitecaps, 0.0f), WWMath::Clamp(TheWaterTransparency->m_shaderWaterTextureTint));

	// The wind waves, each 1.27 times shorter and 0.73 the height of the one before, heading within the spread of the wind.
	// Short waves travel slower than long ones, so each phase comes off the water clock on its own, in double precision.
	if (rich)
	{
		Vector4 waves[2 * WATER_WIND_WAVES + 3];
		const Real firstFrequency = 2.0f * PI / (WATER_WIND_LONGEST * waveScale);
		const Real heightTotal = (1.0f - powf(0.73f, (Real)WATER_WIND_WAVES)) / (1.0f - 0.73f);
		const double seconds = (double)m_riverVOrigin / 0.06;
		Real frequency = firstFrequency;
		Real amplitude = 1.0f;
		for (Int i=0; i<WATER_WIND_WAVES; i++)
		{
			const Real heading = DEG_TO_RADF(WATER_WIND_HEADING) + sinf((Real)i * 2.3999f + 0.6f) * WATER_WIND_SPREAD;
			const Real phase = (Real)fmod((double)i * 1.7 - seconds * sqrt((double)(WATER_WIND_GRAVITY * frequency)), 2.0 * PI);
			waves[2 * i].Set(cosf(heading) * frequency, sinf(heading) * frequency, phase, amplitude / heightTotal);
			// Every wave strays the same distance by its own mix of the two slow fields. A longer stray turns the long waves back.
			const Real stray = WATER_WIND_STRAY * frequency / firstFrequency;
			const Real mix = (Real)i * 2.4f + 0.5f;
			waves[2 * i + 1].Set(frequency / 0.7f, amplitude * WATER_WIND_CHOP * 0.84f / (firstFrequency * frequency), cosf(mix) * stray, sinf(mix) * stray);
			frequency *= 1.27f;
			amplitude *= 0.73f;
		}
		// A map without flat standing water has no deepest point, and keeps the fixed blend.
		const Real deepestWater = TheWaterTransparency->m_shaderWaterFullDepthColor ? getDeepestWater() : 0.0f;
		// Height follows the scale, so the scale leaves the waves' steepness alone.
		const Vector4 windShape(max(TheWaterTransparency->m_shaderWaterWaveStrength, 0.0f) * WATER_WIND_HEIGHT * waveScale,
			TheWaterTransparency->m_shaderWaterTextureTintBrightness ? 1.0f : 0.0f,
			(deepestWater > 0.0f) ? 1.0f : 0.0f, (deepestWater > 0.0f) ? 1.0f / deepestWater : 0.0f);
		DX8Wrapper::Set_Pixel_Shader_Constant(33, &richShallow, 1);
		DX8Wrapper::Set_Pixel_Shader_Constant(34, &windShape, 1);
		// The slow fields are a few of the longest wave's lengths across and drift over minutes.
		const Real fieldFrequency = 0.3f * firstFrequency;
		const Real fieldPhaseA = (Real)fmod(seconds * 0.05, 2.0 * PI);
		const Real fieldPhaseB = (Real)fmod(seconds * 0.037, 2.0 * PI);
		waves[2 * WATER_WIND_WAVES].Set(0.80f * fieldFrequency, 0.60f * fieldFrequency, -0.765f * fieldFrequency, 1.513f * fieldFrequency);
		waves[2 * WATER_WIND_WAVES + 1].Set(0.364f * fieldFrequency, -1.248f * fieldFrequency, 0.76f * fieldFrequency, 0.248f * fieldFrequency);
		waves[2 * WATER_WIND_WAVES + 2].Set(fieldPhaseA, fieldPhaseB, -fieldPhaseA, 1.7f - fieldPhaseB);
		DX8Wrapper::Set_Pixel_Shader_Constant(35, waves, 2 * WATER_WIND_WAVES + 3);

		// The averages of the wave, water and foam textures, then of the sky faces summed, since the sky only gives its hue.
		Vector4 means[4];
		means[0] = Get_Texture_Mean((stageTextures[0] != nullptr) ? stageTextures[0]->Peek_D3D_Texture() : nullptr);
		means[1] = Get_Texture_Mean(m_riverTexture->Peek_D3D_Texture());
		means[2] = Get_Texture_Mean((stageTextures[5] != nullptr) ? stageTextures[5]->Peek_D3D_Texture() : nullptr);
		means[3].Set(0.0f, 0.0f, 0.0f, 0.0f);
		for (Int face=0; face<SKYBOX_FACE_COUNT; face++)
		{
			TextureClass *texture = peekSkyboxFace(face);
			means[3] += Get_Texture_Mean((texture != nullptr) ? texture->Peek_D3D_Texture() : m_whiteTexture->Peek_D3D_Texture());
		}
		DX8Wrapper::Set_Pixel_Shader_Constant(62, means, 4);
	}
	const Vector4 sparkleColor(sceneLight.X * sparkle, sceneLight.Y * sparkle, sceneLight.Z * sparkle, WATER_SPARKLE_POWER);
	const Vector4 richParams(TheWaterTransparency->m_shaderWaterZoomCompensation ? 1.0f / WATER_ZOOM_REFERENCE : 0.0f, WWMath::Clamp(TheWaterTransparency->m_shaderWaterTexturePattern),
		TheWaterTransparency->m_shaderWaterClearReflections ? 1.0f : 0.0f, TheWaterTransparency->m_shaderWaterSoftShadows ? 1.0f : 0.0f);
	DX8Wrapper::Set_Pixel_Shader_Constant(26, &richDeep, 1);
	DX8Wrapper::Set_Pixel_Shader_Constant(27, &waveShading, 1);
	DX8Wrapper::Set_Pixel_Shader_Constant(28, &sparkleColor, 1);
	DX8Wrapper::Set_Pixel_Shader_Constant(29, &richParams, 1);

	// The shoreline foam lines follow the foam's strength, and a foam depth of 0 turns them off with the rest.
	// The surge key sets how often a line rolls in, 0.11 times a second at its default.
	const Bool shoreFoam = TheGlobalData->m_shorelineFoam && foamDepth > 0.01f;
	const Vector4 shoreFoamParams(shoreFoam ? min(foamStrength * 6.0f, 1.0f) : 0.0f, 1.0f / max(TheWaterTransparency->m_shaderWaterShoreFoamDepth, 0.1f),
		WWMath::Clamp(TheWaterTransparency->m_shaderWaterShoreFoamSurge, 0.0f, 0.9f) * 0.275f, 0.0f);
	DX8Wrapper::Set_Pixel_Shader_Constant(32, &shoreFoamParams, 1);

	// What enclosed water keeps of the open water's waves and swell, and the murk. Openness is 1 everywhere with the measure off.
	const Real calm = WWMath::Clamp(TheWaterTransparency->m_shaderWaterEnclosedCalm);
	const Vector4 enclosed(1.0f - 0.6f * calm, max(TheWaterTransparency->m_shaderWaterMurk, 0.0f), 1.0f - 0.8f * calm, 0.0f);
	DX8Wrapper::Set_Pixel_Shader_Constant(30, &enclosed, 1);

	// Standing water reads the scene's depth on stage 1 where the edge texture would be, and the white texture passes every test.
	if (!river)
	{
		IDirect3DTexture8 *depthTexture = DX8Wrapper::Peek_Scene_Depth_Texture();
		IDirect3DSurface8 *boundDepth = nullptr;
		Bool sceneDepth = FALSE;
		if (depthTexture != nullptr && projection._34 != 0.0f && SUCCEEDED(device->GetDepthStencilSurface(&boundDepth)) && boundDepth != nullptr)
		{
			D3DSURFACE_DESC depthDesc;
			depthTexture->GetLevelDesc(0, &depthDesc);
			const DWORD depthWrites = DX8Wrapper::Get_Device_Render_State(D3DRS_ZWRITEENABLE);
			sceneDepth = boundDepth == DX8Wrapper::Peek_Scene_Depth_Surface() && depthWrites == FALSE &&
				depthDesc.Width == copyDesc.Width && depthDesc.Height == copyDesc.Height;
			boundDepth->Release();
		}
		if (sceneDepth)
		{
			device->SetTexture(1, depthTexture);
			DX8Wrapper::Set_DX8_Texture_Stage_State(1, D3DTSS_MINFILTER, D3DTEXF_POINT);
			DX8Wrapper::Set_DX8_Texture_Stage_State(1, D3DTSS_MAGFILTER, D3DTEXF_POINT);
			DX8Wrapper::Set_DX8_Texture_Stage_State(1, D3DTSS_MIPFILTER, D3DTEXF_NONE);
			DX8Wrapper::Set_DX8_Texture_Stage_State(1, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
			DX8Wrapper::Set_DX8_Texture_Stage_State(1, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
		}

		// Stored depth is z over w, which a perspective projection makes a + b / w.
		const Vector4 depthMapping(sceneDepth ? projection._33 / projection._34 : 0.0f, sceneDepth ? projection._43 : 0.0f, hex.W, 0.0f);
		DX8Wrapper::Set_Pixel_Shader_Constant(25, &depthMapping, 1);
	}

	if (!river && m_shaderWaterSwellActive && m_drawingRadial)
	{
		setupSwell(clip);
		device->SetTexture(WATER_MASK_SAMPLER, m_waterMaskTexture->Peek_D3D_Texture());
		// Past the map edge the mask reads empty, or water touching the edge would run to the horizon.
		device->SetSamplerState(WATER_MASK_SAMPLER, D3DSAMP_ADDRESSU, D3DTADDRESS_BORDER);
		device->SetSamplerState(WATER_MASK_SAMPLER, D3DSAMP_ADDRESSV, D3DTADDRESS_BORDER);
		device->SetSamplerState(WATER_MASK_SAMPLER, D3DSAMP_BORDERCOLOR, 0);
		device->SetSamplerState(WATER_MASK_SAMPLER, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
		device->SetSamplerState(WATER_MASK_SAMPLER, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
		device->SetSamplerState(WATER_MASK_SAMPLER, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
		const Vector4 radialPlane(m_radialMaskLevel, 0.0f, 0.0f, 0.0f);
		DX8Wrapper::Set_Pixel_Shader_Constant(20, &radialPlane, 1);
		DX8Wrapper::Set_Pixel_Shader(m_shaderWaterRadialPixelShader[packed]);
	}
	else if (!river && m_shaderWaterSwellActive)
	{
		setupSwell(clip);
		DX8Wrapper::Set_Pixel_Shader(m_shaderWaterSwellPixelShader[packed]);
	}
	else if (m_shaderWaterRichActive)
	{
		float clipColumns[4][4];
		for (Int column=0; column<4; column++)
		{
			for (Int row=0; row<4; row++)
			{
				clipColumns[column][row] = clip.m[row][column];
			}
		}
		DX8Wrapper::Set_Vertex_Shader_Constant(0, clipColumns, 4);
		setupOpenWater(river);
		DX8Wrapper::Bind_Vertex_Shader(Peek_D3D9_Vertex_Shader(m_shaderWaterFlatVertexShader));
		DX8Wrapper::Set_Pixel_Shader(river ? m_shaderRiverRichPixelShader[packed] : m_shaderWaterRichPixelShader[packed]);
	}
	else
	{
		DX8Wrapper::Set_Pixel_Shader(river ? m_shaderRiverPixelShader[packed] : m_shaderWaterPixelShader[packed]);
	}
#endif
}

void WaterRenderObjClass::setupSwell(const D3DMATRIX &clip)
{
#if defined(BUILD_WITH_D3D9)
	IDirect3DDevice8 *device = DX8Wrapper::_Get_D3D_Device8();
	TextureClass *swellTexture = findSwellTexture();
	if (!swellTexture->Is_Initialized())
	{
		swellTexture->Init();
	}
	device->SetTexture(D3DVERTEXTEXTURESAMPLER0, swellTexture->Peek_D3D_Texture());
	device->SetSamplerState(D3DVERTEXTEXTURESAMPLER0, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
	device->SetSamplerState(D3DVERTEXTEXTURESAMPLER0, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
	device->SetSamplerState(D3DVERTEXTEXTURESAMPLER0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
	device->SetSamplerState(D3DVERTEXTEXTURESAMPLER0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
	device->SetSamplerState(D3DVERTEXTEXTURESAMPLER0, D3DSAMP_MIPFILTER, D3DTEXF_LINEAR);

	// The swell shoals over the terrain, so its troughs never sink below a shallow seabed.
	Vector4 groundMapping(0.0f, 0.0f, 0.0f, 0.0f);
	Vector4 groundDecode(0.0f, 0.0f, 0.0f, 0.0f);
	TextureClass *groundTexture = getTerrainHeightTexture(groundMapping, groundDecode);
	groundDecode.Z = (groundTexture != nullptr) ? 1.0f : 0.0f;
	device->SetTexture(D3DVERTEXTEXTURESAMPLER1, (groundTexture != nullptr) ? groundTexture->Peek_D3D_Texture() : nullptr);
	device->SetSamplerState(D3DVERTEXTEXTURESAMPLER1, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
	device->SetSamplerState(D3DVERTEXTEXTURESAMPLER1, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
	device->SetSamplerState(D3DVERTEXTEXTURESAMPLER1, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
	device->SetSamplerState(D3DVERTEXTEXTURESAMPLER1, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
	device->SetSamplerState(D3DVERTEXTEXTURESAMPLER1, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
	DX8Wrapper::Set_Vertex_Shader_Constant(13, &groundMapping, 1);
	DX8Wrapper::Set_Vertex_Shader_Constant(14, &groundDecode, 1);
	setupOpenWater(FALSE);

	float clipColumns[4][4];
	for (Int column=0; column<4; column++)
	{
		for (Int row=0; row<4; row++)
		{
			clipColumns[column][row] = clip.m[row][column];
		}
	}

	// A mip level with about one texel per grid step keeps the swell from shimmering.
	D3DSURFACE_DESC swellDesc;
	swellTexture->Peek_D3D_Texture()->GetLevelDesc(0, &swellDesc);
	const Real swellScale = max(TheWaterTransparency->m_shaderWaterSwellScale, 1.0f);
	const Real step = SWELL_CELL_SIZE * 0.5f;
	const Real texelsPerStep = swellDesc.Width * step / swellScale;
	const Real mipLevel = (texelsPerStep > 1.0f) ? logf(texelsPerStep) / logf(2.0f) : 0.0f;

	// The water clock ticks one unit a second, and the swell drifts across the diagonal at its speed.
	const Real time = m_riverVOrigin / 0.06f;
	const Real drift = time * TheWaterTransparency->m_shaderWaterSwellSpeed / swellScale;
	const Vector4 swell(1.0f / swellScale, TheWaterTransparency->m_shaderWaterSwellHeight, drift * 0.848f, drift * 0.530f);
	const Vector4 swellSample(0.0f, mipLevel, 0.0f, 0.0f);

	// A decoded _hgt texture holds height in every channel, and the generated one holds it in alpha.
	const Vector4 swellChannel = (swellTexture == m_swellTexture) ? Vector4(0.0f, 1.0f, 0.0f, 0.0f) : Vector4(0.0f, 0.0f, 0.0f, 1.0f);

	DX8Wrapper::Set_Vertex_Shader_Constant(0, clipColumns, 4);
	DX8Wrapper::Set_Vertex_Shader_Constant(4, &swell, 1);
	DX8Wrapper::Set_Vertex_Shader_Constant(5, &swellSample, 1);
	DX8Wrapper::Set_Vertex_Shader_Constant(6, &swellChannel, 1);

	// The pixel shader reads the swell again at fixed world points, one texel apart for the slope.
	device->SetTexture(WATER_SWELL_SAMPLER, swellTexture->Peek_D3D_Texture());
	device->SetSamplerState(WATER_SWELL_SAMPLER, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
	device->SetSamplerState(WATER_SWELL_SAMPLER, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
	device->SetSamplerState(WATER_SWELL_SAMPLER, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
	device->SetSamplerState(WATER_SWELL_SAMPLER, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
	device->SetSamplerState(WATER_SWELL_SAMPLER, D3DSAMP_MIPFILTER, D3DTEXF_LINEAR);
	const Vector4 swellStep(swellScale / (Real)swellDesc.Width, 0.0f, 0.0f, 0.0f);
	DX8Wrapper::Set_Pixel_Shader_Constant(22, &swell, 1);
	DX8Wrapper::Set_Pixel_Shader_Constant(23, &swellChannel, 1);
	DX8Wrapper::Set_Pixel_Shader_Constant(24, &swellStep, 1);

	if (m_drawingRadial)
	{
		// drawRadialWater sets the eye and each level's placement. The texcoords and colour match drawTrapezoidWater's.
		const Vector4 wobble(1.0f / 150.0f, 0.02f * cosf(11.0f * m_riverVOrigin), 0.02f * cosf(5.0f * m_riverVOrigin), 25.0f * m_riverVOrigin);
		const Vector4 wobbleRate(PI / (4.0f * MAP_XY_FACTOR), 0.0f, 0.0f, 0.0f);
		const UnsignedInt diffuse = (UnsignedInt)standingWaterDiffuse();
		const Vector4 color(((diffuse >> 16) & 0xff) / 255.0f, ((diffuse >> 8) & 0xff) / 255.0f, (diffuse & 0xff) / 255.0f, (diffuse >> 24) / 255.0f);
		DX8Wrapper::Set_Vertex_Shader_Constant(8, &wobble, 1);
		DX8Wrapper::Set_Vertex_Shader_Constant(9, &wobbleRate, 1);
		DX8Wrapper::Set_Vertex_Shader_Constant(10, &color, 1);
		DX8Wrapper::Bind_Vertex_Shader(Peek_D3D9_Vertex_Shader(m_shaderWaterRadialVertexShader));
		return;
	}

	// The fixed-function vertex format stays bound and feeds the shader's inputs.
	DX8Wrapper::Bind_Vertex_Shader(Peek_D3D9_Vertex_Shader(m_shaderWaterSwellVertexShader));
#endif
}

// The skybox mesh lists its textures north, east, south, west and top, as new_skybox.w3d does.
TextureClass *WaterRenderObjClass::peekSkyboxFace(Int face)
{
	if (m_skyBox == nullptr || m_skyBox->Class_ID() != RenderObjClass::CLASSID_MESH)
	{
		return nullptr;
	}
	MaterialInfoClass *material = ((MeshClass *)m_skyBox)->Get_Material_Info();
	TextureClass *texture = (material != nullptr && face < material->Texture_Count()) ? material->Peek_Texture(face) : nullptr;
	REF_PTR_RELEASE(material);
	return texture;
}

// The skybox faces sit past the fixed-function stages, on samplers only a pixel shader reads.
void WaterRenderObjClass::bindSkyboxFaces(Bool mipmapped)
{
#if defined(BUILD_WITH_D3D9)
	IDirect3DDevice8 *device = DX8Wrapper::_Get_D3D_Device8();
	for (Int face=0; face<SKYBOX_FACE_COUNT; face++)
	{
		TextureClass *texture = peekSkyboxFace(face);
		if (texture != nullptr && !texture->Is_Initialized())
		{
			texture->Init();
		}
		const DWORD sampler = WATER_SKYBOX_SAMPLER + face;
		device->SetTexture(sampler, (texture != nullptr) ? texture->Peek_D3D_Texture() : m_whiteTexture->Peek_D3D_Texture());
		device->SetSamplerState(sampler, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
		device->SetSamplerState(sampler, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
		device->SetSamplerState(sampler, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
		device->SetSamplerState(sampler, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
		device->SetSamplerState(sampler, D3DSAMP_MIPFILTER, mipmapped ? D3DTEXF_LINEAR : D3DTEXF_NONE);
	}
#endif
}

TextureClass *WaterRenderObjClass::findSwellTexture()
{
#if defined(BUILD_WITH_D3D9)
	// Looks for <water texture>_hgt.dds once per water texture.
	if (m_swellSource != m_riverTexture)
	{
		REF_PTR_RELEASE(m_swellTexture);
		m_swellSource = m_riverTexture;

		StringClass name(m_riverTexture->Get_Texture_Name());
		const char *dot = strrchr(name.Peek_Buffer(), '.');
		if (dot != nullptr)
		{
			const Int start = (Int)(dot - name.Peek_Buffer());
			name.Erase(start, name.Get_Length() - start);
		}
		if (!name.Is_Empty())
		{
			name += "_hgt.dds";
			m_swellTexture = Load_Swell_Texture(name.Peek_Buffer());
		}
	}
	return (m_swellTexture != nullptr) ? m_swellTexture : m_normalTexture;
#else
	return m_normalTexture;
#endif
}

// Looks for <water texture>_foam.dds, then WaterFoam.dds for every water texture, once per water texture.
TextureClass *WaterRenderObjClass::findFoamTexture()
{
#if defined(BUILD_WITH_D3D9)
	if (m_foamSource != m_riverTexture)
	{
		REF_PTR_RELEASE(m_foamFile);
		m_foamSource = m_riverTexture;

		StringClass own(m_riverTexture->Get_Texture_Name());
		const char *dot = strrchr(own.Peek_Buffer(), '.');
		if (dot != nullptr)
		{
			const Int start = (Int)(dot - own.Peek_Buffer());
			own.Erase(start, own.Get_Length() - start);
		}
		own += "_foam.dds";

		// A missing file would load as the missing-texture placeholder, so each is checked first.
		const char *names[2] = { own.Peek_Buffer(), "WaterFoam.dds" };
		for (Int i=0; i<2 && m_foamFile == nullptr; i++)
		{
			file_auto_ptr file(_TheFileFactory, names[i]);
			if (file->Is_Available())
			{
				m_foamFile = WW3DAssetManager::Get_Instance()->Get_Texture(names[i]);
			}
		}
	}
	if (m_foamFile != nullptr)
	{
		return m_foamFile;
	}
#endif
	return (m_foamTexture != nullptr) ? m_foamTexture : m_waterSparklesTexture;
}

void WaterRenderObjClass::cleanupShaderWater()
{
#if defined(BUILD_WITH_D3D9)
	DX8Wrapper::Set_Pixel_Shader(0);
	IDirect3DDevice8 *device = DX8Wrapper::_Get_D3D_Device8();
	if (m_shaderWaterSwellActive || m_shaderWaterRichActive)
	{
		DX8Wrapper::Bind_Vertex_Shader(nullptr);
		device->SetTexture(D3DVERTEXTEXTURESAMPLER0, nullptr);
		device->SetTexture(D3DVERTEXTEXTURESAMPLER1, nullptr);
		device->SetTexture(D3DVERTEXTEXTURESAMPLER2, nullptr);
	}
	for (Int face=0; face<SKYBOX_FACE_COUNT; face++)
	{
		device->SetTexture(WATER_SKYBOX_SAMPLER + face, nullptr);
	}
	device->SetTexture(WATER_REFLECTION_SAMPLER, nullptr);
	device->SetTexture(WATER_MASK_SAMPLER, nullptr);
	device->SetTexture(WATER_SWELL_SAMPLER, nullptr);
	DX8Wrapper::Set_Texture(WATER_SHADOW_STAGE, nullptr);

	// The scene depth went onto stage 1 behind the wrapper's back, so both forget it.
	device->SetTexture(1, nullptr);
	DX8Wrapper::Set_Texture(1, nullptr);
	for (Int stage=2; stage<8; stage++)
	{
		device->SetTexture(stage, nullptr);
		DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_TEXCOORDINDEX, stage);
		DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
	}
	DX8Wrapper::Set_DX8_Texture_Stage_State(2, D3DTSS_COLOROP, D3DTOP_DISABLE);
	DX8Wrapper::Set_DX8_Texture_Stage_State(2, D3DTSS_ALPHAOP, D3DTOP_DISABLE);

	// Stage 1's ops came from here, not the shader, so the next shader must set them again.
	ShaderClass::Invalidate();
#endif
}

// A square lattice drawn once per level at double the cell size, whole for the finest and as rings around the finer one.
Bool WaterRenderObjClass::buildRadialGrid()
{
#if defined(BUILD_WITH_D3D9)
	const Int size = CLIPMAP_CELLS;
	const Int hole = CLIPMAP_CELLS / 2;
	m_radialVertexCount = (size + 1) * (size + 1);
	m_radialFullTriangles = size * size * 2;
	m_radialRingTriangles = (size * size - hole * hole) * 2;
	m_radialVertices = NEW_REF(DX8VertexBufferClass, (DX8_FVF_XYZ, m_radialVertexCount));

	{
		DX8VertexBufferClass::WriteLockClass lock(m_radialVertices);
		Vector3 *vertex = (Vector3 *)lock.Get_Vertex_Array();
		for (Int y=0; y<=size; y++)
		{
			for (Int x=0; x<=size; x++)
			{
				vertex->Set((Real)x, (Real)y, 0.0f);
				vertex++;
			}
		}
	}

	// Separate buffers, as index counts and draw offsets are 16-bit.
	for (Int buffer=0; buffer<5; buffer++)
	{
		const Int variant = buffer - 1;
		const Int triangles = (buffer == 0) ? m_radialFullTriangles : m_radialRingTriangles;
		m_radialIndices[buffer] = NEW_REF(DX8IndexBufferClass, ((unsigned short)(triangles * 3)));
		DX8IndexBufferClass::WriteLockClass lock(m_radialIndices[buffer]);
		UnsignedShort *index = lock.Get_Index_Array();
		const Int holeX = size / 4 + (variant & 1);
		const Int holeY = size / 4 + ((variant >> 1) & 1);
		for (Int y=0; y<size; y++)
		{
			for (Int x=0; x<size; x++)
			{
				if (variant >= 0 && x >= holeX && x < holeX + hole && y >= holeY && y < holeY + hole)
				{
					continue;
				}
				const Int corner = y * (size + 1) + x;
				index[0] = (UnsignedShort)corner;
				index[1] = (UnsignedShort)(corner + 1);
				index[2] = (UnsignedShort)(corner + size + 2);
				index[3] = (UnsignedShort)corner;
				index[4] = (UnsignedShort)(corner + size + 2);
				index[5] = (UnsignedShort)(corner + size + 1);
				index += 6;
			}
		}
	}
	return TRUE;
#else
	return FALSE;
#endif
}

// Scripts can raise and lower water, so the polygons' points are hashed every frame, without the offset that changes with each.
static UnsignedInt Water_Area_Signature()
{
	UnsignedInt signature = 2166136261u;
	for (PolygonTrigger *pTrig=PolygonTrigger::getFirstPolygonTrigger(); pTrig; pTrig = pTrig->getNext())
	{
		if (!pTrig->isWaterArea())
		{
			continue;
		}
		signature = (signature ^ (UnsignedInt)(pTrig->isRiver() ? 1 : 2)) * 16777619u;
		for (Int i=0; i<pTrig->getNumPoints(); i++)
		{
			const ICoord3D *point = pTrig->getPoint(i);
			signature = (signature ^ (UnsignedInt)point->x) * 16777619u;
			signature = (signature ^ (UnsignedInt)point->y) * 16777619u;
			signature = (signature ^ (UnsignedInt)point->z) * 16777619u;
		}
	}
	return signature;
}

// Flat standing water cells get alpha 1 and their level at 1/16 unit in red and green, on the height texture's layout.
void WaterRenderObjClass::updateWaterMask()
{
#if defined(BUILD_WITH_D3D9)
	WorldHeightMap *map = TheTerrainRenderObject->getMap();
	if (map == nullptr || m_heightTexture == nullptr)
	{
		return;
	}

	const UnsignedInt signature = Water_Area_Signature();

	SurfaceClass::SurfaceDescription heightDesc;
	m_heightTexture->Get_Level_Description(heightDesc);
	const Int width = (Int)heightDesc.Width;
	const Int height = (Int)heightDesc.Height;
	if (m_waterMaskTexture != nullptr)
	{
		SurfaceClass::SurfaceDescription maskDesc;
		m_waterMaskTexture->Get_Level_Description(maskDesc);
		if (maskDesc.Width != heightDesc.Width || maskDesc.Height != heightDesc.Height)
		{
			REF_PTR_RELEASE(m_waterMaskTexture);
		}
		else if (m_waterMaskSignature == signature && m_waterMaskMap == map)
		{
			return;
		}
	}
	if (m_waterMaskTexture == nullptr)
	{
		m_waterMaskTexture = MSGNEW("TextureClass") TextureClass(width, height, WW3D_FORMAT_A8R8G8B8, MIP_LEVELS_1, TextureClass::POOL_MANAGED, false, false);
		if (m_waterMaskTexture->Peek_D3D_Texture() == nullptr)
		{
			REF_PTR_RELEASE(m_waterMaskTexture);
			return;
		}
	}

	// Rivers and sloping water draw their own surface, so their cells are marked to keep the growth below out.
	const UnsignedInt otherWater = 1;
	UnsignedInt *cells = NEW UnsignedInt[width * height];
	memset(cells, 0, width * height * sizeof(UnsignedInt));

	const Real border = (Real)map->getBorderSizeInline();
	std::vector<Real> crossings;
	for (PolygonTrigger *pTrig=PolygonTrigger::getFirstPolygonTrigger(); pTrig; pTrig = pTrig->getNext())
	{
		if (!pTrig->isWaterArea() || pTrig->getNumPoints() < 3)
		{
			continue;
		}
		Real level = 0.0f;
		const Bool flat = !pTrig->isRiver() && Get_Flat_Water_Level(pTrig, level);
		level -= pTrig->getSurfaceOffset();
		const UnsignedInt value = flat ? (UnsignedInt)WWMath::Clamp(level * 16.0f + 0.5f, 0.0f, 65535.0f) : 0;

		Int minX = pTrig->getPoint(0)->x;
		Int maxX = minX;
		Int minY = pTrig->getPoint(0)->y;
		Int maxY = minY;
		for (Int i=1; i<pTrig->getNumPoints(); i++)
		{
			minX = min(minX, pTrig->getPoint(i)->x);
			maxX = max(maxX, pTrig->getPoint(i)->x);
			minY = min(minY, pTrig->getPoint(i)->y);
			maxY = max(maxY, pTrig->getPoint(i)->y);
		}
		const Int left = max((Int)REAL_TO_INT_FLOOR(minX / MAP_XY_FACTOR + border), 0);
		const Int right = min((Int)REAL_TO_INT_CEIL(maxX / MAP_XY_FACTOR + border), width - 1);
		const Int bottom = max((Int)REAL_TO_INT_FLOOR(minY / MAP_XY_FACTOR + border), 0);
		const Int top = min((Int)REAL_TO_INT_CEIL(maxY / MAP_XY_FACTOR + border), height - 1);

		for (Int y=bottom; y<=top; y++)
		{
			UnsignedInt *row = cells + y * width;
			Get_Row_Crossings(pTrig, REAL_TO_INT(((Real)y - border) * MAP_XY_FACTOR), crossings);
			size_t passed = 0;
			for (Int x=left; x<=right; x++)
			{
				const Int pointX = REAL_TO_INT(((Real)x - border) * MAP_XY_FACTOR);
				while (passed < crossings.size() && crossings[passed] < pointX)
				{
					passed++;
				}
				if (((crossings.size() - passed) & 1) == 0)
				{
					continue;
				}
				// Where polygons overlap, the higher water wins, and flat water wins over the others.
				if (flat && (row[x] <= otherWater || ((row[x] >> 8) & 0xffff) < value))
				{
					row[x] = 0xff000000 | (value << 8);
				}
				else if (!flat && row[x] == 0)
				{
					row[x] = otherWater;
				}
			}
		}
	}

	if (m_waterMaskCellsWidth != width || m_waterMaskCellsHeight != height)
	{
		delete [] m_waterMaskCells;
		m_waterMaskCells = NEW UnsignedInt[width * height];
		delete [] m_seabedCells;
		m_seabedCells = NEW UnsignedByte[width * height];
		m_waterMaskCellsWidth = width;
		m_waterMaskCellsHeight = height;
	}
	memset(m_waterMaskCells, 0, width * height * sizeof(UnsignedInt));
	memset(m_seabedCells, 0, width * height);
	m_seabedCellsStale = TRUE;

	// Grown by a cell, the mask ends on dry land instead of in a step short of the polygon's waterline.
	SurfaceClass *surface = m_waterMaskTexture->Get_Surface_Level(0);
	int pitch;
	UnsignedByte *bits = (UnsignedByte *)surface->Lock(&pitch);
	if (bits != nullptr)
	{
		for (Int y=0; y<height; y++)
		{
			UnsignedInt *row = (UnsignedInt *)(bits + y * pitch);
			for (Int x=0; x<width; x++)
			{
				UnsignedInt cell = cells[y * width + x];
				if (cell == 0)
				{
					for (Int ny=max(y - 1, 0); ny<=min(y + 1, height - 1); ny++)
					{
						for (Int nx=max(x - 1, 0); nx<=min(x + 1, width - 1); nx++)
						{
							cell = max(cell, cells[ny * width + nx]);
						}
					}
				}
				row[x] = (cell == otherWater) ? 0 : cell;
				m_waterMaskCells[y * width + x] = row[x];
			}
		}
		surface->Unlock();
	}
	REF_PTR_RELEASE(surface);
	delete [] m_waterCells;
	m_waterCells = cells;

	m_waterMaskSignature = signature;
	m_waterMaskMap = map;
#endif
}

// Chamfer distances from dry ground over the mask's cells. Water under its polygon's level counts, and so does every river and sloping pool.
TextureClass *WaterRenderObjClass::updateOpenWater()
{
#if defined(BUILD_WITH_D3D9)
	updateWaterMask();
	WorldHeightMap *map = TheTerrainRenderObject->getMap();
	if (m_waterCells == nullptr || map == nullptr)
	{
		return nullptr;
	}
	if (m_openWaterTexture != nullptr && m_openWaterSignature == m_waterMaskSignature && m_openWaterMap == map &&
		m_openWaterHeightVersion == m_heightTextureVersion)
	{
		return m_openWaterTexture;
	}

	const Int width = m_waterMaskCellsWidth;
	const Int height = m_waterMaskCellsHeight;
	if (m_openWaterTexture != nullptr)
	{
		SurfaceClass::SurfaceDescription openDesc;
		m_openWaterTexture->Get_Level_Description(openDesc);
		if ((Int)openDesc.Width != width || (Int)openDesc.Height != height)
		{
			REF_PTR_RELEASE(m_openWaterTexture);
		}
	}
	if (m_openWaterTexture == nullptr)
	{
		m_openWaterTexture = MSGNEW("TextureClass") TextureClass(width, height, WW3D_FORMAT_A8R8G8B8, MIP_LEVELS_1, TextureClass::POOL_MANAGED, false, false);
		if (m_openWaterTexture->Peek_D3D_Texture() == nullptr)
		{
			REF_PTR_RELEASE(m_openWaterTexture);
			return nullptr;
		}
	}

	// The texture's padding past the map is left as water, so it never passes for a shore.
	const UnsignedShort unreached = 0xffff;
	UnsignedShort *distance = NEW UnsignedShort[width * height];
	for (Int y=0; y<height; y++)
	{
		for (Int x=0; x<width; x++)
		{
			const UnsignedInt cell = m_waterCells[y * width + x];
			Bool water = x >= map->getXExtent() || y >= map->getYExtent() || cell == 1;
			if (!water && cell != 0)
			{
				water = ((cell >> 8) & 0xffff) / 16.0f > map->getHeight(x, y) * MAP_HEIGHT_SCALE;
			}
			distance[y * width + x] = water ? unreached : 0;
		}
	}
	for (Int y=0; y<height; y++)
	{
		for (Int x=0; x<width; x++)
		{
			UnsignedInt d = distance[y * width + x];
			if (x > 0)
			{
				d = min(d, (UnsignedInt)distance[y * width + x - 1] + OPEN_WATER_CHAMFER);
			}
			if (y > 0)
			{
				d = min(d, (UnsignedInt)distance[(y - 1) * width + x] + OPEN_WATER_CHAMFER);
				if (x > 0)
				{
					d = min(d, (UnsignedInt)distance[(y - 1) * width + x - 1] + OPEN_WATER_CHAMFER + 1);
				}
				if (x < width - 1)
				{
					d = min(d, (UnsignedInt)distance[(y - 1) * width + x + 1] + OPEN_WATER_CHAMFER + 1);
				}
			}
			distance[y * width + x] = (UnsignedShort)min(d, (UnsignedInt)unreached);
		}
	}
	for (Int y=height - 1; y>=0; y--)
	{
		for (Int x=width - 1; x>=0; x--)
		{
			UnsignedInt d = distance[y * width + x];
			if (x < width - 1)
			{
				d = min(d, (UnsignedInt)distance[y * width + x + 1] + OPEN_WATER_CHAMFER);
			}
			if (y < height - 1)
			{
				d = min(d, (UnsignedInt)distance[(y + 1) * width + x] + OPEN_WATER_CHAMFER);
				if (x < width - 1)
				{
					d = min(d, (UnsignedInt)distance[(y + 1) * width + x + 1] + OPEN_WATER_CHAMFER + 1);
				}
				if (x > 0)
				{
					d = min(d, (UnsignedInt)distance[(y + 1) * width + x - 1] + OPEN_WATER_CHAMFER + 1);
				}
			}
			distance[y * width + x] = (UnsignedShort)min(d, (UnsignedInt)unreached);
		}
	}

	// Water connected to the map's edge is open sea, so only water enclosed by land keeps its distance from shore.
	// Rivers reach over their banks and drain lakes off the map, so the sea never spreads through them.
	Int *pending = NEW Int[width * height];
	Int pendingCount = 0;
	for (Int y=0; y<height; y++)
	{
		for (Int x=0; x<width; x++)
		{
			const Int cell = y * width + x;
			if ((x == 0 || y == 0 || x == width - 1 || y == height - 1) && distance[cell] != 0 && distance[cell] != unreached && m_waterCells[cell] != 1)
			{
				distance[cell] = unreached;
				pending[pendingCount++] = cell;
			}
		}
	}
	while (pendingCount > 0)
	{
		const Int cell = pending[--pendingCount];
		const Int x = cell % width;
		const Int y = cell / width;
		const Int neighbours[4] = { x > 0 ? cell - 1 : -1, x < width - 1 ? cell + 1 : -1, y > 0 ? cell - width : -1, y < height - 1 ? cell + width : -1 };
		for (Int n=0; n<4; n++)
		{
			const Int next = neighbours[n];
			if (next >= 0 && distance[next] != 0 && distance[next] != unreached && m_waterCells[next] != 1)
			{
				distance[next] = unreached;
				pending[pendingCount++] = next;
			}
		}
	}
	delete [] pending;

	// A byte of cells reaches 2550 world units, past which all water is open.
	SurfaceClass *surface = m_openWaterTexture->Get_Surface_Level(0);
	int pitch;
	UnsignedByte *bits = (UnsignedByte *)surface->Lock(&pitch);
	if (bits != nullptr)
	{
		for (Int y=0; y<height; y++)
		{
			UnsignedInt *row = (UnsignedInt *)(bits + y * pitch);
			for (Int x=0; x<width; x++)
			{
				const UnsignedInt cells = min((UnsignedInt)distance[y * width + x] / OPEN_WATER_CHAMFER, 255u);
				row[x] = cells << 24 | cells << 16 | cells << 8 | cells;
			}
		}
		surface->Unlock();
	}
	REF_PTR_RELEASE(surface);
	delete [] distance;

	m_openWaterSignature = m_waterMaskSignature;
	m_openWaterMap = map;
	m_openWaterHeightVersion = m_heightTextureVersion;
	return m_openWaterTexture;
#else
	return nullptr;
#endif
}

// Rivers and sloping water carry no level in the mask, so only flat standing water is measured.
Real WaterRenderObjClass::getDeepestWater()
{
#if defined(BUILD_WITH_D3D9)
	updateWaterMask();
	WorldHeightMap *map = TheTerrainRenderObject->getMap();
	if (m_waterCells == nullptr || map == nullptr)
	{
		return 0.0f;
	}
	if (m_deepestWaterSignature == m_waterMaskSignature && m_deepestWaterMap == map && m_deepestWaterHeightVersion == m_heightTextureVersion)
	{
		return m_deepestWater;
	}

	const Int width = min(m_waterMaskCellsWidth, map->getXExtent());
	const Int height = min(m_waterMaskCellsHeight, map->getYExtent());
	Real deepest = 0.0f;
	for (Int y=0; y<height; y++)
	{
		for (Int x=0; x<width; x++)
		{
			const UnsignedInt cell = m_waterCells[y * m_waterMaskCellsWidth + x];
			if (cell > 1)
			{
				deepest = max(deepest, ((cell >> 8) & 0xffff) / 16.0f - map->getHeight(x, y) * MAP_HEIGHT_SCALE);
			}
		}
	}

	m_deepestWater = deepest;
	m_deepestWaterSignature = m_waterMaskSignature;
	m_deepestWaterMap = map;
	m_deepestWaterHeightVersion = m_heightTextureVersion;
	return m_deepestWater;
#else
	return 0.0f;
#endif
}

// The vertex shaders read each point's distance from shore, and rivers count as enclosed.
void WaterRenderObjClass::setupOpenWater(Bool river)
{
#if defined(BUILD_WITH_D3D9)
	IDirect3DDevice8 *device = DX8Wrapper::_Get_D3D_Device8();
	const Bool measure = TheWaterTransparency->m_shaderWaterAutoMeasure;
	Vector4 groundMapping(0.0f, 0.0f, 0.0f, 0.0f);
	Vector4 groundDecode(0.0f, 0.0f, 0.0f, 0.0f);
	TextureClass *openTexture = nullptr;
	if (measure && !river && m_vertexTextureFetch && getTerrainHeightTexture(groundMapping, groundDecode) != nullptr)
	{
		openTexture = updateOpenWater();
	}
	device->SetTexture(D3DVERTEXTEXTURESAMPLER2, (openTexture != nullptr) ? openTexture->Peek_D3D_Texture() : nullptr);
	device->SetSamplerState(D3DVERTEXTEXTURESAMPLER2, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
	device->SetSamplerState(D3DVERTEXTEXTURESAMPLER2, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
	device->SetSamplerState(D3DVERTEXTEXTURESAMPLER2, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
	device->SetSamplerState(D3DVERTEXTEXTURESAMPLER2, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
	device->SetSamplerState(D3DVERTEXTEXTURESAMPLER2, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
	if (openTexture != nullptr)
	{
		DX8Wrapper::Set_Vertex_Shader_Constant(13, &groundMapping, 1);
	}

	const Real reach = max(TheWaterTransparency->m_shaderWaterOpenReach, 1.0f);
	const Vector4 openParams(255.0f * MAP_XY_FACTOR / reach, (openTexture != nullptr) ? 1.0f : 0.0f, (measure && river) ? 0.0f : 1.0f,
		1.0f - 0.8f * WWMath::Clamp(TheWaterTransparency->m_shaderWaterEnclosedCalm));
	DX8Wrapper::Set_Vertex_Shader_Constant(15, &openParams, 1);
#else
	(void)river;
#endif
}

void WaterRenderObjClass::drawRadialWater(Real planeZ, Real maskLevel)
{
#if defined(BUILD_WITH_D3D9)
	if (m_radialVertices == nullptr && !buildRadialGrid())
	{
		return;
	}

	Matrix3D tm(1);
	Renderer::Set_Transform(RenderTransform_World, tm);
	DX8Wrapper::Set_Index_Buffer(m_radialIndices[0], 0);
	DX8Wrapper::Set_Vertex_Buffer(m_radialVertices);

	m_drawingRadial = TRUE;
	m_radialMaskLevel = maskLevel;
	setupShaderWater(FALSE);

	DWORD cull;
	DX8Wrapper::_Get_D3D_Device8()->GetRenderState(D3DRS_CULLMODE, &cull);
	DX8Wrapper::_Get_D3D_Device8()->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);

	// Each level snaps to its own world lattice, so the vertices stay on fixed world points as the camera moves.
	D3DSURFACE_DESC swellDesc;
	findSwellTexture()->Peek_D3D_Texture()->GetLevelDesc(0, &swellDesc);
	const Real texelsPerUnit = (Real)swellDesc.Width / max(TheWaterTransparency->m_shaderWaterSwellScale, 1.0f);
	const Vector3 eye = m_renderCamera->Get_Transform().Get_Translation();
	const Vector4 eyePosition(eye.X, eye.Y, 0.0f, 0.0f);
	DX8Wrapper::Set_Vertex_Shader_Constant(12, &eyePosition, 1);
	const Int half = CLIPMAP_CELLS / 2;
	Real cell = CLIPMAP_FINEST_CELL;
	for (Int level=0; ; level++)
	{
		const Real span = 2.0f * cell;
		const Bool last = (Real)half * cell >= CLIPMAP_REACH;
		const Vector4 placement(floorf(eye.X / span) * span - (Real)half * cell, floorf(eye.Y / span) * span - (Real)half * cell, planeZ, cell);

		// Cells near the level's edge fold onto the coarser lattice, reaching it where the coarser level takes over.
		const Real foldStart = last ? 1.0e9f : (Real)(half - 2 - CLIPMAP_FOLD_CELLS) * cell;
		const Vector4 fold(foldStart, 1.0f / ((Real)CLIPMAP_FOLD_CELLS * cell), logf(cell * texelsPerUnit) / logf(2.0f), 0.0f);
		DX8Wrapper::Set_Vertex_Shader_Constant(7, &placement, 1);
		DX8Wrapper::Set_Vertex_Shader_Constant(11, &fold, 1);

		if (level == 0)
		{
			DX8Wrapper::Draw_Triangles(0, (unsigned short)m_radialFullTriangles, 0, (unsigned short)m_radialVertexCount);
		}
		else
		{
			const Int variant = (((Int)floorf(eye.X / cell)) & 1) | ((((Int)floorf(eye.Y / cell)) & 1) << 1);
			DX8Wrapper::Set_Index_Buffer(m_radialIndices[1 + variant], 0);
			DX8Wrapper::Draw_Triangles(0, (unsigned short)m_radialRingTriangles, 0, (unsigned short)m_radialVertexCount);
		}

		if (last)
		{
			break;
		}
		cell *= 2.0f;
	}
	cleanupShaderWater();
	DX8Wrapper::_Get_D3D_Device8()->SetRenderState(D3DRS_CULLMODE, cull);
	m_drawingRadial = FALSE;
#else
	(void)planeZ;
	(void)maskLevel;
#endif
}

Bool WaterRenderObjClass::ensureReflectionTargets(UnsignedInt width, UnsignedInt height)
{
#if defined(BUILD_WITH_D3D9)
	if (m_reflectionTexture != nullptr)
	{
		D3DSURFACE_DESC desc;
		m_reflectionTexture->GetLevelDesc(0, &desc);
		if (desc.Width == width && desc.Height == height)
		{
			return TRUE;
		}
		SAFE_RELEASE(m_reflectionTexture);
		SAFE_RELEASE(m_reflectionDepth);
	}

	// Alpha marks where the mirror drew anything, and its own depth keeps it clear of multisampling.
	IDirect3DDevice8 *device = DX8Wrapper::_Get_D3D_Device8();
	if (FAILED(device->CreateTexture(width, height, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &m_reflectionTexture, nullptr)))
	{
		m_reflectionTexture = nullptr;
		return FALSE;
	}
	if (FAILED(device->CreateDepthStencilSurface(width, height, D3DFMT_D24S8, D3DMULTISAMPLE_NONE, 0, TRUE, &m_reflectionDepth, nullptr)))
	{
		m_reflectionDepth = nullptr;
		SAFE_RELEASE(m_reflectionTexture);
		return FALSE;
	}
	VramTrackerClass::Set_Label(m_reflectionTexture, "water reflection");
	VramTrackerClass::Set_Label(m_reflectionDepth, "water reflection depth");
	return TRUE;
#else
	return FALSE;
#endif
}

// The part of the view the water may read its mirror from: every visible water area, raised and lowered by the swell,
// widened by how far the ripples bend the read. False where that is most of the view or cannot be bounded.
Bool WaterRenderObjClass::getMirrorReadRect(CameraClass *camera, Vector2 &lo, Vector2 &hi) const
{
	// Grid mesh water spreads over its own grid, not the water areas.
	if (m_waterType != WATER_TYPE_0_TRANSLUCENT)
	{
		return FALSE;
	}

	const Real swell = max(TheWaterTransparency->m_shaderWaterSwellHeight, 0.0f) + 1.0f;
	Bool found = FALSE;
	lo.Set(1.0f, 1.0f);
	hi.Set(0.0f, 0.0f);
	for (PolygonTrigger *pTrig=PolygonTrigger::getFirstPolygonTrigger(); pTrig; pTrig = pTrig->getNext())
	{
		if (!pTrig->isWaterArea() || pTrig->getNumPoints() < 3 || !isWaterVisible(pTrig, camera))
		{
			continue;
		}

		// A polygon's corners bound its picture as long as none lies behind the camera.
		for (Int i=0; i<pTrig->getNumPoints(); i++)
		{
			const ICoord3D *point = pTrig->getPoint(i);
			for (Int side=0; side<2; side++)
			{
				if (!widenReadRect(camera, Vector3((Real)point->x, (Real)point->y, pTrig->getSurfaceHeight(i) + (side ? swell : -swell)), lo, hi))
				{
					return FALSE;
				}
				found = TRUE;
			}
		}
	}
	if (!found)
	{
		return FALSE;
	}

	// The ripples' slope stays within a few units, scaled by the wave strength.
	const Real margin = 0.02f + 4.0f * TheWaterTransparency->m_shaderWaterPlanarDistortion * max(TheWaterTransparency->m_shaderWaterWaveStrength, 1.0f);
	lo.Set(max(lo.X - margin, 0.0f), max(lo.Y - margin, 0.0f));
	hi.Set(min(hi.X + margin, 1.0f), min(hi.Y + margin, 1.0f));
	return (hi.X - lo.X) * (hi.Y - lo.Y) < 0.9f;
}

Bool WaterRenderObjClass::widenReadRect(CameraClass *camera, const Vector3 &point, Vector2 &lo, Vector2 &hi)
{
	Vector3 projected;
	if (camera->Project(projected, point) == CameraClass::OUTSIDE_NEAR_CLIP)
	{
		return FALSE;
	}
	const Real u = projected.X * 0.5f + 0.5f;
	const Real v = 0.5f - projected.Y * 0.5f;
	lo.Set(min(lo.X, u), min(lo.Y, v));
	hi.Set(max(hi.X, u), max(hi.Y, v));
	return TRUE;
}

void WaterRenderObjClass::narrowReflectionCamera(CameraClass *mirror, CameraClass *view, const Vector2 &lo, const Vector2 &hi)
{
	int width;
	int height;
	int bits;
	bool windowed;
	WW3D::Get_Render_Target_Resolution(width, height, bits, windowed);

	Vector2 planeMin;
	Vector2 planeMax;
	Vector2 portMin;
	Vector2 portMax;
	view->Get_View_Plane(planeMin, planeMax);
	view->Get_Viewport(portMin, portMax);

	// The whole view's pixels as CameraClass::Apply truncates them, and the chosen part of them in whole pixels.
	const Int x0 = (Int)(portMin.X * (Real)width);
	const Int y0 = (Int)(portMin.Y * (Real)height);
	const Int spanX = (Int)((portMax.X - portMin.X) * (Real)width);
	const Int spanY = (Int)((portMax.Y - portMin.Y) * (Real)height);
	if (spanX <= 0 || spanY <= 0)
	{
		return;
	}
	const Int left = min(max((Int)floorf(lo.X * spanX), 0), spanX - 1);
	const Int right = min(max((Int)ceilf(hi.X * spanX), left + 1), spanX);
	const Int top = min(max((Int)floorf(lo.Y * spanY), 0), spanY - 1);
	const Int bottom = min(max((Int)ceilf(hi.Y * spanY), top + 1), spanY);

	// The nudges keep Apply's truncation on those pixels, and the view plane covers exactly them.
	mirror->Set_Viewport(Vector2((x0 + left + 0.25f) / width, (y0 + top + 0.25f) / height),
		Vector2((x0 + right + 0.5f) / width, (y0 + bottom + 0.5f) / height));
	const Real planePerX = (planeMax.X - planeMin.X) / spanX;
	const Real planePerY = (planeMax.Y - planeMin.Y) / spanY;
	mirror->Set_View_Plane(Vector2(planeMin.X + left * planePerX, planeMax.Y - bottom * planePerY),
		Vector2(planeMin.X + right * planePerX, planeMax.Y - top * planePerY));
}

// The copy goes field by field, because the assignment operator leaves out the aspect ratio and depth range.
void WaterRenderObjClass::reflectCamera(CameraClass *mirror, CameraClass *view, Real planeZ, Real clipZ)
{
#if defined(BUILD_WITH_D3D9) && RTS_ZEROHOUR
	Vector2 rangeMin;
	Vector2 rangeMax;
	view->Get_View_Plane(rangeMin, rangeMax);
	mirror->Set_View_Plane(rangeMin, rangeMax);
	view->Get_Viewport(rangeMin, rangeMax);
	mirror->Set_Viewport(rangeMin, rangeMax);
	float zNear;
	float zFar;
	view->Get_Clip_Planes(zNear, zFar);
	mirror->Set_Clip_Planes(zNear, zFar);
	view->Get_Zbuffer_Range(zNear, zFar);
	mirror->Set_Zbuffer_Range(zNear, zFar);
	mirror->Set_Projection_Type(view->Get_Projection_Type());

	// The reflection leaves the camera's basis left-handed.
	Matrix3D reflected(view->Get_Transform());
	reflected[2][0] = -reflected[2][0];
	reflected[2][1] = -reflected[2][1];
	reflected[2][2] = -reflected[2][2];
	reflected[2][3] = 2.0f * planeZ - reflected[2][3];
	mirror->Set_Transform(reflected);
	mirror->Set_Oblique_Clip_Plane(PlaneClass(Vector3(0.0f, 0.0f, 1.0f), clipZ));
#else
	(void)mirror;
	(void)view;
	(void)planeZ;
	(void)clipZ;
#endif
}

void WaterRenderObjClass::renderMirroredScene(RTS3DScene *scene, CameraClass *mirror, CameraClass *view, Real planeZ, UnsignedInt width, UnsignedInt height)
{
#if defined(BUILD_WITH_D3D9) && RTS_ZEROHOUR
	// Drawables outside the view region kept last frame's transforms, so they stay out of the mirror.
	Region3D region;
	((W3DView *)TheTacticalView)->getAxisAlignedViewRegion(region);

	const CustomScenePassModes passMode = scene->getCustomPassMode();
	const SceneClass::ExtraPassPolyRenderType extraPassMode = scene->Get_Extra_Pass_Polygon_Mode();
	const bool bloomCapture = DX8MeshRendererClass::Is_Bloom_Capture_Enabled();
	scene->setCustomPassMode(SCENE_PASS_DEFAULT);
	scene->Set_Extra_Pass_Polygon_Mode(SceneClass::EXTRA_PASS_DISABLE);
	scene->setPlanarMirrorPass(TRUE, planeZ, region);
	DX8MeshRendererClass::Enable_Bloom_Capture(false);

	// Models seen from below have no undersides, so the mirror draws their back faces instead of looking into empty hulls.
	ShaderClass::Invert_Backface_Culling(true);
	ShaderClass::Force_Double_Sided(true);
	WW3D::Render(scene, mirror);
	ShaderClass::Force_Double_Sided(false);
	ShaderClass::Invert_Backface_Culling(false);

	drawReflectionCoverage(width, height);

	DX8MeshRendererClass::Enable_Bloom_Capture(bloomCapture);
	scene->setPlanarMirrorPass(FALSE, planeZ, region);
	scene->Set_Extra_Pass_Polygon_Mode(extraPassMode);
	scene->setCustomPassMode(passMode);

	DX8Wrapper::Set_Render_Target((IDirect3DSurface8 *)nullptr);
	DX8Wrapper::Invalidate_Cached_Render_States();
	view->Apply();
#else
	(void)scene;
	(void)mirror;
	(void)view;
	(void)planeZ;
	(void)width;
	(void)height;
#endif
}

// Sets alpha to 1 where the mirror drew anything and to 0 over the empty sky, whatever alpha the scene wrote.
void WaterRenderObjClass::drawReflectionCoverage(UnsignedInt width, UnsignedInt height)
{
#if defined(BUILD_WITH_D3D9)
	struct CoverageVertex
	{
		float x, y, z, rhw;
	};
	const float right = (float)width - 0.5f;
	const float bottom = (float)height - 0.5f;
	const CoverageVertex quad[4] =
	{
		{ -0.5f, -0.5f, 1.0f, 1.0f },
		{ right, -0.5f, 1.0f, 1.0f },
		{ -0.5f, bottom, 1.0f, 1.0f },
		{ right, bottom, 1.0f, 1.0f }
	};

	DX8Wrapper::Set_Pixel_Shader(0);
	DX8Wrapper::Set_Vertex_Shader(D3DFVF_XYZRHW);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ZENABLE, D3DZB_TRUE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ZWRITEENABLE, FALSE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ALPHABLENDENABLE, FALSE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ALPHATESTENABLE, FALSE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILENABLE, FALSE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_FOGENABLE, FALSE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_CULLMODE, D3DCULL_NONE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_COLORWRITEENABLE, D3DCOLORWRITEENABLE_ALPHA);
	DX8Wrapper::Set_DX8_Texture_Stage_State(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
	DX8Wrapper::Set_DX8_Texture_Stage_State(0, D3DTSS_COLORARG1, D3DTA_TFACTOR);
	DX8Wrapper::Set_DX8_Texture_Stage_State(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
	DX8Wrapper::Set_DX8_Texture_Stage_State(0, D3DTSS_ALPHAARG1, D3DTA_TFACTOR);
	DX8Wrapper::Set_DX8_Texture_Stage_State(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
	DX8Wrapper::Set_DX8_Texture_Stage_State(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);

	// Anything drawn left depth short of the cleared 1.0, which the second quad's GREATER test finds.
	IDirect3DDevice8 *device = DX8Wrapper::_Get_D3D_Device8();
	device->SetTexture(0, nullptr);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ZFUNC, D3DCMP_ALWAYS);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_TEXTUREFACTOR, 0x00000000);
	device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(CoverageVertex));
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ZFUNC, D3DCMP_GREATER);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_TEXTUREFACTOR, 0xff000000);
	device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(CoverageVertex));

	DX8Wrapper::Set_DX8_Render_State(D3DRS_COLORWRITEENABLE, 0x0000000f);
#endif
}

void WaterRenderObjClass::renderPlanarReflection(CameraClass *cam)
{
#if defined(BUILD_WITH_D3D9) && RTS_ZEROHOUR
	m_reflectionSource = nullptr;
	if (!TheGlobalData->m_waterReflections || cam == nullptr || TheTacticalView == nullptr || Is_Hidden() || m_parentScene == nullptr ||
		(m_waterType != WATER_TYPE_0_TRANSLUCENT && m_waterType != WATER_TYPE_3_GRIDMESH) ||
		TheTerrainRenderObject == nullptr || TheTerrainRenderObject->getMap() == nullptr || !useShaderWater() ||
		DX8Wrapper::Is_Render_To_Texture())
	{
		return;
	}

	// The oblique near plane degrades as the view flattens, so a camera looking along the water keeps the skybox.
	Real planeZ;
	const Matrix3D &transform = cam->Get_Transform();
	if (-transform.Get_Z_Vector().Z > -0.09f || !pickReflectionPlane(cam, planeZ) || transform.Get_Z_Translation() < planeZ + 1.0f)
	{
		return;
	}

	IDirect3DDevice8 *device = DX8Wrapper::_Get_D3D_Device8();
	IDirect3DSurface8 *target = nullptr;
	if (FAILED(device->GetRenderTarget(0, &target)))
	{
		return;
	}
	D3DSURFACE_DESC targetDesc;
	target->GetDesc(&targetDesc);
	target->Release();

	const UnsignedInt width = max(targetDesc.Width / 2, 1u);
	const UnsignedInt height = max(targetDesc.Height / 2, 1u);
	IDirect3DSurface8 *surface = nullptr;
	if (!ensureReflectionTargets(width, height) || FAILED(m_reflectionTexture->GetSurfaceLevel(0, &surface)))
	{
		return;
	}

	if (m_reflectionCamera == nullptr)
	{
		m_reflectionCamera = NEW_REF(CameraClass, ());
	}

	// Half a unit under the plane keeps shores and hulls whole where they meet the water.
	reflectCamera(m_reflectionCamera, cam, planeZ, planeZ - 0.5f);

	device->SetTexture(WATER_REFLECTION_SAMPLER, nullptr);
	DX8Wrapper::Set_Render_Target(surface, m_reflectionDepth);
	surface->Release();
	DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILENABLE, FALSE);
	Renderer::Clear(true, true, Vector3(0.0f, 0.0f, 0.0f), 0.0f, 1.0f, 0);

	// Only the water's part of the view reads the mirror, so the mirror draws there alone, and culls to it.
	Vector2 readMin;
	Vector2 readMax;
	const Bool narrowed = getMirrorReadRect(cam, readMin, readMax);
	if (narrowed)
	{
		narrowReflectionCamera(m_reflectionCamera, cam, readMin, readMax);
	}

	// Objects whose picture misses the water stay out of the mirror. Grid mesh water spreads past the water areas.
	m_mirrorCulling = m_waterType == WATER_TYPE_0_TRANSLUCENT && updateMirrorWaterSums();
	m_mirrorCullingPlaneZ = planeZ;
	m_mirrorCullingTested = 0;
	m_mirrorCullingDropped = 0;
	m_mirrorCullingPastEdge = 0;
	renderMirroredScene((RTS3DScene *)m_parentScene, m_reflectionCamera, cam, planeZ, width, height);
	m_mirrorCulling = FALSE;

	// Sampled rather than every frame, so a whole match stays readable.
	static Int passCount = 0;
	if (passCount % 300 == 0 && passCount <= 300 * 15)
	{
		RENDER_LOG(("W3DWater: mirror pass %d at %.1f drew %.0f%% of the view, %d of %d objects off the water, %d past the map's edge",
			passCount, planeZ, narrowed ? 100.0f * (readMax.X - readMin.X) * (readMax.Y - readMin.Y) : 100.0f, m_mirrorCullingDropped,
			m_mirrorCullingTested, m_mirrorCullingPastEdge));
	}
	++passCount;

	m_reflectionSource = cam;
	m_reflectionFrame = WW3D::Get_Frame_Count();
	m_reflectionPlaneZ = planeZ;
#else
	(void)cam;
#endif
}

// Water map cells, rivers included, summed from the map's corner so the mirror pass counts any rectangle's water at once.
// Flat water counts only above the ground, since maps often lay one water area under all their land.
Bool WaterRenderObjClass::updateMirrorWaterSums()
{
	WorldHeightMap *map = (TheTerrainRenderObject != nullptr) ? TheTerrainRenderObject->getMap() : nullptr;
	if (map == nullptr)
	{
		return FALSE;
	}
	const UnsignedInt signature = Water_Area_Signature();
	if (m_mirrorWaterSums != nullptr && m_mirrorWaterSignature == signature && m_mirrorWaterMap == map)
	{
		return TRUE;
	}

	const Int width = map->getXExtent();
	const Int height = map->getYExtent();
	const Real border = (Real)map->getBorderSizeInline();
	UnsignedByte *water = NEW UnsignedByte[width * height];
	memset(water, 0, width * height);
	std::vector<Real> crossings;
	for (PolygonTrigger *pTrig=PolygonTrigger::getFirstPolygonTrigger(); pTrig; pTrig = pTrig->getNext())
	{
		if (!pTrig->isWaterArea() || pTrig->getNumPoints() < 3)
		{
			continue;
		}
		Real level = 0.0f;
		const Bool flat = !pTrig->isRiver() && Get_Flat_Water_Level(pTrig, level);
		Int minX = pTrig->getPoint(0)->x;
		Int maxX = minX;
		Int minY = pTrig->getPoint(0)->y;
		Int maxY = minY;
		for (Int i=1; i<pTrig->getNumPoints(); i++)
		{
			minX = min(minX, pTrig->getPoint(i)->x);
			maxX = max(maxX, pTrig->getPoint(i)->x);
			minY = min(minY, pTrig->getPoint(i)->y);
			maxY = max(maxY, pTrig->getPoint(i)->y);
		}
		const Int left = max((Int)REAL_TO_INT_FLOOR(minX / MAP_XY_FACTOR + border), 0);
		const Int right = min((Int)REAL_TO_INT_CEIL(maxX / MAP_XY_FACTOR + border), width - 1);
		const Int bottom = max((Int)REAL_TO_INT_FLOOR(minY / MAP_XY_FACTOR + border), 0);
		const Int top = min((Int)REAL_TO_INT_CEIL(maxY / MAP_XY_FACTOR + border), height - 1);
		for (Int y=bottom; y<=top; y++)
		{
			Get_Row_Crossings(pTrig, REAL_TO_INT(((Real)y - border) * MAP_XY_FACTOR), crossings);
			size_t passed = 0;
			for (Int x=left; x<=right; x++)
			{
				const Int pointX = REAL_TO_INT(((Real)x - border) * MAP_XY_FACTOR);
				while (passed < crossings.size() && crossings[passed] < pointX)
				{
					passed++;
				}
				if (((crossings.size() - passed) & 1) != 0 && (!flat || level > map->getHeight(x, y) * MAP_HEIGHT_SCALE))
				{
					water[y * width + x] = 1;
				}
			}
		}
	}

	delete [] m_mirrorWaterSums;
	m_mirrorWaterSums = NEW UnsignedInt[(width + 1) * (height + 1)];
	memset(m_mirrorWaterSums, 0, (width + 1) * sizeof(UnsignedInt));
	for (Int y=0; y<height; y++)
	{
		UnsignedInt rowSum = 0;
		m_mirrorWaterSums[(y + 1) * (width + 1)] = 0;
		for (Int x=0; x<width; x++)
		{
			rowSum += water[y * width + x];
			m_mirrorWaterSums[(y + 1) * (width + 1) + x + 1] = m_mirrorWaterSums[y * (width + 1) + x + 1] + rowSum;
		}
	}
	delete [] water;

	m_mirrorWaterWidth = width;
	m_mirrorWaterHeight = height;
	m_mirrorWaterSignature = signature;
	m_mirrorWaterMap = map;
	return TRUE;
}

// The picture of a point above the plane, seen from the mirrored eye under it, lies where the line between them crosses
// the plane, so the crossings of the box around the sphere's part above the plane bound the sphere's picture.
Bool WaterRenderObjClass::canReflectOnWater(const SphereClass &sphere, const Vector3 &mirrorEye)
{
	if (!m_mirrorCulling)
	{
		return TRUE;
	}
	++m_mirrorCullingTested;

	const Real planeZ = m_mirrorCullingPlaneZ;
	if (mirrorEye.Z >= planeZ)
	{
		return TRUE;
	}

	// Bounding spheres reach below the ground, so the box starts at the plane, where a point's picture is the point itself.
	const Real lowZ = max(sphere.Center.Z - sphere.Radius, planeZ + 0.01f);
	const Real highZ = max(sphere.Center.Z + sphere.Radius, lowZ);
	Real minX = 0.0f;
	Real maxX = 0.0f;
	Real minY = 0.0f;
	Real maxY = 0.0f;
	for (Int corner=0; corner<8; corner++)
	{
		const Vector3 point(sphere.Center.X + ((corner & 1) ? sphere.Radius : -sphere.Radius),
			sphere.Center.Y + ((corner & 2) ? sphere.Radius : -sphere.Radius),
			(corner & 4) ? highZ : lowZ);
		const Real along = (planeZ - mirrorEye.Z) / (point.Z - mirrorEye.Z);
		const Real x = mirrorEye.X + along * (point.X - mirrorEye.X);
		const Real y = mirrorEye.Y + along * (point.Y - mirrorEye.Y);
		minX = (corner == 0) ? x : min(minX, x);
		maxX = (corner == 0) ? x : max(maxX, x);
		minY = (corner == 0) ? y : min(minY, y);
		maxY = (corner == 0) ? y : max(maxY, y);
	}

	// Four cells cover the ripples' bend and the sway of the read at the default waves, and stronger or larger ones reach further.
	const Real margin = 4.0f * MAP_XY_FACTOR * max(TheWaterTransparency->m_shaderWaterWaveStrength, 1.0f) *
		sqrtf(max(TheWaterTransparency->m_shaderWaterWaveScale / 450.0f, 1.0f));
	const Real border = (Real)m_mirrorWaterMap->getBorderSizeInline();
	const Int left = (Int)REAL_TO_INT_FLOOR((minX - margin) / MAP_XY_FACTOR + border);
	const Int right = (Int)REAL_TO_INT_CEIL((maxX + margin) / MAP_XY_FACTOR + border);
	const Int bottom = (Int)REAL_TO_INT_FLOOR((minY - margin) / MAP_XY_FACTOR + border);
	const Int top = (Int)REAL_TO_INT_CEIL((maxY + margin) / MAP_XY_FACTOR + border);

	// Standing water can run on past the map's edge.
	if (left < 0 || bottom < 0 || right >= m_mirrorWaterWidth || top >= m_mirrorWaterHeight)
	{
		++m_mirrorCullingPastEdge;
		return TRUE;
	}

	const Int stride = m_mirrorWaterWidth + 1;
	const UnsignedInt cells = m_mirrorWaterSums[(top + 1) * stride + right + 1] - m_mirrorWaterSums[bottom * stride + right + 1] -
		m_mirrorWaterSums[(top + 1) * stride + left] + m_mirrorWaterSums[bottom * stride + left];
	if (cells == 0)
	{
		++m_mirrorCullingDropped;
		return FALSE;
	}
	return TRUE;
}




//-------------------------------------------------------------------------------------------------
/** Destructor. Releases w3d assets. */
//-------------------------------------------------------------------------------------------------
WaterRenderObjClass::~WaterRenderObjClass()
{
	delete [] m_waterMaskCells;
	delete [] m_seabedCells;
	delete [] m_waterCells;
	delete [] m_mirrorWaterSums;
	REF_PTR_RELEASE(m_meshVertexMaterialClass);
	REF_PTR_RELEASE(m_vertexMaterialClass);
	REF_PTR_RELEASE(m_meshLight);
	REF_PTR_RELEASE(m_alphaClippingTexture);
	REF_PTR_RELEASE (m_skyBox);
	REF_PTR_RELEASE (m_reflectionCamera);

	REF_PTR_RELEASE (m_riverTexture);
	REF_PTR_RELEASE (m_whiteTexture);
	REF_PTR_RELEASE (m_waterNoiseTexture);
	REF_PTR_RELEASE (m_riverAlphaEdge);
	REF_PTR_RELEASE (m_waterSparklesTexture);

	Int i;

	for(i=0; i<TIME_OF_DAY_COUNT; i++)
	{	REF_PTR_RELEASE(m_settings[i].skyTexture);
		REF_PTR_RELEASE(m_settings[i].waterTexture);
	}

	i=NUM_BUMP_FRAMES;
	while (i--)
	{	SAFE_RELEASE( m_pBumpTexture[i]);
		SAFE_RELEASE( m_pBumpTexture2[i]);
	}

	delete [] m_meshData;
	m_meshData = nullptr;
	m_meshDataSize = 0;

	//Release strings allocated inside global water settings.
	for  (i=0; i<TIME_OF_DAY_COUNT; i++)
	{	WaterSettings[i].m_skyTextureFile.clear();
		WaterSettings[i].m_waterTextureFile.clear();
	}
	deleteInstance((WaterTransparencySetting*)TheWaterTransparency.getNonOverloadedPointer());
	TheWaterTransparency = nullptr;
	ReleaseResources();

	delete m_waterTrackSystem;
}

//-------------------------------------------------------------------------------------------------
/** Constructor. Just nulls out some variables. */
//-------------------------------------------------------------------------------------------------
WaterRenderObjClass::WaterRenderObjClass()
{
	memset( &m_settings, 0, sizeof( m_settings ) );
	m_dx=0;
	m_dy=0;
	m_indexBuffer=nullptr;
	m_waterTrackSystem = nullptr;
	m_doWaterGrid = FALSE;
	m_meshVertexMaterialClass=nullptr;
	m_meshLight=nullptr;
	m_vertexMaterialClass=nullptr;
	m_alphaClippingTexture=nullptr;
	m_useCloudLayer=true;
	m_waterType = WATER_TYPE_0_TRANSLUCENT;
	m_tod=TIME_OF_DAY_AFTERNOON;
	m_pReflectionTexture=nullptr;
	m_skyBox=nullptr;
	m_vertexBufferD3D=nullptr;
	m_indexBufferD3D=nullptr;
	m_vertexBufferD3DOffset=0;

	m_dwWavePixelShader=0;
	m_dwWaveVertexShader=0;
	m_meshData=nullptr;
	m_meshDataSize = 0;
	m_meshInMotion = FALSE;
	m_gridOrigin=Vector2(0,0);
	m_gridDirectionX=Vector2(1.0f,0.0f);
	m_gridDirectionY=Vector2(1.0f,0.0f);

	m_gridCellSize=WATER_MESH_SPACING;
	m_gridCellsX=WATER_MESH_X_VERTICES;
	m_gridCellsY=WATER_MESH_Y_VERTICES;
	m_gridWidth = m_gridCellsX * m_gridCellSize;
	m_gridHeight = m_gridCellsY * m_gridCellSize;

	Int i=NUM_BUMP_FRAMES;
	while (i--)
		m_pBumpTexture[i]=nullptr;

	m_riverVOrigin=0;
	m_riverTexture=nullptr;
	m_whiteTexture=nullptr;
	m_waterNoiseTexture=nullptr;
	m_riverAlphaEdge=nullptr;
	m_waterPixelShader=0;		///<D3D handle to pixel shader.
	m_riverWaterPixelShader=0;		///<D3D handle to pixel shader.
	m_trapezoidWaterPixelShader=0;		///<D3D handle to pixel shader.
	m_waterSparklesTexture=nullptr;
	m_riverXOffset=0;
	m_riverYOffset=0;

	for (Int i=0; i<2; i++)
	{
		m_shaderWaterPixelShader[i]=0;
		m_shaderRiverPixelShader[i]=0;
		m_shaderWaterSwellPixelShader[i]=0;
	}
	m_heightTexture=nullptr;
	m_normalTexture=nullptr;
	m_foamTexture=nullptr;
	m_refractionTexture=nullptr;
	m_heightTextureDirty=TRUE;
	m_heightTextureMap=nullptr;
	m_shaderWaterActive=FALSE;
	m_refractionFrame=0;
	m_renderCamera=nullptr;
	m_reflectionTexture=nullptr;
	m_reflectionDepth=nullptr;
	m_reflectionCamera=nullptr;
	m_reflectionSource=nullptr;
	m_reflectionFrame=0;
	m_reflectionPlaneZ=0.0f;
	m_radialVertices=nullptr;
	for (Int i=0; i<5; i++)
	{
		m_radialIndices[i]=nullptr;
	}
	m_radialVertexCount=0;
	m_radialFullTriangles=0;
	m_radialRingTriangles=0;
	m_shaderWaterRadialVertexShader=0;
	m_shaderWaterRadialPixelShader[0]=0;
	m_shaderWaterRadialPixelShader[1]=0;
	m_shaderWaterFlatVertexShader=0;
	m_shaderWaterRichPixelShader[0]=0;
	m_shaderWaterRichPixelShader[1]=0;
	m_shaderRiverRichPixelShader[0]=0;
	m_shaderRiverRichPixelShader[1]=0;
	m_shaderWaterRichActive=FALSE;
	m_waterMaskTexture=nullptr;
	m_waterMaskSignature=0;
	m_waterMaskMap=nullptr;
	m_waterMaskCells=nullptr;
	m_seabedCells=nullptr;
	m_seabedCellsStale=TRUE;
	m_seabedCellsVersion=0;
	m_waterCells=nullptr;
	m_openWaterTexture=nullptr;
	m_openWaterSignature=0;
	m_openWaterMap=nullptr;
	m_openWaterHeightVersion=0;
	m_deepestWater=0;
	m_deepestWaterSignature=0;
	m_deepestWaterMap=nullptr;
	m_deepestWaterHeightVersion=0;
	m_heightTextureVersion=0;
	m_vertexTextureFetch=FALSE;
	m_waterMaskCellsWidth=0;
	m_waterMaskCellsHeight=0;
	m_drawingRadial=FALSE;
	m_radialMaskLevel=0.0f;
	m_shaderWaterSwellVertexShader=0;
	m_shaderWaterSwellActive=FALSE;
	m_swellTexture=nullptr;
	m_swellSource=nullptr;
	m_foamFile=nullptr;
	m_foamSource=nullptr;
	m_animationPendingStep=0.0f;
	m_animationPendingTime=0.0f;
	m_mirrorWaterSums=nullptr;
	m_mirrorWaterWidth=0;
	m_mirrorWaterHeight=0;
	m_mirrorWaterSignature=0;
	m_mirrorWaterMap=nullptr;
	m_mirrorCulling=FALSE;
	m_mirrorCullingPlaneZ=0.0f;
	m_mirrorCullingTested=0;
	m_mirrorCullingDropped=0;
	m_mirrorCullingPastEdge=0;
}

//-------------------------------------------------------------------------------------------------
/** WW3D method that returns object bounding sphere used in frustum culling*/
//-------------------------------------------------------------------------------------------------
void WaterRenderObjClass::Get_Obj_Space_Bounding_Sphere(SphereClass & sphere) const
{
	//Since this object is more of a system (containing lots of water pieces),
	//let's disable culling by making bounds huge.  Let each piece do it's own cull.
	Vector3	ObjSpaceCenter(0,0,0);
//	Vector3	ObjSpaceRadius(m_dx,m_dy,0);
	Vector3	ObjSpaceRadius(50000,50000,0);

	sphere.Init(ObjSpaceCenter,ObjSpaceRadius.Length());
}

//-------------------------------------------------------------------------------------------------
/** WW3D method that returns object bounding box used in collision detection*/
//-------------------------------------------------------------------------------------------------
void WaterRenderObjClass::Get_Obj_Space_Bounding_Box(AABoxClass & box) const
{
	//Since this object is more of a system (containing lots of water pieces),
	//let's disable culling by making bounds huge.  Let each piece do it's own cull.

	Vector3	ObjSpaceCenter(0,0,0);
	Vector3	ObjSpaceExtents(50000,50000,0.001f*m_dy);	//since mirror is a plane, it has no thickness. Set to m_dy/1000.

	box.Init(ObjSpaceCenter,ObjSpaceExtents);
}

//-------------------------------------------------------------------------------------------------
/** returns the class id, so the scene can tell what kind of render object it has. */
//-------------------------------------------------------------------------------------------------
Int WaterRenderObjClass::Class_ID() const
{
	return RenderObjClass::CLASSID_UNKNOWN;
}

//-------------------------------------------------------------------------------------------------
/** Not used, but required virtual method. */
//-------------------------------------------------------------------------------------------------
RenderObjClass *	 WaterRenderObjClass::Clone() const
{
	assert(false);
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
/** Copies raw bits from pBumpSrc (a regular grayscale texture) into a D3D
	*   bump-map format. */
//-------------------------------------------------------------------------------------------------
HRESULT WaterRenderObjClass::initBumpMap(LPDIRECT3DTEXTURE8 *pTex, TextureClass *pBumpSource)
{
    SurfaceClass::SurfaceDescription    d3dsd;
	SurfaceClass * surf;
    D3DLOCKED_RECT     d3dlr;
	DWORD dwSrcPitch;
	BYTE* pSrc;
	Int numLevels;

#ifdef MIPMAP_BUMP_TEXTURE

	pBumpSource->Get_Level_Description(d3dsd);

	if (Get_Bytes_Per_Pixel(d3dsd.Format) != 4)
	{
		// LORENZEN WAS BUGGED BY THIS,
		//		DEBUG_CRASH(("WaterRenderObjClass::Invalid BumpMap format - Was it compressed?") );
		return S_OK;
	}

	if (pBumpSource->Peek_D3D_Texture())
	{
		numLevels=pBumpSource->Peek_D3D_Texture()->GetLevelCount();
	}
	else
		return S_OK;

	pTex[0]=DX8Wrapper::_Create_DX8_Texture(d3dsd.Width,d3dsd.Height,WW3D_FORMAT_U8V8,MIP_LEVELS_ALL,D3DPOOL_MANAGED,false);

	for (Int level=0; level < numLevels; level++)
	{
		surf=pBumpSource->Get_Surface_Level(level);
		surf->Get_Description(d3dsd);
		pSrc=(unsigned char *)surf->Lock((int *)&dwSrcPitch);

		DX8Wrapper::_Peek_Lockable_Texture(pTex[0])->LockRect( level, &d3dlr, nullptr, 0 );
		DWORD dwDstPitch = (DWORD)d3dlr.Pitch;
		BYTE* pDst       = (BYTE*)d3dlr.pBits;

		for( DWORD y=0; y<d3dsd.Height; y++ )
		{
			BYTE* pDstT  = pDst;
			BYTE* pSrcB0 = (BYTE*)pSrc;
			BYTE* pSrcB1 = ( pSrcB0 + dwSrcPitch );
			BYTE* pSrcB2 = ( pSrcB0 - dwSrcPitch );

			if( y == d3dsd.Height-1 )  // Don't go past the last line
				pSrcB1 = pSrcB0;
			if( y == 0 )               // Don't go before first line
				pSrcB2 = pSrcB0;

			for( DWORD x=0; x<d3dsd.Width; x++ )
			{
				LONG v00 = 256-*(pSrcB0+0); // Get the current pixel
				LONG v01 = 256-*(pSrcB0+4); // and the pixel to the right
				LONG vM1 = 256-*(pSrcB0-4); // and the pixel to the left
				LONG v10 = 256-*(pSrcB1+0); // and the pixel one line below.
				LONG v1M = 256-*(pSrcB2+0); // and the pixel one line above.

				LONG iDu = (vM1-v01); // The delta-u bump value
				LONG iDv = (v1M-v10); // The delta-v bump value

				if( (v00 < vM1) && (v00 < v01) )  // If we are at valley
				{
					iDu = vM1-v00;                 // Choose greater of 1st order diffs
					if( iDu < v00-v01 )
						iDu = v00-v01;
				}

				// The luminance bump value (land masses are less shiny)
				WORD uL = ( v00>1 ) ? 63 : 127;

				switch( D3DFMT_V8U8)//m_BumpMapFormat )
				{
					case D3DFMT_V8U8:
						*pDstT++ = (BYTE)iDu;
						*pDstT++ = (BYTE)iDv;
						break;

					case D3DFMT_L6V5U5:
						*(WORD*)pDstT  = (WORD)( ( (iDu>>3) & 0x1f ) <<  0 );
						*(WORD*)pDstT |= (WORD)( ( (iDv>>3) & 0x1f ) <<  5 );
						*(WORD*)pDstT |= (WORD)( ( ( uL>>2) & 0x3f ) << 10 );
						pDstT += 2;
						break;

					case D3DFMT_X8L8V8U8:
						*pDstT++ = (BYTE)iDu;
						*pDstT++ = (BYTE)iDv;
						*pDstT++ = (BYTE)uL;
						*pDstT++ = (BYTE)0L;
						break;
				}

				// Move one pixel to the left (src is 32-bpp)
				pSrcB0+=4;   pSrcB1+=4;   pSrcB2+=4;
			}

			// Move to the next line
			pSrc += dwSrcPitch;    pDst += dwDstPitch;
		}

		DX8Wrapper::_Peek_Lockable_Texture(pTex[0])->UnlockRect(level);
		surf->Unlock();
		REF_PTR_RELEASE (surf);
	}
	DX8Wrapper::_Upload_Lockable_Texture(pTex[0]);

#else
	surf=pBumpSource->Get_Surface_Level();
	surf->Get_Description(d3dsd);
	pSrc=(unsigned char *)surf->Lock((int *)&dwSrcPitch);

    // Create the bumpmap's surface and texture objects
	m_pBumpTexture[i]=DX8Wrapper::_Create_DX8_Texture(d3dsd.Width,d3dsd.Height,WW3D_FORMAT_U8V8,TextureClass::MIP_LEVELS_1,D3DPOOL_MANAGED,false);

    // Fill the bits of the new texture surface with bits from
    // a private format.

    DX8Wrapper::_Peek_Lockable_Texture(m_pBumpTexture[i])->LockRect( 0, &d3dlr, 0, 0 );
    DWORD dwDstPitch = (DWORD)d3dlr.Pitch;
    BYTE* pDst       = (BYTE*)d3dlr.pBits;

    for( DWORD y=0; y<d3dsd.Height; y++ )
    {
        BYTE* pDstT  = pDst;
        BYTE* pSrcB0 = (BYTE*)pSrc;
        BYTE* pSrcB1 = ( pSrcB0 + dwSrcPitch );
        BYTE* pSrcB2 = ( pSrcB0 - dwSrcPitch );

        if( y == d3dsd.Height-1 )  // Don't go past the last line
            pSrcB1 = pSrcB0;
        if( y == 0 )               // Don't go before first line
            pSrcB2 = pSrcB0;

        for( DWORD x=0; x<d3dsd.Width; x++ )
        {
            LONG v00 = 256-*(pSrcB0+0); // Get the current pixel
            LONG v01 = 256-*(pSrcB0+4); // and the pixel to the right
            LONG vM1 = 256-*(pSrcB0-4); // and the pixel to the left
            LONG v10 = 256-*(pSrcB1+0); // and the pixel one line below.
            LONG v1M = 256-*(pSrcB2+0); // and the pixel one line above.

            LONG iDu = (vM1-v01); // The delta-u bump value
            LONG iDv = (v1M-v10); // The delta-v bump value

            if( (v00 < vM1) && (v00 < v01) )  // If we are at valley
            {
                iDu = vM1-v00;                 // Choose greater of 1st order diffs
                if( iDu < v00-v01 )
                    iDu = v00-v01;
            }

            // The luminance bump value (land masses are less shiny)
            WORD uL = ( v00>1 ) ? 63 : 127;

            switch( D3DFMT_V8U8)//m_BumpMapFormat )
            {
                case D3DFMT_V8U8:
                    *pDstT++ = (BYTE)iDu;
                    *pDstT++ = (BYTE)iDv;
                    break;

                case D3DFMT_L6V5U5:
                    *(WORD*)pDstT  = (WORD)( ( (iDu>>3) & 0x1f ) <<  0 );
                    *(WORD*)pDstT |= (WORD)( ( (iDv>>3) & 0x1f ) <<  5 );
                    *(WORD*)pDstT |= (WORD)( ( ( uL>>2) & 0x3f ) << 10 );
                    pDstT += 2;
                    break;

                case D3DFMT_X8L8V8U8:
                    *pDstT++ = (BYTE)iDu;
                    *pDstT++ = (BYTE)iDv;
                    *pDstT++ = (BYTE)uL;
                    *pDstT++ = (BYTE)0L;
                    break;
            }

            // Move one pixel to the left (src is 32-bpp)
            pSrcB0+=4;   pSrcB1+=4;   pSrcB2+=4;
        }

        // Move to the next line
        pSrc += dwSrcPitch;    pDst += dwDstPitch;
    }

    DX8Wrapper::_Peek_Lockable_Texture(m_pBumpTexture[i])->UnlockRect(0);
    DX8Wrapper::_Upload_Lockable_Texture(m_pBumpTexture[i]);
    surf->Unlock();
#endif

    return S_OK;
}

//-------------------------------------------------------------------------------------------------
/** Create and fill a D3D vertex buffer with water surface vertices */
//-------------------------------------------------------------------------------------------------
HRESULT WaterRenderObjClass::generateVertexBuffer( Int sizeX, Int sizeY, Int vertexSize, Bool doStatic)
{
	m_numVertices=sizeX*sizeY;
	//Assuming dynamic vertex buffer, allocate maximum multiple of required size to allow rendering from
	//different parts of the buffer. 5-15-03: Disabled this since we use DISCARD mode instead to avoid Nvidia Runtime bug. -MW
	//m_numVertices=(65536 / (sizeX*sizeY))*sizeX*sizeY;

	SEA_PATCH_VERTEX* pVertices;

	Setting *setting=&m_settings[m_tod];

	HRESULT hr;

	//default setting for a dynamic vertex buffer
	D3DPOOL pool = D3DPOOL_DEFAULT;
	DWORD usage = D3DUSAGE_WRITEONLY | D3DUSAGE_DYNAMIC;
	DWORD fvf = WATER_MESH_FVF;

	if (doStatic)
	{
		//change settings for a static vertex buffer
		pool = D3DPOOL_MANAGED;
		usage = D3DUSAGE_WRITEONLY;
		fvf=0;// DX8 Docs confusing on this. Say no FVF for vertex shaders. Else DX8_FVF_XYZDUV1;
		m_numVertices=sizeX*sizeY;
	}

	if (m_vertexBufferD3D == nullptr)
	{
		// Create vertex buffer

		if (FAILED(hr=DX8_CREATE_VERTEX_BUFFER(m_pDev, 
			m_numVertices*vertexSize,
			usage,
			fvf,
			pool,
			&m_vertexBufferD3D
		)))
			return hr;
	}

	m_vertexBufferD3DOffset=0;

	if (!doStatic)
		return S_OK;	//only create the buffer, other code will fill it.

	// load results into buffer
	if (FAILED(hr=m_vertexBufferD3D->Lock
	(
		0,
		m_numVertices*sizeof(SEA_PATCH_VERTEX),
		(DX8LockPointer)&pVertices,
		0//D3DLOCK_DISCARD
	)))
		return hr;

	Int x,z;
	for (z=0; z<sizeY; z++)
	{
		for (x=0; x<sizeX; x++)
		{
			pVertices->x=(float)x;
			pVertices->y=m_level;
			pVertices->z=(float)z;

			pVertices->tu=(float)x*PATCH_UV_SCALE;
			pVertices->tv=(float)z*PATCH_UV_SCALE;
			pVertices->c=setting->transparentWaterDiffuse;	//vertex alpha/color
			pVertices++;
		}
	}

	if (FAILED(hr=m_vertexBufferD3D->Unlock())) return hr;

	return S_OK;
}

//-------------------------------------------------------------------------------------------------
/** Create and fill a D3D index buffer with water surface strip indices */
//-------------------------------------------------------------------------------------------------
HRESULT WaterRenderObjClass::generateIndexBuffer(Int sizeX, Int sizeY)
{
	HRESULT hr;

	//Will need SizeY-1 strips, each of length SizeX*2 (2 indices per strip segment).
	//Will also need 2 extra indices to connect each strip to next one (except last strip)
	//Total index buffer size = (SizeY-1)*(SizeX*2+2) - 2 (drop the extra 2 indices from last strip)

	m_numIndices=(sizeY-1)*(sizeX*2+2) - 2;

	//old way

	// Create index buffer
	WORD* pIndices;

	if (FAILED(hr=DX8_CREATE_INDEX_BUFFER(m_pDev, 
		(m_numIndices+2)*sizeof(WORD),
		D3DUSAGE_WRITEONLY,
		D3DFMT_INDEX16,
		D3DPOOL_MANAGED,
		&m_indexBufferD3D
	)))
		return hr;

	if (FAILED(hr=m_indexBufferD3D->Lock
	(
		0,
		m_numIndices*sizeof(WORD),
		(DX8LockPointer)&pIndices,
		0
	)))
		return hr;

	Int i,j,k;

	for (i=0,j=0,k=0; i<m_numIndices; j++)
	{
		for (;k<(sizeX*(j+1)); k++,i+=2)
		{
			pIndices[i]=(UnsignedShort) k+sizeX;
			pIndices[i+1]=(UnsignedShort) k;
		}
		//Generate 4 degenerate triangle to connect current strip to next strip/row of map
		//To do this, we just repeat the last index of first strip and first index of new strip.
		//Any triangles with repeated vertices will be skipped during rendering.
		if (i<m_numIndices) //check if there is at least 1 more strip to go
		{
			pIndices[i]=k-1;
			pIndices[i+1]=k+sizeX;
			i+=2;
		}
	}

	/*Old way
	Int step=1;
	Int psize=(size-1)/step;

	m_numIndices=psize*((psize+1)*2)+(psize*2)-2;


	Int x,z,s_toggle=1;
	for (z=step; z<size; z+=step)
	{
		if (s_toggle)
		{
			for (x=0; x<(size-step); x+=step)
			{
				*pIndices++=(WORD)((z-0)*size+(x));
				*pIndices++=(WORD)((z-step)*size+(x));
			}
				*pIndices++=(WORD)((z-0)*size+(size-1));
			*pIndices++=(WORD)((z-step)*size+(size-1));
			// insert additional degenerate to start next row
			*pIndices++=pIndices[-2];
			*pIndices++=pIndices[-1];
		}
		else
		{
			*pIndices++=(WORD)((z-step)*size+(size-1));
			*pIndices++=(WORD)((z-0)*size+(size-1));
			for (x=size-1; x>0; x-=step)
			{
				*pIndices++=(WORD)((z-step)*size+(x-step));
				*pIndices++=(WORD)((z-0)*size+(x-step));
			}
			// insert additional degenerate to start next row
			*pIndices++=pIndices[-1];
			*pIndices++=pIndices[-1];
		}

		s_toggle=!s_toggle;
	}
*/
	if (FAILED(hr=m_indexBufferD3D->Unlock())) return hr;

	return S_OK;
}

//-------------------------------------------------------------------------------------------------
/** Releases all w3d assets, to prepare for Reset device call. */
//-------------------------------------------------------------------------------------------------
void WaterRenderObjClass::ReleaseResources()
{

	REF_PTR_RELEASE(m_indexBuffer);

	REF_PTR_RELEASE(m_pReflectionTexture);
	SAFE_RELEASE(m_vertexBufferD3D);
	SAFE_RELEASE(m_indexBufferD3D);

	if (m_waterTrackSystem)
		m_waterTrackSystem->ReleaseResources();

	if (m_dwWavePixelShader)
		DX8_DELETE_PIXEL_SHADER(m_pDev, m_dwWavePixelShader);

	if (m_dwWaveVertexShader)
		DX8_DELETE_VERTEX_SHADER(m_pDev, m_dwWaveVertexShader);

	if (m_waterPixelShader)
		DX8_DELETE_PIXEL_SHADER(m_pDev, m_waterPixelShader);

	if (m_trapezoidWaterPixelShader)
		DX8_DELETE_PIXEL_SHADER(m_pDev, m_trapezoidWaterPixelShader);

	if (m_riverWaterPixelShader)
		DX8_DELETE_PIXEL_SHADER(m_pDev, m_riverWaterPixelShader);

	m_dwWavePixelShader=0;
	m_dwWaveVertexShader=0;
	m_waterPixelShader = 0;
	m_trapezoidWaterPixelShader=0;
	m_riverWaterPixelShader=0;

	for (Int i=0; i<2; i++)
	{
		if (m_shaderWaterPixelShader[i])
		{
			DX8_DELETE_PIXEL_SHADER(m_pDev, m_shaderWaterPixelShader[i]);
		}

		if (m_shaderRiverPixelShader[i])
		{
			DX8_DELETE_PIXEL_SHADER(m_pDev, m_shaderRiverPixelShader[i]);
		}

		if (m_shaderWaterSwellPixelShader[i])
		{
			DX8_DELETE_PIXEL_SHADER(m_pDev, m_shaderWaterSwellPixelShader[i]);
		}

		if (m_shaderWaterRadialPixelShader[i])
		{
			DX8_DELETE_PIXEL_SHADER(m_pDev, m_shaderWaterRadialPixelShader[i]);
		}

		if (m_shaderWaterRichPixelShader[i])
		{
			DX8_DELETE_PIXEL_SHADER(m_pDev, m_shaderWaterRichPixelShader[i]);
		}

		if (m_shaderRiverRichPixelShader[i])
		{
			DX8_DELETE_PIXEL_SHADER(m_pDev, m_shaderRiverRichPixelShader[i]);
		}

		m_shaderWaterPixelShader[i]=0;
		m_shaderRiverPixelShader[i]=0;
		m_shaderWaterSwellPixelShader[i]=0;
		m_shaderWaterRadialPixelShader[i]=0;
		m_shaderWaterRichPixelShader[i]=0;
		m_shaderRiverRichPixelShader[i]=0;
	}

	if (m_shaderWaterSwellVertexShader)
	{
		DX8_DELETE_VERTEX_SHADER(m_pDev, m_shaderWaterSwellVertexShader);
	}

	if (m_shaderWaterRadialVertexShader)
	{
		DX8_DELETE_VERTEX_SHADER(m_pDev, m_shaderWaterRadialVertexShader);
	}

	if (m_shaderWaterFlatVertexShader)
	{
		DX8_DELETE_VERTEX_SHADER(m_pDev, m_shaderWaterFlatVertexShader);
	}

	m_shaderWaterSwellVertexShader=0;
	m_shaderWaterRadialVertexShader=0;
	m_shaderWaterFlatVertexShader=0;
	REF_PTR_RELEASE(m_radialVertices);
	for (Int i=0; i<5; i++)
	{
		REF_PTR_RELEASE(m_radialIndices[i]);
	}
	REF_PTR_RELEASE(m_waterMaskTexture);
	m_waterMaskMap=nullptr;
	REF_PTR_RELEASE(m_openWaterTexture);
	m_openWaterMap=nullptr;
	REF_PTR_RELEASE(m_swellTexture);
	m_swellSource=nullptr;
	REF_PTR_RELEASE(m_foamFile);
	m_foamSource=nullptr;
	SAFE_RELEASE(m_refractionTexture);
	SAFE_RELEASE(m_reflectionTexture);
	SAFE_RELEASE(m_reflectionDepth);
	m_reflectionSource = nullptr;
	REF_PTR_RELEASE(m_normalTexture);
	REF_PTR_RELEASE(m_foamTexture);
	REF_PTR_RELEASE(m_heightTexture);
	m_heightTextureMap=nullptr;
}

//-------------------------------------------------------------------------------------------------
/** (Re)allocates all W3D assets after a reset.. */
//-------------------------------------------------------------------------------------------------
void WaterRenderObjClass::ReAcquireResources()
{
	StartupStepClock clock("Water resources");
	HRESULT hr;

	m_indexBuffer=NEW_REF(DX8IndexBufferClass,(6));
	// Fill up the IB
	{
		DX8IndexBufferClass::WriteLockClass lockIdxBuffer(m_indexBuffer);
		UnsignedShort *ib=lockIdxBuffer.Get_Index_Array();
		//quad of 2 triangles:
		//	3-----2
		//  |    /|
		//  |  /  |
		//	|/    |
		//  0-----1
		ib[0]=3;
		ib[1]=0;
		ib[2]=2;
		ib[3]=2;
		ib[4]=0;
		ib[5]=1;
	}

	m_pDev=DX8Wrapper::_Get_D3D_Device8();

	//We're using the same grid for either 3D Water Mesh or Pixel/Vertex shader.  Just
	//allocate the right size depending on usage
	if (m_meshData)
	{
		//Create new grid data
		if (FAILED(generateIndexBuffer(m_gridCellsX+1,m_gridCellsY+1)))
			return;
		if (FAILED(generateVertexBuffer(m_gridCellsX+1,m_gridCellsY+1,sizeof(MaterMeshVertexFormat),false)))
			return;
	}
	else
	if (m_waterType == WATER_TYPE_2_PVSHADER)
	{
		//pixel/vertex shader based water assets.
		if (FAILED(hr=generateIndexBuffer(PATCH_SIZE,PATCH_SIZE)))
			return;

		if (FAILED(hr=generateVertexBuffer(PATCH_SIZE,PATCH_SIZE,sizeof(SEA_PATCH_VERTEX),true)))
			return;

		//shader decleration
		DWORD Declaration[]=
		{
			(D3DVSD_STREAM(0)),
			(D3DVSD_REG(0, D3DVSDT_FLOAT3)), // Position
			(D3DVSD_REG(1, D3DVSDT_D3DCOLOR)), // Diffuse
			(D3DVSD_REG(2, D3DVSDT_FLOAT2)), // Bump map texture
			(D3DVSD_END())
		};

		hr = W3DShaderManager::LoadAndCreateD3DShader("shaders\\wave.pso", &Declaration[0], 0, false, &m_dwWavePixelShader);
		if (FAILED(hr))
			return;

		hr = W3DShaderManager::LoadAndCreateD3DShader("shaders\\wave.vso", &Declaration[0], 0, true, &m_dwWaveVertexShader);
		if (FAILED(hr))
			return;

		// Create reflection texture
		m_pReflectionTexture = DX8Wrapper::Create_Render_Target (SEA_REFLECTION_SIZE, SEA_REFLECTION_SIZE);
	}

	if (m_waterTrackSystem)
		m_waterTrackSystem->ReAcquireResources();
	clock.mark("index and grid buffers");

	if (W3DShaderManager::getChipset() >= DC_GENERIC_PIXEL_SHADER_1_1)
	{
		// Pre-assembled from the .nvp sources beside the other shipped shaders, so
		// the engine needs no runtime assembler. Pixel shaders ignore the
		// declaration, but the loader signature still takes one.
		static const DWORD water_declaration[] = { D3DVSD_END() };
		W3DShaderManager::LoadAndCreateD3DShader("shaders\\riverwater.pso", water_declaration, 0, false, &m_riverWaterPixelShader);
		W3DShaderManager::LoadAndCreateD3DShader("shaders\\water.pso", water_declaration, 0, false, &m_waterPixelShader);
		W3DShaderManager::LoadAndCreateD3DShader("shaders\\trapezoidwater.pso", water_declaration, 0, false, &m_trapezoidWaterPixelShader);
		clock.mark("classic water shaders");

#if defined(BUILD_WITH_D3D9)
		if (W3DShaderManager::supportsPixelShader2a())
		{
			const char *waterFiles[2] = { "shaders\\shaderwater.pso", "shaders\\shaderwaterpacked.pso" };
			const char *riverFiles[2] = { "shaders\\shaderriver.pso", "shaders\\shaderriverpacked.pso" };
			for (Int i=0; i<2; i++)
			{
				if (FAILED(W3DShaderManager::LoadAndCreateD3DShader(waterFiles[i], nullptr, 0, false, &m_shaderWaterPixelShader[i])))
				{
					m_shaderWaterPixelShader[i] = 0;
				}
				if (FAILED(W3DShaderManager::LoadAndCreateD3DShader(riverFiles[i], nullptr, 0, false, &m_shaderRiverPixelShader[i])))
				{
					m_shaderRiverPixelShader[i] = 0;
				}
			}
			clock.mark("shader water and river shaders");
			createNormalTexture();
			clock.mark("normal texture");
			createFoamTexture();
			clock.mark("foam texture");

			// The vertex shaders read the fixed-function vertex format, so the declaration only has to be valid.
			const DX8Caps *caps = DX8Wrapper::Get_Current_Caps();
			DWORD swellDeclaration[] =
			{
				D3DVSD_STREAM(0),
				D3DVSD_REG(0, D3DVSDT_FLOAT3),
				D3DVSD_END()
			};
			m_vertexTextureFetch = caps->Get_Vertex_Shader_Major_Version() >= 3 && Supports_Vertex_Texture(D3DFMT_A8R8G8B8);
			clock.mark("vertex texture check");
			if (caps->Get_Vertex_Shader_Major_Version() >= 3 && caps->Get_Pixel_Shader_Major_Version() >= 3)
			{
				if (FAILED(W3DShaderManager::LoadAndCreateD3DShader("shaders\\shaderwaterflat.vso", swellDeclaration, 0, true, &m_shaderWaterFlatVertexShader)))
				{
					m_shaderWaterFlatVertexShader = 0;
				}
				const char *richWaterFiles[2] = { "shaders\\shaderwaterrich.pso", "shaders\\shaderwaterrichpacked.pso" };
				const char *richRiverFiles[2] = { "shaders\\shaderriverrich.pso", "shaders\\shaderriverrichpacked.pso" };
				for (Int i=0; i<2; i++)
				{
					if (FAILED(W3DShaderManager::LoadAndCreateD3DShader(richWaterFiles[i], nullptr, 0, false, &m_shaderWaterRichPixelShader[i])))
					{
						m_shaderWaterRichPixelShader[i] = 0;
					}
					if (FAILED(W3DShaderManager::LoadAndCreateD3DShader(richRiverFiles[i], nullptr, 0, false, &m_shaderRiverRichPixelShader[i])))
					{
						m_shaderRiverRichPixelShader[i] = 0;
					}
				}
			}
			clock.mark("rich water shaders");
			if (caps->Get_Vertex_Shader_Major_Version() >= 3 && caps->Get_Pixel_Shader_Major_Version() >= 3 && Supports_Vertex_Texture(D3DFMT_A8R8G8B8))
			{
				if (FAILED(W3DShaderManager::LoadAndCreateD3DShader("shaders\\shaderwaterswell.vso", swellDeclaration, 0, true, &m_shaderWaterSwellVertexShader)))
				{
					m_shaderWaterSwellVertexShader = 0;
				}
				const char *swellFiles[2] = { "shaders\\shaderwaterswell.pso", "shaders\\shaderwaterswellpacked.pso" };
				for (Int i=0; i<2; i++)
				{
					if (FAILED(W3DShaderManager::LoadAndCreateD3DShader(swellFiles[i], nullptr, 0, false, &m_shaderWaterSwellPixelShader[i])))
					{
						m_shaderWaterSwellPixelShader[i] = 0;
					}
				}

				if (FAILED(W3DShaderManager::LoadAndCreateD3DShader("shaders\\shaderwaterradial.vso", swellDeclaration, 0, true, &m_shaderWaterRadialVertexShader)))
				{
					m_shaderWaterRadialVertexShader = 0;
				}
				const char *radialFiles[2] = { "shaders\\shaderwaterradial.pso", "shaders\\shaderwaterradialpacked.pso" };
				for (Int i=0; i<2; i++)
				{
					if (FAILED(W3DShaderManager::LoadAndCreateD3DShader(radialFiles[i], nullptr, 0, false, &m_shaderWaterRadialPixelShader[i])))
					{
						m_shaderWaterRadialPixelShader[i] = 0;
					}
				}
			}
			clock.mark("swell and radial shaders");
		}
#endif
	}

	//W3D Invalidate textures after losing the device and since we peek at the textures directly, it won't
	//know to reinit them for us.  Do it here manually:
	if (m_riverTexture && !m_riverTexture->Is_Initialized())
		m_riverTexture->Init();
	if (m_waterNoiseTexture && !m_waterNoiseTexture->Is_Initialized())
		m_waterNoiseTexture->Init();
	if (m_riverAlphaEdge && !m_riverAlphaEdge->Is_Initialized())
		m_riverAlphaEdge->Init();
	if (m_waterSparklesTexture && !m_waterSparklesTexture->Is_Initialized())
		m_waterSparklesTexture->Init();
	if (m_whiteTexture && !m_whiteTexture->Is_Initialized())
	{	m_whiteTexture->Init();
		SurfaceClass *surface=m_whiteTexture->Get_Surface_Level();
		int pitch;
		void *pBits = surface->Lock(&pitch);
		const unsigned int bytesPerPixel = surface->Get_Bytes_Per_Pixel();
		surface->Draw_Pixel(0, 0, 0xffffffff, bytesPerPixel, pBits, pitch);
		surface->Unlock();
		REF_PTR_RELEASE(surface);
	}
}

void WaterRenderObjClass::load()
{
	if (m_waterTrackSystem)
		m_waterTrackSystem->loadTracks();
}

//-------------------------------------------------------------------------------------------------
/** Initializes water with dimensions and parent scene.
	* During rendering, we will render a water surface of given dimensions
	* and reflect the parent scene in its surface.  For now, waters are
	* forced to be rectangles. */
//-------------------------------------------------------------------------------------------------
Int WaterRenderObjClass::init(Real waterLevel, Real dx, Real dy, SceneClass *parentScene, WaterType type)
{
	StartupStepClock clock("Water");

	m_fBumpFrame=0;
	m_fBumpScale=SEA_BUMP_SCALE;

	m_dx=dx;
	m_dy=dy;
	m_level=waterLevel;

	m_LastUpdateTime=timeGetTime();
	m_uScrollPerMs=0.001f;
	m_vScrollPerMs=0.001f;
	m_uOffset=0;
	m_vOffset=0;

	m_parentScene=parentScene;
	m_waterType = type;

	/// Hack for now
	//m_waterType = WATER_TYPE_0_TRANSLUCENT;

	///@todo: calculate a real normal/distance for arbitrary planes.
	m_planeNormal=Vector3(0,0,1);		//water plane normal
	m_planeDistance=m_level;	//water plane distance(always at zero for now)

	m_meshLight=NEW_REF(LightClass,(LightClass::DIRECTIONAL));
	m_meshLight->Set_Ambient(Vector3(0.1f,0.1f,0.1f));
	m_meshLight->Set_Diffuse(Vector3(1.0f,1.0f,1.0f));
	m_meshLight->Set_Specular(Vector3(1.0f,1.0f,1.0f));
	m_meshLight->Set_Position(Vector3(1000,1000,1000));
	//testLight->Set_Spot_Direction(Vector3(TheGlobalData->m_terrainLightX,TheGlobalData->m_terrainLightY,TheGlobalData->m_terrainLightZ));
	m_meshLight->Set_Spot_Direction(Vector3(-0.57f,-0.57f,-0.57f));

	//Setup material for 3D Mesh water.
	m_meshVertexMaterialClass=NEW_REF(VertexMaterialClass,());
	m_meshVertexMaterialClass->Set_Shininess(20.0);
	m_meshVertexMaterialClass->Set_Ambient(1.0f,1.0f,1.0f);
	m_meshVertexMaterialClass->Set_Diffuse(1.0f,1.0f,1.0f);
	m_meshVertexMaterialClass->Set_Specular(0.5,0.5,0.5);
	m_meshVertexMaterialClass->Set_Opacity(WATER_MESH_OPACITY);
	m_meshVertexMaterialClass->Set_Lighting(true);

	//
	// assign the data from the WaterSettings[] global to the data for this
	// render object (we at present only have one water plane)
	//
	loadSetting( &m_settings[ TIME_OF_DAY_MORNING ], TIME_OF_DAY_MORNING );
	loadSetting( &m_settings[ TIME_OF_DAY_AFTERNOON ], TIME_OF_DAY_AFTERNOON );
	loadSetting( &m_settings[ TIME_OF_DAY_EVENING ], TIME_OF_DAY_EVENING );
	loadSetting( &m_settings[ TIME_OF_DAY_NIGHT ], TIME_OF_DAY_NIGHT );
	clock.mark("sky and water textures for 4 times of day");

	Set_Sort_Level(2);	//force water to be drawn after all other non translucent objects in scene.
	Set_Force_Visible(TRUE);	//water is always visible since it's a composite object made of multiple planes all over the map.

	ReAcquireResources();
	clock.mark("buffers, render targets and shaders");
#if 0	//MD does not support the old bump-mapped water at all so no point loading textures. -MW 8-11-03
	if (type == WATER_TYPE_2_PVSHADER || (W3DShaderManager::getChipset() >= DC_GENERIC_PIXEL_SHADER_1_1))
	{
		//geforce3 specific water requires some extra D3D assets
		m_pDev=DX8Wrapper::_Get_D3D_Device8();
		//save previous thumbnail mode
		bool thumbnails_enabled = WW3D::Get_Thumbnail_Enabled();
		WW3D::Set_Thumbnail_Enabled(false);

		//load bump map textures off disk
		TextureClass *pBumpSource;	//temporary textures in a format W3D understands
		TextureClass *pBumpSource2;	//temporary textures in a format W3D understands
		Int i;
		i=NUM_BUMP_FRAMES;
		while (i--)
		{
			char bump_name[128];

			sprintf(bump_name,"caust%.2d.tga",i);
			pBumpSource=WW3DAssetManager::Get_Instance()->Get_Texture(bump_name);
			sprintf(bump_name,"caustS%.2d.tga",i);
			pBumpSource2=WW3DAssetManager::Get_Instance()->Get_Texture(bump_name);
			initBumpMap(m_pBumpTexture+i, pBumpSource);
			initBumpMap(m_pBumpTexture2+i, pBumpSource2);
			WW3DAssetManager::Get_Instance()->Release_Texture(pBumpSource);
			WW3DAssetManager::Get_Instance()->Release_Texture(pBumpSource2);
			REF_PTR_RELEASE(pBumpSource);
			REF_PTR_RELEASE(pBumpSource2);
		}
		//restore previous thumpnail mode
		WW3D::Set_Thumbnail_Enabled(thumbnails_enabled);
	}
#endif

	//Setup material for regular water
	m_vertexMaterialClass=VertexMaterialClass::Get_Preset(VertexMaterialClass::PRELIT_DIFFUSE);



	m_shaderClass = zFillAlphaShader;//ShaderClass::_PresetAlphaShader;ShaderClass::_PresetOpaqueShader;//detailOpaqueShader;
	m_shaderClass.Set_Cull_Mode(ShaderClass::CULL_MODE_DISABLE);	//water should be visible from both sides

	//Assets used for all types of water
	m_alphaClippingTexture=WW3DAssetManager::Get_Instance()->Get_Texture(SKYBODY_TEXTURE);

#ifdef CLIP_GEOMETRY_TO_PLANE
	m_alphaClippingTexture=WW3DAssetManager::Get_Instance()->Get_Texture("alphaclip.tga");
#endif

	clock.mark("sky body texture");

	m_skyBox = ((W3DAssetManager*)W3DAssetManager::Get_Instance())->Create_Render_Obj( "new_skybox", TheGlobalData->m_skyBoxScale, 0);
	clock.mark("skybox model");

	//Enable clamping on all textures used by the skybox (to reduce corner seams).
	if (m_skyBox && m_skyBox->Class_ID() == RenderObjClass::CLASSID_MESH)
	{
		MeshClass *mesh=(MeshClass*) m_skyBox;
		MaterialInfoClass	*material = mesh->Get_Material_Info();

		for (Int i=0; i<material->Texture_Count(); i++)
		{
			if (material->Peek_Texture(i))
			{
				material->Peek_Texture(i)->Get_Filter().Set_U_Addr_Mode(TextureFilterClass::TEXTURE_ADDRESS_CLAMP);
				material->Peek_Texture(i)->Get_Filter().Set_V_Addr_Mode(TextureFilterClass::TEXTURE_ADDRESS_CLAMP);
			}
		}

		REF_PTR_RELEASE(material);
	}

	m_riverTexture=WW3DAssetManager::Get_Instance()->Get_Texture(TheWaterTransparency->m_standingWaterTexture.str());

	//For some reason setting a null texture does not result in 0xffffffff for pixel shaders so using explicit "white" texture.
	m_whiteTexture=MSGNEW("TextureClass") TextureClass(1,1,WW3D_FORMAT_A4R4G4B4,MIP_LEVELS_1);
	SurfaceClass *surface=m_whiteTexture->Get_Surface_Level();
	int pitch;
	void *pBits = surface->Lock(&pitch);
	const unsigned int bytesPerPixel = surface->Get_Bytes_Per_Pixel();
	surface->Draw_Pixel(0, 0, 0xffffffff, bytesPerPixel, pBits, pitch);
	surface->Unlock();
	REF_PTR_RELEASE(surface);

	m_waterNoiseTexture=WW3DAssetManager::Get_Instance()->Get_Texture("Noise0000.tga");
	m_riverAlphaEdge=WW3DAssetManager::Get_Instance()->Get_Texture("TWAlphaEdge.tga");
	m_waterSparklesTexture=WW3DAssetManager::Get_Instance()->Get_Texture("WaterSurfaceBubbles.tga");
#ifdef DRAW_WATER_WAKES
	m_waterTrackSystem = NEW WaterTracksRenderSystem;
	m_waterTrackSystem->init();
#endif
	clock.mark("river, noise, edge and sparkle textures");

	return 0;
}

void WaterRenderObjClass::updateMapOverrides()
{
	if (m_riverTexture && TheWaterTransparency->m_standingWaterTexture.compareNoCase(m_riverTexture->Get_Texture_Name()) != 0)
	{
		REF_PTR_RELEASE(m_riverTexture);
		m_riverTexture = WW3DAssetManager::Get_Instance()->Get_Texture(TheWaterTransparency->m_standingWaterTexture.str());

		// The new texture may reuse the old one's address, which findSwellTexture and findFoamTexture key on.
		REF_PTR_RELEASE(m_swellTexture);
		m_swellSource = nullptr;
		REF_PTR_RELEASE(m_foamFile);
		m_foamSource = nullptr;
	}
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void WaterRenderObjClass::reset()
{

	// for vertex animated water mesh reset the values
	if( m_meshData)
	{
		Int i, j;
		WaterMeshData *pData;
		Int	mx = m_gridCellsX + 1;
		Int my = m_gridCellsY + 1;

		// go through each mesh point and adjust the height according to the velocity
		for( j = 0, pData = m_meshData; j < (my + 2); j++ )
		{

			for( i = 0; i < (mx + 2); i++ )
			{

				// areset grid values for this cell
				pData->velocity = 0.0f;
				pData->height = 0.0f;
				pData->preferredHeight = 0.0f;
				pData->status = WaterRenderObjClass::AT_REST;

				// on to the next one
				pData++;

			}

		}

		// mesh data is no longer in motion
		m_meshInMotion = FALSE;

	}

	if (m_waterTrackSystem)
		m_waterTrackSystem->reset();
}

void WaterRenderObjClass::enableWaterGrid(Bool state)
{
	m_doWaterGrid = state;

	m_drawingRiver = false;
	m_disableRiver = false;

	if (state && m_meshData == nullptr)
	{
		//water type has changed, must allocate necessary assets for new water.
		//contains the current deformed water surface z(height) values.  With 1 vertex invisible border
		//around surface to speed up normal calculations.
		m_meshDataSize = (m_gridCellsX+1+2)*(m_gridCellsY+1+2);
		m_meshData=NEW WaterMeshData[ m_meshDataSize ];
		memset(m_meshData,0,sizeof(WaterMeshData)*(m_gridCellsX+1+2)*(m_gridCellsY+1+2));
		reset();

		//Release existing grid data
		SAFE_RELEASE(m_vertexBufferD3D);
		SAFE_RELEASE(m_indexBufferD3D);

		//Create new grid data
		if (FAILED(generateIndexBuffer(m_gridCellsX+1,m_gridCellsY+1)))
			return;
		if (FAILED(generateVertexBuffer(m_gridCellsX+1,m_gridCellsY+1,sizeof(MaterMeshVertexFormat),false)))
			return;
	}
}

// ------------------------------------------------------------------------------------------------
// Tuning the water means seeing each change, so cheat builds reload Water.ini when it is saved.
// ------------------------------------------------------------------------------------------------
void WaterRenderObjClass::reloadEditedIni()
{
#if defined(RTS_DEBUG) || defined(_ALLOW_DEBUG_CHEATS_IN_RELEASE)
	const char *const fileName = "Data\\INI\\Water.ini";
	static LooseFileWatch watch(fileName);
	if (!watch.hasChanged())
	{
		return;
	}

	try
	{
		reloadWaterINI(fileName);
	}
	catch (...)
	{
		RENDER_LOG(("Water.ini stopped at an error, so only the keys above it took effect until the next save"));
		return;
	}

	for (Int i=TIME_OF_DAY_FIRST; i<TIME_OF_DAY_COUNT; i++)
	{
		REF_PTR_RELEASE(m_settings[i].skyTexture);
		REF_PTR_RELEASE(m_settings[i].waterTexture);
		loadSetting(&m_settings[i], (TimeOfDay)i);
	}
	updateMapOverrides();
	RENDER_LOG(("Water.ini reloaded"));
#endif
}

// ------------------------------------------------------------------------------------------------
/** Update phase for water if we need it. */
// ------------------------------------------------------------------------------------------------
void WaterRenderObjClass::update()
{
	reloadEditedIni();

	// TheSuperHackers @tweak The water movement time step is now decoupled from the render update.
#if defined(GENONLINE)
	// GenOnline @bugfix arcticdolphin 09/12/2026 The water steps are authored per base frame.
	Real timeScale = TheFramePacer->getActualLogicTimeScaleOverFpsRatio() / (Real)LOGICFRAMES_PER_BASEFRAME;
#else
	Real timeScale = TheFramePacer->getActualLogicTimeScaleOverFpsRatio();
#endif

	// Uncapped logic speeds the water up with the fps, so there WaterAnimationFps moves it at most a logic frame per step.
	const Bool logicUncapped = TheFramePacer->getActualLogicTimeScaleFps() >= RenderFpsPreset::UncappedFpsValue;
	const Int animationFps = TheWaterTransparency->m_waterAnimationFps;
	if (animationFps > 0)
	{
		const Real interval = 1.0f / (Real)clamp(animationFps, 30, 60);
		m_animationPendingStep += timeScale;
		m_animationPendingTime += TheFramePacer->getUpdateTime();
		if (m_animationPendingTime < interval)
		{
			timeScale = 0.0f;
		}
		else
		{
			timeScale = logicUncapped ? min(m_animationPendingStep, 1.0f) : m_animationPendingStep;
			m_animationPendingStep = 0.0f;
			m_animationPendingTime = min(m_animationPendingTime - interval, interval);
		}
	}
	else
	{
		m_animationPendingStep = 0.0f;
		m_animationPendingTime = 0.0f;
	}

	{
		constexpr const Real MagicOffset = 0.0125f * 33 / 5000; ///< the work of top Munkees; do not question it

		m_riverVOrigin += 0.002f * timeScale;
		m_riverXOffset += (Real)(MagicOffset * timeScale);
		m_riverYOffset += (Real)(2 * MagicOffset * timeScale);

		// This moves offsets towards zero when smaller -1.0 or larger 1.0
		m_riverXOffset -= (Int)m_riverXOffset;
		m_riverYOffset -= (Int)m_riverYOffset;

		m_fBumpFrame += timeScale;
		if (m_fBumpFrame >= NUM_BUMP_FRAMES)
			m_fBumpFrame = 0.0f;

		// for vertex animated water we need to update the vector field
		if( m_doWaterGrid && m_meshInMotion == TRUE )
		{
			const Real PREFERRED_HEIGHT_FUDGE = 1.0f;		///< this is close enough to at rest
			const Real AT_REST_VELOCITY_FUDGE = 1.0f;		///< when we're close enough to at rest height and velocity we will stop
			const Real WATER_DAMPENING = 0.93f;					///< use with up force of 15.0
			Int i, j;
			Int	mx = m_gridCellsX+1;
			Int my = m_gridCellsY+1;
			WaterMeshData *pData;

			//
			// we will mark the mesh as clean now ... if any of the fields are still in motion
			// they will continue to mark the mesh as dirty so processing continues next frame
			//
			m_meshInMotion = FALSE;

			// go through each mesh point and adjust the height according to the velocity
			for( j = 0, pData = m_meshData; j < (my + 2); j++ )
			{

				for( i = 0; i < (mx + 2); i++ )
				{

					// only pay attention to mesh points that are in motion
					if( BitIsSet( pData->status, WaterRenderObjClass::IN_MOTION ) )
					{

						// DAMPENING to slow the changes down
						pData->velocity *= WATER_DAMPENING;

						// if the height here is below our preferred height, we want to add upward force to counteract it
						if( pData->height < pData->preferredHeight )
							pData->velocity -= TheGlobalData->m_gravity * 3.0f;
						else
							pData->velocity += TheGlobalData->m_gravity * 3.0f;

						// adjust the height at this grid location according to the current velocity
						pData->height = pData->height + pData->velocity;

						//
						// if we are close enough to our preferred height and our velocity is small enough
						// this will be our resting location
						//
						if( fabs( pData->height - pData->preferredHeight ) < PREFERRED_HEIGHT_FUDGE &&
								fabs( pData->velocity ) < AT_REST_VELOCITY_FUDGE )
						{

							BitClear( pData->status, WaterRenderObjClass::IN_MOTION );
							pData->height = pData->preferredHeight;
							pData->velocity = 0.0f;

						}
						else
						{

							// there is still motion in the mesh, we need to process next frame
							m_meshInMotion = TRUE;

						}

					}

					// on to the next one
					pData++;

				}

			}

		}

	}

}


//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void WaterRenderObjClass::replaceSkyboxTexture(const AsciiString& oldTexName, const AsciiString& newTextName)
{
	W3DAssetManager* assetManager = ((W3DAssetManager*)W3DAssetManager::Get_Instance());

	assetManager->replacePrototypeTexture(m_skyBox, oldTexName.str(), newTextName.str());

	//Enable clamping on all textures used by the skybox (to reduce corner seams).
	if (m_skyBox && m_skyBox->Class_ID() == RenderObjClass::CLASSID_MESH)
	{
		MeshClass *mesh=(MeshClass*) m_skyBox;
		MaterialInfoClass	*material = mesh->Get_Material_Info();

		for (Int i=0; i<material->Texture_Count(); i++)
		{
			if (material->Peek_Texture(i))
			{
				material->Peek_Texture(i)->Get_Filter().Set_U_Addr_Mode(TextureFilterClass::TEXTURE_ADDRESS_CLAMP);
				material->Peek_Texture(i)->Get_Filter().Set_V_Addr_Mode(TextureFilterClass::TEXTURE_ADDRESS_CLAMP);
			}
		}
	}

}

//-------------------------------------------------------------------------------------------------
/** Adjusts various water/sky rendering settings that depend on time of day. */
//-------------------------------------------------------------------------------------------------
void WaterRenderObjClass::setTimeOfDay(TimeOfDay tod)
{
	m_tod=tod;
	if (m_waterType == WATER_TYPE_2_PVSHADER)
		generateVertexBuffer(PATCH_SIZE,PATCH_SIZE,sizeof(SEA_PATCH_VERTEX),true);	//update the water mesh with new lighting/alpha
}

//-------------------------------------------------------------------------------------------------
/**Copies GDF settings dealing with a particular time of day into our own
	* structures.  Also allocates any required W3D assets (textures). */
//-------------------------------------------------------------------------------------------------
void WaterRenderObjClass::loadSetting( Setting *setting, TimeOfDay timeOfDay )
{
	SurfaceClass::SurfaceDescription surfaceDesc;

	// sanity
	DEBUG_ASSERTCRASH( setting, ("WaterRenderObjClass::loadSetting, null setting") );

	// textures
	setting->skyTexture = WW3DAssetManager::Get_Instance()->Get_Texture( WaterSettings[ timeOfDay ].m_skyTextureFile.str() );
	setting->waterTexture = WW3DAssetManager::Get_Instance()->Get_Texture( WaterSettings[ timeOfDay ].m_waterTextureFile.str() );

	// texelss per unit
	setting->skyTexelsPerUnit = WaterSettings[ timeOfDay ].m_skyTexelsPerUnit;
	setting->waterTexture->Get_Level_Description( surfaceDesc, 0 );
	setting->skyTexelsPerUnit /= (Real)surfaceDesc.Width;

	// water repeat
	setting->waterRepeatCount = WaterSettings[ timeOfDay ].m_waterRepeatCount;

	// U and V scroll per ms
	setting->uScrollPerMs = WaterSettings[ timeOfDay ].m_uScrollPerMs;
	setting->vScrollPerMs = WaterSettings[ timeOfDay ].m_vScrollPerMs;

	//
	// vertex colors
	//
	// bottom left
	setting->vertex00Diffuse = (WaterSettings[ timeOfDay ].m_vertex00Diffuse.red << 16) |
														 (WaterSettings[ timeOfDay ].m_vertex00Diffuse.green << 8) |
														  WaterSettings[ timeOfDay ].m_vertex00Diffuse.blue;
	// top left
	setting->vertex01Diffuse = (WaterSettings[ timeOfDay ].m_vertex01Diffuse.red << 16) |
														 (WaterSettings[ timeOfDay ].m_vertex01Diffuse.green << 8) |
														  WaterSettings[ timeOfDay ].m_vertex01Diffuse.blue;
	// bottom right
	setting->vertex10Diffuse = (WaterSettings[ timeOfDay ].m_vertex10Diffuse.red << 16) |
														 (WaterSettings[ timeOfDay ].m_vertex10Diffuse.green << 8) |
														  WaterSettings[ timeOfDay ].m_vertex10Diffuse.blue;
	// top right
	setting->vertex11Diffuse = (WaterSettings[ timeOfDay ].m_vertex11Diffuse.red << 16) |
														 (WaterSettings[ timeOfDay ].m_vertex11Diffuse.green << 8) |
														  WaterSettings[ timeOfDay ].m_vertex11Diffuse.blue;

	// diffuse water color
	setting->waterDiffuse = (WaterSettings[ timeOfDay ].m_waterDiffuseColor.alpha << 24) |
												  (WaterSettings[ timeOfDay ].m_waterDiffuseColor.red		<< 16) |
													(WaterSettings[ timeOfDay ].m_waterDiffuseColor.green << 8) |
												   WaterSettings[ timeOfDay ].m_waterDiffuseColor.blue;

	// transparent water color
	setting->transparentWaterDiffuse = (WaterSettings[ timeOfDay ].m_transparentWaterDiffuse.alpha << 24) |
																		 (WaterSettings[ timeOfDay ].m_transparentWaterDiffuse.red	 << 16) |
																		 (WaterSettings[ timeOfDay ].m_transparentWaterDiffuse.green << 8) |
																		  WaterSettings[ timeOfDay ].m_transparentWaterDiffuse.blue;

}

//-------------------------------------------------------------------------------------------------
/** Our water may use effects that require run-time rendered textures.  These
	*	textures need to be updated before we start rendering to the main screen
	* render target because D3D doesn't multiple render targets. */
//-------------------------------------------------------------------------------------------------
void WaterRenderObjClass::updateRenderTargetTextures(CameraClass *cam)
{
	if (m_waterType == WATER_TYPE_2_PVSHADER && getClippedWaterPlane(cam, nullptr) &&
		TheTerrainRenderObject && TheTerrainRenderObject->getMap())
		renderMirror(cam);	//generate texture containing reflected scene
}

//-------------------------------------------------------------------------------------------------
/** Reflects a point or direction across the horizontal plane at the given height. */
//-------------------------------------------------------------------------------------------------
static Vector3 reflectAcrossWaterPlane(const Vector3& point, Real planeHeight)
{
	const Vector3 waterNormal(0.0f, 0.0f, 1.0f);
	const Real distance = Vector3::Dot_Product(point, waterNormal) - planeHeight;
	return point - (2.0f * distance * waterNormal);
}

//-------------------------------------------------------------------------------------------------
/** Reflects a camera transform across the water plane at the given height. */
//-------------------------------------------------------------------------------------------------
static Matrix3D reflectCameraTransform(const Matrix3D& transform, Real waterLevel)
{
	// The axes are directions, so they reflect across the plane through the origin.
	return Matrix3D(
		reflectAcrossWaterPlane(transform.Get_X_Vector(), 0.0f),
		reflectAcrossWaterPlane(transform.Get_Y_Vector(), 0.0f),
		reflectAcrossWaterPlane(transform.Get_Z_Vector(), 0.0f),
		reflectAcrossWaterPlane(transform.Get_Translation(), waterLevel));
}

//-------------------------------------------------------------------------------------------------
/** Renders the reflected scene into an offscreen texture. */
//-------------------------------------------------------------------------------------------------
void WaterRenderObjClass::renderMirror(CameraClass *cam)
{
#ifdef EXTENDED_STATS
	if (DX8Wrapper::stats.m_disableWater) {
		return;
	}
#endif
	Matrix3D	OldCameraMatrix=cam->Get_Transform();


	Renderer::Set_Render_Target_With_Z((TextureClass*)m_pReflectionTexture);

	// Clear the backbuffer
	if (WW3D::Begin_Render(false,true,Vector3(0.0f,0.0f,0.0f)) == WW3D_ERROR_OK)	//clearing only z-buffer since background always filled with clouds
	{
		Matrix3D	reflectedTransform(reflectCameraTransform(OldCameraMatrix,m_level));
		cam->Set_Transform( reflectedTransform );

		//Force reflected image to be drawn into full texture size - not a viewport inside texture.
		Vector2 vMin,vMax,vOldMax,vOldMin;
		cam->Get_Viewport(vOldMin,vOldMax);
		vMax.X=vMax.Y=1.0f;
		vMin.X=vMin.Y=0.0f;
		cam->Set_Viewport(vMin,vMax);

		cam->Apply();	//force an update of all the camera dependent parameters like frustum clip planes

		//flip the winding order of polygons to draw the reflected back sides.
		ShaderClass::Invert_Backface_Culling(true);

		// Render the scene
		renderSky();
		if (m_tod == TIME_OF_DAY_NIGHT)
			renderSkyBody(&reflectedTransform);

		WW3D::Render(m_parentScene,cam);

		cam->Set_Transform(OldCameraMatrix);	//restore original non-reflected matrix
		cam->Set_Viewport(vOldMin,vOldMax);

		cam->Apply();	//force an update of all the camera dependent parameters like frustum clip planes

		ShaderClass::Invert_Backface_Culling(false);

		WW3D::End_Render(false);
	}

	// Change the rendertarget back to the main backbuffer
	Renderer::Set_Default_Render_Target();
}

//-------------------------------------------------------------------------------------------------
/** Renders (draws) the water.
	*	Algorithm:
	*	Draw reflected scene.
	*	Draw reflected sky layer(s) and bodies.
	*	Clear Zbuffer
	*	Fill Zbuffer by drawing water surface (allows proper sorting into regular scene).
	*	Draw non-reflected scene (done in regular app render loop).
	*
	*	This algorithm doesn't apply to translucent water, which is rendered into a
	*   texture and rendered at end of scene. */
//-------------------------------------------------------------------------------------------------
//DECLARE_PERF_TIMER(Water)
void WaterRenderObjClass::Render(RenderInfoClass & rinfo)
{
	//USE_PERF_TIMER(Water)
	if (TheTerrainRenderObject && !TheTerrainRenderObject->getMap())
		return;	//no map has been loaded yet.

	if (((RTS3DScene *)rinfo.Camera.Get_User_Data())->getCustomPassMode() == SCENE_PASS_ALPHA_MASK ||
		((SceneClass *)rinfo.Camera.Get_User_Data())->Get_Extra_Pass_Polygon_Mode() == SceneClass::EXTRA_PASS_CLEAR_LINE)
		return;	//water is not drawn in wireframe or custom scene passes

#ifdef EXTENDED_STATS
	if (DX8Wrapper::stats.m_disableWater) {
		return;
	}
#endif
	if (ShaderClass::Is_Backface_Culling_Inverted())
		return;	//the water object will not reflect in itself, so don't do anything if rendering a mirror.

	//this water type needs to rendered after the rest of scene, so buffer it up for later

	// If static sort lists are enabled and this mesh has a sort level, put it on the list instead
	// of rendering it.
	unsigned int sort_level = (unsigned int)Get_Sort_Level();

	if (WW3D::Are_Static_Sort_Lists_Enabled() && sort_level != SORT_LEVEL_NONE)
	{
		WW3D::Add_To_Static_Sort_List(this, sort_level);
		return;
	}

	m_renderCamera = &rinfo.Camera;

	switch(m_waterType)
	{
		case WATER_TYPE_0_TRANSLUCENT:
		case WATER_TYPE_3_GRIDMESH:
			//Draw the water surface as a bunch of alpha blended tiles covering areas where water is visible
			renderWater();
			if (!m_drawingRiver || m_disableRiver) {
				renderWaterMesh();	//Draw water surface as 3D deforming mesh if it's enabled on this map.
			}
			break;

		case WATER_TYPE_2_PVSHADER:
			//Pixel/Vertex Shader based water which uses an off-screen rendered reflection texture
			drawSea(rinfo);	//draw water surface
			break;

		case WATER_TYPE_1_FB_REFLECTION:
			{
				//Normal frame buffer reflection water type. Non translucent.  Legacy code we're not using anymore.
				Matrix3D	OldCameraMatrix=rinfo.Camera.Get_Transform();
				Vector3		WaterNormal(0,0,1);	//normal of plane used for reflection
				Vector4		WaterPlane(WaterNormal.X,WaterNormal.Y,WaterNormal.Z,m_level);	//assume distance to origin 0

				//flip the winding order of polygons to draw the reflected back sides.
				ShaderClass::Invert_Backface_Culling(true);

			#ifdef CLIP_GEOMETRY_TO_PLANE
			  // Set a clip plane, so that only objects above the water are reflected
				WaterPlane.W *= -1.0f;	//flip sign of plane distance for D3D use.

			//	DX8Wrapper::Set_DX8_Clip_Plane( 0, &WaterPlane.X );
			//	DX8Wrapper::Set_DX8_Render_State(D3DRS_CLIPPLANEENABLE, D3DCLIPPLANE0 );	//turn on first clip plane

				// Alternate Clipping Method using alpha testing hack!
				/**************************************************************************************/

				//get current view matrix
				D3DMATRIX curView;
				DX8Wrapper::_Get_DX8_Transform(D3DTS_VIEW, curView);

				//get inverse of view matrix(= view to world matrix)
				D3DMATRIX inv;
				Real det;
				Invert_D3DMATRIX(inv, &det, curView);

				//create clipping matrix by inserting our plane equation into the 1st column
				D3DMATRIX clipMatrix;
				Set_D3DMATRIX_Identity(clipMatrix);
				clipMatrix(0,0)=WaterNormal.X;
				clipMatrix(1,0)=WaterNormal.Y;
				clipMatrix(2,0)=WaterNormal.Z;
				clipMatrix(3,0)=WaterPlane.W+0.5f;
				inv *=clipMatrix;

				// Change texture wrapping mode to 'clamp' for texture stage 1
				DX8Wrapper::Set_DX8_Texture_Stage_State( 1, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
				DX8Wrapper::Set_DX8_Texture_Stage_State( 1, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);

				// Use CameraSpace vertices as input to matrix and use texture wrap mode from stage 1
				DX8Wrapper::Set_DX8_Texture_Stage_State(1, D3DTSS_TEXCOORDINDEX, D3DTSS_TCI_CAMERASPACEPOSITION|1);
				// Two output coordinates are used.
				DX8Wrapper::Set_DX8_Texture_Stage_State(1, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_COUNT2);

				// Set texture generation matrix for stage 1
				DX8Wrapper::_Set_DX8_Transform(D3DTS_TEXTURE1, inv);

				// Disable bilinear filtering
				DX8Wrapper::Set_DX8_Texture_Stage_State(1, D3DTSS_MINFILTER, D3DTEXF_POINT);
				DX8Wrapper::Set_DX8_Texture_Stage_State(1, D3DTSS_MAGFILTER, D3DTEXF_POINT);

				// Pass stage 0 texture data untouched(by modulating with white)
				DX8Wrapper::Set_DX8_Texture_Stage_State( 1, D3DTSS_COLORARG1, D3DTA_TEXTURE );	//stage 1 texture
				DX8Wrapper::Set_DX8_Texture_Stage_State( 1, D3DTSS_COLORARG2, D3DTA_CURRENT );	//previous stage texture
				DX8Wrapper::Set_DX8_Texture_Stage_State( 1, D3DTSS_COLOROP,   D3DTOP_MODULATE );	//module with white => does nothing

				DX8Wrapper::Set_DX8_Texture_Stage_State( 1, D3DTSS_ALPHAARG1, D3DTA_TEXTURE );	//stage 1 texture
				DX8Wrapper::Set_DX8_Texture_Stage_State( 1, D3DTSS_ALPHAARG2, D3DTA_CURRENT );	//previous stage texture
				DX8Wrapper::Set_DX8_Texture_Stage_State( 1, D3DTSS_ALPHAOP,   D3DTOP_MODULATE );	//modulate with clipping texture

				DX8Wrapper::Set_DX8_Render_State(D3DRS_ALPHAREF,0x00);
				DX8Wrapper::Set_DX8_Render_State(D3DRS_ALPHAFUNC,D3DCMP_NOTEQUAL);	//pass pixels who's alpha is not zero
				DX8Wrapper::Set_DX8_Render_State(D3DRS_ALPHATESTENABLE, true);	//test pixels if transparent(clipped) before rendering.

				// Set clipping texture
				m_alphaClippingTexture->Set_U_Addr_Mode(TextureClass::TEXTURE_ADDRESS_CLAMP);
				m_alphaClippingTexture->Set_V_Addr_Mode(TextureClass::TEXTURE_ADDRESS_CLAMP);
				m_alphaClippingTexture->Set_Min_Filter(TextureClass::FILTER_TYPE_NONE);
				m_alphaClippingTexture->Set_Mag_Filter(TextureClass::FILTER_TYPE_NONE);
				m_alphaClippingTexture->Set_Mip_Mapping(TextureClass::FILTER_TYPE_NONE);

				Renderer::Set_Texture(0,m_alphaClippingTexture);

				//TODO: Will have to make sure that the shader system is not resetting my stage 1 setup
				//while rendering the scene

				/*************************************************************************************/
			#endif

			#if 0	// No longer do simple rendering.
				if (TheGlobalData->m_useWaterPlane)
				{
					Matrix3D	reflectedTransform(reflectCameraTransform(OldCameraMatrix,m_level));
					//@todo : Would it be better to create a new camera or change the transform of the
					//existing one?
					rinfo.Camera.Set_Transform( reflectedTransform );
					rinfo.Camera.Apply();	//force an update of all the camera dependent parameters like frustum clip planes

					if(m_useCloudLayer)
					{
						if (TheGlobalData && TheGlobalData->m_drawEntireTerrain)
							m_skyBox->Render(rinfo);
						else
						{
							renderSky();
							if (m_tod == TIME_OF_DAY_NIGHT)
								renderSkyBody(&reflectedTransform);
						}
					}

					WW3D::Render(m_parentScene,&rinfo.Camera);

					rinfo.Camera.Set_Transform(OldCameraMatrix);	//restore original non-reflected matrix
					rinfo.Camera.Apply();	//force an update of all the camera dependent parameters like frustum clip planes

					//clear the z-buffer to remove changes made by objects inside mirror
					Renderer::Clear(false,true,Vector3(0.1f,0.1f,0.1f));
				}
			#endif

			#ifdef CLIP_GEOMETRY_TO_PLANE
				//restore default culling mode
			//	DX8Wrapper::Set_DX8_Render_State(D3DRS_CLIPPLANEENABLE, 0 );	//turn off first clip plane

				//disable texture coordinate generation
				DX8Wrapper::Set_DX8_Texture_Stage_State(1, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
				DX8Wrapper::Set_DX8_Render_State(D3DRS_ALPHATESTENABLE, false);	//disable alpha testing
			#endif

				ShaderClass::Invert_Backface_Culling(false);	//return culling back to normal

				ShaderClass::Invalidate();	//reset shading system so it forces full state set.

				renderWater();
			}
			break;

		default:
			break;
	}

	m_renderCamera = nullptr;

	if (TheGlobalData && TheGlobalData->m_drawSkyBox)
	{
		//center skybox around camera
		Vector3 pos=rinfo.Camera.Get_Position();
		pos.Z = TheGlobalData->m_skyBoxPositionZ;
		m_skyBox->Set_Position(pos);
		m_skyBox->Render(rinfo);
	}

	//Clean up after any pixel shaders.
	//Force render state apply so that the null texture gets applied to D3D, thus releasing shroud reference count.
	Renderer::Apply_Render_State_Changes();
	Renderer::Invalidate_Cached_Render_States();

	if (m_waterTrackSystem)
		m_waterTrackSystem->flush(rinfo);

//	renderWaterMesh();
//	renderWaterWave();
}

//-------------------------------------------------------------------------------------------------
/** Clips the water plane to the current camera frustum and returns a bounding
	* box enclosing the clipped plane.  Returns false if water plane is not visible. */
//-------------------------------------------------------------------------------------------------
Bool WaterRenderObjClass::getClippedWaterPlane(CameraClass *cam, AABoxClass *box)
{
	const FrustumClass & frustum = cam->Get_Frustum();

	ClipPolyClass	ClippedPoly0;
	ClipPolyClass	ClippedPoly1;

	///@todo: generate proper sized polygon
	ClippedPoly0.Reset();
	ClippedPoly0.Add_Vertex(Vector3(0,0,m_level));
	ClippedPoly0.Add_Vertex(Vector3(0,m_dy,m_level));
	ClippedPoly0.Add_Vertex(Vector3(m_dx,m_dy,m_level));
	ClippedPoly0.Add_Vertex(Vector3(m_dx,0,m_level));

	//clip against all 6 frustum planes
	ClippedPoly0.Clip(frustum.Planes[0],ClippedPoly1);
	ClippedPoly1.Clip(frustum.Planes[1],ClippedPoly0);
	ClippedPoly0.Clip(frustum.Planes[2],ClippedPoly1);
	ClippedPoly1.Clip(frustum.Planes[3],ClippedPoly0);
	ClippedPoly0.Clip(frustum.Planes[4],ClippedPoly1);
	ClippedPoly1.Clip(frustum.Planes[5],ClippedPoly0);

	Int final_vcount = ClippedPoly0.Verts.Count();

	//make sure the polygon is visible
	if (final_vcount >= 3)
	{
		//find axis aligned bounding box around visible polygon
		if (box)
  			box->Init(&(ClippedPoly0.Verts[0]),final_vcount);
		return TRUE;
	}

	return FALSE;	//water plane is not visible
}

//-------------------------------------------------------------------------------------------------
/** Draws the water surface using a custom D3D vertex/pixel shader and a
	* reflection texture.  Only tested to work on GeForce3. */
//-------------------------------------------------------------------------------------------------
void WaterRenderObjClass::drawSea(RenderInfoClass & rinfo)
{
	AABoxClass	seaBox;

	if (!getClippedWaterPlane(&rinfo.Camera,&seaBox))
		return;	//the sea is not visible

	D3DMATRIX matProj, matView, matWW3D;

	//create a transform which will flip the y and z coordinates to fit our system
	memset(&matWW3D,0,sizeof(D3DMATRIX));
	matWW3D._11=1.0f;
	matWW3D._32=1.0f;
	matWW3D._23=1.0f;
	matWW3D._44=1.0f;

	Renderer::Set_Transform(RenderTransform_World,Transform);	//position the water surface
	Renderer::Set_Texture(0,nullptr);	//we'll be setting our own textures, so reset W3D
	Renderer::Set_Texture(1,nullptr);	//we'll be setting our own textures, so reset W3D


	Renderer::Apply_Render_State_Changes();	//force update of view and projection matrices

	Vector3 camTran;

	rinfo.Camera.Get_Transform().Get_Translation(&camTran);

	DX8Wrapper::_Get_DX8_Transform(D3DTS_VIEW, matView);
	DX8Wrapper::_Get_DX8_Transform(D3DTS_PROJECTION, matProj);

	//default setup from Kenny's demo
	m_pDev->SetTextureStageState( 0, D3DTSS_COLORARG1, D3DTA_TEXTURE );
	m_pDev->SetTextureStageState( 0, D3DTSS_COLORARG2, D3DTA_DIFFUSE );
	m_pDev->SetTextureStageState( 0, D3DTSS_COLOROP,   D3DTOP_MODULATE);
	m_pDev->SetTextureStageState( 0, D3DTSS_ALPHAOP,   D3DTOP_DISABLE );
	m_pDev->SetTextureStageState( 0, D3DTSS_TEXCOORDINDEX, 0 );

	m_pDev->SetTextureStageState( 1, D3DTSS_COLORARG1, D3DTA_TEXTURE );
	m_pDev->SetTextureStageState( 1, D3DTSS_COLORARG2, D3DTA_CURRENT );
	m_pDev->SetTextureStageState( 1, D3DTSS_COLOROP,   D3DTOP_MODULATE);
	m_pDev->SetTextureStageState( 1, D3DTSS_ALPHAOP,   D3DTOP_DISABLE );
	m_pDev->SetTextureStageState( 1, D3DTSS_TEXCOORDINDEX, 1 );

	m_pDev->SetTextureStageState( 2, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
	m_pDev->SetTextureStageState( 2, D3DTSS_TEXCOORDINDEX, D3DTSS_TCI_PASSTHRU|2);

	m_pDev->SetTextureStageState( 3, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
	m_pDev->SetTextureStageState( 3, D3DTSS_TEXCOORDINDEX, D3DTSS_TCI_PASSTHRU|3);

//	m_pDev->SetTextureStageState( 0, D3DTSS_MINFILTER, D3DTEXF_LINEAR );
//	m_pDev->SetTextureStageState( 0, D3DTSS_MAGFILTER, D3DTEXF_LINEAR );
//	m_pDev->SetTextureStageState( 0, D3DTSS_MIPFILTER, D3DTEXF_POINT );

//	m_pDev->SetTextureStageState( 1, D3DTSS_MINFILTER, D3DTEXF_POINT );
//	m_pDev->SetTextureStageState( 1, D3DTSS_MAGFILTER, D3DTEXF_POINT );
//	m_pDev->SetTextureStageState( 1, D3DTSS_MIPFILTER, D3DTEXF_NONE );
	//end of default setup

	DX8Wrapper::Set_DX8_Texture_Stage_State(0, D3DTSS_ADDRESSU, D3DTADDRESS_WRAP);
	DX8Wrapper::Set_DX8_Texture_Stage_State(0, D3DTSS_ADDRESSV, D3DTADDRESS_WRAP);
	m_pDev->SetRenderState( D3DRS_WRAP0, D3DWRAP_U | D3DWRAP_V);

	DX8Wrapper::Set_DX8_Texture_Stage_State(1, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
	DX8Wrapper::Set_DX8_Texture_Stage_State(1, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);

	m_pDev->SetTexture( 0, m_pBumpTexture[(Int)m_fBumpFrame]);
#ifdef MIPMAP_BUMP_TEXTURE
	DX8Wrapper::Set_DX8_Texture_Stage_State( 0, D3DTSS_MIPFILTER, D3DTEXF_POINT );
	DX8Wrapper::Set_DX8_Texture_Stage_State( 0, D3DTSS_MINFILTER, D3DTEXF_LINEAR );
	DX8Wrapper::Set_DX8_Texture_Stage_State( 0, D3DTSS_MAGFILTER, D3DTEXF_LINEAR );
#endif
	m_pDev->SetTextureStageState( 1, D3DTSS_BUMPENVMAT00, F2DW(m_fBumpScale) );
	m_pDev->SetTextureStageState( 1, D3DTSS_BUMPENVMAT01, F2DW(0.0f) );
	m_pDev->SetTextureStageState( 1, D3DTSS_BUMPENVMAT10, F2DW(0.0f) );
	m_pDev->SetTextureStageState( 1, D3DTSS_BUMPENVMAT11, F2DW(m_fBumpScale) );
	m_pDev->SetTextureStageState( 1, D3DTSS_BUMPENVLSCALE, F2DW(1.0f) );
	m_pDev->SetTextureStageState( 1, D3DTSS_BUMPENVLOFFSET, F2DW(0.0f) );

	m_pDev->SetTextureStageState( 2, D3DTSS_COLOROP,   D3DTOP_DISABLE );
	m_pDev->SetTextureStageState( 2, D3DTSS_ALPHAOP,   D3DTOP_DISABLE );

	m_pDev->SetRenderState(D3DRS_ZWRITEENABLE , FALSE);

	D3DMATRIX mat;
	memset(&mat,0,sizeof(D3DMATRIX));

	mat._11 = 0.5f; mat._12 = -0.5f; mat._13 = 0.5f;   mat._14=0.5f;
	mat._21 = 0.5f; mat._22 = 0.5f; mat._23 = 0.0f;   mat._24=0.0f;
	mat._31 = 0.0f; mat._32 = 0.0f; mat._33 = 0.0f;   mat._34=1.0f;
	mat._41 = 0.0f; mat._42 = 0.0f; mat._43 = 0.0f;   mat._44=1.0f;

	DX8Wrapper::Set_Vertex_Shader_Constant(CV_TEXPROJ_0, &mat, 4);

	// Setup constants
	const Vector4 vector_zero(0.0f, 0.0f, 0.0f, 0.0f);
	DX8Wrapper::Set_Vertex_Shader_Constant(CV_ZERO, &vector_zero, 1);
	const Vector4 vector_one(1.0f, 1.0f, 1.0f, 1.0f);
	DX8Wrapper::Set_Vertex_Shader_Constant(CV_ONE, &vector_one, 1);

	DX8Wrapper::Set_Vertex_Shader(m_dwWaveVertexShader);
	DX8Wrapper::Set_Pixel_Shader(m_dwWavePixelShader);

//	Make reflection brighter to compensate for darker coloring on sea floor
//	m_pDev->SetRenderState( D3DRS_SRCBLEND, D3DBLEND_ONE );
//	m_pDev->SetRenderState( D3DRS_DESTBLEND, D3DBLEND_SRCCOLOR );

	m_pDev->SetRenderState( D3DRS_SRCBLEND, D3DBLEND_SRCALPHA );
	m_pDev->SetRenderState( D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA );

	m_pDev->SetRenderState(D3DRS_ALPHABLENDENABLE , TRUE);
	m_pDev->SetTexture( 1, m_pReflectionTexture->Peek_D3D_Texture());

//	m_pDev->SetRenderState(D3DRS_FILLMODE,D3DFILL_WIREFRAME);//LORENZEN

	Int patchX,patchY,startX,startY;

	D3DMATRIX patchMatrix;
	memset(&patchMatrix,0,sizeof(D3DMATRIX));
	patchMatrix._11=PATCH_SCALE;
	patchMatrix._22=1.0f;
	patchMatrix._33=PATCH_SCALE;
	patchMatrix._44=1.0f;

	DX8Wrapper::Set_DX8_Stream_Source(0, m_vertexBufferD3D, 0, sizeof(WaterRenderObjClass::SEA_PATCH_VERTEX));
	DX8Wrapper::Set_DX8_Indices(m_indexBufferD3D, 0);

	for (startY=patchY=(seaBox.Center.Y-seaBox.Extent.Y)/(PATCH_WIDTH*PATCH_SCALE); (patchY*PATCH_WIDTH*PATCH_SCALE)<(seaBox.Center.Y+seaBox.Extent.Y); patchY++)
	{
		for (startX=patchX=(seaBox.Center.X-seaBox.Extent.X)/(PATCH_WIDTH*PATCH_SCALE); (patchX*PATCH_WIDTH*PATCH_SCALE)<(seaBox.Center.X+seaBox.Extent.X); patchX++)
		{
			D3DMATRIX matWorldViewProj, matTemp, matTempWorld;
			patchMatrix._41=(float)(patchX*PATCH_WIDTH*PATCH_SCALE );
			patchMatrix._43=(float)(patchY*PATCH_WIDTH*PATCH_SCALE );
			//convert the default D3D coordinate system into ours
			matTempWorld = patchMatrix * matWW3D;

			matTemp = matTempWorld * matView;
			matWorldViewProj = matTemp * matProj;
			//matrices must be transposed before loading into vertex shader registers
			Transpose_D3DMATRIX(matWorldViewProj, matWorldViewProj);
			DX8Wrapper::Set_Vertex_Shader_Constant(CV_WORLDVIEWPROJ_0, &matWorldViewProj, 4);	//pass transform matrix into shader

			DX8Wrapper::Draw_DX8_Indexed_Primitive(D3DPT_TRIANGLESTRIP,0,m_numVertices,0,m_numIndices);
		}
	}
//	m_pDev->SetRenderState(D3DRS_FILLMODE,D3DFILL_SOLID);
	m_pDev->SetRenderState(D3DRS_ALPHABLENDENABLE , FALSE);
	m_pDev->SetTexture( 0, nullptr);	//release reference to bump texture
	m_pDev->SetTexture( 1, nullptr);	//release reference to reflection texture
	m_pDev->SetTexture( 2, nullptr);	//release reference to reflection texture

	m_pDev->SetTextureStageState( 0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
	m_pDev->SetTextureStageState( 0, D3DTSS_TEXCOORDINDEX, D3DTSS_TCI_PASSTHRU|0);
	m_pDev->SetTextureStageState( 1, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
	m_pDev->SetTextureStageState( 1, D3DTSS_TEXCOORDINDEX, D3DTSS_TCI_PASSTHRU|1);
	m_pDev->SetRenderState(D3DRS_ZWRITEENABLE , TRUE);

	DX8Wrapper::Set_DX8_Texture_Stage_State(1, D3DTSS_ADDRESSU, D3DTADDRESS_WRAP);
	DX8Wrapper::Set_DX8_Texture_Stage_State(1, D3DTSS_ADDRESSV, D3DTADDRESS_WRAP);

	m_pDev->SetRenderState( D3DRS_WRAP0, 0);	//turn off texture wrapping

	m_pDev->SetTextureStageState( 0, D3DTSS_COLOROP,   D3DTOP_DISABLE );
	m_pDev->SetTextureStageState( 0, D3DTSS_ALPHAOP,   D3DTOP_DISABLE );
	m_pDev->SetTextureStageState( 1, D3DTSS_COLOROP,   D3DTOP_DISABLE );
	m_pDev->SetTextureStageState( 1, D3DTSS_ALPHAOP,   D3DTOP_DISABLE );
	m_pDev->SetTextureStageState( 2, D3DTSS_COLOROP,   D3DTOP_DISABLE );
	m_pDev->SetTextureStageState( 2, D3DTSS_ALPHAOP,   D3DTOP_DISABLE );

	//Restore old transforms
	DX8Wrapper::_Set_DX8_Transform(D3DTS_VIEW, matView);
	DX8Wrapper::_Set_DX8_Transform(D3DTS_PROJECTION, matProj);

	DX8Wrapper::Set_Pixel_Shader(0);	//turn off pixel shader
	DX8Wrapper::Set_Vertex_Shader(DX8_FVF_XYZDUV1);	//turn off custom vertex shader

	Renderer::Invalidate_Cached_Render_States();

	if (TheTerrainRenderObject->getShroud())
	{
		//do second pass to apply the shroud on water plane
		W3DShaderManager::setTexture(0,TheTerrainRenderObject->getShroud()->getShroudTexture());
		W3DShaderManager::setShader(W3DShaderManager::ST_SHROUD_TEXTURE, 0);
		DX8Wrapper::Set_DX8_Stream_Source(0, m_vertexBufferD3D, 0, sizeof(WaterRenderObjClass::SEA_PATCH_VERTEX));
		DX8Wrapper::Set_DX8_Indices(m_indexBufferD3D, 0);
		for (startY=patchY=(seaBox.Center.Y-seaBox.Extent.Y)/(PATCH_WIDTH*PATCH_SCALE); (patchY*PATCH_WIDTH*PATCH_SCALE)<(seaBox.Center.Y+seaBox.Extent.Y); patchY++)
		{
			for (startX=patchX=(seaBox.Center.X-seaBox.Extent.X)/(PATCH_WIDTH*PATCH_SCALE); (patchX*PATCH_WIDTH*PATCH_SCALE)<(seaBox.Center.X+seaBox.Extent.X); patchX++)
			{
				D3DMATRIX matTemp;
				patchMatrix._41=(float)(patchX*PATCH_WIDTH*PATCH_SCALE);
				patchMatrix._43=(float)(patchY*PATCH_WIDTH*PATCH_SCALE);

				matTemp = patchMatrix * matWW3D;

				DX8Wrapper::_Set_DX8_Transform(D3DTS_WORLD, matTemp);

				DX8Wrapper::Draw_DX8_Indexed_Primitive(D3DPT_TRIANGLESTRIP,0,m_numVertices,0,m_numIndices);
			}
		}
		W3DShaderManager::resetShader(W3DShaderManager::ST_SHROUD_TEXTURE);
	}

}


#define FEATHER_LAYER_COUNT (5.0f)
#define FEATHER_THICKNESS   (4.0f)

//-------------------------------------------------------------------------------------------------
/** Renders (draws) the water surface.*/
//-------------------------------------------------------------------------------------------------
void WaterRenderObjClass::renderWater()
{
	m_shaderWaterActive = useShaderWater();
#if defined(BUILD_WITH_D3D9)
	m_shaderWaterSwellActive = m_shaderWaterActive && ShaderWaterMode >= 2 && m_shaderWaterSwellVertexShader != 0 &&
		m_shaderWaterSwellPixelShader[0] != 0 && m_shaderWaterSwellPixelShader[1] != 0 && TheWaterTransparency->m_shaderWaterSwellHeight > 0.0f;
	m_shaderWaterRichActive = m_shaderWaterActive && ShaderWaterMode >= 2 && m_shaderWaterFlatVertexShader != 0 &&
		m_shaderWaterRichPixelShader[0] != 0 && m_shaderWaterRichPixelShader[1] != 0 &&
		m_shaderRiverRichPixelShader[0] != 0 && m_shaderRiverRichPixelShader[1] != 0;
#endif

	// Flat standing water is gathered by level and drawn afterwards on the polar grid.
	Bool radial = FALSE;
	Real radialLevels[RADIAL_LEVEL_COUNT];
	Real radialMaskLevels[RADIAL_LEVEL_COUNT];
	Int radialLevelCount = 0;
#if defined(BUILD_WITH_D3D9)
	if (m_shaderWaterSwellActive && ShaderWaterMode >= 3 && m_shaderWaterRadialVertexShader != 0 &&
		m_shaderWaterRadialPixelShader[0] != 0 && m_shaderWaterRadialPixelShader[1] != 0 && m_renderCamera != nullptr)
	{
		updateHeightTexture();
		updateWaterMask();
		radial = m_waterMaskTexture != nullptr;
	}
#endif

	for (PolygonTrigger *pTrig=PolygonTrigger::getFirstPolygonTrigger(); pTrig; pTrig = pTrig->getNext()) {
		if (pTrig->isWaterArea()) {
			if (pTrig->getNumPoints()>2) {
				if (m_shaderWaterActive)
				{
					if (!isWaterVisible(pTrig))
					{
						continue;
					}

					// The scene is copied once, before the first water covers any of it.
					grabRefraction();
					if (m_refractionTexture == nullptr)
					{
						m_shaderWaterActive = FALSE;
					}
				}
				if (pTrig->isRiver()) {
					drawRiverWater(pTrig);
					continue;
				}
				Real level;
				if (radial && m_shaderWaterActive && Get_Flat_Water_Level(pTrig, level))
				{
					// shortcut: moving water shares the surface of other water within the same unit, give the mask an area index if it shows.
					const Real maskLevel = level - pTrig->getSurfaceOffset();
					Int match = 0;
					while (match < radialLevelCount && fabs(radialMaskLevels[match] - maskLevel) > 0.5f)
					{
						match++;
					}
					if (match < radialLevelCount)
					{
						continue;
					}
					if (radialLevelCount < RADIAL_LEVEL_COUNT)
					{
						radialMaskLevels[radialLevelCount] = maskLevel;
						radialLevels[radialLevelCount++] = level;
						continue;
					}
				}
				Int k;
				for (k=1; k<pTrig->getNumPoints()-1; k=k+2) {
					ICoord3D pt3 = *pTrig->getPoint(0);
					ICoord3D pt2 = *pTrig->getPoint(k);
					ICoord3D pt1 = *pTrig->getPoint(k+1);
					ICoord3D pt0 = *pTrig->getPoint(k+1);
					if (k+2<pTrig->getNumPoints()) {
						pt0 = *pTrig->getPoint(k+2);
					}
					Vector3 points[4];
					points[0].Set(pt0.x, pt0.y, pt0.z);
					points[1].Set(pt1.x, pt1.y, pt1.z);
					points[2].Set(pt2.x, pt2.y, pt2.z);
					points[3].Set(pt3.x, pt3.y, pt3.z);
					for (Int p=0; p<4; p++)
					{
						points[p].Z += pTrig->getSurfaceOffset();
					}

					if ( TheGlobalData->m_featherWater && !m_shaderWaterActive )
					{
						for (int r = 0; r < TheGlobalData->m_featherWater; ++r)
						{
							drawTrapezoidWater(points);
							points[0].Z += (FEATHER_THICKNESS/TheGlobalData->m_featherWater);
						}
					}

					else
						drawTrapezoidWater(points);


				}
			}
		}
	}

	for (Int i=0; i<radialLevelCount && m_shaderWaterActive; i++)
	{
		drawRadialWater(radialLevels[i], radialMaskLevels[i]);
	}

	m_shaderWaterActive = FALSE;
	m_shaderWaterSwellActive = FALSE;
	m_shaderWaterRichActive = FALSE;
}

//-------------------------------------------------------------------------------------------------
/** Renders (draws) the sky plane.  Will apply current time-of-day settings including
	* some simple UV scrolling animation. */
//-------------------------------------------------------------------------------------------------
void WaterRenderObjClass::renderSky()
{
	Int timeNow,timeDiff;
	Real fu,fv;

	Setting *setting=&m_settings[m_tod];

	timeNow=timeGetTime();

	timeDiff=timeNow-m_LastUpdateTime;
	m_LastUpdateTime=timeNow;

	m_uOffset += timeDiff * setting->uScrollPerMs * setting->skyTexelsPerUnit;
	m_vOffset += timeDiff * setting->vScrollPerMs * setting->skyTexelsPerUnit;

	//clamp uv coordinate into 0,1 range
	m_uOffset = m_uOffset - (Real)((Int) m_uOffset);
	m_vOffset = m_vOffset - (Real)((Int) m_vOffset);

	fu= m_uOffset + (SKYPLANE_SIZE * 2) * setting->skyTexelsPerUnit;
	fv= m_vOffset + (SKYPLANE_SIZE * 2) * setting->skyTexelsPerUnit;


	VertexMaterialClass *vmat=VertexMaterialClass::Get_Preset(VertexMaterialClass::PRELIT_DIFFUSE);
	Renderer::Set_Material(vmat);
	REF_PTR_RELEASE(vmat);

	ShaderClass m_shader2=ShaderClass::_PresetOpaqueShader;
	m_shader2.Set_Cull_Mode(ShaderClass::CULL_MODE_DISABLE);
	m_shader2.Set_Depth_Compare(ShaderClass::PASS_ALWAYS);	//no need to check against z-buffer, sky always rendered first.
	m_shader2.Set_Depth_Mask(ShaderClass::DEPTH_WRITE_DISABLE);	//sky is always behind everything so no need to update z-buffer

	Renderer::Set_Shader(m_shader2);

	Renderer::Set_Texture(0,setting->skyTexture);

	//draw an infinite sky plane
	DynamicVBAccessClass vb_access(BUFFER_TYPE_DYNAMIC_DX8,dynamic_fvf_type,4);
	{
		DynamicVBAccessClass::WriteLockClass lock(&vb_access);
		VertexFormatXYZNDUV2* verts=lock.Get_Formatted_Vertex_Array();
		if(verts)
		{
			verts[0].x=-SKYPLANE_SIZE;
			verts[0].y=SKYPLANE_SIZE;
			verts[0].z=SKYPLANE_HEIGHT;
			verts[0].u1=m_uOffset;
			verts[0].v1=fv;
			verts[0].diffuse=setting->vertex01Diffuse;

			verts[1].x=SKYPLANE_SIZE;
			verts[1].y=SKYPLANE_SIZE;
			verts[1].z=SKYPLANE_HEIGHT;
			verts[1].u1=fu;
			verts[1].v1=fv;
			verts[1].diffuse=setting->vertex11Diffuse;

			verts[2].x=SKYPLANE_SIZE;
			verts[2].y=-SKYPLANE_SIZE;
			verts[2].z=SKYPLANE_HEIGHT;
			verts[2].u1=fu;
			verts[2].v1=m_vOffset;
			verts[2].diffuse=setting->vertex10Diffuse;

			verts[3].x=-SKYPLANE_SIZE;
			verts[3].y=-SKYPLANE_SIZE;
			verts[3].z=SKYPLANE_HEIGHT;
			verts[3].u1=m_uOffset;
			verts[3].v1=m_vOffset;
			verts[3].diffuse=setting->vertex00Diffuse;
		}
	}

	Renderer::Set_Index_Buffer(m_indexBuffer,0);
	Renderer::Set_Vertex_Buffer(vb_access);

	Matrix3D tm(1);
	tm.Set_Translation(Vector3(0,0,0));
	Renderer::Set_Transform(RenderTransform_World,tm);

	Renderer::Draw_Triangles(	0,2, 0,	4);	//draw a quad, 2 triangles, 4 verts
}

//-------------------------------------------------------------------------------------------------
/** Renders (draws) the sky body.  Used for moon and sun.  We rotate the image
	* so that it always faces the camera.  This removes perspective and helps hide that
	* it's a flat image. */
//-------------------------------------------------------------------------------------------------
///	@todo: Add code to render properly sorted sun sky body.
void WaterRenderObjClass::renderSkyBody(Matrix3D *mat)
{
	Vector3 cPos;

	Vector3 pView,pRight,pUp,pPos(SKYBODY_X,SKYBODY_Y,SKYBODY_HEIGHT);

	mat->Get_Translation(&cPos);

	pView=cPos-pPos;	//billboard to camera
	pView.Normalize();	//particle view direction

	Vector3 WorldUp(0,0,-1);	///@todo: hacked so only works for reflections across xy plane

#ifdef ALLOW_TEMPORARIES
	Vector3 rotAxis=Vector3::Cross_Product(WorldUp,pView);	//get axis of rotation.
	rotAxis.Normalize();
#else
	Vector3 rotAxis;
	Vector3::Normalized_Cross_Product(WorldUp, pView, &rotAxis);
#endif

	Real angle=Vector3::Dot_Product(WorldUp,pView);

	angle = acos(angle);


	Matrix3D tm(1);
	tm.Set(rotAxis,angle);
	tm.Adjust_Translation(Vector3(SKYBODY_X,SKYBODY_Y,SKYBODY_HEIGHT));


	Renderer::Set_Transform(RenderTransform_World,tm);


	VertexMaterialClass *vmat=VertexMaterialClass::Get_Preset(VertexMaterialClass::PRELIT_DIFFUSE);
	Renderer::Set_Material(vmat);
	REF_PTR_RELEASE(vmat);

	ShaderClass m_shader2=ShaderClass::_PresetAlphaShader;
	m_shader2.Set_Cull_Mode(ShaderClass::CULL_MODE_DISABLE);
	m_shader2.Set_Depth_Compare(ShaderClass::PASS_ALWAYS);	//no need to check against z-buffer, sky always rendered first.
	m_shader2.Set_Depth_Mask(ShaderClass::DEPTH_WRITE_DISABLE);	//sky is always behind everything so no need to update z-buffer

	Renderer::Set_Shader(m_shader2);


//	DX8Wrapper::Set_Shader(ShaderClass::/*_PresetAdditiveShader*//*_PresetOpaqueShader*/_PresetAlphaShader);
//	DX8Wrapper::Set_Texture(0,setting->skyBodyTexture);

	Renderer::Set_Texture(0,m_alphaClippingTexture);

	//draw an infinite sky plane
	DynamicVBAccessClass vb_access(BUFFER_TYPE_DYNAMIC_DX8,dynamic_fvf_type,4);
	{
		DynamicVBAccessClass::WriteLockClass lock(&vb_access);
		VertexFormatXYZNDUV2* verts=lock.Get_Formatted_Vertex_Array();
		if(verts)
		{
			verts[0].x=-SKYBODY_SIZE;
			verts[0].y=SKYBODY_SIZE;
			verts[0].z=0;
			verts[0].u2=0;
			verts[0].v2=1;
			verts[0].diffuse=0xffffffff;

			verts[1].x=SKYBODY_SIZE;
			verts[1].y=SKYBODY_SIZE;
			verts[1].z=0;
			verts[1].u2=1;
			verts[1].v2=1;
			verts[1].diffuse=0xffffffff;

			verts[2].x=SKYBODY_SIZE;
			verts[2].y=-SKYBODY_SIZE;
			verts[2].z=0;
			verts[2].u2=1;
			verts[2].v2=0;
			verts[2].diffuse=0xffffffff;

			verts[3].x=-SKYBODY_SIZE;
			verts[3].y=-SKYBODY_SIZE;
			verts[3].z=0;
			verts[3].u2=0;
			verts[3].v2=0;
			verts[3].diffuse=0xffffffff;
		}
	}

	Renderer::Set_Index_Buffer(m_indexBuffer,0);
	Renderer::Set_Vertex_Buffer(vb_access);

	Renderer::Draw_Triangles(	0,2, 0,	4);	//draw a quad, 2 triangles, 4 verts
}

//Defines for procedural water animation.
#define WATER_FREQ	(2.0*3.2831/4.0)	//2pi (full cycle) cover 4 units
#define WATER_AMP	(1.0f)
#define	WATER_OFFSET (0.1f)

//-------------------------------------------------------------------------------------------------
/** Renders (draws) the water surface mesh geometry.
	*	This is a work-in-progress!  Do not use this code! */
//-------------------------------------------------------------------------------------------------
void WaterRenderObjClass::renderWaterMesh()
{

	if (!m_doWaterGrid)
		return;	//the water grid is disabled.

	//According to Nvidia there's a D3D bug that happens if you don't start with a
	//new dynamic VB each frame - so we force a DISCARD by overflowing the counter.
	m_vertexBufferD3DOffset = 0xffff;

	Setting *setting=&m_settings[m_tod];

	WaterMeshData *pData;
	Int	mx=m_gridCellsX+1;
	Int my=m_gridCellsY+1;
	Int i,j;

	Real cellSizeX=m_gridCellSize;
	Real cellSizeY=m_gridCellSize;
//	Real	uScale2=5.0f*setting->waterRepeatCount/(128.0f)*cellSizeX/10.0f;
//	Real	vScale2=5.0f*setting->waterRepeatCount/(128.0f)*cellSizeY/10.0f;

	//Old waterRepeatCount settings in INI were based on 128x128 water grid of cellsize=10
	//Scale values to correct size.
	Real	uScale=setting->waterRepeatCount/(128.0f)*cellSizeX/10.0f*0.2f;
	Real	vScale=setting->waterRepeatCount/(128.0f)*cellSizeY/10.0f*0.2f;

	Vector3	nx(cellSizeX*2.0f,0,0);
	Vector3 ny(0,cellSizeY*2.0f,0);
	Vector3 C;

#ifdef DO_WATER_SIMULATION		//Debug code used to create a dummy water animation
	//
	// Mark: If you re-enable this water simulation, you might want to consider moving
	// this code to the update() method of the water render object (Colin)
	//

	static Real PhasePerFrameX=0.1f;
	static Real PhasePerFrameY=0.1f;

	//update the mesh heights for this frame (update buffer is 2 samples wider/taller due to border)
	for (j=0,pData=m_meshData; j<(my+2); j++)
	{
		for (i=0; i<(mx+2); i++)
		{
			//*pData = WATER_AMP * sin(WATER_FREQ*(0.7f*i + 0.7f*j) - PhasePerFrame);

			pData->height=WATER_OFFSET+WATER_AMP*(sin((float)i*WATER_FREQ*0.4+PhasePerFrameX*0.5)+sin((float)i*WATER_FREQ*0.6+PhasePerFrameX*0.2)+sin((float)j*WATER_FREQ+PhasePerFrameX)+sin((float)j*WATER_FREQ*0.7+PhasePerFrameX*0.3));
//			*pData=WATER_OFFSET+WATER_AMP*(sin((float)i*WATER_FREQ*0.4+PhasePerFrameX*0.5)+sin((float)i*WATER_FREQ*0.6+PhasePerFrameX*0.2)+sin((float)j*WATER_FREQ+PhasePerFrameX)+sin((float)j*WATER_FREQ*0.7+PhasePerFrameX*0.3));
			pData++;
		}
	}

	PhasePerFrameX -= 0.08f;
	PhasePerFrameY -= 0.1f;
#endif

	MaterMeshVertexFormat *vb;
	if (m_vertexBufferD3DOffset < m_numVertices)
	{
		//we have room in current VB, append new verts
		if(m_vertexBufferD3D->Lock(m_vertexBufferD3DOffset*sizeof(MaterMeshVertexFormat),mx*my*sizeof(MaterMeshVertexFormat),(DX8LockPointer)&vb,D3DLOCK_NOOVERWRITE) != D3D_OK)
			return;
	}
	else
	{
		//ran out of room in last VB, request a substitute VB.
		if(m_vertexBufferD3D->Lock(0,mx*my*sizeof(MaterMeshVertexFormat),(DX8LockPointer)&vb,D3DLOCK_DISCARD) != D3D_OK)
			return;
		m_vertexBufferD3DOffset=0;	//reset start of page to first vertex
	}
	Int diffuse;
	diffuse = setting->waterDiffuse&0x00ffffff;
	Int alpha = (setting->waterDiffuse & 0xff000000)>>24;
	// Reduce alpha for wave mesh
	alpha -= 0x20;
	diffuse |= alpha<<24;

	//I pulled some of these constants out of the loops for speed:
	Real uvCosScale=0.02*cos(3*m_riverVOrigin);
	Real sinOffset=25*m_riverVOrigin;
	Real originScale=m_riverVOrigin/vScale;
	Real bumpSizeDiv=cellSizeY/BUMP_SIZE;
	Real bumpSizeDiv2=0.3f*cellSizeY/BUMP_SIZE;

	//Data has a 1 vertex padding all around it so we don't need to special-case edges.  Improves performance
	for (j=0,pData=m_meshData+mx+2+1; j<my; j++,pData+=2)	//skip 2 horizontal border samples after each row
	{
		Real y=(float)j*cellSizeY;
		Real v1Offset=m_riverVOrigin+(float)j*vScale + uvCosScale*WWMath::Fast_Sin(sinOffset+y*PI/(8*MAP_XY_FACTOR));
		Real v2Offset=((float)j+originScale)*bumpSizeDiv + (float)j*bumpSizeDiv2;

		for (i=0; i<mx; i++)
		{
			//compute normal by looking at 4 vertex neightbors
#ifdef USE_MESH_NORMALS
			nx.Z=(pData+1)->height - (pData-1)->height;
			ny.Z=(pData+mx+2)->height - (pData-mx-2)->height;
//			nx.Z=*(pData+1)-*(pData-1);
//			ny.Z=*(pData+mx+2)-*(pData-mx-2);
			Vector3::Cross_Product(nx,ny,&C);
			C.Normalize();
			vb->nx = C.X;
			vb->ny = C.X;
			vb->nz = C.X;
#endif
			Real x = (float)i*cellSizeX;
			vb->x=	x;
			vb->y=	y;
			vb->z=  pData->height;//WATER_OFFSET+WATER_AMP*(sin((float)i*WATER_FREQ+PhasePerFrame)+cos((float)j*WATER_FREQ+PhasePerFrame));

			vb->diffuse = diffuse;
#ifdef SCROLL_UV
//			vb->diffuse=0x80ffffff;
			vb->u1=(float)i*uScale;
			vb->v1=v1Offset;

			//old slow version
			//vb->v1=m_riverVOrigin+(float)j*vScale + 0.02*cos(3*m_riverVOrigin)*sin(25*m_riverVOrigin+y*PI/(8*MAP_XY_FACTOR));

//			vb->u2=m_initialGridU2+(float)i*uScale2;
//			vb->v2=m_initialGridV2+(float)j*vScale2;
#else
			vb->u1=(float)i*uScale;
			vb->v1=(float)j*vScale;
#endif
			vb->u2=(float)(i)*cellSizeX/BUMP_SIZE;
			vb->v2=v2Offset;
			//old slow code
			//vb->v2=(float)(j+m_riverVOrigin/vScale )*cellSizeY/BUMP_SIZE+ 0.3f*(float)j*cellSizeY/BUMP_SIZE;
			vb++;
			pData++;
		}
	}

	m_vertexBufferD3D->Unlock();

	Renderer::Set_Transform(RenderTransform_World,Transform);	//position the water surface
	Renderer::Set_Material(m_meshVertexMaterialClass);

	ShaderClass::CullModeType oldCullMode=m_shaderClass.Get_Cull_Mode();

	ShaderClass::DepthMaskType oldDepthMask=m_shaderClass.Get_Depth_Mask();
	m_shaderClass.Set_Depth_Mask(ShaderClass::DEPTH_WRITE_DISABLE);	//disable writing to z-buffer to prevent particle clipping.

	m_shaderClass.Set_Cull_Mode(ShaderClass::CULL_MODE_ENABLE);	//water should be visible from both sides

	Renderer::Set_Shader(m_shaderClass);
#if 1
	setupFlatWaterShader();
#else
	//DX8Wrapper::Set_Shader(ShaderClass::_PresetOpaqueShader);
	Renderer::Set_Texture(0,setting->waterTexture);
	Renderer::Set_Texture(1,setting->waterTexture);

	Renderer::Set_Light(0,*m_meshLight);
	Renderer::Clear_Light(1);
	Renderer::Clear_Light(2);
	Renderer::Clear_Light(3);
/*
	DX8Wrapper::Set_DX8_Render_State(D3DRS_AMBIENT,0);	//turn off scene ambient
	DX8Wrapper::Set_DX8_Render_State(D3DRS_SPECULARENABLE,TRUE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_LOCALVIEWER,TRUE);
*/

	Renderer::Apply_Render_State_Changes();	//force update of view and projection matrices
#endif


//	m_pDev->SetRenderState(D3DRS_ZFUNC,D3DCMP_ALWAYS);	//used to display grid under map.

	DX8Wrapper::Set_DX8_Indices(m_indexBufferD3D, m_vertexBufferD3DOffset);
	DX8Wrapper::Set_DX8_Stream_Source(0, m_vertexBufferD3D, 0, sizeof(MaterMeshVertexFormat));
	DX8_SET_FVF(m_pDev, WATER_MESH_FVF);


	if (TheTerrainRenderObject->getShroud() && !m_trapezoidWaterPixelShader)
	{
		//we have a shroud to apply and can't do it inside the pixel shader.
		//so do it in stage1
		W3DShaderManager::setTexture(0,TheTerrainRenderObject->getShroud()->getShroudTexture());
		W3DShaderManager::setShader(W3DShaderManager::ST_SHROUD_TEXTURE, 1);

		//modulate with shroud texture
		DX8Wrapper::Set_DX8_Texture_Stage_State( 1, D3DTSS_COLORARG1, D3DTA_TEXTURE );	//stage 1 texture
		DX8Wrapper::Set_DX8_Texture_Stage_State( 1, D3DTSS_COLORARG2, D3DTA_CURRENT );	//previous stage texture
		DX8Wrapper::Set_DX8_Texture_Stage_State( 1, D3DTSS_COLOROP,   D3DTOP_MODULATE );
		DX8Wrapper::Set_DX8_Texture_Stage_State( 1, D3DTSS_ALPHAOP,   D3DTOP_MODULATE );

		//Shroud shader uses z-compare of EQUAL which wouldn't work on water because it doesn't
		//write to the zbuffer.  Change to LESSEQUAL.
		DX8Wrapper::_Get_D3D_Device8()->SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
		DX8Wrapper::Draw_DX8_Indexed_Primitive(D3DPT_TRIANGLESTRIP,0,mx*my,0,m_numIndices-2);
		DX8Wrapper::_Get_D3D_Device8()->SetRenderState(D3DRS_ZFUNC, D3DCMP_EQUAL);
		W3DShaderManager::resetShader(W3DShaderManager::ST_SHROUD_TEXTURE);
	}
	else
		DX8Wrapper::Draw_DX8_Indexed_Primitive(D3DPT_TRIANGLESTRIP,0,mx*my,0,m_numIndices-2);

	Debug_Statistics::Record_DX8_Polys_And_Vertices(m_numIndices-2,mx*my,ShaderClass::_PresetOpaqueShader);

//	m_pDev->SetRenderState(D3DRS_FILLMODE,D3DFILL_SOLID);

	if (m_trapezoidWaterPixelShader) DX8Wrapper::Set_Pixel_Shader(0);

	m_vertexBufferD3DOffset += mx*my;	//advance past vertices already in buffer

	Renderer::Set_Texture(0,nullptr);
	Renderer::Set_Texture(1,nullptr);
	ShaderClass::Invalidate();
	m_shaderClass.Set_Cull_Mode(oldCullMode);	//water should be visible from both sides

	// restore shader to old mask
	m_shaderClass.Set_Depth_Mask(oldDepthMask);

	//W3DShaderManager::resetShader(W3DShaderManager::ST_SHROUD_TEXTURE);

}

inline void WaterRenderObjClass::setGridVertexHeight(Int x, Int y, Real value)
{
	DEBUG_ASSERTCRASH( x < (m_gridCellsX+1) && y < (m_gridCellsY+1), ("Invalid Water Mesh Coordinates") );

	if (m_meshData)
	{
		m_meshData[(y+1)*(m_gridCellsX+1+2)+x+1].height = value;
	}
}

void WaterRenderObjClass::setGridHeightClamps(Real minz, Real maxz)
{
	m_minGridHeight = minz;
	m_maxGridHeight = maxz;
}

void WaterRenderObjClass::addVelocity( Real worldX, Real worldY,
																			 Real zVelocity, Real preferredHeight )
{

	if( m_doWaterGrid)
	{
		Real gx,gy;
		Real minX,maxX,minY,maxY;
		Int x,y;
		WaterMeshData *meshPoint;
		m_disableRiver = true;

		//check if center falls within grid bounds
		if (worldToGridSpace(worldX, worldY, gx, gy))
		{

			//find extents of influence
			minX = floorf(gx - m_gridChangeMaxRange);
			if (minX < 0 )
				minX = 0;	//clamp extent to fall within box
			maxX = ceilf(gx + m_gridChangeMaxRange);
			if (maxX > m_gridCellsX)
				maxX = m_gridCellsX;	//clamp extent to fall within box

			minY = floorf(gy - m_gridChangeMaxRange);
			if (minY < 0 )
				minY = 0;	//clamp extent to fall within box
			maxY = ceilf(gy + m_gridChangeMaxRange);
			if (maxY > m_gridCellsY)
				maxY = m_gridCellsY;	//clamp extent to fall within box

			for (y=minY; y<=maxY; y++)
			{
				for (x=minX; x<=maxX; x++)
				{

					// get the mesh point that we're concerned with
					meshPoint = &m_meshData[ (y + 1) * (m_gridCellsX + 1 + 2) + x + 1 ];

					// we now have a new preferred height
					meshPoint->preferredHeight = preferredHeight;

					//
					// set the velocity of this point based on the distance from the center of the
					// "core" point for this call
					//
					meshPoint->velocity = meshPoint->velocity + zVelocity;

					// this point is now "in motion"
					BitSet( meshPoint->status, WaterRenderObjClass::IN_MOTION );

				}
			}

			//
			// the mesh data is now dirty, we need to pass through the velocity field
			// during an update phase to update the positions
			//
			m_meshInMotion = TRUE;

		}

	}

}

void WaterRenderObjClass::changeGridHeight(Real wx, Real wy, Real delta)
{
	Real gx,gy;
	Real *oldData;
	Real newData;
	Real distance;
	Real minX,maxX,minY,maxY;
	Int x,y;

	//check if center falls within grid bounds
	if (worldToGridSpace(wx, wy, gx, gy))
	{
		//find extents of influence
		minX = floorf(gx - m_gridChangeMaxRange);
		if (minX < 0 )
			minX = 0;	//clamp extent to fall within box
		maxX = ceilf(gx + m_gridChangeMaxRange);
		if (maxX > m_gridCellsX)
			maxX = m_gridCellsX;	//clamp extent to fall within box

		minY = floorf(gy - m_gridChangeMaxRange);
		if (minY < 0 )
			minY = 0;	//clamp extent to fall within box
		maxY = ceilf(gy + m_gridChangeMaxRange);
		if (maxY > m_gridCellsY)
			maxY = m_gridCellsY;	//clamp extent to fall within box

		for (y=minY; y<=maxY; y++)
		{
			for (x=minX; x<=maxX; x++)
			{	oldData = &m_meshData[(y+1)*(m_gridCellsX+1+2)+x+1].height;
				distance = (gx - (Real)x)*(gx - (Real)x) + (gy - (Real)y)*(gy - (Real)y);
				distance = sqrt(distance);
				newData = *oldData + 1.0f/(m_gridChangeAtt0+m_gridChangeAtt1*distance+distance*distance*m_gridChangeAtt2)*delta;
				//Clamp to min/max values
				if (newData < m_minGridHeight)
					newData = m_minGridHeight;
				if (newData > m_maxGridHeight)
					newData = m_maxGridHeight;
				*oldData = newData;
			}
		}
	}
}

void WaterRenderObjClass::setGridChangeAttenuationFactors(Real a, Real b, Real c, Real range)
{
	m_gridChangeAtt0 = a;
	m_gridChangeAtt1 = b;
	m_gridChangeAtt2 = c;
	m_gridChangeMaxRange = range/m_gridCellSize;	//convert range to grid space
}

void WaterRenderObjClass::setGridTransform(Real angle, Real x, Real y, Real z)
{
	m_gridDirectionX = Vector2(1.0f,0.0f);

	m_gridOrigin.X = x;
	m_gridOrigin.Y = y;

	Matrix3D xform(1);
	xform.Rotate_Z(angle);

	m_gridDirectionX.X = xform.Get_X_Vector().X;
	m_gridDirectionX.Y = xform.Get_X_Vector().Y;

	m_gridDirectionY.X = xform.Get_Y_Vector().X;
	m_gridDirectionY.Y = xform.Get_Y_Vector().Y;

	xform.Set_Translation(Vector3(x,y,z));
	Set_Transform(xform);
}

void WaterRenderObjClass::setGridTransform(const Matrix3D *transform )
{

	if( transform )
		Set_Transform( *transform );

}

void WaterRenderObjClass::getGridTransform(Matrix3D *transform )
{

	if( transform )
		*transform = Get_Transform();

}

void WaterRenderObjClass::setGridResolution(Real gridCellsX, Real gridCellsY, Real cellSize)
{
	m_gridCellSize=cellSize;

	if (m_gridCellsX != gridCellsX || m_gridCellsY != gridCellsY)
	{
		//resolution has changed
		m_gridCellsX=gridCellsX;
		m_gridCellsY=gridCellsY;

		if (m_meshData)
		{

			delete [] m_meshData;//free previously allocated grid and allocate new size
			m_meshData = nullptr;	 // must set to null so that we properly re-allocate
			m_meshDataSize = 0;

			Bool enable = m_doWaterGrid;
			enableWaterGrid(true);	// allocates buffers.
			m_doWaterGrid = enable;

		}
	}
}

void WaterRenderObjClass::getGridResolution( Real *gridCellsX, Real *gridCellsY, Real *cellSize )
{

	if( gridCellsX )
		*gridCellsX = m_gridCellsX;
	if( gridCellsY )
		*gridCellsY = m_gridCellsY;
	if( cellSize )
		*cellSize = m_gridCellSize;

}

static Real wobble(Real baseV, Real offset, Bool wobble)
{
	if (!wobble) return 0;
	offset = sin(2*PI*baseV - 3*offset);
	return offset/22;
}

/**Utility function used to query water heights in a manner that works in both RTS and WB.*/
Real WaterRenderObjClass::getWaterHeight(Real x, Real y)
{
	const WaterHandle *waterHandle = nullptr;
	Real waterZ = 0.0f;
	ICoord3D iLoc;

	iLoc.x = REAL_TO_INT_FLOOR( x + 0.5f );
	iLoc.y = REAL_TO_INT_FLOOR( y + 0.5f );
	iLoc.z = 0;

	for( PolygonTrigger *pTrig = PolygonTrigger::getFirstPolygonTrigger(); pTrig; pTrig = pTrig->getNext() )
	{

		if( !pTrig->isWaterArea() )
			continue;

		// See if point is in a water area
		if( pTrig->pointInTrigger( iLoc ) )
		{

			if( pTrig->getPoint( 0 )->z >= waterZ )
			{

				waterZ = pTrig->getPoint( 0 )->z;
				waterHandle = pTrig->getWaterHandle();

			}

		}

	}

	if (waterHandle)
		return waterHandle->m_polygon->getPoint( 0 )->z;
	return INVALID_WATER_HEIGHT;	//point not underwater
}

//-------------------------------------------------------------------------------------------------
//Draw a many sided river polygon.
//-------------------------------------------------------------------------------------------------
void WaterRenderObjClass::drawRiverWater(PolygonTrigger *pTrig)
{
	Renderer::Invalidate_Cached_Render_States();	///@todo: Figure out why rivers don't draw without reset of all states.

	Int rectangleCount = pTrig->getNumPoints()/2;
	rectangleCount--;

	Real bumpFactor = 5;
	static Bool doWobble = true;

	if (m_disableRiver) return;

	//allocate 2 triangles per side with 3 indices per triangle
	const Int indexCount = (rectangleCount+1)*2*3;
	// TheSuperHackers @bugfix arcticdolphin 12/10/2026 Skip rivers that do not fit the 16 bit dynamic buffers.
	DEBUG_ASSERTCRASH(indexCount <= DynamicIBAccessClass::MAX_INDEX_COUNT, ("River has too many points to draw"));
	if (indexCount > DynamicIBAccessClass::MAX_INDEX_COUNT)
		return;

	m_drawingRiver = true;

	DynamicIBAccessClass ib_access(BUFFER_TYPE_DYNAMIC_DX8,indexCount);
	{
		DynamicIBAccessClass::WriteLockClass lockib(&ib_access);
 		UnsignedShort *curIb = lockib.Get_Index_Array();
		for (Int i=0; i<rectangleCount; i++)
		{
			//triangle 1
			curIb[0] = i*2;
			curIb[1] = i*2+1;
			curIb[2] = i*2+3;

			//triangle 2
			curIb[3] = i*2;
			curIb[4] = i*2+3;
			curIb[5] = i*2+2;

			curIb += 6;	//skip the 6 indices we just added.
		}
	}


	Real shadeR=TheWaterTransparency->m_standingWaterColor.red;
	Real shadeG=TheWaterTransparency->m_standingWaterColor.green;
	Real shadeB=TheWaterTransparency->m_standingWaterColor.blue;

	//If the water color is not overridden, use legacy lighting code.
	if ( shadeR==1.0f && shadeG==1.0f && shadeB==1.0f)
	{
		shadeR = TheGlobalData->m_terrainAmbient[0].red;
		shadeG = TheGlobalData->m_terrainAmbient[0].green;
		shadeB = TheGlobalData->m_terrainAmbient[0].blue;

		//Add in diffuse lighting from each terrain light
		for (Int lightIndex=0; lightIndex < TheGlobalData->m_numGlobalLights; lightIndex++)
		{
			if (-TheGlobalData->m_terrainLightPos[lightIndex].z > 0)
			{	shadeR += -TheGlobalData->m_terrainLightPos[lightIndex].z * TheGlobalData->m_terrainDiffuse[lightIndex].red;
				shadeG += -TheGlobalData->m_terrainLightPos[lightIndex].z * TheGlobalData->m_terrainDiffuse[lightIndex].green;
				shadeB += -TheGlobalData->m_terrainLightPos[lightIndex].z * TheGlobalData->m_terrainDiffuse[lightIndex].blue;
			}
		}

		//Get water material colors
		Real waterShadeR = (m_settings[m_tod].waterDiffuse & 0xff) / 255.0f;
		Real waterShadeG = ((m_settings[m_tod].waterDiffuse >> 8) & 0xff) / 255.0f;
		Real waterShadeB = ((m_settings[m_tod].waterDiffuse >> 16) & 0xff) / 255.0f;

		shadeR=shadeR*waterShadeR*255.0f;
		shadeG=shadeG*waterShadeG*255.0f;
		shadeB=shadeB*waterShadeB*255.0f;
	}
	else
	{
		shadeR=shadeR*255.0f;
		shadeG=shadeG*255.0f;
		shadeB=shadeB*255.0f;

		if (shadeR == 0 && shadeG == 0 && shadeB == 0)
		{
			//special case where we disable lighting
			shadeR=255;
			shadeG=255;
			shadeB=255;
		}
	}

	const RGBColor lightScale = Get_Lighting_Modifier_Scale();
	shadeR *= lightScale.red;
	shadeG *= lightScale.green;
	shadeB *= lightScale.blue;

	Int diffuse=REAL_TO_INT(shadeB) | (REAL_TO_INT(shadeG) << 8) | (REAL_TO_INT(shadeR) << 16);

	//Keep diffuse from lighting calculations but substitute custom alpha
	diffuse |= m_settings[m_tod].waterDiffuse & 0xff000000;	//copy alpha/opacity from ini setting

	Int innerNdx = pTrig->getRiverStart();
	Int outerNdx = innerNdx+1;

	Real endLen=0;
	Real totalLen=0;
	Int i;
	for (i=0; i<pTrig->getNumPoints()-1; i++) {
		ICoord3D innerPt = *pTrig->getPoint(i);
		ICoord3D outerPt = *pTrig->getPoint(i+1);
		Real dx = innerPt.x-outerPt.x;
		Real dy = innerPt.y-outerPt.y;
		Real curLen = sqrt(dx*dx+dy*dy);
		totalLen += curLen;
		if ( i==innerNdx) {
			endLen = curLen;
		}
	}
	bumpFactor = endLen/BUMP_SIZE;

	Real lengthOfRiver = (totalLen/2)-endLen;
	Real repeatCount = lengthOfRiver / (endLen);

	Real vScale=(Real)repeatCount/(Real)rectangleCount;

#define HEIGHT_TO_USE (0.5f)
	if (innerNdx >= pTrig->getNumPoints()-1) return;
	//allocate 2 vertices per side
	DynamicVBAccessClass vb_access(BUFFER_TYPE_DYNAMIC_DX8,dynamic_fvf_type,(rectangleCount+1)*2);
	{
		DynamicVBAccessClass::WriteLockClass lock(&vb_access);
		VertexFormatXYZNDUV2* vb=lock.Get_Formatted_Vertex_Array();

		Real constA=3*m_riverVOrigin;

		// TheSuperHackers @bugfix afc-afc0 14/04/2026 Apply shroud per-vertex to avoid double-darkening
		// at river borders.
		// The shader water applies the shroud itself.
		W3DShroud *shroud = (TheTerrainRenderObject && !m_shaderWaterActive) ? TheTerrainRenderObject->getShroud() : nullptr;

		for (i=0; i<(pTrig->getNumPoints()/2); i++)
		{
			Real x,y;
			ICoord3D innerPt = *pTrig->getPoint(outerNdx);
			ICoord3D outerPt = *pTrig->getPoint(innerNdx);
			outerNdx++;
			innerNdx--;
			if (innerNdx<0) {
				innerNdx = pTrig->getNumPoints()-1;
			}
			if (outerNdx >= pTrig->getNumPoints()) {
				outerNdx = 0;
			}
			x=innerPt.x;
			y=innerPt.y;

			vb->x=x;
			vb->y=y;

			vb->z=innerPt.z + pTrig->getSurfaceOffset();

			vb->diffuse = getRiverVertexDiffuse(shroud, x, y, shadeR, shadeG, shadeB, diffuse);

			Real wobbleConst=-m_riverVOrigin+vScale*(Real)i + WWMath::Fast_Sin(2*PI*(vScale*(Real)i) - constA)/22.0f;
 			//old slower version
			//vb->v1=-m_riverVOrigin+vScale*(Real)i + wobble(vScale*i, m_riverVOrigin, doWobble);
			vb->v1=wobbleConst;
			vb->u1=HEIGHT_TO_USE ;
			//old slower version
			//vb->v2 = -m_riverVOrigin+vScale*(Real)i + wobble(vScale*i, m_riverVOrigin, doWobble);
			vb->v2=wobbleConst;
			vb->u2 = 1.0f;
			vb->nx = 0;
			vb->ny = 0;
			vb->nz = 1.0f;
			vb++;

			x=outerPt.x;
			y=outerPt.y;

			vb->x=x;
			vb->y=y;
			vb->z=outerPt.z + pTrig->getSurfaceOffset();

			vb->diffuse = getRiverVertexDiffuse(shroud, x, y, shadeR, shadeG, shadeB, diffuse);
 			//old slower version
			//vb->v1=-m_riverVOrigin+vScale*(Real)i + wobble(vScale*i, m_riverVOrigin, doWobble);
			vb->v1=wobbleConst;
			vb->u1=0;
			//old slower version
 			//vb->v2 = -m_riverVOrigin+vScale*(Real)i + wobble(vScale*i, m_riverVOrigin, doWobble);
			vb->v2 =wobbleConst;
			vb->u2 = 0;
			vb->nx = 0;
			vb->ny = 0;
			vb->nz = 1.0f;
			vb++;

		}
	}

	Matrix3D tm(1);

	Renderer::Set_Transform(RenderTransform_World,tm);	//position the water surface
	Renderer::Set_Index_Buffer(ib_access,0);
	Renderer::Set_Vertex_Buffer(vb_access);
	Renderer::Set_Texture(0,m_riverTexture);	//set to blue

	if (m_shaderWaterActive)
		setupShaderWater(TRUE);
	else
		setupJbaWaterShader();

	//In additive blending we need to use the alpha at the edges of river to darken
	//rgb instead.
	// TheSuperHackers @info bobtista 11/12/2026 Destination factor One matches _PresetAdditiveShader set in setupJbaWaterShader.
	if (TheWaterTransparency->m_additiveBlend)
		Renderer::Set_Blend_Factors(RenderBlend_SrcAlpha, RenderBlend_One);

	if (m_riverWaterPixelShader && !m_shaderWaterActive) DX8Wrapper::Set_Pixel_Shader(m_riverWaterPixelShader);
 	DWORD cull;
	DX8Wrapper::_Get_D3D_Device8()->GetRenderState(D3DRS_CULLMODE, &cull);
	DX8Wrapper::_Get_D3D_Device8()->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);



	if (wireframeForDebug) {
		Renderer::Set_Fill_Mode(RenderFillMode_Wireframe);
	}
	Renderer::Draw_Triangles(	0,rectangleCount*2, 0,	(rectangleCount+1)*2);
	if (wireframeForDebug) {
		Renderer::Set_Fill_Mode(RenderFillMode_Solid);
	}

	if (m_shaderWaterActive)
		cleanupShaderWater();
	else if (m_riverWaterPixelShader) DX8Wrapper::Set_Pixel_Shader(0);

	//restore blend mode to what W3D expects.
	if (TheWaterTransparency->m_additiveBlend)
		Renderer::Set_Blend_Factors(RenderBlend_One, RenderBlend_One);

	DX8Wrapper::_Get_D3D_Device8()->SetRenderState(D3DRS_CULLMODE, cull);


}

void WaterRenderObjClass::setupFlatWaterShader()
{

	Renderer::Set_Texture(0,m_riverTexture);
	if (!TheWaterTransparency->m_additiveBlend)
		Renderer::Set_Shader(ShaderClass::_PresetAlphaShader);
	else
		Renderer::Set_Shader(ShaderClass::_PresetAdditiveShader);

	VertexMaterialClass *vmat=VertexMaterialClass::Get_Preset(VertexMaterialClass::PRELIT_DIFFUSE);
	Renderer::Set_Material(vmat);
	REF_PTR_RELEASE(vmat);
	m_riverTexture->Get_Filter().Set_Mag_Filter(TextureFilterClass::FILTER_TYPE_BEST);
	m_riverTexture->Get_Filter().Set_Min_Filter(TextureFilterClass::FILTER_TYPE_BEST);
	m_riverTexture->Get_Filter().Set_Mip_Mapping(TextureFilterClass::FILTER_TYPE_BEST);

	Renderer::Apply_Render_State_Changes();	//force update of view and projection matrices

	//Setup shroud to render in same pass as water
	if (m_trapezoidWaterPixelShader)
	{	if (TheTerrainRenderObject->getShroud())
		{
			W3DShaderManager::setTexture(0,TheTerrainRenderObject->getShroud()->getShroudTexture());
			//Use stage 3 to apply the shroud
			W3DShaderManager::setShader(W3DShaderManager::ST_SHROUD_TEXTURE, 3);
			//Shroud shader uses z-compare of EQUAL which wouldn't work on water because it doesn't
			//write to the zbuffer.  Change to LESSEQUAL.
			DX8Wrapper::_Get_D3D_Device8()->SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
		}
		else
		{
			//Assume no shroud, so stage 3 will be null texture but using actual white because
			//pixel shader on GF4 generates random colors with SetTexture(3,nullptr).
			if (!m_whiteTexture->Is_Initialized())
			{	m_whiteTexture->Init();
				SurfaceClass *surface=m_whiteTexture->Get_Surface_Level();
				int pitch;
				void *pBits = surface->Lock(&pitch);
				const unsigned int bytesPerPixel = surface->Get_Bytes_Per_Pixel();
				surface->Draw_Pixel(0, 0, 0xffffffff, bytesPerPixel, pBits, pitch);
				surface->Unlock();
				REF_PTR_RELEASE(surface);
			}
			DX8Wrapper::_Get_D3D_Device8()->SetTexture(3,m_whiteTexture->Peek_D3D_Texture());
		}
	}

	DX8Wrapper::Set_DX8_Texture_Stage_State( 0, D3DTSS_ALPHAOP,   D3DTOP_ADD );
	DX8Wrapper::Set_DX8_Texture_Stage_State(0,  D3DTSS_TEXCOORDINDEX, 0);
	DX8Wrapper::Set_DX8_Texture_Stage_State(1,  D3DTSS_TEXCOORDINDEX, 0);

	Bool doSparkles = true;

	if (m_trapezoidWaterPixelShader && doSparkles) {

		if (!m_waterSparklesTexture->Is_Initialized())
			m_waterSparklesTexture->Init();

		DX8Wrapper::_Get_D3D_Device8()->SetTexture(1,m_waterSparklesTexture->Peek_D3D_Texture());

		if (!m_waterNoiseTexture->Is_Initialized())
			m_waterNoiseTexture->Init();

		DX8Wrapper::_Get_D3D_Device8()->SetTexture(2,m_waterNoiseTexture->Peek_D3D_Texture());

		DX8Wrapper::Set_DX8_Texture_Stage_State(1,  D3DTSS_ADDRESSU, D3DTADDRESS_WRAP);
		DX8Wrapper::Set_DX8_Texture_Stage_State(1,  D3DTSS_ADDRESSV, D3DTADDRESS_WRAP);

		DX8Wrapper::Set_DX8_Texture_Stage_State(2,  D3DTSS_TEXCOORDINDEX, D3DTSS_TCI_CAMERASPACEPOSITION);
		// Two output coordinates are used.
		DX8Wrapper::Set_DX8_Texture_Stage_State(2,  D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_COUNT2);
		DX8Wrapper::Set_DX8_Texture_Stage_State(2,  D3DTSS_ADDRESSU, D3DTADDRESS_WRAP);
		DX8Wrapper::Set_DX8_Texture_Stage_State(2,  D3DTSS_ADDRESSV, D3DTADDRESS_WRAP);

		D3DMATRIX curView;
		DX8Wrapper::_Get_DX8_Transform(D3DTS_VIEW, curView);
		D3DMATRIX inv;
		float det;
		Invert_D3DMATRIX(inv, &det, curView);
		D3DMATRIX scale;
		Set_D3DMATRIX_Scaling(scale, NOISE_REPEAT_FACTOR, NOISE_REPEAT_FACTOR,1);
		D3DMATRIX destMatrix = inv * scale;
		Set_D3DMATRIX_Translation(scale, m_riverVOrigin, m_riverVOrigin,0);
		destMatrix = destMatrix*scale;
		DX8Wrapper::_Set_DX8_Transform(D3DTS_TEXTURE2, destMatrix);

	}
	DX8Wrapper::Set_DX8_Texture_Stage_State( 0, D3DTSS_MINFILTER, D3DTEXF_LINEAR );
	DX8Wrapper::Set_DX8_Texture_Stage_State( 0, D3DTSS_MAGFILTER, D3DTEXF_LINEAR );
	DX8Wrapper::Set_DX8_Texture_Stage_State( 1, D3DTSS_MINFILTER, D3DTEXF_LINEAR );
	DX8Wrapper::Set_DX8_Texture_Stage_State( 1, D3DTSS_MAGFILTER, D3DTEXF_LINEAR );
	DX8Wrapper::Set_DX8_Texture_Stage_State( 2, D3DTSS_MINFILTER, D3DTEXF_LINEAR );
	DX8Wrapper::Set_DX8_Texture_Stage_State( 2, D3DTSS_MAGFILTER, D3DTEXF_LINEAR );
	if (m_trapezoidWaterPixelShader){
		const Vector4 reflection_factor(REFLECTION_FACTOR, REFLECTION_FACTOR, REFLECTION_FACTOR, 1.0f);
		DX8Wrapper::Set_Pixel_Shader_Constant(0, &reflection_factor, 1);
		DX8Wrapper::Set_Pixel_Shader(m_trapezoidWaterPixelShader);
	}
}

// The standing water colour, from StandingWaterColor or else the map's lighting.
Int WaterRenderObjClass::standingWaterDiffuse() const
{
	Real shadeR=TheWaterTransparency->m_standingWaterColor.red;
	Real shadeG=TheWaterTransparency->m_standingWaterColor.green;
	Real shadeB=TheWaterTransparency->m_standingWaterColor.blue;

	//If the water color is not overridden, use legacy lighting code.
	if ( shadeR==1.0f && shadeG==1.0f && shadeB==1.0f)
	{
		shadeR = TheGlobalData->m_terrainAmbient[0].red;
		shadeG = TheGlobalData->m_terrainAmbient[0].green;
		shadeB = TheGlobalData->m_terrainAmbient[0].blue;

		//Add in diffuse lighting from each terrain light
		for (Int lightIndex=0; lightIndex < TheGlobalData->m_numGlobalLights; lightIndex++)
		{
			if (-TheGlobalData->m_terrainLightPos[lightIndex].z > 0)
			{	shadeR += -TheGlobalData->m_terrainLightPos[lightIndex].z * TheGlobalData->m_terrainDiffuse[lightIndex].red;
				shadeG += -TheGlobalData->m_terrainLightPos[lightIndex].z * TheGlobalData->m_terrainDiffuse[lightIndex].green;
				shadeB += -TheGlobalData->m_terrainLightPos[lightIndex].z * TheGlobalData->m_terrainDiffuse[lightIndex].blue;
			}
		}

		//Get water material colors
		Real waterShadeR = (m_settings[m_tod].waterDiffuse & 0xff) / 255.0f;
		Real waterShadeG = ((m_settings[m_tod].waterDiffuse >> 8) & 0xff) / 255.0f;
		Real waterShadeB = ((m_settings[m_tod].waterDiffuse >> 16) & 0xff) / 255.0f;

		shadeR=shadeR*waterShadeR*255.0f;
		shadeG=shadeG*waterShadeG*255.0f;
		shadeB=shadeB*waterShadeB*255.0f;
	}
	else
	{
		shadeR=shadeR*255.0f;
		shadeG=shadeG*255.0f;
		shadeB=shadeB*255.0f;

		if (shadeR == 0 && shadeG == 0 && shadeB == 0)
		{
			//special case where we disable lighting
			shadeR=255;
			shadeG=255;
			shadeB=255;
		}
	}

	const RGBColor lightScale = Get_Lighting_Modifier_Scale();
	shadeR *= lightScale.red;
	shadeG *= lightScale.green;
	shadeB *= lightScale.blue;

	Int diffuse=REAL_TO_INT(shadeB) | (REAL_TO_INT(shadeG) << 8) | (REAL_TO_INT(shadeR) << 16);

	//Keep diffuse from lighting calculations but substitute custom alpha
	diffuse |= m_settings[m_tod].waterDiffuse & 0xff000000;	//copy alpha/opacity from ini setting

	return diffuse;
}

//-------------------------------------------------------------------------------------------------
//Draw a 4 sided flat water area.
//-------------------------------------------------------------------------------------------------
void WaterRenderObjClass::drawTrapezoidWater(Vector3 points[4])
{
	Vector3 origin(points[0]);
	Vector3 uVec1(points[1]);
	Vector3 vVec1(points[3]);
	Vector3 uVec2(points[2]);
	Vector3 vVec2(points[2]);
	uVec2 -= vVec1;
	vVec2	-= uVec1;
	uVec1 -= origin;
	vVec1 -= origin;
	// Vertex waves need a finer grid, up to what 16-bit indices allow.
	const Real cellSize = m_shaderWaterSwellActive ? SWELL_CELL_SIZE : 8*MAP_XY_FACTOR;
	const Int maxCells = m_shaderWaterSwellActive ? 100 : 50;
	Int uCount = (uVec1.Length()+uVec2.Length()) / cellSize;
	if (uCount<1) uCount = 1;
	Int vCount = (vVec1.Length()+vVec2.Length()) / cellSize;
	if (vCount<1) vCount = 1;

	if (uCount>maxCells) uCount = maxCells;
	if (vCount>maxCells) vCount = maxCells;

	static Bool doWobble = true;

	Int rectangleCount = uCount*vCount;

	uCount++;
	vCount++;

	Int i, j;
	//allocate 2 triangles per side with 3 indices per triangle
	DynamicIBAccessClass ib_access(BUFFER_TYPE_DYNAMIC_DX8,(rectangleCount+1)*2*3);
	{
		DynamicIBAccessClass::WriteLockClass lockib(&ib_access);
 		UnsignedShort *curIb = lockib.Get_Index_Array();
		for (j=0; j<vCount-1; j++)
		{	for (i=0; i<uCount-1; i++)
			{
				//triangle 1
				curIb[0] = (j)*uCount + i;
				curIb[1] = (j+1)*uCount + i+1;
				curIb[2] = (j+1)*uCount + i;

				//triangle 2
				curIb[3] = (j)*uCount + i;
				curIb[4] = (j)*uCount + i+1;
				curIb[5] = (j+1)*uCount + i+1;

				curIb += 6;	//skip the 6 indices we just added.
			}
		}
	}

	Real	waterFactor=150;
	const Int diffuse = standingWaterDiffuse();

	DynamicVBAccessClass vb_access(BUFFER_TYPE_DYNAMIC_DX8,dynamic_fvf_type,(rectangleCount+1)*2);

//#define WAVY_WATER
//#define FEATHER_LAYER_COUNT (3) //LORENZEN
//#define FEATHER_LAYER_THICKNESS (2.5f)
//#define FEATHER_WATER

//#ifdef WAVY_WATER // the NEW WATER a'la LORENZEN
	if ( TheGlobalData->m_featherWater )
	{

		DynamicVBAccessClass::WriteLockClass lock(&vb_access);
		VertexFormatXYZNDUV2* vb=lock.Get_Formatted_Vertex_Array();

		Real phase = 0;
		Real mapCoeff = PI/(4*MAP_XY_FACTOR);
		Real wave = 0;
		Real amplitude = 0.5f;

		//The first (high order) byte is the Alpha value for this patch
		// It needs to be set proportional to the number of feather layers
		// this comes from TheGlobalData->m_featherWater, which is a count of layers


		Int Alpha = 0;
		if ( TheGlobalData->m_featherWater == 5) Alpha = 80;
		if ( TheGlobalData->m_featherWater == 4) Alpha = 110;
		if ( TheGlobalData->m_featherWater == 3) Alpha = 140;
		if ( TheGlobalData->m_featherWater == 2) Alpha = 200;
		if ( TheGlobalData->m_featherWater == 1) Alpha = 255;

		//Keep diffuse from lighting calculations but substitute custom alpha
		Int customDiffuse = (diffuse & 0x00ffffff) | (Alpha<< 24);//(0x80 << 16)|(0x90 << 8)|0xa0;

		for (j=0; j<vCount; j++)
		{
			Real dv = j;
			dv /= (vCount-1);
			for (i=0; i<uCount; i++)
			{
				Real du = i;
				du /= (uCount-1);
				Vector3 vertex = origin;
				vertex += uVec1*du;
				vertex += vVec1*dv;
				vertex += (dv)*(du)*(vVec2-vVec1);

				vb->x=vertex.X;
				vb->y=vertex.Y;

				// common to all the waving effects
				phase = 25 * m_riverVOrigin + vertex.X * mapCoeff;
				wave = (sin(phase) - 1.0f) * amplitude;

				vb->z = (vertex.Z + wave);
				vb->diffuse = customDiffuse;
				vb->u1 = (vertex.X/waterFactor) + 0.02*cos(11*m_riverVOrigin)*wave;
				vb->v1 = (vertex.Y/waterFactor) + 0.02*cos(5*m_riverVOrigin)*wave;
				vb->u2 = vertex.X/BUMP_SIZE;
				vb->v2 = vertex.Y/BUMP_SIZE + 0.3f*vertex.X/BUMP_SIZE;
				vb->nx = 0;
				vb->ny = 0;
				vb->nz = 1.0f;
				vb++;
			}
		}
	}
//#else // STILL THE OLD FLAT WATER
	else

	{
		DynamicVBAccessClass::WriteLockClass lock(&vb_access);
		VertexFormatXYZNDUV2* vb=lock.Get_Formatted_Vertex_Array();

		//Pulling some constants out of the inner loops to improve performance -MW
		Real constA=0.02*cos(11*m_riverVOrigin);
		Real constB=0.02*cos(5*m_riverVOrigin);
		Real constC=25*m_riverVOrigin;
		Real ooWaterFactor = 1.0f/waterFactor;
		const Real constD=PI/(4*MAP_XY_FACTOR);
		Real constE=1.0f/(Real)(vCount-1);
		Real constF=1.0f/(Real)(uCount-1);

		for (j=0; j<vCount; j++)
		{
			Real dv = (Real)j * constE;

			for (i=0; i<uCount; i++)
			{
				Real du = (Real)i * constF;
				Vector3 vertex = origin;
				vertex += uVec1*du;
				vertex += vVec1*dv;
				vertex += (dv)*(du)*(vVec2-vVec1);

				vb->x=vertex.X;
				vb->y=vertex.Y;
				vb->z=vertex.Z;

				vb->diffuse= diffuse;
				//Old slower version
 				//vb->u1=(vertex.X/waterFactor) + 0.02*cos(11*m_riverVOrigin)*sin(25*m_riverVOrigin+vertex.X*PI/(4*MAP_XY_FACTOR));
 				//vb->v1=(vertex.Y/waterFactor) + 0.02*cos(5*m_riverVOrigin)*sin(25*m_riverVOrigin+vertex.Y*PI/(4*MAP_XY_FACTOR));
				vb->u1=vertex.X*ooWaterFactor + constA*WWMath::Fast_Sin(constC+vertex.X*constD);
				vb->v1=vertex.Y*ooWaterFactor + constB*WWMath::Fast_Sin(constC+vertex.Y*constD);
				vb->u2 = vertex.X/BUMP_SIZE;
				//Old slower version
 				//vb->v2 = vertex.Y/BUMP_SIZE + 0.3f*vertex.X/BUMP_SIZE;
				vb->v2 = (vertex.Y+0.3f*vertex.X)/BUMP_SIZE;
				vb->nx = 0;
				vb->ny = 0;
				vb->nz = 1.0f;
				vb++;
			}
		}
	}

//#endif // OLD VS NEW WATER



	Matrix3D tm(1);

	Renderer::Set_Transform(RenderTransform_World,tm);	//position the water surface
	Renderer::Set_Index_Buffer(ib_access,0);
	Renderer::Set_Vertex_Buffer(vb_access);

	if (m_shaderWaterActive)
		setupShaderWater(FALSE);
	else
		setupFlatWaterShader();// lorenzen sez use the alpha shader

	//If video card supports it and it's enabled, feather the water edge using destination alpha
	if (!m_shaderWaterActive && Renderer::Get_Back_Buffer_Format() == WW3D_FORMAT_A8R8G8B8 && TheGlobalData->m_showSoftWaterEdge && TheWaterTransparency->m_transparentWaterDepth !=0)
	{
			if (!TheWaterTransparency->m_additiveBlend)
			{
				Renderer::Set_Blend_Factors(RenderBlend_DestAlpha, RenderBlend_InvDestAlpha);
			}
			else
			{
				// TheSuperHackers @info bobtista 11/12/2026 Destination factor One matches _PresetAdditiveShader set in setupFlatWaterShader.
				Renderer::Set_Blend_Factors(RenderBlend_DestAlpha, RenderBlend_One);
			}
	}


 	DWORD cull;
	DX8Wrapper::_Get_D3D_Device8()->GetRenderState(D3DRS_CULLMODE, &cull);
	DX8Wrapper::_Get_D3D_Device8()->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);



//#ifdef FEATHER_WATER // the NEW WATER a'la LORENZEN

//	int layer = 0;//LORENZEN
//	for (layer = 0; layer < FEATHER_LAYER_COUNT; ++layer)//LORENZEN
//#endif // FEATHER_WATER
	{
//#ifdef WAVY_WATER // the NEW WATER a'la LORENZEN

		//increment the depth of the water's surface for every vert in the buffer
//#ifdef  FEATHER_WATER
//		VertexFormatXYZNDUV2 *vertBuf = vertexBufferStart;
//		while (vertBuf < vertexBufferStart + vCount * uCount)
//		{
//			vertBuf->z *= FEATHER_LAYER_THICKNESS;
//			++vertBuf;
//		}
//#endif // FEATHER_WATER
//#endif //WAVY_WATER
		Renderer::Draw_Triangles(	0,rectangleCount*2, 0,	(rectangleCount+1)*2);//lorenzen thinks this is where to itereate the soft shoreline effect
	}




	if (false) {
		Renderer::Set_Fill_Mode(RenderFillMode_Wireframe);
		m_pDev->SetRenderState(D3DRS_ALPHABLENDENABLE , false);
		Renderer::Draw_Triangles(	0,rectangleCount*2, 0,	(rectangleCount+1)*2);
		m_pDev->SetRenderState(D3DRS_ALPHABLENDENABLE , true);
		Renderer::Set_Fill_Mode(RenderFillMode_Solid);
	}

	if (m_shaderWaterActive)
	{
		cleanupShaderWater();
		DX8Wrapper::_Get_D3D_Device8()->SetRenderState(D3DRS_CULLMODE, cull);
		return;
	}

	if (m_trapezoidWaterPixelShader)
	{
		DX8Wrapper::Set_Pixel_Shader(0);
	}
	//Restore alpha blend to default values since we may have changed them to feather edges.
	if (!TheWaterTransparency->m_additiveBlend)
	{	DX8Wrapper::Set_DX8_Render_State(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA );
		DX8Wrapper::Set_DX8_Render_State(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA );
	}
	else
	{
		DX8Wrapper::Set_DX8_Render_State(D3DRS_SRCBLEND, D3DBLEND_ONE );
		DX8Wrapper::Set_DX8_Render_State(D3DRS_DESTBLEND, D3DBLEND_ONE );
	}

	if (TheTerrainRenderObject->getShroud())
	{
		if (m_trapezoidWaterPixelShader)
		{
			//shroud was applied in stage3 of main pass so just need to restore state here.
			W3DShaderManager::resetShader(W3DShaderManager::ST_SHROUD_TEXTURE);
			DX8Wrapper::_Get_D3D_Device8()->SetTexture(3,nullptr);	//free possible reference to shroud texture
			DX8Wrapper::_Get_D3D_Device8()->SetRenderState(D3DRS_ZFUNC, D3DCMP_EQUAL);
		}
		else
		{
			//do second pass to apply the shroud on water plane for cards that can't do it in main pass.
			W3DShaderManager::setTexture(0,TheTerrainRenderObject->getShroud()->getShroudTexture());
			W3DShaderManager::setShader(W3DShaderManager::ST_SHROUD_TEXTURE, 0);
			DX8Wrapper::_Get_D3D_Device8()->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
			//Shroud shader uses z-compare of EQUAL which wouldn't work on water because it doesn't
			//write to the zbuffer.  Change to LESSEQUAL.
			DX8Wrapper::_Get_D3D_Device8()->SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
			Renderer::Draw_Triangles(	0,rectangleCount*2, 0,	(rectangleCount+1)*2);
			DX8Wrapper::_Get_D3D_Device8()->SetRenderState(D3DRS_ZFUNC, D3DCMP_EQUAL);
			W3DShaderManager::resetShader(W3DShaderManager::ST_SHROUD_TEXTURE);
		}
	}
	DX8Wrapper::_Get_D3D_Device8()->SetRenderState(D3DRS_CULLMODE, cull);
}



//-------------------------------------------------------------------------------------------------
//debug version where moon rotates with the camera	(always upright on screen)
//-------------------------------------------------------------------------------------------------
#if 0
void WaterRenderObjClass::renderSkyBody(Matrix3D *mat)
{
	Vector3 vRight,vUp,V0,V1,V2,V3;

	mat->Get_X_Vector(&vRight);
	mat->Get_Y_Vector(&vUp);

	//calculate offsets from quad center to each of the 4 corners
	//	0-----1
	//  |    /|
	//  |  /  |
	//	|/    |
	//  3-----2
	V0=-vRight+vUp;
	V2=vRight+vUp;
	V2=vRight-vUp;
	V3=-vRight-vUp;

	VertexMaterialClass *vmat=VertexMaterialClass::Get_Preset(VertexMaterialClass::PRELIT_DIFFUSE);
	Renderer::Set_Material(vmat);
	REF_PTR_RELEASE(vmat);
	Renderer::Set_Shader(ShaderClass::/*_PresetAdditiveShader*//*_PresetOpaqueShader*/_PresetAlphaShader);
//	DX8Wrapper::Set_Texture(0,setting->skyBodyTexture);

	Renderer::Set_Texture(0,m_alphaClippingTexture);

	//draw an infinite sky plane
	DynamicVBAccessClass vb_access(BUFFER_TYPE_DYNAMIC_DX8,4);
	{
		DynamicVBAccessClass::WriteLockClass lock(&vb_access);
		VertexFormatXYZNDUV2* verts=lock.Get_Formatted_Vertex_Array();
		if(verts)
		{
			verts[0].x=SKYBODY_SIZE*V0.X;
			verts[0].y=SKYBODY_SIZE*V0.Y;
			verts[0].z=SKYBODY_SIZE*V0.Z;
			verts[0].u2=0;
			verts[0].v2=1;
			verts[0].diffuse=0xffffffff;

			verts[1].x=SKYBODY_SIZE*V1.X;
			verts[1].y=SKYBODY_SIZE*V1.Y;
			verts[1].z=SKYBODY_SIZE*V1.Z;
			verts[1].u2=1;
			verts[1].v2=1;
			verts[1].diffuse=0xffffffff;

			verts[2].x=SKYBODY_SIZE*V2.X;
			verts[2].y=SKYBODY_SIZE*V2.Y;
			verts[2].z=SKYBODY_SIZE*V2.Z;
			verts[2].u2=1;
			verts[2].v2=0;
			verts[2].diffuse=0xffffffff;

			verts[3].x=SKYBODY_SIZE*V3.X;
			verts[3].y=SKYBODY_SIZE*V3.Y;
			verts[3].z=SKYBODY_SIZE*V3.Z;
			verts[3].u2=0;
			verts[3].v2=0;
			verts[3].diffuse=0xffffffff;
		}
	}

	Renderer::Set_Index_Buffer(m_indexBuffer,0);
	Renderer::Set_Vertex_Buffer(vb_access);

	Matrix3D tm(1);
	//set position of skybody in world
//	tm.Set_Translation(Vector3(40,0,0));
	Renderer::Set_Transform(RenderTransform_World,tm);

	Renderer::Draw_Triangles(	0,2, 0,	4);	//draw a quad, 2 triangles, 4 verts
}
#endif

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void WaterRenderObjClass::crc( Xfer *xfer )
{

}

// ------------------------------------------------------------------------------------------------
/** Xfer
	* Version Info:
	* 1: Initial version */
// ------------------------------------------------------------------------------------------------
void WaterRenderObjClass::xfer( Xfer *xfer )
{

	// version
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// grid cells x
	Int cellsX = m_gridCellsX;
	xfer->xferInt( &cellsX );
	if( cellsX != m_gridCellsX )
	{

		DEBUG_CRASH(( "WaterRenderObjClass::xfer - cells X mismatch" ));
		throw SC_INVALID_DATA;

	}

	// grid cells Y
	Int cellsY = m_gridCellsY;
	xfer->xferInt( &cellsY );
	if( cellsY != m_gridCellsY )
	{

		DEBUG_CRASH(( "WaterRenderObjClass::xfer - cells Y mismatch" ));
		throw SC_INVALID_DATA;

	}

	// xfer each of the mesh data points
	for( UnsignedInt i = 0; i < m_meshDataSize; ++i )
	{

		// height
		xfer->xferReal( &m_meshData[ i ].height );

		// velocity
		xfer->xferReal( &m_meshData[ i ].velocity );

		// status
		xfer->xferUnsignedByte( &m_meshData[ i ].status );

		// preferred height
		xfer->xferUnsignedByte( &m_meshData[ i ].preferredHeight );

	}

}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void WaterRenderObjClass::loadPostProcess()
{

}


