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
#include "W3DDevice/GameClient/BaseHeightMap.h"
#include "W3DDevice/GameClient/W3DGpuLights.h"
#include "W3DDevice/GameClient/W3DShaderManager.h"
#include "WW3D2/dx8wrapper.h"
#include "WW3D2/Renderer.h"
#include "WW3D2/dx8caps.h"
#include "WW3D2/formconv.h"
#include "WW3D2/shader.h"
#include "WW3D2/vertmaterial.h"
#include "WW3D2/rinfo.h"
#include "WW3D2/camera.h"
#include "WW3D2/renderthread.h"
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

// A lamp high on a tower lights no ground, and would fill the cells under it. The corners of its reach find a cliff beside it.
static Bool Reaches_Ground(const W3DShaderManager::PixelLight &light)
{
	static const Real corners[5][2] = { { 0.0f, 0.0f }, { -1.0f, -1.0f }, { 1.0f, -1.0f }, { -1.0f, 1.0f }, { 1.0f, 1.0f } };
	WorldHeightMap *map = (TheTerrainRenderObject != nullptr) ? TheTerrainRenderObject->getMap() : nullptr;
	if (map == nullptr)
	{
		return TRUE;
	}
	const Real lowest = light.position.Z - light.outerRadius;
	for (Int i = 0; i < ARRAY_SIZE(corners) && lowest < TheTerrainRenderObject->getMaxHeight(); i++)
	{
		const Int x = (Int)((light.position.X + corners[i][0] * light.outerRadius) / MAP_XY_FACTOR) + map->getBorderSizeInline();
		const Int y = (Int)((light.position.Y + corners[i][1] * light.outerRadius) / MAP_XY_FACTOR) + map->getBorderSizeInline();
		if (lowest < map->getHeight(min(max(x, 0), map->getXExtent() - 1), min(max(y, 0), map->getYExtent() - 1)) * MAP_HEIGHT_SCALE)
		{
			return TRUE;
		}
	}
	return FALSE;
}

static Bool Reaches_Grid(const W3DShaderManager::PixelLight &light, Bool ground)
{
	return light.outerRadius > 0.0f && (ground ? !light.objectsOnly && Reaches_Ground(light) : !light.terrainOnly);
}

static IDirect3DTexture8 *LightTexture = nullptr;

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
	if (FAILED(Renderer::Create_Texture_Raw(width, rows, 1, D3DUSAGE_DYNAMIC, format, D3DPOOL_DEFAULT, &texture)))
	{
		texture = nullptr;
		rows = 0;
		return FALSE;
	}
	return TRUE;
}

W3DGpuLights::Grid::Grid()
	: width(0),
	  height(0),
	  cell(0.0f),
	  minX(0.0f),
	  minY(0.0f),
	  cellRows(0),
	  indexRows(0),
	  uploaded(FALSE),
	  cellTexture(nullptr),
	  indexTexture(nullptr)
{
}

W3DGpuLights::W3DGpuLights()
	: m_lightCount(0),
	  m_lightRows(0),
	  m_loaded(FALSE),
	  m_failed(FALSE),
	  m_debugVertexShader(0),
	  m_debugPixelShader(0),
	  m_frames(0),
	  m_buildSeconds(0.0)
{
	m_groundVertexShaders[0] = 0;
	m_groundVertexShaders[1] = 0;
}

W3DGpuLights::~W3DGpuLights()
{
	ReleaseResources();
}

void W3DGpuLights::ReleaseResources()
{
	SAFE_RELEASE(LightTexture);
	for (Int type = 0; type < GRID_COUNT; type++)
	{
		Grid &grid = m_grids[type];
		SAFE_RELEASE(grid.cellTexture);
		SAFE_RELEASE(grid.indexTexture);
		grid.cellRows = 0;
		grid.indexRows = 0;
		grid.uploaded = FALSE;
	}

	IDirect3DDevice8 *device = DX8Wrapper::_Get_D3D_Device8();
	if (device != nullptr)
	{
		DX8_DELETE_VERTEX_SHADER(device, m_debugVertexShader);
		DX8_DELETE_PIXEL_SHADER(device, m_debugPixelShader);
		DX8_DELETE_VERTEX_SHADER(device, m_groundVertexShaders[0]);
		DX8_DELETE_VERTEX_SHADER(device, m_groundVertexShaders[1]);
	}
	m_groundVertexShaders[0] = 0;
	m_groundVertexShaders[1] = 0;
	m_debugVertexShader = 0;
	m_debugPixelShader = 0;
	m_lightRows = 0;
	m_loaded = FALSE;
	m_failed = FALSE;
}

// Loaded on first use, once the device can say whether it runs shader model 3.
Bool W3DGpuLights::loadResources()
{
	if (!m_loaded)
	{
		m_loaded = TRUE;
		if (!Renderer::Supports_Vertex_Shader_Model(3) || !Renderer::Supports_Pixel_Shader_Model(3))
		{
			m_failed = TRUE;
			return FALSE;
		}
		// The draws keep their fixed-function vertex format bound, so the declaration only has to be valid.
		DWORD declaration[] =
		{
			D3DVSD_STREAM(0),
			D3DVSD_REG(0, D3DVSDT_FLOAT3),
			D3DVSD_END()
		};
		static const char *const groundFiles[2] = { "shaders\\groundlightsroad.vso", "shaders\\groundlights.vso" };
		for (Int i = 0; i < 2; i++)
		{
			if (FAILED(W3DShaderManager::LoadAndCreateD3DShader(groundFiles[i], declaration, 0, true, &m_groundVertexShaders[i])))
			{
				m_groundVertexShaders[i] = 0;
			}
		}
		if (GpuLightsMode >= 2)
		{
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
}

void W3DGpuLights::update()
{
	m_grids[GRID_OBJECTS].uploaded = FALSE;
	m_grids[GRID_GROUND].uploaded = FALSE;
	Bool quality = FALSE;
#if defined(RTS_ZEROHOUR)
	quality = TheGlobalData->m_usePathTracing && !TheGlobalData->m_pathTracingFast;
#endif
	// Only Quality's per-mesh lit pass and ground read the grids, unless the heat map shows one.
	if (GpuLightsMode == 0 || (!quality && GpuLightsMode < 2) || !loadResources())
	{
		return;
	}

	LARGE_INTEGER start;
	LARGE_INTEGER end;
	LARGE_INTEGER frequency;
	QueryPerformanceCounter(&start);
	m_lightCount = W3DShaderManager::getPixelLightCount();
	const Bool lightsUploaded = m_lightCount > 0 && uploadLights();
	for (Int type = 0; type < GRID_COUNT; type++)
	{
		Grid &grid = m_grids[type];
		buildGrid((GridType)type);
		grid.uploaded = lightsUploaded && grid.width > 0 && uploadGrid(grid);
	}
	QueryPerformanceCounter(&end);
	QueryPerformanceFrequency(&frequency);
	m_buildSeconds += (double)(end.QuadPart - start.QuadPart) / (double)frequency.QuadPart;

	if (++m_frames >= LOG_INTERVAL)
	{
		logCells(GRID_OBJECTS);
		logCells(GRID_GROUND);
		m_frames = 0;
		m_buildSeconds = 0.0;
	}
}

Int W3DGpuLights::column(const Grid &grid, Real x)
{
	return (Int)min(max((Real)floor((x - grid.minX) / grid.cell), 0.0f), (Real)(grid.width - 1));
}

Int W3DGpuLights::row(const Grid &grid, Real y)
{
	return (Int)min(max((Real)floor((y - grid.minY) / grid.cell), 0.0f), (Real)(grid.height - 1));
}

// Whether the light's circle on the ground overlaps the cell, which every point it reaches lies above.
Bool W3DGpuLights::reachesCell(const Grid &grid, const W3DShaderManager::PixelLight &light, Int x, Int y)
{
	const Real cellMinX = grid.minX + x * grid.cell;
	const Real cellMinY = grid.minY + y * grid.cell;
	const Real dx = max(max(cellMinX - light.position.X, light.position.X - (cellMinX + grid.cell)), 0.0f);
	const Real dy = max(max(cellMinY - light.position.Y, light.position.Y - (cellMinY + grid.cell)), 0.0f);
	return dx * dx + dy * dy <= light.outerRadius * light.outerRadius;
}

// Bins each light into every cell its reach overlaps. Lights go in by index, so each cell lists the most important first.
void W3DGpuLights::buildGrid(GridType type)
{
	Grid &grid = m_grids[type];
	grid.takes.assign(m_lightCount, FALSE);
	grid.width = 0;
	grid.height = 0;
	grid.cellStarts.clear();
	grid.cellIndexes.clear();

	Bool found = FALSE;
	Real minX = 0.0f;
	Real minY = 0.0f;
	Real maxX = 0.0f;
	Real maxY = 0.0f;
	for (Int i = 0; i < m_lightCount; i++)
	{
		const W3DShaderManager::PixelLight &light = W3DShaderManager::getPixelLight(i);
		grid.takes[i] = Reaches_Grid(light, type == GRID_GROUND);
		if (!grid.takes[i])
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
	grid.minX = minX;
	grid.minY = minY;
	grid.cell = max(MIN_CELL, max(maxX - minX, maxY - minY) / (Real)(MAX_GRID_SIDE - 1));
	grid.width = min((Int)((maxX - minX) / grid.cell) + 1, (Int)MAX_GRID_SIDE);
	grid.height = min((Int)((maxY - minY) / grid.cell) + 1, (Int)MAX_GRID_SIDE);

	// Counted first, so each cell's lights lie together in one array.
	grid.cellStarts.assign(grid.width * grid.height + 1, 0);
	for (Int pass = 0; pass < 2; pass++)
	{
		static std::vector<Int> next;
		if (pass == 1)
		{
			for (size_t cell = 1; cell < grid.cellStarts.size(); cell++)
			{
				grid.cellStarts[cell] += grid.cellStarts[cell - 1];
			}
			grid.cellIndexes.resize(grid.cellStarts.back());
			next.assign(grid.cellStarts.begin(), grid.cellStarts.end() - 1);
		}
		for (Int i = 0; i < m_lightCount; i++)
		{
			const W3DShaderManager::PixelLight &light = W3DShaderManager::getPixelLight(i);
			if (!grid.takes[i])
			{
				continue;
			}
			const Int x0 = column(grid, light.position.X - light.outerRadius);
			const Int x1 = column(grid, light.position.X + light.outerRadius);
			const Int y0 = row(grid, light.position.Y - light.outerRadius);
			const Int y1 = row(grid, light.position.Y + light.outerRadius);
			for (Int y = y0; y <= y1; y++)
			{
				for (Int x = x0; x <= x1; x++)
				{
					if (!reachesCell(grid, light, x, y))
					{
						continue;
					}
					const Int cell = y * grid.width + x;
					if (pass == 0)
					{
						grid.cellStarts[cell + 1]++;
					}
					else
					{
						grid.cellIndexes[next[cell]++] = (float)i;
					}
				}
			}
		}
	}
}

Bool W3DGpuLights::uploadLights()
{
	const Int lightRows = max((m_lightCount + LIGHTS_PER_ROW - 1) / LIGHTS_PER_ROW, 1);
	if (!Ensure_Texture(LightTexture, m_lightRows, lightRows, LIGHTS_PER_ROW * LIGHT_TEXELS, D3DFMT_A32B32G32R32F))
	{
		m_failed = TRUE;
		RENDER_LOG(("GPU lights: could not make the light textures"));
		return FALSE;
	}

	// Each light as position and falloff scale, diffuse and falloff offset, then ambient share and outer radius.
	std::vector<float> &texels = m_texels;
	texels.assign(lightRows * LIGHTS_PER_ROW * LIGHT_TEXELS * 4, 0.0f);
	for (Int i = 0; i < m_lightCount; i++)
	{
		const W3DShaderManager::PixelLight &light = W3DShaderManager::getPixelLight(i);
		float *texel = &texels[i * LIGHT_TEXELS * 4];
		const Real scale = 1.0f / max(light.outerRadius - light.innerRadius, 0.001f);
		texel[0] = light.position.X;
		texel[1] = light.position.Y;
		texel[2] = light.position.Z;
		texel[3] = scale;
		texel[4] = light.diffuse.X;
		texel[5] = light.diffuse.Y;
		texel[6] = light.diffuse.Z;
		texel[7] = 1.0f + light.innerRadius * scale;
		texel[8] = light.packedAmbient();
		texel[9] = light.outerRadius;
		texel[10] = 0.0f;
		texel[11] = 0.0f;
	}
	return Update_Dynamic_Texture(LightTexture, &texels[0], LIGHTS_PER_ROW * LIGHT_TEXELS * 4 * sizeof(float), lightRows);
}

Bool W3DGpuLights::uploadGrid(Grid &grid)
{
	const Int indexRows = max(((Int)grid.cellIndexes.size() + INDEXES_PER_ROW - 1) / INDEXES_PER_ROW, 1);
	if (!Ensure_Texture(grid.cellTexture, grid.cellRows, MAX_GRID_SIDE, MAX_GRID_SIDE, D3DFMT_G32R32F) ||
		!Ensure_Texture(grid.indexTexture, grid.indexRows, indexRows, INDEXES_PER_ROW, D3DFMT_R32F))
	{
		m_failed = TRUE;
		RENDER_LOG(("GPU lights: could not make the grid textures"));
		return FALSE;
	}

	std::vector<float> &texels = m_texels;
	texels.resize(max(grid.width * grid.height, 1) * 2);
	for (Int y = 0; y < grid.height; y++)
	{
		float *texel = &texels[y * grid.width * 2];
		for (Int x = 0; x < grid.width; x++)
		{
			const Int cell = y * grid.width + x;
			texel[x * 2] = (float)grid.cellStarts[cell];
			texel[x * 2 + 1] = (float)(grid.cellStarts[cell + 1] - grid.cellStarts[cell]);
		}
	}
	if (!Update_Dynamic_Texture(grid.cellTexture, &texels[0], grid.width * 2 * sizeof(float), grid.height))
	{
		return FALSE;
	}

	texels.assign(grid.cellIndexes.begin(), grid.cellIndexes.end());
	texels.resize(indexRows * INDEXES_PER_ROW, 0.0f);
	return Update_Dynamic_Texture(grid.indexTexture, &texels[0], INDEXES_PER_ROW * sizeof(float), indexRows);
}

// Logs how full the cells run, and checks against every light at sample points that no cell misses a light reaching them.
void W3DGpuLights::logCells(GridType type)
{
	const Grid &grid = m_grids[type];
	const char *receiver = (type == GRID_GROUND) ? "ground" : "objects";
	if (grid.width == 0)
	{
		RENDER_LOG(("GPU lights: %d lights, none reach %s", m_lightCount, receiver));
		return;
	}

	const Int cells = grid.width * grid.height;
	Int used = 0;
	Int most = 0;
	Int over = 0;
	for (Int cell = 0; cell < cells; cell++)
	{
		const Int count = grid.cellStarts[cell + 1] - grid.cellStarts[cell];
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
		if (!grid.takes[i])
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
				expected += (grid.takes[j] && (light.position - point).Length2() < light.outerRadius * light.outerRadius) ? 1 : 0;
			}

			const Int cell = row(grid, point.Y) * grid.width + column(grid, point.X);
			Int found = 0;
			Int walked = 0;
			for (Int k = grid.cellStarts[cell]; k < grid.cellStarts[cell + 1]; k++)
			{
				const W3DShaderManager::PixelLight &light = W3DShaderManager::getPixelLight((Int)grid.cellIndexes[k]);
				if ((light.position - point).Length2() < light.outerRadius * light.outerRadius)
				{
					found++;
					walked += (k - grid.cellStarts[cell] < MAX_CELL_LIGHTS) ? 1 : 0;
				}
			}
			missed += expected - found;
			dropped += found - walked;
		}
	}

	RENDER_LOG(("GPU lights: %d lights, %s grid %dx%d of %.0f, %d indexes, %d cells used, most %d, mean %.1f, %d over %d; "
		"%d samples, %d lights missed, %d past the cap; %.3f ms a frame",
		m_lightCount, receiver, grid.width, grid.height, grid.cell, (Int)grid.cellIndexes.size(), used, most,
		(used > 0) ? (double)grid.cellIndexes.size() / used : 0.0, over, (Int)MAX_CELL_LIGHTS,
		samples, missed, dropped, m_buildSeconds * 1000.0 / max(m_frames, 1)));
}

void W3DGpuLights::gridConstants(const Grid &grid, Vector4 *constants) const
{
	constants[0].Set(grid.minX, grid.minY, 1.0f / grid.cell, 0.0f);
	constants[1].Set((Real)grid.width, (Real)grid.height, 1.0f / (Real)MAX_GRID_SIDE, 1.0f / (Real)MAX_GRID_SIDE);
	constants[2].Set((Real)LIGHTS_PER_ROW, 1.0f / (Real)LIGHTS_PER_ROW, 1.0f / (Real)(LIGHTS_PER_ROW * LIGHT_TEXELS), 1.0f / m_lightRows);
	constants[3].Set((Real)INDEXES_PER_ROW, 1.0f / (Real)INDEXES_PER_ROW, 1.0f / grid.indexRows, 0.0f);
}

Bool W3DGpuLights::hasGround() const
{
	return m_grids[GRID_GROUND].uploaded && m_groundVertexShaders[0] != 0 && m_groundVertexShaders[1] != 0;
}

Bool W3DGpuLights::reachesGround(Real minX, Real minY, Real maxX, Real maxY) const
{
	const Grid &grid = m_grids[GRID_GROUND];
	if (grid.width == 0 || maxX < grid.minX || maxY < grid.minY || minX > grid.minX + grid.width * grid.cell || minY > grid.minY + grid.height * grid.cell)
	{
		return FALSE;
	}
	const Int x0 = column(grid, minX);
	const Int x1 = column(grid, maxX);
	const Int y1 = row(grid, maxY);
	for (Int y = row(grid, minY); y <= y1; y++)
	{
		if (grid.cellStarts[y * grid.width + x1 + 1] > grid.cellStarts[y * grid.width + x0])
		{
			return TRUE;
		}
	}
	return FALSE;
}

Bool W3DGpuLights::bindLights(GridType type, const Int *stages, Int constantRegister)
{
	const Grid &grid = m_grids[type];
	if (!grid.uploaded)
	{
		return FALSE;
	}

	// The stages lie past the wrapper's, so the device is set directly and keeps nothing it would restore.
	IDirect3DTexture8 *textures[LIGHT_STAGES] = { LightTexture, grid.cellTexture, grid.indexTexture };
	for (Int i = 0; i < LIGHT_STAGES; i++)
	{
		const DWORD stage = (DWORD)stages[i];
		Renderer::Bind_Texture_Raw(stage, textures[i]);
		Renderer::Set_Sampler_State_Raw(stage, D3DSAMP_MINFILTER, D3DTEXF_POINT);
		Renderer::Set_Sampler_State_Raw(stage, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
		Renderer::Set_Sampler_State_Raw(stage, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
		Renderer::Set_Sampler_State_Raw(stage, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
		Renderer::Set_Sampler_State_Raw(stage, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
	}
	Vector4 constants[4];
	gridConstants(grid, constants);
	Renderer::Set_Pixel_Shader_Constant(constantRegister, constants, 4);
	return TRUE;
}

void W3DGpuLights::unbindLights(const Int *stages)
{
	for (Int i = 0; i < LIGHT_STAGES; i++)
	{
		Renderer::Bind_Texture_Raw((DWORD)stages[i], nullptr);
	}
}

void W3DGpuLights::renderDebug(RenderInfoClass &rinfo)
{
	IDirect3DTexture8 *depthTexture = DX8Wrapper::Peek_Scene_Depth_Texture();
	const Grid &grid = m_grids[GRID_OBJECTS];
	if (GpuLightsMode < 2 || !grid.uploaded || m_debugVertexShader == 0 || m_debugPixelShader == 0 || depthTexture == nullptr)
	{
		return;
	}

	// Only while the scene's depth is the bound one, which leaves out reflections.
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
	Renderer::Apply_Render_State_Changes();
	D3DMATRIX view;
	D3DMATRIX projection;
	D3DVIEWPORT8 cameraViewport;
	Renderer::Get_Legacy_Transform(D3DTS_VIEW, view);
	Renderer::Get_Legacy_Transform(D3DTS_PROJECTION, projection);
	Renderer::Get_Viewport_Raw(cameraViewport);
	const Vector4 depthMap = W3DShaderManager::getClipToTargetMapping((Real)depthDesc.Width, (Real)depthDesc.Height);

	// Depth texture uv to the camera's clip space, then back through the projection and the view to world space.
	const D3DMATRIX uvToClip = W3DShaderManager::getTargetToClipMatrix(depthMap);
	D3DMATRIX unproject;
	D3DMATRIX unview;
	float det;
	Invert_D3DMATRIX(unproject, &det, projection);
	Invert_D3DMATRIX(unview, &det, view);
	const D3DMATRIX toWorld = uvToClip * unproject * unview;

	Vector4 constants[4];
	gridConstants(grid, constants);

	Renderer::Set_Texture(0, nullptr);
	Renderer::Set_Texture(1, nullptr);
	Renderer::Set_Texture(2, nullptr);
	Renderer::Set_Texture(3, nullptr);
	VertexMaterialClass *material = VertexMaterialClass::Get_Preset(VertexMaterialClass::PRELIT_DIFFUSE);
	Renderer::Set_Material(material);
	REF_PTR_RELEASE(material);
	ShaderClass shader = ShaderClass::_PresetOpaque2DShader;
	shader.Set_Cull_Mode(ShaderClass::CULL_MODE_DISABLE);
	Renderer::Set_Shader(shader);
	Renderer::Apply_Render_State_Changes();

	// The device is read because the wrapper's cache can hold a placeholder after an invalidate.
	DWORD depthTest = D3DZB_TRUE;
	DWORD stencil = FALSE;
	depthTest = Renderer::Get_Render_State_Raw(D3DRS_ZENABLE);
	stencil = Renderer::Get_Render_State_Raw(D3DRS_STENCILENABLE);
	Renderer::Set_Depth_Test_Enable(false);
	Renderer::Set_Stencil_Enable(false);
	Renderer::Set_Alpha_Test_Enable(false);
	Renderer::Set_Fog_Enable(false);
	Renderer::Set_Alpha_Blend_Enable(true);
	Renderer::Set_Blend_Factors(RenderBlend_SrcAlpha, RenderBlend_InvSrcAlpha);
	Renderer::Set_Blend_Op(RenderBlendOp_Add);

	// Float data reads stay point sampled, so no index or position blends with its neighbour.
	for (Int stage = 0; stage < 4; stage++)
	{
		Renderer::Set_Texture_Sample_Filter(stage, RenderTextureFilter_Point, RenderTextureFilter_Point, RenderTextureFilter_None);
		Renderer::Set_Texture_Address_Mode(stage, RenderTextureAddress_Clamp, RenderTextureAddress_Clamp);
	}

	// No depth is bound while the pass reads it, and the new binding starts with a full viewport.
	if (SUCCEEDED(Renderer::Set_Render_Surfaces_Raw(sceneTarget, nullptr)))
	{
		Renderer::Set_Viewport_Raw(cameraViewport);
		Renderer::Bind_Texture_Raw(0, depthTexture);
		Renderer::Bind_Texture_Raw(1, LightTexture);
		Renderer::Bind_Texture_Raw(2, grid.cellTexture);
		Renderer::Bind_Texture_Raw(3, grid.indexTexture);
		Renderer::Set_Pixel_Shader(m_debugPixelShader);
		Renderer::Set_Pixel_Shader_Constant(0, &toWorld, 4);
		Renderer::Set_Pixel_Shader_Constant(4, constants, 4);
		W3DShaderManager::drawClipQuad(depthMap, m_debugVertexShader);
	}

	Renderer::Set_Pixel_Shader(0);
	for (Int stage = 0; stage < 4; stage++)
	{
		Renderer::Bind_Texture_Raw(stage, nullptr);
	}
	Renderer::Set_Vertex_Buffer(nullptr);
	Renderer::Set_Index_Buffer(nullptr, 0);
	Renderer::Set_Render_Surfaces_Raw(sceneTarget, sceneDepth);
	Renderer::Set_Depth_Test_Enable(depthTest);
	Renderer::Set_Stencil_Enable(stencil);
	sceneTarget->Release();
	sceneDepth->Release();

	// Blend, alpha test, fog and cull are ShaderClass state, so the next shader set restores them in full.
	ShaderClass::Invalidate();
	rinfo.Camera.Apply();
	Renderer::Apply_Render_State_Changes();
}
