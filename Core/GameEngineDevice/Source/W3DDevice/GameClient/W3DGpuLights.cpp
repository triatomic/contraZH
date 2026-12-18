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

// W3DGpuLights.cpp ///////////////////////////////////////////////////////////////////////////////
// The frame's pixel lights binned into a world xy grid and uploaded as float textures
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "Lib/BaseType.h"
#include "WWLib/always.h"
#include "Common/GlobalData.h"
#include "W3DDevice/GameClient/W3DGpuLights.h"
#include "W3DDevice/GameClient/W3DShaderManager.h"
#include "WW3D2/dx8wrapper.h"
#include "WW3D2/dx8caps.h"
#include "WW3D2/formconv.h"
#include "WW3D2/shader.h"
#include "WW3D2/vertmaterial.h"
#include "WW3D2/rinfo.h"
#include "WW3D2/camera.h"
#include "WWLib/WWCommon.h"

W3DGpuLights *TheW3DGpuLights = nullptr;

// On by default. -gpulights N on the command line wins over CONTRA_GPULIGHTS, for profilers that launch the exe themselves.
static Int Get_Gpu_Lights_Mode()
{
	const char *line = GetCommandLineA();
	const char *flag = (line != nullptr) ? strstr(line, " -gpulights ") : nullptr;
	if (flag != nullptr && flag[strlen(" -gpulights ")] >= '0' && flag[strlen(" -gpulights ")] <= '9')
	{
		return atoi(flag + strlen(" -gpulights "));
	}
	const char *value = getenv("CONTRA_GPULIGHTS");
	return (value != nullptr) ? atoi(value) : 1;
}

static const Int GpuLightsMode = Get_Gpu_Lights_Mode();

Int W3DGpuLights::getMode()
{
	return GpuLightsMode;
}

// Rows are powers of two, so the shader's divisions by them stay exact.
enum
{
	LIGHT_TEXELS = 3,
	LIGHTS_PER_ROW = 256,
	INDEXES_PER_ROW = 1024,
	MAX_GRID_SIDE = 128,
	MAX_CELL_LIGHTS = 64,
	LOG_INTERVAL = 300,
	CHECK_SAMPLES = 512
};
static const Real MIN_CELL = 32.0f;

static Bool Reaches_Grid(const W3DShaderManager::PixelLight &light)
{
	return !light.terrainOnly && light.outerRadius > 0.0f;
}

#if defined(BUILD_WITH_D3D9)

static IDirect3DTexture8 *LightTexture = nullptr;
static IDirect3DTexture8 *CellTexture = nullptr;
static IDirect3DTexture8 *IndexTexture = nullptr;

// Makes the texture again when it has fewer rows than needed, with room to grow.
static Bool Ensure_Texture(IDirect3DTexture8 *&texture, Int &rows, Int needed, Int width, D3DFORMAT format)
{
	if (texture != nullptr && rows >= needed)
	{
		return TRUE;
	}
	SAFE_RELEASE(texture);
	rows = 1;
	while (rows < needed)
	{
		rows *= 2;
	}
	if (FAILED(DX8Wrapper::_Get_D3D_Device8()->CreateTexture(width, rows, 1, D3DUSAGE_DYNAMIC, format, D3DPOOL_DEFAULT, &texture, nullptr)))
	{
		texture = nullptr;
		rows = 0;
		return FALSE;
	}
	return TRUE;
}

#endif

W3DGpuLights::W3DGpuLights()
	: m_lightCount(0),
	  m_gridWidth(0),
	  m_gridHeight(0),
	  m_cell(0.0f),
	  m_minX(0.0f),
	  m_minY(0.0f),
	  m_lightRows(0),
	  m_indexRows(0),
	  m_uploaded(FALSE),
	  m_loaded(FALSE),
	  m_failed(FALSE),
	  m_debugVertexShader(0),
	  m_debugPixelShader(0),
	  m_frames(0),
	  m_buildSeconds(0.0)
{
}

W3DGpuLights::~W3DGpuLights()
{
	ReleaseResources();
}

void W3DGpuLights::ReleaseResources()
{
#if defined(BUILD_WITH_D3D9)
	SAFE_RELEASE(LightTexture);
	SAFE_RELEASE(CellTexture);
	SAFE_RELEASE(IndexTexture);

	IDirect3DDevice8 *device = DX8Wrapper::_Get_D3D_Device8();
	if (device != nullptr)
	{
		DX8_DELETE_VERTEX_SHADER(device, m_debugVertexShader);
		DX8_DELETE_PIXEL_SHADER(device, m_debugPixelShader);
	}
#endif
	m_debugVertexShader = 0;
	m_debugPixelShader = 0;
	m_lightRows = 0;
	m_indexRows = 0;
	m_uploaded = FALSE;
	m_loaded = FALSE;
	m_failed = FALSE;
}

// Loaded on first use, once the device can say whether it runs shader model 3.
Bool W3DGpuLights::loadResources()
{
#if defined(BUILD_WITH_D3D9)
	if (!m_loaded)
	{
		m_loaded = TRUE;
		const DX8Caps *caps = DX8Wrapper::Get_Current_Caps();
		if (caps == nullptr || caps->Get_Vertex_Shader_Major_Version() < 3 || caps->Get_Pixel_Shader_Major_Version() < 3)
		{
			m_failed = TRUE;
			return FALSE;
		}
		if (GpuLightsMode >= 2)
		{
			// The quad keeps its fixed-function vertex format bound, so the declaration only has to be valid.
			DWORD declaration[] =
			{
				D3DVSD_STREAM(0),
				D3DVSD_REG(0, D3DVSDT_FLOAT3),
				D3DVSD_END()
			};
			if (FAILED(W3DShaderManager::LoadAndCreateD3DShader("shaders\\gpulightsdebug.vso", declaration, 0, true, &m_debugVertexShader)))
			{
				m_debugVertexShader = 0;
			}
			if (FAILED(W3DShaderManager::LoadAndCreateD3DShader("shaders\\gpulightsdebug.pso", nullptr, 0, false, &m_debugPixelShader)))
			{
				m_debugPixelShader = 0;
			}
		}
	}
	return !m_failed;
#else
	return FALSE;
#endif
}

void W3DGpuLights::update()
{
#if defined(BUILD_WITH_D3D9)
	m_uploaded = FALSE;
	Bool quality = FALSE;
#if defined(RTS_ZEROHOUR)
	quality = TheGlobalData->m_usePathTracing && !TheGlobalData->m_pathTracingFast;
#endif
	// Only Quality's per-mesh lit pass reads the grid, unless the heat map shows it.
	if (GpuLightsMode == 0 || (!quality && GpuLightsMode < 2) || !loadResources())
	{
		return;
	}

	LARGE_INTEGER start;
	LARGE_INTEGER end;
	LARGE_INTEGER frequency;
	QueryPerformanceCounter(&start);
	buildGrid();
	if (m_gridWidth > 0)
	{
		m_uploaded = upload();
	}
	QueryPerformanceCounter(&end);
	QueryPerformanceFrequency(&frequency);
	m_buildSeconds += (double)(end.QuadPart - start.QuadPart) / (double)frequency.QuadPart;

	if (++m_frames >= LOG_INTERVAL)
	{
		logCells();
		m_frames = 0;
		m_buildSeconds = 0.0;
	}
#endif
}

Int W3DGpuLights::column(Real x) const
{
	return (Int)min(max((Real)floor((x - m_minX) / m_cell), 0.0f), (Real)(m_gridWidth - 1));
}

Int W3DGpuLights::row(Real y) const
{
	return (Int)min(max((Real)floor((y - m_minY) / m_cell), 0.0f), (Real)(m_gridHeight - 1));
}

// Whether the light's circle on the ground overlaps the cell, which every point it reaches lies above.
Bool W3DGpuLights::reachesCell(const W3DShaderManager::PixelLight &light, Int x, Int y) const
{
	const Real cellMinX = m_minX + x * m_cell;
	const Real cellMinY = m_minY + y * m_cell;
	const Real dx = max(max(cellMinX - light.position.X, light.position.X - (cellMinX + m_cell)), 0.0f);
	const Real dy = max(max(cellMinY - light.position.Y, light.position.Y - (cellMinY + m_cell)), 0.0f);
	return dx * dx + dy * dy <= light.outerRadius * light.outerRadius;
}

// Bins each light into every cell its reach overlaps. Lights go in by index, so each cell lists the most important first.
void W3DGpuLights::buildGrid()
{
	m_lightCount = W3DShaderManager::getPixelLightCount();
	m_gridWidth = 0;
	m_gridHeight = 0;
	m_cellStarts.clear();
	m_cellIndexes.clear();

	Bool found = FALSE;
	Real minX = 0.0f;
	Real minY = 0.0f;
	Real maxX = 0.0f;
	Real maxY = 0.0f;
	for (Int i = 0; i < m_lightCount; i++)
	{
		const W3DShaderManager::PixelLight &light = W3DShaderManager::getPixelLight(i);
		if (!Reaches_Grid(light))
		{
			continue;
		}
		const Real r = light.outerRadius;
		minX = found ? min(minX, light.position.X - r) : light.position.X - r;
		minY = found ? min(minY, light.position.Y - r) : light.position.Y - r;
		maxX = found ? max(maxX, light.position.X + r) : light.position.X + r;
		maxY = found ? max(maxY, light.position.Y + r) : light.position.Y + r;
		found = TRUE;
	}
	if (!found)
	{
		return;
	}

	// One cell short of the cap, so the far edge still lands inside the grid.
	m_minX = minX;
	m_minY = minY;
	m_cell = max(MIN_CELL, max(maxX - minX, maxY - minY) / (Real)(MAX_GRID_SIDE - 1));
	m_gridWidth = min((Int)((maxX - minX) / m_cell) + 1, (Int)MAX_GRID_SIDE);
	m_gridHeight = min((Int)((maxY - minY) / m_cell) + 1, (Int)MAX_GRID_SIDE);

	// Counted first, so each cell's lights lie together in one array.
	m_cellStarts.assign(m_gridWidth * m_gridHeight + 1, 0);
	for (Int pass = 0; pass < 2; pass++)
	{
		static std::vector<Int> next;
		if (pass == 1)
		{
			for (size_t cell = 1; cell < m_cellStarts.size(); cell++)
			{
				m_cellStarts[cell] += m_cellStarts[cell - 1];
			}
			m_cellIndexes.resize(m_cellStarts.back());
			next.assign(m_cellStarts.begin(), m_cellStarts.end() - 1);
		}
		for (Int i = 0; i < m_lightCount; i++)
		{
			const W3DShaderManager::PixelLight &light = W3DShaderManager::getPixelLight(i);
			if (!Reaches_Grid(light))
			{
				continue;
			}
			const Int x0 = column(light.position.X - light.outerRadius);
			const Int x1 = column(light.position.X + light.outerRadius);
			const Int y0 = row(light.position.Y - light.outerRadius);
			const Int y1 = row(light.position.Y + light.outerRadius);
			for (Int y = y0; y <= y1; y++)
			{
				for (Int x = x0; x <= x1; x++)
				{
					if (!reachesCell(light, x, y))
					{
						continue;
					}
					const Int cell = y * m_gridWidth + x;
					if (pass == 0)
					{
						m_cellStarts[cell + 1]++;
					}
					else
					{
						m_cellIndexes[next[cell]++] = (float)i;
					}
				}
			}
		}
	}
}

Bool W3DGpuLights::upload()
{
#if defined(BUILD_WITH_D3D9)
	const Int lightRows = max((m_lightCount + LIGHTS_PER_ROW - 1) / LIGHTS_PER_ROW, 1);
	const Int indexRows = max(((Int)m_cellIndexes.size() + INDEXES_PER_ROW - 1) / INDEXES_PER_ROW, 1);
	Int cellRows = (CellTexture != nullptr) ? MAX_GRID_SIDE : 0;
	if (!Ensure_Texture(LightTexture, m_lightRows, lightRows, LIGHTS_PER_ROW * LIGHT_TEXELS, D3DFMT_A32B32G32R32F) ||
		!Ensure_Texture(CellTexture, cellRows, MAX_GRID_SIDE, MAX_GRID_SIDE, D3DFMT_G32R32F) ||
		!Ensure_Texture(IndexTexture, m_indexRows, indexRows, INDEXES_PER_ROW, D3DFMT_R32F))
	{
		m_failed = TRUE;
		RENDER_LOG(("GPU lights: could not make the light textures"));
		return FALSE;
	}

	// Each light as position and falloff scale, diffuse and falloff offset, then ambient share and outer radius.
	D3DLOCKED_RECT locked;
	if (FAILED(LightTexture->LockRect(0, &locked, nullptr, D3DLOCK_DISCARD)))
	{
		return FALSE;
	}
	for (Int i = 0; i < m_lightCount; i++)
	{
		const W3DShaderManager::PixelLight &light = W3DShaderManager::getPixelLight(i);
		float *texel = (float *)((char *)locked.pBits + (i / LIGHTS_PER_ROW) * locked.Pitch) + (i % LIGHTS_PER_ROW) * LIGHT_TEXELS * 4;
		const Real scale = 1.0f / max(light.outerRadius - light.innerRadius, 0.001f);
		texel[0] = light.position.X;
		texel[1] = light.position.Y;
		texel[2] = light.position.Z;
		texel[3] = scale;
		texel[4] = light.diffuse.X;
		texel[5] = light.diffuse.Y;
		texel[6] = light.diffuse.Z;
		texel[7] = 1.0f + light.innerRadius * scale;
		texel[8] = light.ambientScale;
		texel[9] = light.outerRadius;
		texel[10] = 0.0f;
		texel[11] = 0.0f;
	}
	LightTexture->UnlockRect(0);

	if (FAILED(CellTexture->LockRect(0, &locked, nullptr, D3DLOCK_DISCARD)))
	{
		return FALSE;
	}
	for (Int y = 0; y < m_gridHeight; y++)
	{
		float *texel = (float *)((char *)locked.pBits + y * locked.Pitch);
		for (Int x = 0; x < m_gridWidth; x++)
		{
			const Int cell = y * m_gridWidth + x;
			texel[x * 2] = (float)m_cellStarts[cell];
			texel[x * 2 + 1] = (float)(m_cellStarts[cell + 1] - m_cellStarts[cell]);
		}
	}
	CellTexture->UnlockRect(0);

	if (FAILED(IndexTexture->LockRect(0, &locked, nullptr, D3DLOCK_DISCARD)))
	{
		return FALSE;
	}
	for (size_t first = 0; first < m_cellIndexes.size(); first += INDEXES_PER_ROW)
	{
		const size_t count = min(m_cellIndexes.size() - first, (size_t)INDEXES_PER_ROW);
		memcpy((char *)locked.pBits + (first / INDEXES_PER_ROW) * locked.Pitch, &m_cellIndexes[first], count * sizeof(float));
	}
	IndexTexture->UnlockRect(0);
	return TRUE;
#else
	return FALSE;
#endif
}

// Logs how full the cells run, and checks against every light at sample points that no cell misses a light reaching them.
void W3DGpuLights::logCells()
{
#if defined(BUILD_WITH_D3D9)
	if (m_gridWidth == 0)
	{
		RENDER_LOG(("GPU lights: %d lights, none reach objects", m_lightCount));
		return;
	}

	const Int cells = m_gridWidth * m_gridHeight;
	Int used = 0;
	Int most = 0;
	Int over = 0;
	for (Int cell = 0; cell < cells; cell++)
	{
		const Int count = m_cellStarts[cell + 1] - m_cellStarts[cell];
		used += (count > 0) ? 1 : 0;
		most = max(most, count);
		over += (count > MAX_CELL_LIGHTS) ? 1 : 0;
	}

	// Samples sit on and beside the lights, where the lights crowd.
	Int samples = 0;
	Int missed = 0;
	Int dropped = 0;
	const Int stride = max(m_lightCount / (CHECK_SAMPLES / 2), 1);
	for (Int i = 0; i < m_lightCount && samples < CHECK_SAMPLES; i += stride)
	{
		const W3DShaderManager::PixelLight &source = W3DShaderManager::getPixelLight(i);
		if (!Reaches_Grid(source))
		{
			continue;
		}
		for (Int side = 0; side < 2; side++)
		{
			Vector3 point = source.position;
			point.X += (side == 0) ? 0.0f : 0.7f * source.outerRadius;
			point.Y += (side == 0) ? 0.0f : 0.3f * source.outerRadius;
			samples++;

			Int expected = 0;
			for (Int j = 0; j < m_lightCount; j++)
			{
				const W3DShaderManager::PixelLight &light = W3DShaderManager::getPixelLight(j);
				expected += (Reaches_Grid(light) && (light.position - point).Length2() < light.outerRadius * light.outerRadius) ? 1 : 0;
			}

			const Int cell = row(point.Y) * m_gridWidth + column(point.X);
			Int found = 0;
			Int walked = 0;
			for (Int k = m_cellStarts[cell]; k < m_cellStarts[cell + 1]; k++)
			{
				const W3DShaderManager::PixelLight &light = W3DShaderManager::getPixelLight((Int)m_cellIndexes[k]);
				if ((light.position - point).Length2() < light.outerRadius * light.outerRadius)
				{
					found++;
					walked += (k - m_cellStarts[cell] < MAX_CELL_LIGHTS) ? 1 : 0;
				}
			}
			missed += expected - found;
			dropped += found - walked;
		}
	}

	RENDER_LOG(("GPU lights: %d lights, grid %dx%d of %.0f, %d indexes, %d cells used, most %d, mean %.1f, %d over %d; "
		"%d samples, %d lights missed, %d past the cap; %.3f ms a frame",
		m_lightCount, m_gridWidth, m_gridHeight, m_cell, (Int)m_cellIndexes.size(), used, most,
		(used > 0) ? (double)m_cellIndexes.size() / used : 0.0, over, (Int)MAX_CELL_LIGHTS,
		samples, missed, dropped, m_buildSeconds * 1000.0 / max(m_frames, 1)));
#endif
}

void W3DGpuLights::gridConstants(Vector4 *constants) const
{
	constants[0].Set(m_minX, m_minY, 1.0f / m_cell, 0.0f);
	constants[1].Set((Real)m_gridWidth, (Real)m_gridHeight, 1.0f / (Real)MAX_GRID_SIDE, 1.0f / (Real)MAX_GRID_SIDE);
	constants[2].Set((Real)LIGHTS_PER_ROW, 1.0f / (Real)LIGHTS_PER_ROW, 1.0f / (Real)(LIGHTS_PER_ROW * LIGHT_TEXELS), 1.0f / m_lightRows);
	constants[3].Set((Real)INDEXES_PER_ROW, 1.0f / (Real)INDEXES_PER_ROW, 1.0f / m_indexRows, 0.0f);
}

Bool W3DGpuLights::bindLights(Int firstStage, Int constantRegister)
{
#if defined(BUILD_WITH_D3D9)
	if (!m_uploaded)
	{
		return FALSE;
	}

	// The stages lie past the wrapper's, so the device is set directly and keeps nothing it would restore.
	IDirect3DDevice8 *device = DX8Wrapper::_Get_D3D_Device8();
	IDirect3DTexture8 *textures[3] = { LightTexture, CellTexture, IndexTexture };
	for (Int i = 0; i < 3; i++)
	{
		const DWORD stage = (DWORD)(firstStage + i);
		device->SetTexture(stage, textures[i]);
		device->SetSamplerState(stage, D3DSAMP_MINFILTER, D3DTEXF_POINT);
		device->SetSamplerState(stage, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
		device->SetSamplerState(stage, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
		device->SetSamplerState(stage, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
		device->SetSamplerState(stage, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
	}
	Vector4 constants[4];
	gridConstants(constants);
	DX8Wrapper::Set_Pixel_Shader_Constant(constantRegister, constants, 4);
	return TRUE;
#else
	(void)firstStage;
	(void)constantRegister;
	return FALSE;
#endif
}

void W3DGpuLights::unbindLights(Int firstStage)
{
#if defined(BUILD_WITH_D3D9)
	IDirect3DDevice8 *device = DX8Wrapper::_Get_D3D_Device8();
	for (Int i = 0; i < 3; i++)
	{
		device->SetTexture((DWORD)(firstStage + i), nullptr);
	}
#else
	(void)firstStage;
#endif
}

void W3DGpuLights::renderDebug(RenderInfoClass &rinfo)
{
#if defined(BUILD_WITH_D3D9)
	IDirect3DTexture8 *depthTexture = DX8Wrapper::Peek_Scene_Depth_Texture();
	if (GpuLightsMode < 2 || !m_uploaded || m_debugVertexShader == 0 || m_debugPixelShader == 0 || depthTexture == nullptr)
	{
		return;
	}

	// Only while the scene's depth is the bound one, which leaves out reflections.
	IDirect3DDevice8 *device = DX8Wrapper::_Get_D3D_Device8();
	IDirect3DSurface8 *sceneDepth = nullptr;
	IDirect3DSurface8 *sceneTarget = nullptr;
	if (FAILED(device->GetDepthStencilSurface(&sceneDepth)) || sceneDepth == nullptr)
	{
		return;
	}
	if (sceneDepth != DX8Wrapper::Peek_Scene_Depth_Surface() || FAILED(device->GetRenderTarget(0, &sceneTarget)) || sceneTarget == nullptr)
	{
		sceneDepth->Release();
		return;
	}
	D3DSURFACE_DESC depthDesc;
	D3DSURFACE_DESC targetDesc;
	depthTexture->GetLevelDesc(0, &depthDesc);
	sceneTarget->GetDesc(&targetDesc);
	if (targetDesc.Width != depthDesc.Width || targetDesc.Height != depthDesc.Height || targetDesc.MultiSampleType != D3DMULTISAMPLE_NONE)
	{
		sceneTarget->Release();
		sceneDepth->Release();
		return;
	}

	rinfo.Camera.Apply();
	DX8Wrapper::Apply_Render_State_Changes();
	D3DMATRIX view;
	D3DMATRIX projection;
	D3DVIEWPORT8 cameraViewport;
	DX8Wrapper::_Get_DX8_Transform(D3DTS_VIEW, view);
	DX8Wrapper::_Get_DX8_Transform(D3DTS_PROJECTION, projection);
	DX8Wrapper::Get_Viewport(cameraViewport);
	const Vector4 depthMap = W3DShaderManager::getClipToTargetMapping((Real)depthDesc.Width, (Real)depthDesc.Height);

	// Depth texture uv to the camera's clip space, then back through the projection and the view to world space.
	D3DMATRIX uvToClip;
	Set_D3DMATRIX_Identity(uvToClip);
	uvToClip.m[0][0] = 1.0f / depthMap.X;
	uvToClip.m[1][1] = 1.0f / depthMap.Y;
	uvToClip.m[3][0] = -depthMap.Z / depthMap.X;
	uvToClip.m[3][1] = -depthMap.W / depthMap.Y;
	D3DMATRIX unproject;
	D3DMATRIX unview;
	float det;
	Invert_D3DMATRIX(unproject, &det, projection);
	Invert_D3DMATRIX(unview, &det, view);
	const D3DMATRIX toWorld = uvToClip * unproject * unview;

	Vector4 constants[4];
	gridConstants(constants);

	DX8Wrapper::Set_Texture(0, nullptr);
	DX8Wrapper::Set_Texture(1, nullptr);
	DX8Wrapper::Set_Texture(2, nullptr);
	DX8Wrapper::Set_Texture(3, nullptr);
	VertexMaterialClass *material = VertexMaterialClass::Get_Preset(VertexMaterialClass::PRELIT_DIFFUSE);
	DX8Wrapper::Set_Material(material);
	REF_PTR_RELEASE(material);
	ShaderClass shader = ShaderClass::_PresetOpaque2DShader;
	shader.Set_Cull_Mode(ShaderClass::CULL_MODE_DISABLE);
	DX8Wrapper::Set_Shader(shader);
	DX8Wrapper::Apply_Render_State_Changes();

	// The device is read because the wrapper's cache can hold a placeholder after an invalidate.
	DWORD depthTest = D3DZB_TRUE;
	DWORD stencil = FALSE;
	device->GetRenderState(D3DRS_ZENABLE, &depthTest);
	device->GetRenderState(D3DRS_STENCILENABLE, &stencil);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ZENABLE, FALSE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILENABLE, FALSE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ALPHATESTENABLE, FALSE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_FOGENABLE, FALSE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ALPHABLENDENABLE, TRUE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_BLENDOP, D3DBLENDOP_ADD);

	// Float data reads stay point sampled, so no index or position blends with its neighbour.
	for (Int stage = 0; stage < 4; stage++)
	{
		DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_MINFILTER, D3DTEXF_POINT);
		DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_MAGFILTER, D3DTEXF_POINT);
		DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_MIPFILTER, D3DTEXF_NONE);
		DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
		DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
	}

	// No depth is bound while the pass reads it, and the new binding starts with a full viewport.
	if (SUCCEEDED(DX8Wrapper::Set_DX8_Render_Target_Surfaces(sceneTarget, nullptr)))
	{
		DX8Wrapper::Set_Viewport(&cameraViewport);
		device->SetTexture(0, depthTexture);
		device->SetTexture(1, LightTexture);
		device->SetTexture(2, CellTexture);
		device->SetTexture(3, IndexTexture);
		DX8Wrapper::Set_Pixel_Shader(m_debugPixelShader);
		DX8Wrapper::Set_Pixel_Shader_Constant(0, &toWorld, 4);
		DX8Wrapper::Set_Pixel_Shader_Constant(4, constants, 4);
		W3DShaderManager::drawClipQuad(depthMap, m_debugVertexShader);
	}

	DX8Wrapper::Set_Pixel_Shader(0);
	for (Int stage = 0; stage < 4; stage++)
	{
		device->SetTexture(stage, nullptr);
	}
	DX8Wrapper::Set_Vertex_Buffer(nullptr);
	DX8Wrapper::Set_Index_Buffer(nullptr, 0);
	DX8Wrapper::Set_DX8_Render_Target_Surfaces(sceneTarget, sceneDepth);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ZENABLE, depthTest);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILENABLE, stencil);
	sceneTarget->Release();
	sceneDepth->Release();

	// Blend, alpha test, fog and cull are ShaderClass state, so the next shader set restores them in full.
	ShaderClass::Invalidate();
	rinfo.Camera.Apply();
	DX8Wrapper::Apply_Render_State_Changes();
#else
	(void)rinfo;
#endif
}
