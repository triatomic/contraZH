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

#include "Lib/BaseType.h"
#include "WWLib/always.h"
#include "W3DDevice/GameClient/W3DDistanceFog.h"
#include "W3DDevice/GameClient/BaseHeightMap.h"
#include "W3DDevice/GameClient/W3DNoiseTexture.h"
#include "W3DDevice/GameClient/W3DShaderManager.h"
#include "W3DDevice/GameClient/W3DShroud.h"
#include "W3DDevice/GameClient/WorldHeightMap.h"
#include "Common/GlobalData.h"
#include "WW3D2/dx8wrapper.h"
#include "WW3D2/Renderer.h"
#include "WW3D2/dx8caps.h"
#include "WW3D2/formconv.h"
#include "WW3D2/shader.h"
#include "WW3D2/vertmaterial.h"
#include "WW3D2/camera.h"
#include "WW3D2/texture.h"
#include "WW3D2/ww3d.h"
#include <algorithm>
#include <vector>

W3DDistanceFog *TheW3DDistanceFog = nullptr;

static const Int BANKS_SIZE = 256;

// Seconds the banks and the wisps take to drift across one tile of their noise, along x and y.
static const Real BANK_DRIFT_SECONDS[2] = { 160.0f, 290.0f };
static const Real WISP_DRIFT_SECONDS[2] = { 75.0f, -210.0f };

W3DDistanceFog::W3DDistanceFog() : m_sceneCopy(nullptr), m_banks(nullptr), m_shader(0), m_loaded(FALSE)
{
}

W3DDistanceFog::~W3DDistanceFog()
{
	ReleaseResources();
}

void W3DDistanceFog::ReleaseResources()
{
	if (m_sceneCopy != nullptr)
	{
		m_sceneCopy->Release();
		m_sceneCopy = nullptr;
	}
	REF_PTR_RELEASE(m_banks);
	IDirect3DDevice8 *device = DX8Wrapper::_Get_D3D_Device8();
	if (device != nullptr)
	{
		DX8_DELETE_PIXEL_SHADER(device, m_shader);
	}
	m_shader = 0;
	m_loaded = FALSE;
}

TextureClass *W3DDistanceFog::createBanks()
{
	std::vector<Real> field(BANKS_SIZE * BANKS_SIZE);
	std::vector<UnsignedInt> pixels(BANKS_SIZE * BANKS_SIZE, 0xff000000u);
	for (Int channel = 0; channel < 2; channel++)
	{
		W3DNoiseTexture::buildLayer(&field[0], BANKS_SIZE, 4, 5, 0.5f, 0.0f, channel + 1);
		for (size_t i = 0; i < pixels.size(); i++)
		{
			pixels[i] |= W3DNoiseTexture::toByte(0.5f + 0.2f * field[i]) << (16 - channel * 8);
		}
	}
	return W3DNoiseTexture::createTexture(&pixels[0], BANKS_SIZE);
}

// The median ground height of the map, which stays put as the camera moves and ignores a few deep pits or peaks.
static Real Usual_Ground_Height()
{
	WorldHeightMap *map = (TheTerrainRenderObject != nullptr) ? TheTerrainRenderObject->getMap() : nullptr;
	if (map == nullptr)
	{
		return 0.0f;
	}
	enum { SAMPLES = 9 };
	const Int border = map->getBorderSizeInline();
	const Int width = map->getXExtent() - 2 * border - 1;
	const Int height = map->getYExtent() - 2 * border - 1;
	Int samples[SAMPLES * SAMPLES];
	for (Int i = 0; i < SAMPLES * SAMPLES; i++)
	{
		samples[i] = map->getHeight(border + width * (i % SAMPLES) / (SAMPLES - 1), border + height * (i / SAMPLES) / (SAMPLES - 1));
	}
	std::nth_element(samples, samples + SAMPLES * SAMPLES / 2, samples + SAMPLES * SAMPLES);
	return samples[SAMPLES * SAMPLES / 2] * MAP_HEIGHT_SCALE;
}

static Real Drift_Share(Real seconds)
{
	return (Real)fmod(WW3D::Get_Sync_Time() / (seconds * 1000.0), 1.0);
}

void W3DDistanceFog::render(CameraClass &camera)
{
#if RTS_ZEROHOUR
	const GlobalData *data = TheGlobalData;
	IDirect3DTexture8 *depth = DX8Wrapper::Peek_Scene_Depth_Texture();
	if (data == nullptr || !data->m_distanceFog || !(data->m_distanceFogStrength > 0.0f) ||
		!(data->m_distanceFogEnd > max(data->m_distanceFogStart, 0.0f)) || depth == nullptr)
	{
		return;
	}
	if (!m_loaded)
	{
		m_loaded = TRUE;
		if (W3DShaderManager::supportsPixelShader2a())
		{
			if (FAILED(W3DShaderManager::LoadAndCreateD3DShader("shaders\\distancefog.pso", nullptr, 0, false, &m_shader)))
			{
				m_shader = 0;
			}
			m_banks = createBanks();
		}
	}
	if (m_shader == 0 || m_banks == nullptr)
	{
		return;
	}

	IDirect3DSurface8 *bound = nullptr;
	if (FAILED(Renderer::Get_Depth_Surface_Raw(&bound)) || bound == nullptr)
	{
		return;
	}
	if (bound != DX8Wrapper::Peek_Scene_Depth_Surface())
	{
		bound->Release();
		return;
	}

	camera.Apply();
	Renderer::Apply_Render_State_Changes();
	D3DMATRIX view;
	D3DMATRIX projection;
	Renderer::Get_Legacy_Transform(D3DTS_VIEW, view);
	Renderer::Get_Legacy_Transform(D3DTS_PROJECTION, projection);
	if (!W3DShaderManager::copyRenderTarget(m_sceneCopy))
	{
		bound->Release();
		return;
	}
	D3DSURFACE_DESC sceneDesc;
	D3DSURFACE_DESC depthDesc;
	m_sceneCopy->GetLevelDesc(0, &sceneDesc);
	depth->GetLevelDesc(0, &depthDesc);
	if (sceneDesc.Width != depthDesc.Width || sceneDesc.Height != depthDesc.Height)
	{
		bound->Release();
		return;
	}

	static const Vector3 presets[] = {
		Vector3(0.65f, 0.72f, 0.75f),
		Vector3(0.78f, 0.64f, 0.43f),
		Vector3(0.28f, 0.60f, 0.68f),
		Vector3(0.24f, 0.28f, 0.34f),
		Vector3(0.48f, 0.43f, 0.25f)
	};
	Int preset = data->m_distanceFogPreset;
	Vector3 color(data->m_distanceFogColor.red, data->m_distanceFogColor.green, data->m_distanceFogColor.blue);
	if (preset >= 0 && preset < 5)
	{
		color = presets[preset];
	}
	const RGBColor &ambient = data->m_terrainAmbient[0];
	const RGBColor &sun = data->m_terrainDiffuse[0];
	const Vector3 light(min(max(ambient.red + sun.red, 0.0f), 1.0f),
		min(max(ambient.green + sun.green, 0.0f), 1.0f), min(max(ambient.blue + sun.blue, 0.0f), 1.0f));
	const Real influence = preset == 0 ? 1.0f : WWMath::Clamp(data->m_distanceFogSunInfluence, 0.0f, 1.0f);
	color = color * (1.0f - influence) + light * influence;
	const Vector4 screenMap = W3DShaderManager::getClipToTargetMapping((Real)sceneDesc.Width, (Real)sceneDesc.Height);

	// Texel uv to clip space, then back through the projection and the view, less the camera's place to keep precision.
	D3DMATRIX uvToClip;
	Set_D3DMATRIX_Identity(uvToClip);
	uvToClip.m[0][0] = 1.0f / screenMap.X;
	uvToClip.m[1][1] = 1.0f / screenMap.Y;
	uvToClip.m[3][0] = -screenMap.Z / screenMap.X;
	uvToClip.m[3][1] = -screenMap.W / screenMap.Y;
	D3DMATRIX unproject;
	D3DMATRIX unview;
	float det;
	Invert_D3DMATRIX(unproject, &det, projection);
	Invert_D3DMATRIX(unview, &det, view);
	const Vector3 eye(unview.m[3][0], unview.m[3][1], unview.m[3][2]);
	unview.m[3][0] = unview.m[3][1] = unview.m[3][2] = 0.0f;
	const D3DMATRIX toWorld = uvToClip * unproject * unview;

	const Coord3D &lightPos = data->m_terrainLightPos[0];
	Vector3 sunSide(-lightPos.x, -lightPos.y, -lightPos.z);
	sunSide.Normalize();

	W3DShroud *shroud = (TheTerrainRenderObject != nullptr) ? TheTerrainRenderObject->getShroud() : nullptr;
	TextureClass *shroudTexture = (shroud != nullptr) ? shroud->getShroudTexture() : nullptr;

	enum { CONSTANT_COUNT = 11 };
	Vector4 constants[CONSTANT_COUNT];
	for (Int row = 0; row < 4; row++)
	{
		constants[row].Set(toWorld.m[row][0], toWorld.m[row][1], toWorld.m[row][2], toWorld.m[row][3]);
	}
	const Real start = max(data->m_distanceFogStart, 0.0f);
	constants[4].Set(eye.X, eye.Y, eye.Z, Usual_Ground_Height());
	constants[5].Set(start, 1.0f / max(data->m_distanceFogEnd - start, 1.0f),
		WWMath::Clamp(data->m_distanceFogStrength, 0.0f, 1.0f), (shroudTexture != nullptr) ? 1.0f : 0.0f);
	constants[6].Set(color.X, color.Y, color.Z, 0.0f);
	constants[7].Set(sun.red * influence, sun.green * influence, sun.blue * influence, 0.0f);
	constants[8].Set(sunSide.X, sunSide.Y, (Real)sceneDesc.Width, (Real)sceneDesc.Height);
	constants[9].Set(0.0f, 0.0f, 0.0f, 0.0f);
	if (shroudTexture != nullptr)
	{
		const Real cellWidth = shroud->getCellWidth();
		const Real cellHeight = shroud->getCellHeight();
		const Real scaleX = 1.0f / (cellWidth * shroud->getTextureWidth());
		const Real scaleY = 1.0f / (cellHeight * shroud->getTextureHeight());
		constants[9].Set(scaleX, scaleY, (cellWidth - (Real)shroud->getDrawOriginX()) * scaleX, (cellHeight - (Real)shroud->getDrawOriginY()) * scaleY);
	}
	constants[10].Set(Drift_Share(BANK_DRIFT_SECONDS[0]), Drift_Share(BANK_DRIFT_SECONDS[1]),
		Drift_Share(WISP_DRIFT_SECONDS[0]), Drift_Share(WISP_DRIFT_SECONDS[1]));

	// D3D9 cannot sample the depth surface while it is attached.
	if (FAILED(Renderer::Set_Depth_Surface_Raw(nullptr)))
	{
		bound->Release();
		return;
	}

	enum { STAGE_SCENE, STAGE_DEPTH, STAGE_BANKS, STAGE_SHROUD, STAGE_COUNT };
	for (Int i = 0; i < STAGE_COUNT; i++)
	{
		Renderer::Set_Texture(i, nullptr);
	}
	VertexMaterialClass *material = VertexMaterialClass::Get_Preset(VertexMaterialClass::PRELIT_DIFFUSE);
	Renderer::Set_Material(material);
	REF_PTR_RELEASE(material);
	Renderer::Set_World_Identity();
	Renderer::Set_View_Identity();
	Renderer::Set_Transform(RenderTransform_Projection, Matrix4x4(true));
	ShaderClass replace = ShaderClass::_PresetOpaque2DShader;
	replace.Set_Cull_Mode(ShaderClass::CULL_MODE_DISABLE);
	Renderer::Set_Shader(replace);
	Renderer::Apply_Render_State_Changes();

	DWORD depthTest = D3DZB_TRUE;
	DWORD stencil = FALSE;
	depthTest = Renderer::Get_Render_State_Raw(D3DRS_ZENABLE);
	stencil = Renderer::Get_Render_State_Raw(D3DRS_STENCILENABLE);
	Renderer::Set_Depth_Test_Enable(false);
	Renderer::Set_Stencil_Enable(false);
	Renderer::Set_Fog_Enable(false);
	for (Int stage = 0; stage < STAGE_COUNT; stage++)
	{
		const RenderTextureFilter filter = (stage >= STAGE_BANKS) ? RenderTextureFilter_Linear : RenderTextureFilter_Point;
		const RenderTextureAddress address = (stage == STAGE_BANKS) ? RenderTextureAddress_Wrap : RenderTextureAddress_Clamp;
		Renderer::Set_Texture_Sample_Filter(stage, filter, filter, RenderTextureFilter_None);
		Renderer::Set_Texture_Address_Mode(stage, address, address);
	}
	Renderer::Set_Texture_Coord_Source(0, RenderTexcoordSource_MeshUV);
	Renderer::Set_Texture_Transform_Count(0, 0);

	Renderer::Bind_Texture_Raw(STAGE_SCENE, m_sceneCopy);
	Renderer::Bind_Texture_Raw(STAGE_DEPTH, depth);
	Renderer::Bind_Texture_Raw(STAGE_BANKS, m_banks->Peek_D3D_Texture());
	Renderer::Bind_Texture_Raw(STAGE_SHROUD, (shroudTexture != nullptr) ? shroudTexture->Peek_D3D_Texture() : nullptr);
	Renderer::Set_Pixel_Shader(m_shader);
	Renderer::Set_Pixel_Shader_Constant(0, constants, CONSTANT_COUNT);
	W3DShaderManager::drawClipQuad(screenMap);

	Renderer::Set_Pixel_Shader(0);
	for (Int i = 0; i < STAGE_COUNT; i++)
	{
		Renderer::Bind_Texture_Raw(i, nullptr);
	}
	Renderer::Set_Depth_Surface_Raw(bound);
	bound->Release();
	Renderer::Set_Vertex_Buffer(nullptr);
	Renderer::Set_Index_Buffer(nullptr, 0);
	Renderer::Set_Depth_Test_Enable(depthTest);
	Renderer::Set_Stencil_Enable(stencil);
	ShaderClass::Invalidate();
	camera.Apply();
	Renderer::Apply_Render_State_Changes();
#else
	(void)camera;
#endif
}
