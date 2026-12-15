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

// W3DSmaa.cpp ////////////////////////////////////////////////////////////////////////////////////
// SMAA 1x edge smoothing over a view's finished 3D scene
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "Lib/BaseType.h"
#include "WWLib/always.h"
#include "W3DDevice/GameClient/W3DSmaa.h"
#include "W3DDevice/GameClient/W3DShaderManager.h"
#include "Common/GlobalData.h"
#include "WW3D2/dx8wrapper.h"
#include "WW3D2/dx8caps.h"
#include "WW3D2/ww3d.h"
#include "WW3D2/shader.h"
#include "WW3D2/camera.h"

#if defined(BUILD_WITH_D3D9)
#include "Shaders/SMAA/AreaTex.h"
#include "Shaders/SMAA/SearchTex.h"
#endif

W3DSmaa *TheW3DSmaa = nullptr;

// Stages the passes read: the scene or edges, then the area table or weights, then the search table.
enum { STAGE_COUNT = 3, SEARCH_STAGE = 2 };

#if defined(BUILD_WITH_D3D9)
static IDirect3DTexture8 *Create_Table(D3DFORMAT format, Int width, Int height, Int pitch, const UnsignedByte *bytes)
{
	IDirect3DTexture8 *table = nullptr;
	if (FAILED(DX8Wrapper::_Get_D3D_Device8()->CreateTexture(width, height, 1, D3DUSAGE_DYNAMIC, format, D3DPOOL_DEFAULT, &table, nullptr)))
	{
		return nullptr;
	}

	D3DLOCKED_RECT locked;
	if (FAILED(table->LockRect(0, &locked, nullptr, D3DLOCK_DISCARD)))
	{
		table->Release();
		return nullptr;
	}
	for (Int y = 0; y < height; y++)
	{
		memcpy((UnsignedByte *)locked.pBits + y * locked.Pitch, bytes + y * pitch, pitch);
	}
	table->UnlockRect(0);
	return table;
}
#endif

W3DSmaa::W3DSmaa()
	: m_sceneCopy(nullptr),
	  m_areaTable(nullptr),
	  m_searchTable(nullptr),
	  m_loaded(FALSE)
{
	for (Int i = 0; i < PASS_BLEND; i++)
	{
		m_target[i] = nullptr;
		m_targetSurface[i] = nullptr;
	}
	for (Int i = 0; i < PASS_COUNT; i++)
	{
		m_vertexShader[i] = 0;
		m_pixelShader[i] = 0;
	}
}

W3DSmaa::~W3DSmaa()
{
	ReleaseResources();
}

void W3DSmaa::ReleaseResources()
{
	releaseTargets();
	SAFE_RELEASE(m_areaTable);
	SAFE_RELEASE(m_searchTable);

	IDirect3DDevice8 *device = DX8Wrapper::_Get_D3D_Device8();
	for (Int i = 0; i < PASS_COUNT; i++)
	{
		if (device != nullptr)
		{
			DX8_DELETE_VERTEX_SHADER(device, m_vertexShader[i]);
			DX8_DELETE_PIXEL_SHADER(device, m_pixelShader[i]);
		}
		m_vertexShader[i] = 0;
		m_pixelShader[i] = 0;
	}
	m_loaded = FALSE;
}

void W3DSmaa::releaseTargets()
{
	SAFE_RELEASE(m_sceneCopy);
	for (Int i = 0; i < PASS_BLEND; i++)
	{
		SAFE_RELEASE(m_targetSurface[i]);
		SAFE_RELEASE(m_target[i]);
	}
}

// Loaded on first use, once the device can say whether it runs the shaders.
Bool W3DSmaa::loadResources()
{
#if defined(BUILD_WITH_D3D9)
	if (!m_loaded)
	{
		m_loaded = TRUE;
		const DX8Caps *caps = DX8Wrapper::Get_Current_Caps();
		if (caps != nullptr && caps->Get_Vertex_Shader_Major_Version() >= 3 && caps->Get_Pixel_Shader_Major_Version() >= 3)
		{
			static const char *const vertexFiles[PASS_COUNT] = { "shaders\\smaaedges.vso", "shaders\\smaaweights.vso", "shaders\\smaablend.vso" };
			static const char *const pixelFiles[PASS_COUNT] = { "shaders\\smaaedges.pso", "shaders\\smaaweights.pso", "shaders\\smaablend.pso" };

			// The quad keeps its fixed-function vertex format bound, so the declaration only has to be valid.
			DWORD declaration[] =
			{
				D3DVSD_STREAM(0),
				D3DVSD_REG(0, D3DVSDT_FLOAT3),
				D3DVSD_END()
			};
			for (Int i = 0; i < PASS_COUNT; i++)
			{
				if (FAILED(W3DShaderManager::LoadAndCreateD3DShader(vertexFiles[i], declaration, 0, true, &m_vertexShader[i])))
				{
					m_vertexShader[i] = 0;
				}
				if (FAILED(W3DShaderManager::LoadAndCreateD3DShader(pixelFiles[i], nullptr, 0, false, &m_pixelShader[i])))
				{
					m_pixelShader[i] = 0;
				}
			}
			m_areaTable = Create_Table(D3DFMT_A8L8, AREATEX_WIDTH, AREATEX_HEIGHT, AREATEX_PITCH, areaTexBytes);
			m_searchTable = Create_Table(D3DFMT_L8, SEARCHTEX_WIDTH, SEARCHTEX_HEIGHT, SEARCHTEX_PITCH, searchTexBytes);
		}
	}

	for (Int i = 0; i < PASS_COUNT; i++)
	{
		if (m_vertexShader[i] == 0 || m_pixelShader[i] == 0)
		{
			return FALSE;
		}
	}
	return m_areaTable != nullptr && m_searchTable != nullptr;
#else
	return FALSE;
#endif
}

Bool W3DSmaa::acquireTargets(UnsignedInt width, UnsignedInt height)
{
#if defined(BUILD_WITH_D3D9)
	if (m_target[0] != nullptr)
	{
		D3DSURFACE_DESC desc;
		m_target[0]->GetLevelDesc(0, &desc);
		if (desc.Width == width && desc.Height == height)
		{
			return TRUE;
		}
		releaseTargets();
	}

	IDirect3DDevice8 *device = DX8Wrapper::_Get_D3D_Device8();
	for (Int i = 0; i < PASS_BLEND; i++)
	{
		if (FAILED(device->CreateTexture(width, height, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &m_target[i], nullptr)) ||
			FAILED(m_target[i]->GetSurfaceLevel(0, &m_targetSurface[i])))
		{
			releaseTargets();
			return FALSE;
		}
	}
	return TRUE;
#else
	(void)width;
	(void)height;
	return FALSE;
#endif
}

void W3DSmaa::render(CameraClass &camera)
{
#if defined(BUILD_WITH_D3D9) && RTS_ZEROHOUR
	// MSAA and supersampling smooth the scene themselves. While it is off, the targets are freed rather than held for nothing.
	if (!TheGlobalData->m_smaa || WW3D::Get_MSAA_Mode() != WW3D::MULTISAMPLE_MODE_NONE || DX8Wrapper::Get_Super_Sampling() > 1.0f || !loadResources())
	{
		releaseTargets();
		return;
	}

	IDirect3DDevice8 *device = DX8Wrapper::_Get_D3D_Device8();
	IDirect3DSurface8 *sceneTarget = nullptr;
	if (FAILED(device->GetRenderTarget(0, &sceneTarget)) || sceneTarget == nullptr)
	{
		return;
	}
	D3DSURFACE_DESC sceneDesc;
	sceneTarget->GetDesc(&sceneDesc);
	if (!acquireTargets(sceneDesc.Width, sceneDesc.Height) || !W3DShaderManager::copyRenderTarget(m_sceneCopy))
	{
		sceneTarget->Release();
		return;
	}
	IDirect3DSurface8 *sceneDepth = nullptr;
	device->GetDepthStencilSurface(&sceneDepth);

	// Every target is the scene's size, so the camera's viewport and its uv fit all three passes.
	const Real width = (Real)sceneDesc.Width;
	const Real height = (Real)sceneDesc.Height;
	D3DVIEWPORT8 cameraViewport;
	camera.Apply();
	DX8Wrapper::Get_Viewport(cameraViewport);
	const Vector4 screenMap = W3DShaderManager::getClipToTargetMapping(width, height);
	const Vector4 targetSize(1.0f / width, 1.0f / height, width, height);

	for (Int stage = 0; stage < STAGE_COUNT; stage++)
	{
		DX8Wrapper::Set_Texture(stage, nullptr);
	}
	ShaderClass replace = ShaderClass::_PresetOpaque2DShader;
	replace.Set_Cull_Mode(ShaderClass::CULL_MODE_DISABLE);
	DX8Wrapper::Set_Shader(replace);
	DX8Wrapper::Apply_Render_State_Changes();

	// The device is read because the wrapper's cache can hold a placeholder after an invalidate.
	DWORD depthTest = D3DZB_TRUE;
	DWORD stencil = FALSE;
	device->GetRenderState(D3DRS_ZENABLE, &depthTest);
	device->GetRenderState(D3DRS_STENCILENABLE, &stencil);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ZENABLE, FALSE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILENABLE, FALSE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_FOGENABLE, FALSE);

	// The shaders read between texels to fetch several at once. Only the search table holds values that must not mix.
	for (Int stage = 0; stage < STAGE_COUNT; stage++)
	{
		const DWORD filter = (stage == SEARCH_STAGE) ? D3DTEXF_POINT : D3DTEXF_LINEAR;
		DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_MINFILTER, filter);
		DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_MAGFILTER, filter);
		DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_MIPFILTER, D3DTEXF_NONE);
		DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
		DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
	}
	DX8Wrapper::Set_Vertex_Shader_Constant(0, &targetSize, 1);
	DX8Wrapper::Set_Pixel_Shader_Constant(0, &targetSize, 1);

	IDirect3DSurface8 *const targets[PASS_COUNT] = { m_targetSurface[PASS_EDGES], m_targetSurface[PASS_WEIGHTS], sceneTarget };
	IDirect3DTexture8 *const inputs[PASS_COUNT][STAGE_COUNT] =
	{
		{ m_sceneCopy, nullptr, nullptr },
		{ m_target[PASS_EDGES], m_areaTable, m_searchTable },
		{ m_sceneCopy, m_target[PASS_WEIGHTS], nullptr }
	};
	for (Int pass = 0; pass < PASS_COUNT; pass++)
	{
		// The target goes in first, which lets go of the one this pass reads.
		if (FAILED(DX8Wrapper::Set_DX8_Render_Target_Surfaces(targets[pass], nullptr)))
		{
			break;
		}
		if (pass != PASS_BLEND)
		{
			device->Clear(0, nullptr, D3DCLEAR_TARGET, 0, 1.0f, 0);
		}
		DX8Wrapper::Set_Viewport(&cameraViewport);
		for (Int stage = 0; stage < STAGE_COUNT; stage++)
		{
			device->SetTexture(stage, inputs[pass][stage]);
		}
		DX8Wrapper::Set_Pixel_Shader(m_pixelShader[pass]);

		// Colours mix in linear light, while edges are found in the scene's own values.
		device->SetSamplerState(0, D3DSAMP_SRGBTEXTURE, pass == PASS_BLEND);
		device->SetRenderState(D3DRS_SRGBWRITEENABLE, pass == PASS_BLEND);
		W3DShaderManager::drawClipQuad(screenMap, m_vertexShader[pass]);
	}
	device->SetSamplerState(0, D3DSAMP_SRGBTEXTURE, FALSE);
	device->SetRenderState(D3DRS_SRGBWRITEENABLE, FALSE);

	DX8Wrapper::Set_Pixel_Shader(0);
	for (Int stage = 0; stage < STAGE_COUNT; stage++)
	{
		device->SetTexture(stage, nullptr);
	}
	DX8Wrapper::Set_Vertex_Buffer(nullptr);
	DX8Wrapper::Set_Index_Buffer(nullptr, 0);
	DX8Wrapper::Set_DX8_Render_Target_Surfaces(sceneTarget, sceneDepth);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ZENABLE, depthTest);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILENABLE, stencil);
	sceneTarget->Release();
	SAFE_RELEASE(sceneDepth);

	// Blend, cull and fog are ShaderClass state, so the next shader set restores them in full.
	ShaderClass::Invalidate();
	camera.Apply();
	DX8Wrapper::Apply_Render_State_Changes();
#else
	(void)camera;
#endif
}
