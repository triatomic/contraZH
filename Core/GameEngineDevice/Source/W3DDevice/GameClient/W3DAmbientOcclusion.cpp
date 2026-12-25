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

// W3DAmbientOcclusion.cpp ////////////////////////////////////////////////////////////////////////
// Screen-space ambient occlusion from the scene's INTZ depth
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "Lib/BaseType.h"
#include "WWLib/always.h"
#include "W3DDevice/GameClient/W3DAmbientOcclusion.h"
#include "W3DDevice/GameClient/W3DShaderManager.h"
#include "Common/GlobalData.h"
#include "WW3D2/dx8wrapper.h"
#include "WW3D2/Renderer.h"
#include "WW3D2/formconv.h"
#include "WW3D2/shader.h"
#include "WW3D2/vertmaterial.h"
#include "WW3D2/rinfo.h"
#include "WW3D2/camera.h"

W3DAmbientOcclusion *TheW3DAmbientOcclusion = nullptr;

// CONTRA_SSAO bisects faults: 0 off, 1 on.
static Int Get_Ambient_Occlusion_Mode()
{
	const char *value = getenv("CONTRA_SSAO");
	return (value != nullptr) ? atoi(value) : 1;
}

static const Int AmbientOcclusionMode = Get_Ambient_Occlusion_Mode();

enum { SPIRAL_SAMPLES = 12, SPIRAL_TURNS = 7 };

// A sample's facing must pass this cosine before it occludes, so curved and tessellated surfaces don't shade themselves.
static const Real OCCLUSION_BIAS = 0.1f;

// The shade fades out well before the disc's rim, so the disc is this much wider than AmbientOcclusionRadius.
static const Real DISC_REACH = 1.5f;

// The disc never spans more than this much of the screen, which keeps close-ups from thrashing the texture cache.
static const Real MAX_RADIUS_UV = 0.1f;

// The blur stops where the depth leaves the pixel's own slope by more than this fraction of its depth.
static const Real BLUR_DEPTH_TOLERANCE = 0.02f;

// Disc offsets, two per register, spiralling outwards to crowd near the centre where contact shading is strongest.
static Vector4 Spiral[SPIRAL_SAMPLES / 2];

W3DAmbientOcclusion::W3DAmbientOcclusion()
	: m_occlusionShader(0),
	  m_blurShader(0),
	  m_loaded(FALSE)
{
	for (Int i = 0; i < TARGET_COUNT; i++)
	{
		m_target[i] = nullptr;
		m_targetSurface[i] = nullptr;
	}

	for (Int i = 0; i < SPIRAL_SAMPLES / 2; i++)
	{
		Real offset[4];
		for (Int j = 0; j < 2; j++)
		{
			const Real along = ((Real)(i * 2 + j) + 0.5f) / (Real)SPIRAL_SAMPLES;
			const Real angle = along * (Real)SPIRAL_TURNS * 2.0f * PI;
			offset[j * 2 + 0] = along * cos(angle);
			offset[j * 2 + 1] = along * sin(angle);
		}
		Spiral[i].Set(offset[0], offset[1], offset[2], offset[3]);
	}
}

W3DAmbientOcclusion::~W3DAmbientOcclusion()
{
	ReleaseResources();
}

void W3DAmbientOcclusion::ReleaseResources()
{
	releaseTargets();

	IDirect3DDevice8 *device = DX8Wrapper::_Get_D3D_Device8();
	if (device != nullptr)
	{
		DX8_DELETE_PIXEL_SHADER(device, m_occlusionShader);
		DX8_DELETE_PIXEL_SHADER(device, m_blurShader);
	}
	m_occlusionShader = 0;
	m_blurShader = 0;
	m_loaded = FALSE;
}

void W3DAmbientOcclusion::releaseTargets()
{
	W3DShaderManager::releaseTargets(TARGET_COUNT, m_target, m_targetSurface);
}

// Loaded on first use, once the device can say whether it runs them.
Bool W3DAmbientOcclusion::loadShaders()
{
	if (!m_loaded)
	{
		m_loaded = TRUE;
		if (W3DShaderManager::supportsPixelShader2a())
		{
			if (FAILED(W3DShaderManager::LoadAndCreateD3DShader("shaders\\ambientocclusion.pso", nullptr, 0, false, &m_occlusionShader)))
			{
				m_occlusionShader = 0;
			}
			if (FAILED(W3DShaderManager::LoadAndCreateD3DShader("shaders\\ambientocclusionblur.pso", nullptr, 0, false, &m_blurShader)))
			{
				m_blurShader = 0;
			}
		}
	}
	return m_occlusionShader != 0 && m_blurShader != 0;
}

void W3DAmbientOcclusion::render(RenderInfoClass &rinfo)
{
	// Switched off or without readable depth, the targets are freed rather than held for nothing.
	IDirect3DTexture8 *depthTexture = DX8Wrapper::Peek_Scene_Depth_Texture();
	if (AmbientOcclusionMode == 0 || !TheGlobalData->m_useAmbientOcclusion ||
		TheGlobalData->m_ambientOcclusionRadius <= 0.0f || TheGlobalData->m_ambientOcclusionStrength <= 0.0f ||
		depthTexture == nullptr || !loadShaders())
	{
		releaseTargets();
		return;
	}

	// Only while the scene's depth is the bound one, which leaves out reflections and shadow maps.
	IDirect3DSurface8 *sceneDepth = nullptr;
	IDirect3DSurface8 *sceneTarget = nullptr;
	if (FAILED(Renderer::Get_Depth_Surface_Raw(&sceneDepth)) || sceneDepth == nullptr)
	{
		return;
	}
	if (sceneDepth != DX8Wrapper::Peek_Scene_Depth_Surface() || FAILED(Renderer::Get_Render_Target_Raw(&sceneTarget)) || sceneTarget == nullptr)
	{
		sceneDepth->Release();
		return;
	}

	// The passes work in uv, so under supersampling the occlusion is computed at the screen's size and read up from there.
	D3DSURFACE_DESC depthDesc;
	D3DSURFACE_DESC targetDesc;
	depthTexture->GetLevelDesc(0, &depthDesc);
	sceneTarget->GetDesc(&targetDesc);
	const Real scale = DX8Wrapper::Get_Super_Sampling();
	const UnsignedInt occlusionWidth = max((UnsignedInt)(depthDesc.Width / scale + 0.5f), 1u);
	const UnsignedInt occlusionHeight = max((UnsignedInt)(depthDesc.Height / scale + 0.5f), 1u);
	if (targetDesc.Width != depthDesc.Width || targetDesc.Height != depthDesc.Height ||
		targetDesc.MultiSampleType != D3DMULTISAMPLE_NONE || !W3DShaderManager::acquireTargets(TARGET_COUNT, occlusionWidth, occlusionHeight, m_target, m_targetSurface))
	{
		sceneTarget->Release();
		sceneDepth->Release();
		return;
	}

	const Real width = (Real)occlusionWidth;
	const Real height = (Real)occlusionHeight;
	const Vector4 sceneMap = W3DShaderManager::getClipToTargetMapping((Real)depthDesc.Width, (Real)depthDesc.Height);

	rinfo.Camera.Apply();
	D3DMATRIX projection;
	D3DVIEWPORT8 cameraViewport;
	Renderer::Get_Legacy_Transform(D3DTS_PROJECTION, projection);
	Renderer::Get_Viewport_Raw(cameraViewport);
	const Vector4 cameraMap = W3DShaderManager::getClipToTargetMapping(width, height);

	// Texel uv to the camera's clip space, then back through the projection to camera space.
	D3DMATRIX uvToClip;
	Set_D3DMATRIX_Identity(uvToClip);
	uvToClip.m[0][0] = 1.0f / cameraMap.X;
	uvToClip.m[1][1] = 1.0f / cameraMap.Y;
	uvToClip.m[3][0] = -cameraMap.Z / cameraMap.X;
	uvToClip.m[3][1] = -cameraMap.W / cameraMap.Y;
	D3DMATRIX unproject;
	float det;
	Invert_D3DMATRIX(unproject, &det, projection);
	const D3DMATRIX toView = uvToClip * unproject;

	const D3DMATRIX &p = projection;
	const Real radius = TheGlobalData->m_ambientOcclusionRadius * DISC_REACH;
	const Vector4 radiusConstant(radius * p.m[0][0] * cameraMap.X, radius * p.m[1][1] * fabs(cameraMap.Y), p.m[2][3], p.m[3][3]);
	const Vector4 params(1.0f / (radius * radius), OCCLUSION_BIAS, TheGlobalData->m_ambientOcclusionStrength * 2.0f / (Real)SPIRAL_SAMPLES, MAX_RADIUS_UV);
	const Vector4 targetSize(width, height, 0.0f, 0.0f);
	const Vector4 linearize(p.m[3][2], p.m[3][3], p.m[2][3], p.m[2][2]);

	// Depth reads stay point sampled; filtering the occlusion would blur it across depth edges.
	Renderer::Set_Texture(0, nullptr);
	Renderer::Set_Texture(1, nullptr);
	VertexMaterialClass *material = VertexMaterialClass::Get_Preset(VertexMaterialClass::PRELIT_DIFFUSE);
	Renderer::Set_Material(material);
	REF_PTR_RELEASE(material);
	Matrix4x4 identity(true);
	Renderer::Set_World_Identity();
	Renderer::Set_View_Identity();
	Renderer::Set_Transform(RenderTransform_Projection, identity);

	ShaderClass replace = ShaderClass::_PresetOpaque2DShader;
	replace.Set_Cull_Mode(ShaderClass::CULL_MODE_DISABLE);
	ShaderClass multiply = ShaderClass::_PresetMultiplicative2DShader;
	multiply.Set_Cull_Mode(ShaderClass::CULL_MODE_DISABLE);

	Renderer::Set_Shader(replace);
	Renderer::Apply_Render_State_Changes();

	// The device is read because the wrapper's cache can hold a placeholder after an invalidate.
	DWORD depthTest = D3DZB_TRUE;
	DWORD stencil = FALSE;
	depthTest = Renderer::Get_Render_State_Raw(D3DRS_ZENABLE);
	stencil = Renderer::Get_Render_State_Raw(D3DRS_STENCILENABLE);
	Renderer::Set_Depth_Test_Enable(false);
	Renderer::Set_Stencil_Enable(false);
	for (Int stage = 0; stage < 2; stage++)
	{
		Renderer::Set_Texture_Sample_Filter(stage, RenderTextureFilter_Point, RenderTextureFilter_Point, RenderTextureFilter_None);
		Renderer::Set_Texture_Address_Mode(stage, RenderTextureAddress_Clamp, RenderTextureAddress_Clamp);
	}
	Renderer::Set_Texture_Coord_Source(0, RenderTexcoordSource_MeshUV);
	Renderer::Set_Texture_Transform_Count(0, 0);

	// No depth is bound while the passes read it, and each new target starts with a full viewport.
	Renderer::Bind_Texture_Raw(0, depthTexture);
	if (SUCCEEDED(Renderer::Set_Render_Surfaces_Raw(m_targetSurface[TARGET_OCCLUSION], nullptr)))
	{
		const Vector4 fullMap = W3DShaderManager::getClipToTargetMapping(width, height);
		Renderer::Set_Pixel_Shader(m_occlusionShader);
		Renderer::Set_Pixel_Shader_Constant(0, &toView, 4);
		Renderer::Set_Pixel_Shader_Constant(4, &radiusConstant, 1);
		Renderer::Set_Pixel_Shader_Constant(5, &params, 1);
		Renderer::Set_Pixel_Shader_Constant(6, &targetSize, 1);
		Renderer::Set_Pixel_Shader_Constant(7, Spiral, SPIRAL_SAMPLES / 2);
		W3DShaderManager::drawClipQuad(fullMap);

		if (SUCCEEDED(Renderer::Set_Render_Surfaces_Raw(m_targetSurface[TARGET_BLUR], nullptr)))
		{
			const Vector4 across(1.0f / width, 0.0f, 1.0f / BLUR_DEPTH_TOLERANCE, 0.0f);
			Renderer::Set_Pixel_Shader(m_blurShader);
			Renderer::Set_Pixel_Shader_Constant(0, &linearize, 1);
			Renderer::Set_Pixel_Shader_Constant(1, &across, 1);
			Renderer::Bind_Texture_Raw(1, m_target[TARGET_OCCLUSION]);
			W3DShaderManager::drawClipQuad(fullMap);

			// The last pass blurs down and lays the result over the camera's part of the scene.
			if (SUCCEEDED(Renderer::Set_Render_Surfaces_Raw(sceneTarget, nullptr)))
			{
				Renderer::Set_Viewport_Raw(cameraViewport);
				Renderer::Set_Shader(TheGlobalData->m_ambientOcclusionDebug ? replace : multiply);
				Renderer::Apply_Render_State_Changes();

				const Vector4 down(0.0f, 1.0f / height, 1.0f / BLUR_DEPTH_TOLERANCE, 0.0f);
				Renderer::Set_Pixel_Shader_Constant(1, &down, 1);
				Renderer::Bind_Texture_Raw(1, m_target[TARGET_BLUR]);
				if (occlusionWidth != depthDesc.Width)
				{
					Renderer::Set_Texture_Min_Mag_Filter(1, RenderTextureFilter_Linear, RenderTextureFilter_Linear);
				}
				W3DShaderManager::drawClipQuad(sceneMap);
			}
		}
	}

	Renderer::Set_Pixel_Shader(0);
	Renderer::Bind_Texture_Raw(0, nullptr);
	Renderer::Bind_Texture_Raw(1, nullptr);
	Renderer::Set_Vertex_Buffer(nullptr);
	Renderer::Set_Index_Buffer(nullptr, 0);
	Renderer::Set_Render_Surfaces_Raw(sceneTarget, sceneDepth);
	Renderer::Set_Depth_Test_Enable(depthTest);
	Renderer::Set_Stencil_Enable(stencil);
	sceneTarget->Release();
	sceneDepth->Release();

	// Blend and cull are ShaderClass state, so the next shader set restores them in full.
	ShaderClass::Invalidate();
	rinfo.Camera.Apply();

	// The camera's view is deferred, and rivers invalidate the wrapper before drawing, which would drop it.
	Renderer::Apply_Render_State_Changes();
}
