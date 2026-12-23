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

// W3DSoftParticles.cpp ///////////////////////////////////////////////////////////////////////////
// Fades particle sprites where they near the scene's depth or the terrain behind them, shades
// flame sprites as fire, electric sprites as arcs, laser beams and streaks as lasers and cryo effects
// as ice, and draws the heat haze behind flames, the disruption behind jammers and the smudges
// of heat particles
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "Lib/BaseType.h"
#include "WWLib/always.h"
#include "W3DDevice/GameClient/W3DSoftParticles.h"
#include "W3DDevice/GameClient/W3DFluidPools.h"
#include "W3DDevice/GameClient/W3DShaderManager.h"
#include "W3DDevice/GameClient/W3DWater.h"
#include "W3DDevice/GameClient/W3DPlanarMirror.h"
#include "Common/GlobalData.h"
#include "GameClient/ParticleSys.h"
#include "GameClient/DisruptionShader.h"
#include "GameClient/TornadoShader.h"
#include "GameClient/CycloneShader.h"
#include "W3DDevice/GameClient/Module/W3DLaserDraw.h"
#include "WW3D2/dx8wrapper.h"
#include "WW3D2/dx8caps.h"
#include "WW3D2/formconv.h"
#include "WW3D2/shader.h"
#include "WW3D2/texture.h"
#include "WW3D2/rinfo.h"
#include "WW3D2/camera.h"
#include "WW3D2/renderthread.h"
#include "WW3D2/ww3d.h"

W3DSoftParticles *TheW3DSoftParticles = nullptr;

// CONTRA_SOFTPARTICLES bisects faults: 0 hard, 1 scene depth where readable else terrain, 2 terrain only.
enum { SOFT_PARTICLES_OFF = 0, SOFT_PARTICLES_AUTO = 1, SOFT_PARTICLES_TERRAIN = 2 };

// CONTRA_FLAMESHADER bisects faults: 0 plain flames, 1 flame shading, 2 flame shading and heat haze.
enum { FLAME_SHADER_OFF = 0, FLAME_SHADER_SPRITES = 1, FLAME_SHADER_HAZE = 2 };

static Int Get_Env_Mode(const char *name, Int fallback)
{
	const char *value = getenv(name);
	return (value != nullptr) ? atoi(value) : fallback;
}

static const Int SoftParticleMode = Get_Env_Mode("CONTRA_SOFTPARTICLES", SOFT_PARTICLES_AUTO);
static const Int FlameShaderMode = Get_Env_Mode("CONTRA_FLAMESHADER", FLAME_SHADER_HAZE);

// CONTRA_ELECTRICSHADER bisects faults: 0 plain electric sprites, 1 electric shading.
static const Int ElectricShaderMode = Get_Env_Mode("CONTRA_ELECTRICSHADER", 1);

// CONTRA_LASERSHADER bisects faults: 0 plain lasers, 1 laser shading.
static const Int LaserShaderMode = Get_Env_Mode("CONTRA_LASERSHADER", 1);

// CONTRA_CRYOSHADER bisects faults: 0 plain cryo effects, 1 cryo shading.
static const Int CryoShaderMode = Get_Env_Mode("CONTRA_CRYOSHADER", 1);

// The fluid pools draw through this hook with settings of their own.
static Bool Fluid_Pools_Allowed()
{
#if RTS_ZEROHOUR
	return W3DFluidPools::isAllowed();
#else
	return FALSE;
#endif
}

// CONTRA_DISRUPTSHADER bisects faults: 0 no disruption, 1 disruption shading.
static const Int DisruptionShaderMode = Get_Env_Mode("CONTRA_DISRUPTSHADER", 1);

// CONTRA_SMUDGESHADER bisects faults: 0 heat particles as the smudge manager's fans, 1 as shaded sprites.
static const Int SmudgeShaderMode = Get_Env_Mode("CONTRA_SMUDGESHADER", 1);

// CONTRA_TORNADOSHADER bisects faults: 0 plain tornado models, 1 tornado shading.
static const Int TornadoShaderMode = Get_Env_Mode("CONTRA_TORNADOSHADER", 1);

// CONTRA_CYCLONESHADER bisects faults: 0 plain cyclone meshes, 1 cyclone shading.
static const Int CycloneShaderMode = Get_Env_Mode("CONTRA_CYCLONESHADER", 1);

// A bilinear lookup at the area's edge reads this many pixels past it.
static const Int SMUDGE_AREA_PAD = 2;

// DisruptionGlitchSize counts pixels on a screen this many lines tall, so the bands look the same at any resolution.
static const Real GLITCH_SCREEN_LINES = 1080.0f;

// The sprite's camera-space position comes through this stage, which also holds the surface it fades against.
static const Int SOFT_STAGE = 1;
static const Int NOISE_STAGE = 2;
static const Int SCENE_STAGE = 3;
static const Int BOLT_STAGE = 3;

static const Int NOISE_SIZE = 64;
static const Int GRAIN_SIZE = 256;

// The bolt texture holds the closeness to its strokes, which falls to nothing this many texels away.
static const Int BOLT_SIZE = 256;
static const Real BOLT_REACH = 11.0f;
static const Real BOLT_SEGMENT_LENGTH = 5.0f;
static const Int MAX_BOLT_SEGMENTS = 64;
static const Int BOLT_COUNT = 5;
static const Int BOLT_FORKS = 5;
static const UnsignedInt BOLT_SEED = 98;	// chosen for bolts that fill the tile evenly

// The film grain jumps to a new place this many times a second, as film runs.
static const Int GRAIN_STEPS_PER_SECOND = 24;

W3DSoftParticles::W3DSoftParticles()
	: m_depthShader(0),
	  m_heightShader(0),
	  m_flameDepthShader(0),
	  m_flameHeightShader(0),
	  m_flameShader(0),
	  m_flameTerrainShader(0),
	  m_laserDepthShader(0),
	  m_laserHeightShader(0),
	  m_laserShader(0),
	  m_cryoDepthShader(0),
	  m_cryoHeightShader(0),
	  m_cryoShader(0),
	  m_cryoBeamDepthShader(0),
	  m_cryoBeamHeightShader(0),
	  m_cryoBeamShader(0),
	  m_hazeShader(0),
	  m_smudgeShader(0),
	  m_tornadoVertexShader(0),
	  m_tornadoPixelShader(0),
	  m_cycloneVertexShader(0),
	  m_cyclonePixelShader(0),
	  m_noise(nullptr),
	  m_bolts(nullptr),
	  m_grain(nullptr),
	  m_sceneCopy(nullptr),
	  m_loaded(FALSE),
	  m_disrupting(FALSE),
	  m_smudging(FALSE),
	  m_bound(0),
	  m_tornadoPass(0),
	  m_tornadoSwirlFacing(0.0f)
{
	static_assert(ARRAY_SIZE(m_electricShaders) == ELECTRIC_STYLE_COUNT, "Incorrect array size");
	memset(m_electricShaders, 0, sizeof(m_electricShaders));
	m_disruptionShaders[0] = 0;
	m_disruptionShaders[1] = 0;
	m_disruptionShaders[2] = 0;
	m_smudgeBounds[0] = 0.0f;
	m_smudgeBounds[1] = 0.0f;
	m_smudgeBounds[2] = 1.0f;
	m_smudgeBounds[3] = 1.0f;
	Set_D3DMATRIX_Identity(m_view);
	Set_D3DMATRIX_Identity(m_projection);
	Set_D3DMATRIX_Identity(m_toWorld);

	if (SoftParticleMode != SOFT_PARTICLES_OFF || FlameShaderMode != FLAME_SHADER_OFF || ElectricShaderMode != 0 || LaserShaderMode != 0 || CryoShaderMode != 0 ||
		DisruptionShaderMode != 0 || Fluid_Pools_Allowed() || SmudgeShaderMode != 0 || TornadoShaderMode != 0 || CycloneShaderMode != 0)
	{
		SortingRendererClass::Set_Soft_Particle_Hook(this);
	}
}

W3DSoftParticles::~W3DSoftParticles()
{
	if (SortingRendererClass::Peek_Soft_Particle_Hook() == this)
	{
		SortingRendererClass::Set_Soft_Particle_Hook(nullptr);
	}

	ReleaseResources();
}

// The next draw makes them again, so a device made anew gets its own.
void W3DSoftParticles::ReleaseResources()
{
	IDirect3DDevice8 *device = DX8Wrapper::_Get_D3D_Device8();
	if (device != nullptr)
	{
		DX8_DELETE_PIXEL_SHADER(device, m_depthShader);
		DX8_DELETE_PIXEL_SHADER(device, m_heightShader);
		DX8_DELETE_PIXEL_SHADER(device, m_flameDepthShader);
		DX8_DELETE_PIXEL_SHADER(device, m_flameHeightShader);
		DX8_DELETE_PIXEL_SHADER(device, m_flameShader);
		DX8_DELETE_PIXEL_SHADER(device, m_flameTerrainShader);
		for (Int style = 0; style < ELECTRIC_STYLE_COUNT; style++)
		{
			DX8_DELETE_PIXEL_SHADER(device, m_electricShaders[style].depth);
			DX8_DELETE_PIXEL_SHADER(device, m_electricShaders[style].height);
			DX8_DELETE_PIXEL_SHADER(device, m_electricShaders[style].plain);
			DX8_DELETE_PIXEL_SHADER(device, m_electricShaders[style].terrain);
		}
		DX8_DELETE_PIXEL_SHADER(device, m_laserDepthShader);
		DX8_DELETE_PIXEL_SHADER(device, m_laserHeightShader);
		DX8_DELETE_PIXEL_SHADER(device, m_laserShader);
		DX8_DELETE_PIXEL_SHADER(device, m_cryoDepthShader);
		DX8_DELETE_PIXEL_SHADER(device, m_cryoHeightShader);
		DX8_DELETE_PIXEL_SHADER(device, m_cryoShader);
		DX8_DELETE_PIXEL_SHADER(device, m_cryoBeamDepthShader);
		DX8_DELETE_PIXEL_SHADER(device, m_cryoBeamHeightShader);
		DX8_DELETE_PIXEL_SHADER(device, m_cryoBeamShader);
		DX8_DELETE_PIXEL_SHADER(device, m_hazeShader);
		DX8_DELETE_PIXEL_SHADER(device, m_disruptionShaders[0]);
		DX8_DELETE_PIXEL_SHADER(device, m_disruptionShaders[1]);
		DX8_DELETE_PIXEL_SHADER(device, m_disruptionShaders[2]);
		DX8_DELETE_PIXEL_SHADER(device, m_smudgeShader);
		DX8_DELETE_VERTEX_SHADER(device, m_tornadoVertexShader);
		DX8_DELETE_PIXEL_SHADER(device, m_tornadoPixelShader);
		DX8_DELETE_VERTEX_SHADER(device, m_cycloneVertexShader);
		DX8_DELETE_PIXEL_SHADER(device, m_cyclonePixelShader);
	}
	m_depthShader = 0;
	m_heightShader = 0;
	m_flameDepthShader = 0;
	m_flameHeightShader = 0;
	m_flameShader = 0;
	m_flameTerrainShader = 0;
	memset(m_electricShaders, 0, sizeof(m_electricShaders));
	m_laserDepthShader = 0;
	m_laserHeightShader = 0;
	m_laserShader = 0;
	m_cryoDepthShader = 0;
	m_cryoHeightShader = 0;
	m_cryoShader = 0;
	m_cryoBeamDepthShader = 0;
	m_cryoBeamHeightShader = 0;
	m_cryoBeamShader = 0;
	m_hazeShader = 0;
	m_disruptionShaders[0] = 0;
	m_disruptionShaders[1] = 0;
	m_disruptionShaders[2] = 0;
	m_smudgeShader = 0;
	m_tornadoVertexShader = 0;
	m_tornadoPixelShader = 0;
	m_cycloneVertexShader = 0;
	m_cyclonePixelShader = 0;
	m_disrupting = FALSE;
	m_smudging = FALSE;

	if (m_noise != nullptr)
	{
		m_noise->Release();
		m_noise = nullptr;
	}
	if (m_bolts != nullptr)
	{
		m_bolts->Release();
		m_bolts = nullptr;
	}
	if (m_grain != nullptr)
	{
		m_grain->Release();
		m_grain = nullptr;
	}
	if (m_sceneCopy != nullptr)
	{
		m_sceneCopy->Release();
		m_sceneCopy = nullptr;
	}
	m_loaded = FALSE;
}

void W3DSoftParticles::beginPass(RenderInfoClass &rinfo)
{
	rinfo.Camera.Apply();

	// Apply defers the view to the next state flush, so it is read from the camera, not the device.
	m_view = To_D3DMATRIX(rinfo.Camera.Get_View_Matrix());
	DX8Wrapper::_Get_DX8_Transform(D3DTS_PROJECTION, m_projection);

	float det;
	Invert_D3DMATRIX(m_toWorld, &det, m_view);
}

Bool W3DSoftParticles::flameEnabled()
{
	if (FlameShaderMode == FLAME_SHADER_OFF || !TheGlobalData->m_useFlameShaders)
	{
		return FALSE;
	}
	loadShaders();
	return m_flameShader != 0 && m_noise != nullptr;
}

Bool W3DSoftParticles::electricEnabled()
{
	if (ElectricShaderMode == 0 || !TheGlobalData->m_useElectricShaders)
	{
		return FALSE;
	}
	loadShaders();
	return m_electricShaders[ELECTRIC_STYLE_CLASSIC].plain != 0 && m_noise != nullptr;
}

Bool W3DSoftParticles::laserEnabled()
{
	if (LaserShaderMode == 0 || !TheGlobalData->m_useLaserShaders)
	{
		return FALSE;
	}
	loadShaders();
	return m_laserShader != 0 && m_noise != nullptr;
}

Bool W3DSoftParticles::cryoEnabled()
{
	if (CryoShaderMode == 0 || !TheGlobalData->m_useCryoShaders)
	{
		return FALSE;
	}
	loadShaders();
	return m_cryoShader != 0 && m_cryoBeamShader != 0 && m_noise != nullptr;
}

Bool W3DSoftParticles::disruptionEnabled()
{
	if (DisruptionShaderMode == 0 || !TheGlobalData->m_useHeatEffects)
	{
		return FALSE;
	}
	loadShaders();
	return m_disruptionShaders[0] != 0 && m_disruptionShaders[1] != 0 && m_disruptionShaders[2] != 0 && m_noise != nullptr;
}

// The Heat Effects option is left out, so turning it off does not hand heat particles back to the smudge manager.
Bool W3DSoftParticles::smudgeEnabled()
{
	if (SmudgeShaderMode == 0)
	{
		return FALSE;
	}
	loadShaders();
	return m_smudgeShader != 0 && m_noise != nullptr;
}

Bool W3DSoftParticles::tornadoEnabled()
{
	if (TornadoShaderMode == 0)
	{
		return FALSE;
	}
	loadShaders();
	return m_tornadoVertexShader != 0 && m_tornadoPixelShader != 0;
}

Bool W3DSoftParticles::cycloneEnabled()
{
	if (CycloneShaderMode == 0)
	{
		return FALSE;
	}
	loadShaders();
	return m_cycloneVertexShader != 0 && m_cyclonePixelShader != 0;
}

static void Load_Pixel_Shader(const char *path, DWORD &shader)
{
	if (FAILED(W3DShaderManager::LoadAndCreateD3DShader(path, nullptr, 0, false, &shader)))
	{
		shader = 0;
	}
}

#if defined(BUILD_WITH_D3D9)
static void Load_Mesh_Vertex_Shader(const char *path, DWORD &shader)
{
	// The draw keeps its fixed-function vertex format bound, so the declaration only has to be valid.
	DWORD declaration[] =
	{
		D3DVSD_STREAM(0),
		D3DVSD_REG(0, D3DVSDT_FLOAT3),
		D3DVSD_END()
	};
	if (FAILED(W3DShaderManager::LoadAndCreateD3DShader(path, declaration, 0, true, &shader)))
	{
		shader = 0;
	}
}
#endif

// Loaded on first use, once the device can say whether it runs them.
Bool W3DSoftParticles::loadShaders()
{
#if defined(BUILD_WITH_D3D9)
	if (!m_loaded)
	{
		m_loaded = TRUE;
		const DX8Caps *caps = DX8Wrapper::Get_Current_Caps();
		if (caps != nullptr && caps->Get_Pixel_Shader_Major_Version() >= 2)
		{
			Load_Pixel_Shader("shaders\\softparticledepth.pso", m_depthShader);
			Load_Pixel_Shader("shaders\\softparticleheight.pso", m_heightShader);
			if (FlameShaderMode != FLAME_SHADER_OFF)
			{
				Load_Pixel_Shader("shaders\\softparticleflamedepth.pso", m_flameDepthShader);
				Load_Pixel_Shader("shaders\\softparticleflameheight.pso", m_flameHeightShader);
				Load_Pixel_Shader("shaders\\particleflame.pso", m_flameShader);
				Load_Pixel_Shader("shaders\\particleflameterrain.pso", m_flameTerrainShader);
				Load_Pixel_Shader("shaders\\heathaze.pso", m_hazeShader);
			}
			if (ElectricShaderMode != 0)
			{
				static const char *const styleFiles[] = { "electric", "forked", "subtle", "storm" };
				static_assert(ARRAY_SIZE(styleFiles) == ELECTRIC_STYLE_COUNT, "Incorrect array size");
				for (Int style = 0; style < ELECTRIC_STYLE_COUNT; style++)
				{
					AsciiString path;
					path.format("shaders\\softparticle%sdepth.pso", styleFiles[style]);
					Load_Pixel_Shader(path.str(), m_electricShaders[style].depth);
					path.format("shaders\\softparticle%sheight.pso", styleFiles[style]);
					Load_Pixel_Shader(path.str(), m_electricShaders[style].height);
					path.format("shaders\\particle%s.pso", styleFiles[style]);
					Load_Pixel_Shader(path.str(), m_electricShaders[style].plain);
					path.format("shaders\\particle%sterrain.pso", styleFiles[style]);
					Load_Pixel_Shader(path.str(), m_electricShaders[style].terrain);
				}
				createBolts();
			}
			if (LaserShaderMode != 0)
			{
				Load_Pixel_Shader("shaders\\softparticlelaserdepth.pso", m_laserDepthShader);
				Load_Pixel_Shader("shaders\\softparticlelaserheight.pso", m_laserHeightShader);
				Load_Pixel_Shader("shaders\\particlelaser.pso", m_laserShader);
			}
			if (CryoShaderMode != 0)
			{
				Load_Pixel_Shader("shaders\\softparticlecryodepth.pso", m_cryoDepthShader);
				Load_Pixel_Shader("shaders\\softparticlecryoheight.pso", m_cryoHeightShader);
				Load_Pixel_Shader("shaders\\particlecryo.pso", m_cryoShader);
				Load_Pixel_Shader("shaders\\softparticlecryobeamdepth.pso", m_cryoBeamDepthShader);
				Load_Pixel_Shader("shaders\\softparticlecryobeamheight.pso", m_cryoBeamHeightShader);
				Load_Pixel_Shader("shaders\\particlecryobeam.pso", m_cryoBeamShader);
			}
			if (DisruptionShaderMode != 0)
			{
				Load_Pixel_Shader("shaders\\disruptionsprite.pso", m_disruptionShaders[DisruptionShaderInfo::SHAPE_SPRITE]);
				Load_Pixel_Shader("shaders\\disruptioncenter.pso", m_disruptionShaders[DisruptionShaderInfo::SHAPE_CENTER]);
				Load_Pixel_Shader("shaders\\disruptionbeam.pso", m_disruptionShaders[DisruptionShaderInfo::SHAPE_BEAM]);
			}
			if (SmudgeShaderMode != 0)
			{
				Load_Pixel_Shader("shaders\\heatsmudge.pso", m_smudgeShader);
			}
			if (TornadoShaderMode != 0 && caps->Get_Vertex_Shader_Major_Version() >= 2)
			{
				Load_Mesh_Vertex_Shader("shaders\\tornado.vso", m_tornadoVertexShader);
				Load_Pixel_Shader("shaders\\tornado.pso", m_tornadoPixelShader);
			}
			if (CycloneShaderMode != 0 && caps->Get_Vertex_Shader_Major_Version() >= 3 && caps->Get_Pixel_Shader_Major_Version() >= 3)
			{
				Load_Mesh_Vertex_Shader("shaders\\cyclone.vso", m_cycloneVertexShader);
				Load_Pixel_Shader("shaders\\cyclone.pso", m_cyclonePixelShader);
			}
			if (FlameShaderMode != FLAME_SHADER_OFF || ElectricShaderMode != 0 || LaserShaderMode != 0 || CryoShaderMode != 0 || DisruptionShaderMode != 0 ||
				SmudgeShaderMode != 0)
			{
				createNoise();
			}
			if (TornadoShaderMode != 0)
			{
				createGrain();
			}
		}
	}
	return m_depthShader != 0 || m_heightShader != 0 || m_flameShader != 0 || m_electricShaders[ELECTRIC_STYLE_CLASSIC].plain != 0 || m_laserShader != 0 ||
		m_cryoShader != 0 || m_cryoBeamShader != 0;
#else
	return FALSE;
#endif
}

static UnsignedInt Hash_Lattice(Int x, Int y, Int seed)
{
	UnsignedInt h = (UnsignedInt)x * 374761393u + (UnsignedInt)y * 668265263u + (UnsignedInt)seed * 2246822519u;
	h = (h ^ (h >> 13)) * 1274126177u;
	return h ^ (h >> 16);
}

// Smooth value noise that tiles across the texture, with this many cells along each side.
static Real Value_Noise(Int x, Int y, Int cells, Int seed)
{
	const Real fx = (Real)(x * cells) / NOISE_SIZE;
	const Real fy = (Real)(y * cells) / NOISE_SIZE;
	const Int x0 = (Int)fx;
	const Int y0 = (Int)fy;
	const Int x1 = (x0 + 1) % cells;
	const Int y1 = (y0 + 1) % cells;
	Real tx = fx - x0;
	Real ty = fy - y0;
	tx = tx * tx * (3.0f - 2.0f * tx);
	ty = ty * ty * (3.0f - 2.0f * ty);

	const Real v00 = (Hash_Lattice(x0, y0, seed) & 0xffff) / 65535.0f;
	const Real v10 = (Hash_Lattice(x1, y0, seed) & 0xffff) / 65535.0f;
	const Real v01 = (Hash_Lattice(x0, y1, seed) & 0xffff) / 65535.0f;
	const Real v11 = (Hash_Lattice(x1, y1, seed) & 0xffff) / 65535.0f;
	const Real top = v00 + (v10 - v00) * tx;
	const Real bottom = v01 + (v11 - v01) * tx;
	return top + (bottom - top) * ty;
}

// Three unrelated noise fields, one per colour channel, two octaves each.
void W3DSoftParticles::createNoise()
{
#if defined(BUILD_WITH_D3D9)
	m_noise = DX8Wrapper::_Create_DX8_Texture(NOISE_SIZE, NOISE_SIZE, WW3D_FORMAT_A8R8G8B8, MIP_LEVELS_1, D3DPOOL_MANAGED, false);
	if (m_noise == nullptr)
	{
		return;
	}

	IDirect3DTexture8 *lockable = DX8Wrapper::_Peek_Lockable_Texture(m_noise);
	D3DLOCKED_RECT locked;
	if (FAILED(lockable->LockRect(0, &locked, nullptr, 0)))
	{
		m_noise->Release();
		m_noise = nullptr;
		return;
	}

	for (Int y = 0; y < NOISE_SIZE; y++)
	{
		UnsignedInt *row = (UnsignedInt *)((UnsignedByte *)locked.pBits + y * locked.Pitch);
		for (Int x = 0; x < NOISE_SIZE; x++)
		{
			UnsignedInt pixel = 0xff000000u;
			for (Int channel = 0; channel < 3; channel++)
			{
				const Real value = 0.65f * Value_Noise(x, y, 8, channel) + 0.35f * Value_Noise(x, y, 16, channel + 3);
				pixel |= (UnsignedInt)(value * 255.0f + 0.5f) << (16 - channel * 8);
			}
			row[x] = pixel;
		}
	}

	lockable->UnlockRect(0);
	DX8Wrapper::_Upload_Lockable_Texture(m_noise);
#endif
}

// Each texel sums four bytes of one random sequence, so the grain bunches about middle grey as film's does.
void W3DSoftParticles::createGrain()
{
#if defined(BUILD_WITH_D3D9)
	m_grain = DX8Wrapper::_Create_DX8_Texture(GRAIN_SIZE, GRAIN_SIZE, WW3D_FORMAT_A8R8G8B8, MIP_LEVELS_1, D3DPOOL_MANAGED, false);
	if (m_grain == nullptr)
	{
		return;
	}

	IDirect3DTexture8 *lockable = DX8Wrapper::_Peek_Lockable_Texture(m_grain);
	D3DLOCKED_RECT locked;
	if (FAILED(lockable->LockRect(0, &locked, nullptr, 0)))
	{
		m_grain->Release();
		m_grain = nullptr;
		return;
	}

	UnsignedInt seed = 0x9e3779b9u;
	for (Int y = 0; y < GRAIN_SIZE; y++)
	{
		UnsignedInt *row = (UnsignedInt *)((UnsignedByte *)locked.pBits + y * locked.Pitch);
		for (Int x = 0; x < GRAIN_SIZE; x++)
		{
			Int sum = 0;
			for (Int byte = 0; byte < 4; byte++)
			{
				seed = seed * 1664525u + 1013904223u;
				sum += (Int)(seed >> 24);
			}
			const UnsignedInt value = (UnsignedInt)min(max(128 + (sum - 510) * 2 / 7, 0), 255);
			row[x] = 0xff000000u | (value << 16) | (value << 8) | value;
		}
	}

	lockable->UnlockRect(0);
	DX8Wrapper::_Upload_Lockable_Texture(m_grain);
#endif
}

struct BoltTexel
{
	Real main;			// closeness to a main bolt, 1 on it
	Real fork;			// closeness to a side fork
	Real strength;	// how strong the nearest strokes are
};

// The next value of a fixed sequence, so every launch makes the same bolts.
static Real Next_Bolt_Random(UnsignedInt &seed, Real low, Real high)
{
	seed = seed * 1664525u + 1013904223u;
	return low + (high - low) * ((seed >> 16) / 65535.0f);
}

// Splits a straight stroke in half again and again, pushing each middle point aside. Returns the number of segments.
static Int Grow_Bolt(Vector2 *points, const Vector2 &start, Real angle, Real length, UnsignedInt &seed)
{
	const Real roughness = 0.25f;
	Int segments = 1;
	while (segments < MAX_BOLT_SEGMENTS && length > segments * BOLT_SEGMENT_LENGTH)
	{
		segments *= 2;
	}

	points[0] = start;
	points[segments] = start + Vector2(cosf(angle), sinf(angle)) * length;
	for (Int step = segments; step > 1; step /= 2)
	{
		for (Int i = 0; i < segments; i += step)
		{
			const Vector2 along = points[i + step] - points[i];
			const Real push = Next_Bolt_Random(seed, -roughness, roughness);
			points[i + step / 2] = points[i] + along * 0.5f + Vector2(-along.Y, along.X) * push;
		}
	}
	return segments;
}

// The strength runs from the stroke's start to its end. The texture tiles, so a stroke leaving one side comes back on the other.
static void Draw_Bolt(BoltTexel *texels, const Vector2 *points, Int segments, Bool fork, Real startStrength, Real endStrength)
{
	for (Int i = 0; i < segments; i++)
	{
		const Vector2 &a = points[i];
		const Vector2 &b = points[i + 1];
		const Vector2 along = b - a;
		const Real lengthSquared = max(along.Length2(), 0.0001f);
		const Real strength = startStrength + (endStrength - startStrength) * (i + 0.5f) / segments;
		const Int x1 = (Int)floorf(max(a.X, b.X) + BOLT_REACH);
		const Int y1 = (Int)floorf(max(a.Y, b.Y) + BOLT_REACH);
		for (Int y = (Int)ceilf(min(a.Y, b.Y) - BOLT_REACH); y <= y1; y++)
		{
			for (Int x = (Int)ceilf(min(a.X, b.X) - BOLT_REACH); x <= x1; x++)
			{
				const Vector2 offset = Vector2((Real)x, (Real)y) - a;
				const Real t = clamp(0.0f, Vector2::Dot_Product(offset, along) / lengthSquared, 1.0f);
				const Real closeness = 1.0f - (offset - along * t).Length() / BOLT_REACH;
				if (closeness > 0.0f)
				{
					BoltTexel &texel = texels[(y & (BOLT_SIZE - 1)) * BOLT_SIZE + (x & (BOLT_SIZE - 1))];
					Real &nearest = fork ? texel.fork : texel.main;
					nearest = max(nearest, closeness);
					texel.strength = max(texel.strength, strength * min(closeness * 1.6f, 1.0f));
				}
			}
		}
	}
}

// Forked lightning that tiles, one BoltTexel value per colour channel.
void W3DSoftParticles::createBolts()
{
#if defined(BUILD_WITH_D3D9)
	m_bolts = DX8Wrapper::_Create_DX8_Texture(BOLT_SIZE, BOLT_SIZE, WW3D_FORMAT_A8R8G8B8, MIP_LEVELS_1, D3DPOOL_MANAGED, false);
	if (m_bolts == nullptr)
	{
		return;
	}

	IDirect3DTexture8 *lockable = DX8Wrapper::_Peek_Lockable_Texture(m_bolts);
	D3DLOCKED_RECT locked;
	if (FAILED(lockable->LockRect(0, &locked, nullptr, 0)))
	{
		m_bolts->Release();
		m_bolts = nullptr;
		return;
	}

	const BoltTexel empty = { 0.0f, 0.0f, 0.0f };
	std::vector<BoltTexel> texels(BOLT_SIZE * BOLT_SIZE, empty);
	Vector2 bolt[MAX_BOLT_SEGMENTS + 1];
	Vector2 fork[MAX_BOLT_SEGMENTS + 1];
	Vector2 twig[MAX_BOLT_SEGMENTS + 1];
	UnsignedInt seed = BOLT_SEED;
	for (Int i = 0; i < BOLT_COUNT; i++)
	{
		Vector2 start;
		start.X = Next_Bolt_Random(seed, 0.0f, (Real)BOLT_SIZE);
		start.Y = Next_Bolt_Random(seed, 0.0f, (Real)BOLT_SIZE);

		// Turned by the golden angle each time, so the bolts head all ways.
		const Real angle = i * 2.4f + Next_Bolt_Random(seed, -0.4f, 0.4f);
		const Real length = BOLT_SIZE * Next_Bolt_Random(seed, 0.65f, 0.95f);
		const Int segments = Grow_Bolt(bolt, start, angle, length, seed);
		Draw_Bolt(&texels[0], bolt, segments, FALSE, 1.0f, 0.45f);

		for (Int j = 0; j < BOLT_FORKS; j++)
		{
			const Real share = Next_Bolt_Random(seed, 0.12f, 0.95f);
			const Real side = (Next_Bolt_Random(seed, 0.0f, 1.0f) < 0.5f) ? -1.0f : 1.0f;
			const Real forkAngle = angle + side * Next_Bolt_Random(seed, 0.45f, 0.95f);
			const Real forkLength = length * Next_Bolt_Random(seed, 0.16f, 0.36f) * (1.0f - share * 0.5f);
			const Int forkSegments = Grow_Bolt(fork, bolt[(Int)(share * segments)], forkAngle, forkLength, seed);
			Draw_Bolt(&texels[0], fork, forkSegments, TRUE, 0.7f, 0.15f);

			const Real twigSide = (Next_Bolt_Random(seed, 0.0f, 1.0f) < 0.5f) ? -1.0f : 1.0f;
			const Int twigSegments = Grow_Bolt(twig, fork[forkSegments / 2], forkAngle + twigSide * 0.7f, forkLength * 0.45f, seed);
			Draw_Bolt(&texels[0], twig, twigSegments, TRUE, 0.4f, 0.1f);
		}
	}

	for (Int y = 0; y < BOLT_SIZE; y++)
	{
		UnsignedInt *row = (UnsignedInt *)((UnsignedByte *)locked.pBits + y * locked.Pitch);
		for (Int x = 0; x < BOLT_SIZE; x++)
		{
			const BoltTexel &texel = texels[y * BOLT_SIZE + x];
			row[x] = 0xff000000u | ((UnsignedInt)(texel.main * 255.0f + 0.5f) << 16) | ((UnsignedInt)(texel.fork * 255.0f + 0.5f) << 8) |
				(UnsignedInt)(texel.strength * 255.0f + 0.5f);
		}
	}

	lockable->UnlockRect(0);
	DX8Wrapper::_Upload_Lockable_Texture(m_bolts);
#endif
}

// Camera space to clip space, then to a texture of the given size, at c0 to c3. Returns the mapping at c3.
Vector4 W3DSoftParticles::setClipConstants(Real width, Real height)
{
	const D3DMATRIX &p = m_projection;
	const Vector4 clipX(p.m[0][0], p.m[1][0], p.m[2][0], p.m[3][0]);
	const Vector4 clipY(p.m[0][1], p.m[1][1], p.m[2][1], p.m[3][1]);
	const Vector4 clipW(p.m[0][3], p.m[1][3], p.m[2][3], p.m[3][3]);
	const Vector4 screenMap = W3DShaderManager::getClipToTargetMapping(width, height);

	DX8Wrapper::Set_Pixel_Shader_Constant(0, &clipX, 1);
	DX8Wrapper::Set_Pixel_Shader_Constant(1, &clipY, 1);
	DX8Wrapper::Set_Pixel_Shader_Constant(2, &clipW, 1);
	DX8Wrapper::Set_Pixel_Shader_Constant(3, &screenMap, 1);
	return screenMap;
}

// Camera space back to world, one row per register from the first.
void W3DSoftParticles::setWorldConstants(Int firstRegister)
{
	const D3DMATRIX &w = m_toWorld;
	const Vector4 worldX(w.m[0][0], w.m[1][0], w.m[2][0], w.m[3][0]);
	const Vector4 worldY(w.m[0][1], w.m[1][1], w.m[2][1], w.m[3][1]);
	const Vector4 worldZ(w.m[0][2], w.m[1][2], w.m[2][2], w.m[3][2]);
	DX8Wrapper::Set_Pixel_Shader_Constant(firstRegister, &worldX, 1);
	DX8Wrapper::Set_Pixel_Shader_Constant(firstRegister + 1, &worldY, 1);
	DX8Wrapper::Set_Pixel_Shader_Constant(firstRegister + 2, &worldZ, 1);
}

// Only while the scene's depth is the bound one, which leaves out reflections and shadow maps.
// It stays bound as the depth buffer, which INTZ allows while depth writes are off.
IDirect3DTexture8 *W3DSoftParticles::peekReadableSceneDepth()
{
#if defined(BUILD_WITH_D3D9)
	IDirect3DTexture8 *depthTexture = DX8Wrapper::Peek_Scene_Depth_Texture();
	if (depthTexture == nullptr || SoftParticleMode != SOFT_PARTICLES_AUTO)
	{
		return nullptr;
	}

	IDirect3DSurface8 *bound = RenderThreadClass::Peek_Depth_Surface();
	if (bound == nullptr)
	{
		if (FAILED(DX8Wrapper::_Get_D3D_Device8()->GetDepthStencilSurface(&bound)) || bound == nullptr)
		{
			return nullptr;
		}
		bound->Release();
	}
	const Bool sceneDepth = (bound == DX8Wrapper::Peek_Scene_Depth_Surface());

	if (!sceneDepth || DX8Wrapper::Get_Device_Render_State(D3DRS_ZWRITEENABLE) != FALSE)
	{
		return nullptr;
	}
	return depthTexture;
#else
	return nullptr;
#endif
}

Bool W3DSoftParticles::bindSceneDepth(DWORD shader)
{
#if defined(BUILD_WITH_D3D9)
	IDirect3DTexture8 *depthTexture = (shader != 0) ? peekReadableSceneDepth() : nullptr;
	if (depthTexture == nullptr)
	{
		return FALSE;
	}

	const D3DMATRIX &p = m_projection;
	const Vector4 linearize(p.m[3][2], p.m[3][3], p.m[2][3], p.m[2][2]);

	setClipConstants((Real)DX8Wrapper::Get_Scene_Depth_Width(), (Real)DX8Wrapper::Get_Scene_Depth_Height());
	DX8Wrapper::Set_Pixel_Shader_Constant(4, &linearize, 1);

	DX8Wrapper::_Get_D3D_Device8()->SetTexture(SOFT_STAGE, depthTexture);
	DX8Wrapper::Set_DX8_Texture_Stage_State(SOFT_STAGE, D3DTSS_MINFILTER, D3DTEXF_POINT);
	DX8Wrapper::Set_DX8_Texture_Stage_State(SOFT_STAGE, D3DTSS_MAGFILTER, D3DTEXF_POINT);
	DX8Wrapper::Set_Pixel_Shader(shader);
	return TRUE;
#else
	return FALSE;
#endif
}

Bool W3DSoftParticles::bindTerrainHeight(DWORD shader)
{
#if defined(BUILD_WITH_D3D9)
	if (shader == 0 || TheWaterRenderObj == nullptr)
	{
		return FALSE;
	}

	Vector4 heightMap;
	Vector4 heightDecode;
	TextureClass *heightTexture = TheWaterRenderObj->getTerrainHeightTexture(heightMap, heightDecode);
	if (heightTexture == nullptr || heightTexture->Peek_D3D_Texture() == nullptr)
	{
		return FALSE;
	}

	// Camera space back to world, where the terrain heights are.
	setWorldConstants(0);
	DX8Wrapper::Set_Pixel_Shader_Constant(3, &heightMap, 1);
	DX8Wrapper::Set_Pixel_Shader_Constant(4, &heightDecode, 1);

	// Filtering each byte on its own still blends the heights linearly.
	DX8Wrapper::_Get_D3D_Device8()->SetTexture(SOFT_STAGE, heightTexture->Peek_D3D_Texture());
	DX8Wrapper::Set_DX8_Texture_Stage_State(SOFT_STAGE, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
	DX8Wrapper::Set_DX8_Texture_Stage_State(SOFT_STAGE, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
	DX8Wrapper::Set_Pixel_Shader(shader);
	return TRUE;
#else
	return FALSE;
#endif
}

// The shaders scroll this times 1, 1.3 or 1.4, all whole tiles at 10, so the wrap is seamless for any rate.
static Real Noise_Rise(Real tilesPerSecond)
{
	return (Real)fmod(WW3D::Get_Sync_Time() / 1000.0 * tilesPerSecond, 10.0);
}

static void Bind_Tiling(Int stage, IDirect3DTexture8 *texture)
{
	DX8Wrapper::_Get_D3D_Device8()->SetTexture(stage, texture);
	DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_ADDRESSU, D3DTADDRESS_WRAP);
	DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_ADDRESSV, D3DTADDRESS_WRAP);
	DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
	DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
	DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_MIPFILTER, D3DTEXF_NONE);
}

static void Bind_Noise(IDirect3DTexture8 *noise)
{
	Bind_Tiling(NOISE_STAGE, noise);
}

// The sprite's camera-space position reaches the pixel shader as TEXCOORD1.
static void Bind_Camera_Position()
{
	D3DMATRIX identity;
	Set_D3DMATRIX_Identity(identity);
	DX8Wrapper::_Set_DX8_Transform((D3DTRANSFORMSTATETYPE)(D3DTS_TEXTURE0 + SOFT_STAGE), identity);
	DX8Wrapper::Set_DX8_Texture_Stage_State(SOFT_STAGE, D3DTSS_TEXCOORDINDEX, D3DTSS_TCI_CAMERASPACEPOSITION);
	DX8Wrapper::Set_DX8_Texture_Stage_State(SOFT_STAGE, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_COUNT3);
	DX8Wrapper::Set_DX8_Texture_Stage_State(SOFT_STAGE, D3DTSS_MIPFILTER, D3DTEXF_NONE);
	DX8Wrapper::Set_DX8_Texture_Stage_State(SOFT_STAGE, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
	DX8Wrapper::Set_DX8_Texture_Stage_State(SOFT_STAGE, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
}

// World units across a noise tile, as the scale from world units to tiles.
static Real Noise_Scale(Real size)
{
	return 1.0f / ((size > 0.01f) ? size : 0.01f);
}

// Pulses run LaserPulseSpeed world units a second along the beam: x = travel so far, y = world to noise scale, z = swing.
static Vector4 Laser_Pulse(const BeamShaderTuning &tuning)
{
	const Real scale = Noise_Scale(tuning.laserPulseSize);
	return Vector4(Noise_Rise(tuning.laserPulseSpeed * scale), scale, tuning.laserPulse, 0.0f);
}

// The default camera's distance to the ground it looks at, past which the flame and electric shaders ease their detail.
static Real Default_Camera_Distance()
{
	const Real pitch = DEG_TO_RADF(max(TheGlobalData->m_cameraPitch, 10.0f));
	return TheGlobalData->m_cameraHeight / sinf(pitch);
}

// A beam's texture tiles along its length in v and a mesh's may tile both ways, so a warped lookup stays inside the texture only where it does not tile.
static Vector4 Warp_Clamp(Bool beam, Bool mesh)
{
	const Real open = 1.0e6f;
	return Vector4(mesh ? -open : 0.0f, (beam || mesh) ? -open : 0.0f, mesh ? open : 1.0f, (beam || mesh) ? open : 1.0f);
}

void W3DSoftParticles::bindFlame(const FlameShaderTuning &tuning, Bool beam, Bool mesh)
{
	const Vector4 flame(Noise_Rise(tuning.rise), tuning.warp, Noise_Scale(tuning.noiseSize), tuning.heat);
	const Vector4 shape(tuning.flicker, tuning.breakup, Default_Camera_Distance(), 0.0f);
	const Vector4 clamp = Warp_Clamp(beam, mesh);
	DX8Wrapper::Set_Pixel_Shader_Constant(6, &flame, 1);
	DX8Wrapper::Set_Pixel_Shader_Constant(10, &shape, 1);
	DX8Wrapper::Set_Pixel_Shader_Constant(11, &clamp, 1);
	setWorldConstants(7);
	Bind_Noise(m_noise);
}

// A card without shader model 2.0a draws every style as Classic.
const W3DSoftParticles::ElectricShaders &W3DSoftParticles::pickElectricShaders(Real style) const
{
	const ElectricShaders &shaders = m_electricShaders[clamp(0, (Int)style, ELECTRIC_STYLE_COUNT - 1)];
	return (shaders.plain != 0 && m_bolts != nullptr) ? shaders : m_electricShaders[ELECTRIC_STYLE_CLASSIC];
}

// The field jumps to a fresh spot ElectricRate times a second, so arcs crackle rather than drift.
void W3DSoftParticles::bindElectric(const BeamShaderTuning &tuning, Bool beam, Bool mesh)
{
	const Real rate = tuning.electricRate;
	const double crackles = (rate > 0.0f) ? fmod(WW3D::Get_Sync_Time() / 1000.0 * rate, 65536.0) : 0.0;
	const Int jump = (Int)crackles;
	const Real offsetX = (Hash_Lattice(jump, 0, 7) & 0xffff) / 65536.0f;
	const Real offsetY = (Hash_Lattice(jump, 1, 7) & 0xffff) / 65536.0f;

	const Vector4 electric(offsetX, offsetY, Noise_Scale(tuning.electricNoiseSize), tuning.electricJitter);
	const Vector4 shape(tuning.electricFlicker, tuning.electricArcSharpness, tuning.electricArcs * 0.5f, Default_Camera_Distance());
	const Vector4 clamp = Warp_Clamp(beam, mesh);
	const Vector4 strobe(1.0f - 0.5f * tuning.electricFlicker, (Real)(crackles - jump), 0.0f, 0.0f);
	DX8Wrapper::Set_Pixel_Shader_Constant(6, &electric, 1);
	DX8Wrapper::Set_Pixel_Shader_Constant(7, &shape, 1);
	DX8Wrapper::Set_Pixel_Shader_Constant(8, &clamp, 1);
	DX8Wrapper::Set_Pixel_Shader_Constant(9, &strobe, 1);
	Bind_Noise(m_noise);
	if (m_bolts != nullptr)
	{
		Bind_Tiling(BOLT_STAGE, m_bolts);
	}
}

void W3DSoftParticles::bindLaser(const BeamShaderTuning &tuning)
{
	const Vector4 pulse = Laser_Pulse(tuning);
	const Real coreWidth = max(tuning.laserCoreWidth, 0.01f);
	const Real waver = min(max(tuning.laserShimmer, 0.0f), 1.0f);

	const Vector4 laser(pulse.X, pulse.Y, -3.0f / (coreWidth * coreWidth), tuning.laserCore);
	const Vector4 shape(waver, pulse.Z, 0.0f, 0.0f);
	DX8Wrapper::Set_Pixel_Shader_Constant(6, &laser, 1);
	DX8Wrapper::Set_Pixel_Shader_Constant(7, &shape, 1);
	Bind_Noise(m_noise);

	// The beam coordinates are the second uv set, and reach the pixel shader as TEXCOORD2.
	DX8Wrapper::Set_DX8_Texture_Stage_State(NOISE_STAGE, D3DTSS_TEXCOORDINDEX, 1);
	DX8Wrapper::Set_DX8_Texture_Stage_State(NOISE_STAGE, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
}

// A beam's frost bands drift CryoFrostSpeed world units a second. A sprite's glints twinkle about CryoGlintRate times a second.
void W3DSoftParticles::bindCryo(const BeamShaderTuning &tuning, Bool beam)
{
	RGBColor tint;
	const Real strength = W3DLaserDrawModuleData::getIceTint(tuning, tint);
	const Vector4 ice(tint.red, tint.green, tint.blue, strength);
	const Real shards = max(tuning.cryoShards, 0.0f);
	DX8Wrapper::Set_Pixel_Shader_Constant(8, &ice, 1);
	Bind_Noise(m_noise);

	if (beam)
	{
		const Real frostScale = Noise_Scale(tuning.cryoFrostSize);
		const Real coreWidth = max(tuning.cryoCoreWidth, 0.01f);
		const Real toothScale = Noise_Scale(tuning.cryoShardSize);
		const Vector4 cryo(Noise_Rise(tuning.cryoFrostSpeed * frostScale), frostScale, -3.0f / (coreWidth * coreWidth), tuning.cryoCore);
		const Vector4 shape(tuning.cryoFrost, shards * 2.0f, toothScale, toothScale * 0.3f);
		DX8Wrapper::Set_Pixel_Shader_Constant(6, &cryo, 1);
		DX8Wrapper::Set_Pixel_Shader_Constant(7, &shape, 1);

		// The beam coordinates are the second uv set, and reach the pixel shader as TEXCOORD2.
		DX8Wrapper::Set_DX8_Texture_Stage_State(NOISE_STAGE, D3DTSS_TEXCOORDINDEX, 1);
		DX8Wrapper::Set_DX8_Texture_Stage_State(NOISE_STAGE, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
		return;
	}

	// The noise holds about eight features a tile, so a shard or glint is an eighth of a tile across,
	// and a glint twinkles eight times for each tile the twinkle field slides.
	const Real shardScale = Noise_Scale(tuning.cryoShardSize * 8.0f);
	const Real glintScale = Noise_Scale(TheGlobalData->m_cryoGlintSize * 8.0f);
	const Real twinkle = Noise_Rise(TheGlobalData->m_cryoGlintRate / 8.0f);
	const Real glints = max(TheGlobalData->m_cryoGlints, 0.0f);

	// Camera space less the view's translation is the world projected onto the view plane.
	const Vector4 cryo(-m_view.m[3][0], -m_view.m[3][1], shardScale, shardScale * 2.7f);
	const Vector4 shape(glintScale, glintScale * 1.7f, twinkle, twinkle * 1.3f);
	const Vector4 glint((tint.red * 0.3f + 0.7f) * glints, (tint.green * 0.3f + 0.7f) * glints, (tint.blue * 0.3f + 0.7f) * glints, shards);
	DX8Wrapper::Set_Pixel_Shader_Constant(6, &cryo, 1);
	DX8Wrapper::Set_Pixel_Shader_Constant(7, &shape, 1);
	DX8Wrapper::Set_Pixel_Shader_Constant(9, &glint, 1);
}

IDirect3DTexture8 *W3DSoftParticles::getLaserPulse(const BeamShaderTuning *pulses, Vector4 &pulse)
{
	pulse = Vector4(0.0f, 0.0f, 0.0f, 0.0f);
	if (pulses != nullptr && laserEnabled())
	{
		BeamShaderTuning tuning;
		W3DLaserDrawModuleData::resolveShaderTuning(pulses, tuning);
		pulse = Laser_Pulse(tuning);
	}
	loadShaders();
	return m_noise;
}

IDirect3DTexture8 *W3DSoftParticles::copyScene()
{
	return W3DShaderManager::copyRenderTarget(m_sceneCopy) ? m_sceneCopy : nullptr;
}

Bool W3DSoftParticles::beginHaze()
{
	if (FlameShaderMode != FLAME_SHADER_HAZE || !TheGlobalData->m_useHeatEffects || !flameEnabled() || m_hazeShader == 0)
	{
		return FALSE;
	}
	return W3DShaderManager::copyRenderTarget(m_sceneCopy);
}

void W3DSoftParticles::bindSceneCopy()
{
	DX8Wrapper::_Get_D3D_Device8()->SetTexture(SCENE_STAGE, m_sceneCopy);
	DX8Wrapper::Set_DX8_Texture_Stage_State(SCENE_STAGE, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
	DX8Wrapper::Set_DX8_Texture_Stage_State(SCENE_STAGE, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
	DX8Wrapper::Set_DX8_Texture_Stage_State(SCENE_STAGE, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
	DX8Wrapper::Set_DX8_Texture_Stage_State(SCENE_STAGE, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
	DX8Wrapper::Set_DX8_Texture_Stage_State(SCENE_STAGE, D3DTSS_MIPFILTER, D3DTEXF_NONE);
}

// The flame's shader tells the mask whether alpha counts. Fog is off because the scene copy already carries it.
Bool W3DSoftParticles::bindHaze(const ShaderClass &shader, const FlameShaderTuning &tuning)
{
#if defined(BUILD_WITH_D3D9)
	if (m_hazeShader == 0 || m_noise == nullptr || m_sceneCopy == nullptr)
	{
		return FALSE;
	}

	DX8Wrapper::Set_Texture(SOFT_STAGE, nullptr);
	DX8Wrapper::Set_Texture(NOISE_STAGE, nullptr);
	DX8Wrapper::Set_Texture(SCENE_STAGE, nullptr);
	DX8Wrapper::Apply_Render_State_Changes();

	D3DSURFACE_DESC desc;
	m_sceneCopy->GetLevelDesc(0, &desc);
	const Vector4 screenMap = setClipConstants((Real)desc.Width, (Real)desc.Height);
	setWorldConstants(7);

	// A world unit at unit depth, in scene uv. The shader divides by the sprite's depth.
	const Real bend = tuning.hazeBend * fabs(m_projection.m[0][0] * screenMap.X);
	const Vector4 haze(Noise_Rise(tuning.hazeRise), bend, Noise_Scale(tuning.hazeNoiseSize), tuning.hazeMask);
	DX8Wrapper::Set_Pixel_Shader_Constant(4, &haze, 1);

	const Bool addsColor = shader.Get_Src_Blend_Func() == ShaderClass::SRCBLEND_ONE;
	const Vector4 params(0.0f, addsColor ? 1.0f : 0.0f, 0.0f, 0.0f);
	DX8Wrapper::Set_Pixel_Shader_Constant(5, &params, 1);

	Bind_Noise(m_noise);
	bindSceneCopy();

	DX8Wrapper::Set_DX8_Render_State(D3DRS_ALPHABLENDENABLE, TRUE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_FOGENABLE, FALSE);
	Bind_Camera_Position();
	DX8Wrapper::Set_Pixel_Shader(m_hazeShader);
	m_bound = EFFECT_HAZE;
	return TRUE;
#else
	return FALSE;
#endif
}

bool W3DSoftParticles::Can_Disrupt()
{
	return disruptionEnabled() != FALSE;
}

Bool W3DSoftParticles::beginDisruption()
{
	m_disrupting = disruptionEnabled() && W3DShaderManager::copyRenderTarget(m_sceneCopy);
	return m_disrupting;
}

void W3DSoftParticles::endDisruption()
{
	m_disrupting = FALSE;
}

// Blend, alpha test, depth write and fog are overridden as the haze does, and End puts them back the same way.
Bool W3DSoftParticles::bindDisruption(const ShaderClass &shader, const DisruptionShaderInfo &info)
{
#if defined(BUILD_WITH_D3D9)
	if (!m_disrupting || m_sceneCopy == nullptr || info.shape < 0 || info.shape > DisruptionShaderInfo::SHAPE_BEAM)
	{
		return FALSE;
	}

	DisruptionShaderTuning tuning;
	info.resolveTuning(tuning);

	// The rings start at the draw's own origin, so its transforms are read before anything here changes state.
	IDirect3DDevice8 *device = DX8Wrapper::_Get_D3D_Device8();
	D3DMATRIX world;
	D3DMATRIX view;
	device->GetTransform(D3DTS_WORLD, &world);
	DX8Wrapper::_Get_DX8_Transform(D3DTS_VIEW, view);
	const D3DMATRIX worldView = world * view;
	Vector4 center(worldView.m[3][0], worldView.m[3][1], worldView.m[3][2], 0.0f);

	// A draw with world-space vertices has no transform to read, so the sorter says where it sits.
	const Vector3 *placed = SortingRendererClass::Peek_Disruption_Center();
	if (placed != nullptr)
	{
		center.X = placed->X * view.m[0][0] + placed->Y * view.m[1][0] + placed->Z * view.m[2][0] + view.m[3][0];
		center.Y = placed->X * view.m[0][1] + placed->Y * view.m[1][1] + placed->Z * view.m[2][1] + view.m[3][1];
		center.Z = placed->X * view.m[0][2] + placed->Y * view.m[1][2] + placed->Z * view.m[2][2] + view.m[3][2];
	}

	DX8Wrapper::Set_Texture(SOFT_STAGE, nullptr);
	DX8Wrapper::Set_Texture(NOISE_STAGE, nullptr);
	DX8Wrapper::Set_Texture(SCENE_STAGE, nullptr);
	DX8Wrapper::Apply_Render_State_Changes();

	D3DSURFACE_DESC desc;
	m_sceneCopy->GetLevelDesc(0, &desc);
	const Vector4 screenMap = setClipConstants((Real)desc.Width, (Real)desc.Height);
	setWorldConstants(7);

	const double seconds = WW3D::Get_Sync_Time() / 1000.0;
	const Real twoPi = 2.0f * PI;
	const Real ringSize = max(tuning.ringSize, 0.01f);
	const Vector4 rings(twoPi / ringSize, (Real)fmod(seconds * tuning.ringSpeed / ringSize, 1.0) * twoPi, tuning.ringStrength, tuning.chromaSpread);

	const Bool addsColor = shader.Get_Src_Blend_Func() == ShaderClass::SRCBLEND_ONE;
	const Vector4 params(SortingRendererClass::Get_Disruption_Strength(), addsColor ? 1.0f : 0.0f, 0.0f, 0.0f);

	const Vector4 wobble(Noise_Scale(tuning.wobbleSize), Noise_Rise(tuning.wobbleSpeed), tuning.wobble, tuning.mask);

	// The bands jump to fresh texels DisruptionGlitchRate times a second, each lookup on a texel's centre.
	const Int jump = (tuning.glitchRate > 0.0f) ? (Int)fmod(seconds * tuning.glitchRate, 65536.0) : 0;
	const Real spotU = ((Hash_Lattice(jump, 0, 11) % NOISE_SIZE) + 0.5f) / NOISE_SIZE;
	const Real spotV = ((Hash_Lattice(jump, 1, 11) % NOISE_SIZE) + 0.5f) / NOISE_SIZE;
	const Vector4 glitch(0.5f * GLITCH_SCREEN_LINES / max(tuning.glitchSize, 1.0f), spotU, spotV, tuning.glitch);

	// A world unit at unit depth, in scene uv. The shader divides by the shape's depth.
	const Vector4 bend(fabs(m_projection.m[0][0] * screenMap.X), fabs(m_projection.m[1][1] * screenMap.Y), 1.0f + tuning.chroma, 1.0f - tuning.chroma);

	DX8Wrapper::Set_Pixel_Shader_Constant(4, &rings, 1);
	DX8Wrapper::Set_Pixel_Shader_Constant(5, &params, 1);
	DX8Wrapper::Set_Pixel_Shader_Constant(6, &wobble, 1);
	DX8Wrapper::Set_Pixel_Shader_Constant(10, &glitch, 1);
	DX8Wrapper::Set_Pixel_Shader_Constant(11, &bend, 1);
	DX8Wrapper::Set_Pixel_Shader_Constant(12, &center, 1);

	Bind_Noise(m_noise);
	bindSceneCopy();

	// Texture coordinates arrive packed by textured stage, so the later ones keep their places only with stage 1 filled.
	device->SetTexture(SOFT_STAGE, m_noise);

	const Bool beam = info.shape == DisruptionShaderInfo::SHAPE_BEAM;
	if (beam)
	{
		// The beam coordinates are the second uv set, and reach the pixel shader as TEXCOORD2.
		DX8Wrapper::Set_DX8_Texture_Stage_State(NOISE_STAGE, D3DTSS_TEXCOORDINDEX, 1);
		DX8Wrapper::Set_DX8_Texture_Stage_State(NOISE_STAGE, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
	}

	DX8Wrapper::Set_DX8_Render_State(D3DRS_ALPHABLENDENABLE, TRUE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ALPHATESTENABLE, FALSE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ZWRITEENABLE, FALSE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_FOGENABLE, FALSE);
	Bind_Camera_Position();
	DX8Wrapper::Set_Pixel_Shader(m_disruptionShaders[info.shape]);
	m_bound = beam ? (EFFECT_DISRUPT | EFFECT_BEAM) : EFFECT_DISRUPT;
	return TRUE;
#else
	return FALSE;
#endif
}

// Only the area the heat sprites cover is copied, which is all their shader reads.
Bool W3DSoftParticles::beginSmudges(const Vector4 &clipArea)
{
	m_smudging = FALSE;
#if defined(BUILD_WITH_D3D9)
	if (!smudgeEnabled())
	{
		return FALSE;
	}

	IDirect3DSurface8 *target = nullptr;
	if (FAILED(DX8Wrapper::_Get_D3D_Device8()->GetRenderTarget(0, &target)))
	{
		return FALSE;
	}
	D3DSURFACE_DESC desc;
	target->GetDesc(&desc);
	target->Release();

	D3DVIEWPORT8 viewport;
	DX8Wrapper::Get_Viewport(viewport);
	const Vector4 map = W3DShaderManager::getClipToTargetMapping((Real)desc.Width, (Real)desc.Height);

	// The mapping lands on texel centres, and clip y runs up where the target's runs down.
	const Real left = (max(clipArea.X, -1.0f) * map.X + map.Z) * desc.Width - 0.5f;
	const Real right = (min(clipArea.Z, 1.0f) * map.X + map.Z) * desc.Width - 0.5f;
	const Real top = (min(clipArea.W, 1.0f) * map.Y + map.W) * desc.Height - 0.5f;
	const Real bottom = (max(clipArea.Y, -1.0f) * map.Y + map.W) * desc.Height - 0.5f;

	RECT area;
	area.left = max((Int)floorf(left) - SMUDGE_AREA_PAD, (Int)viewport.X);
	area.top = max((Int)floorf(top) - SMUDGE_AREA_PAD, (Int)viewport.Y);
	area.right = min((Int)ceilf(right) + 1 + SMUDGE_AREA_PAD, (Int)(viewport.X + viewport.Width));
	area.bottom = min((Int)ceilf(bottom) + 1 + SMUDGE_AREA_PAD, (Int)(viewport.Y + viewport.Height));
	if (area.right <= area.left || area.bottom <= area.top)
	{
		return FALSE;
	}

	if (!W3DShaderManager::copyRenderTarget(m_sceneCopy, &area))
	{
		return FALSE;
	}

	m_smudgeBounds[0] = (area.left + 0.5f) / desc.Width;
	m_smudgeBounds[1] = (area.top + 0.5f) / desc.Height;
	m_smudgeBounds[2] = (area.right - 0.5f) / desc.Width;
	m_smudgeBounds[3] = (area.bottom - 0.5f) / desc.Height;
	m_smudging = TRUE;
#else
	(void)clipArea;
#endif
	return m_smudging;
}

void W3DSoftParticles::endSmudges()
{
	m_smudging = FALSE;
}

// Blend, alpha test, depth write and fog are overridden as the haze does, and End puts them back the same way.
Bool W3DSoftParticles::bindSmudge()
{
#if defined(BUILD_WITH_D3D9)
	if (!m_smudging || m_smudgeShader == 0 || m_sceneCopy == nullptr)
	{
		return FALSE;
	}

	DX8Wrapper::Set_Texture(SOFT_STAGE, nullptr);
	DX8Wrapper::Set_Texture(SCENE_STAGE, nullptr);
	DX8Wrapper::Apply_Render_State_Changes();

	D3DSURFACE_DESC desc;
	m_sceneCopy->GetLevelDesc(0, &desc);
	const Vector4 screenMap = setClipConstants((Real)desc.Width, (Real)desc.Height);

	// A world unit at unit depth, in scene uv. The shader divides by the sprite's depth.
	const Vector4 bend(fabs(m_projection.m[0][0] * screenMap.X), fabs(m_projection.m[1][1] * screenMap.Y), 0.0f, 0.0f);
	const Vector4 bounds(m_smudgeBounds[0], m_smudgeBounds[1], m_smudgeBounds[2], m_smudgeBounds[3]);

	// Retail read the copy half a texel off the texel centres, which is the slight blur a smudge has.
	const Vector4 lookup(screenMap.X, screenMap.Y, screenMap.Z - 0.5f / desc.Width, screenMap.W - 0.5f / desc.Height);
	DX8Wrapper::Set_Pixel_Shader_Constant(3, &lookup, 1);
	DX8Wrapper::Set_Pixel_Shader_Constant(4, &bend, 1);
	DX8Wrapper::Set_Pixel_Shader_Constant(5, &bounds, 1);

	bindSceneCopy();

	// Texture coordinates arrive packed by textured stage, so the camera position reaches TEXCOORD1 only with stage 1 filled.
	DX8Wrapper::_Get_D3D_Device8()->SetTexture(SOFT_STAGE, m_noise);

	DX8Wrapper::Set_DX8_Render_State(D3DRS_ALPHABLENDENABLE, TRUE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ALPHATESTENABLE, FALSE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ZWRITEENABLE, FALSE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_FOGENABLE, FALSE);
	Bind_Camera_Position();
	DX8Wrapper::Set_Pixel_Shader(m_smudgeShader);
	m_bound = EFFECT_SMUDGE;
	return TRUE;
#else
	return FALSE;
#endif
}

// The funnel's lobes, bulges and writhing repeat by this many world units of height, however tall the model.
static const Real TORNADO_WAVE_HEIGHT = 240.0f;

// FirstLayerTiles in tornado.hlsl.
static const Real TORNADO_FIRST_LAYER_TILES = 2.0f;

// A swirl's middle keeps this much width, so the shader's wall normal never comes from a point.
static const Real TORNADO_SWIRL_HUB = 0.02f;

// A swirl's rings crowd toward its middle by this power, so its streaks keep their shape all the way in.
static const Real TORNADO_SWIRL_CURVE = 2.0f;

// A funnel's passes in the order they draw. A ring mesh and a funnel with no swirl start at the inner face.
enum
{
	TORNADO_PASS_SWIRL,
	TORNADO_PASS_INNER,
	TORNADO_PASS_OUTER
};

// A whole turn of a cycle that runs this many times a second, so the count never grows past what a float holds.
static Real Cycle_Phase(Real timesPerSecond)
{
	const double turns = WW3D::Get_Sync_Time() / 1000.0 * timesPerSecond;
	return (Real)(turns - floor(turns));
}

#if defined(BUILD_WITH_D3D9)
// The bound transforms, and from them the vertex constants 0 to 6, which are the view projection's columns and the world's rows.
static void Get_Mesh_Transforms(D3DMATRIX &world, D3DMATRIX &view, D3DMATRIX &projection, Vector4 *constants)
{
	DX8Wrapper::_Get_DX8_Transform(D3DTS_WORLD, world);
	DX8Wrapper::_Get_DX8_Transform(D3DTS_VIEW, view);
	DX8Wrapper::_Get_DX8_Transform(D3DTS_PROJECTION, projection);

	for (Int column = 0; column < 4; column++)
	{
		for (Int row = 0; row < 4; row++)
		{
			constants[column][row] = view.m[row][0] * projection.m[0][column] + view.m[row][1] * projection.m[1][column] +
				view.m[row][2] * projection.m[2][column] + view.m[row][3] * projection.m[3][column];
		}
	}
	for (Int axis = 0; axis < 3; axis++)
	{
		constants[4 + axis].Set(world.m[0][axis], world.m[1][axis], world.m[2][axis], world.m[3][axis]);
	}
}
#endif

Bool W3DSoftParticles::bindTornado(const TornadoShaderDraw &draw)
{
#if defined(BUILD_WITH_D3D9)
	if (draw.tuning == nullptr || draw.height <= 0.0f || !tornadoEnabled())
	{
		return FALSE;
	}
	const TornadoShaderTuning &tuning = *draw.tuning;

	D3DMATRIX world;
	D3DMATRIX view;
	D3DMATRIX projection;
	Vector4 constants[17];
	Get_Mesh_Transforms(world, view, projection, constants);

	const Real strength = min(max(draw.strength, 0.0f), 1.0f);
	const Real startSize = min(max(tuning.startSize, 0.0f), 1.0f);
	const Real size = startSize + (1.0f - startSize) * strength;
	const Real rise = Cycle_Phase(tuning.rise);

	// The lobes turn the way the streaks run. Every angle is a whole cycle, so none jumps where its count wraps.
	const Real lobeTurn = ((tuning.spin < 0.0f) ? 2.0f : -2.0f) * PI;
	const Real lobeRate = (Real)fabs(tuning.spin);
	Real spin = Cycle_Phase(tuning.spin);
	Real detailSpin = Cycle_Phase(tuning.spin * 1.6f);
	Real patchSpin = Cycle_Phase(tuning.spin * 0.45f);
	Real twoLobes = lobeTurn * Cycle_Phase(lobeRate * 1.3f);
	Real threeLobes = lobeTurn * Cycle_Phase(lobeRate * 0.9f);
	Real turn = 0.0f;
	if (draw.turns)
	{
		// A turning mesh carries its first layer and its lobes around with it, and the other layers only drift past.
		// The turn its animation gave it comes out.
		spin = 0.0f;
		detailSpin = Cycle_Phase(tuning.spin * 0.6f);
		patchSpin = -Cycle_Phase(tuning.spin * 0.55f);
		twoLobes = 2.0f * draw.turn;
		threeLobes = 2.0f * draw.turn;
		turn = draw.turn - (Real)atan2(world.m[0][1], world.m[0][0]);
	}

	// A whole number of tiles around keeps the second layer joined at the texture seam.
	const Real detailAround = max(1.0f, (Real)floor(tuning.detail + 0.5f));

	constants[7].Set(draw.base[0], draw.base[1], draw.base[2], 1.0f / draw.height);
	constants[8].Set(tuning.baseWidth, tuning.topWidth, max(tuning.flareCurve, 0.01f), size);
	constants[9].Set(tuning.sway, Cycle_Phase(tuning.swaySpeed) * 2.0f * PI, tuning.twist * 2.0f * PI, 0.0f);
	constants[10].Set(m_toWorld.m[3][0], m_toWorld.m[3][1], m_toWorld.m[3][2], 1.0f);
	constants[11].Set(spin, rise, detailSpin, Cycle_Phase(tuning.rise * 0.6f));
	constants[12].Set(detailAround, tuning.detail, (Real)cos(turn), (Real)sin(turn));

	const Real chaos = max(tuning.chaos, 0.0f);
	constants[13].Set(chaos * 0.14f, chaos * 0.08f, chaos * 0.035f * draw.height, draw.height / TORNADO_WAVE_HEIGHT);
	constants[14].Set(twoLobes, threeLobes, Cycle_Phase(0.5f) * 2.0f * PI, 0.0f);
	constants[15].Set(Cycle_Phase(0.31f) * 2.0f * PI, Cycle_Phase(0.53f) * 2.0f * PI, Cycle_Phase(0.23f) * 2.0f * PI,
		Cycle_Phase(0.43f) * 2.0f * PI);
	constants[16].Set(1.0f, 0.4f, patchSpin, Cycle_Phase(tuning.rise * 0.35f));

	// A swirl is the funnel laid flat, round and unleaning, with streaks that flow inward and turn at half the funnel's rate.
	Int pass = TORNADO_PASS_INNER;
	if (!draw.ring && tuning.swirlWidth > 0.0f && tuning.swirlOpacity > 0.0f)
	{
		memcpy(m_tornadoFunnel, &constants[8], sizeof(m_tornadoFunnel));
		const Real halfTurn = draw.turns ? draw.turn / (2.0f * PI) : 0.0f;
		constants[8].Set(TORNADO_SWIRL_HUB, tuning.swirlWidth, TORNADO_SWIRL_CURVE, size);
		constants[9].X = 0.0f;
		constants[11].Set(spin + TORNADO_FIRST_LAYER_TILES * halfTurn, -rise, detailSpin + detailAround * halfTurn, -constants[11].W);
		constants[13].Set(0.0f, 0.0f, 0.0f, constants[13].W);
		constants[16].Set(1.0f, 0.4f, patchSpin + halfTurn, -constants[16].W);
		m_tornadoSwirlFacing = tuning.swirlOpacity * max(tuning.edgeFade, 0.01f);
		pass = TORNADO_PASS_SWIRL;
	}
	DX8Wrapper::Set_Vertex_Shader_Constant(0, constants, 17);

	const Vector4 tint(tuning.color.red * tuning.brightness, tuning.color.green * tuning.brightness, tuning.color.blue * tuning.brightness,
		strength * min(max(draw.fade, 0.0f), 1.0f));
	const Vector4 edge(1.0f / max(tuning.edgeFade, 0.01f), chaos * 0.14f, min(chaos * 0.7f, 1.0f), draw.ring ? 1.0f : 0.0f);
	DX8Wrapper::Set_Pixel_Shader_Constant(0, &tint, 1);
	DX8Wrapper::Set_Pixel_Shader_Constant(1, &edge, 1);

	// A grain texel covers a pixel of the back buffer, sampled at its centre, and the whole grain jumps by whole texels.
	D3DVIEWPORT8 viewport;
	DX8Wrapper::Get_Viewport(viewport);
	const Real across = 0.5f * viewport.Width / (GRAIN_SIZE * DX8Wrapper::Get_Super_Sampling());
	const Real down = 0.5f * viewport.Height / (GRAIN_SIZE * DX8Wrapper::Get_Super_Sampling());
	const UnsignedInt step = (UnsignedInt)(WW3D::Get_Sync_Time() / 1000.0 * GRAIN_STEPS_PER_SECOND);
	const Vector4 screen(across, -down, across + ((step * 73u) % GRAIN_SIZE + 0.5f) / GRAIN_SIZE, down + ((step * 151u) % GRAIN_SIZE + 0.5f) / GRAIN_SIZE);
	DX8Wrapper::Set_Vertex_Shader_Constant(19, &screen, 1);
	const Vector4 grain((m_grain != nullptr) ? max(tuning.grain, 0.0f) : 0.0f, 0.0f, 0.0f, 0.0f);
	DX8Wrapper::Set_Pixel_Shader_Constant(2, &grain, 1);
	Bind_Noise(m_grain);
	DX8Wrapper::Set_DX8_Texture_Stage_State(NOISE_STAGE, D3DTSS_MINFILTER, D3DTEXF_POINT);
	DX8Wrapper::Set_DX8_Texture_Stage_State(NOISE_STAGE, D3DTSS_MAGFILTER, D3DTEXF_POINT);

	DX8Wrapper::Set_DX8_Render_State(D3DRS_FOGENABLE, FALSE);
	DX8Wrapper::Bind_Vertex_Shader(Peek_D3D9_Vertex_Shader(m_tornadoVertexShader));
	DX8Wrapper::Set_Pixel_Shader(m_tornadoPixelShader);
	setTornadoPass(pass);
	m_bound = EFFECT_TORNADO;
	return TRUE;
#else
	return FALSE;
#endif
}

// The swirl draws first and the wall's inner face next, so the outer face blends over both whatever order the mesh's triangles come in.
void W3DSoftParticles::setTornadoPass(Int pass)
{
#if defined(BUILD_WITH_D3D9)
	const Coord3D &lightPos = TheGlobalData->m_terrainLightPos[0];
	Vector3 toSun(-lightPos.x, -lightPos.y, -lightPos.z);
	toSun.Normalize();
	Vector4 constants[2];
	constants[0].Set(toSun.X, toSun.Y, toSun.Z, (pass == TORNADO_PASS_INNER) ? -1.0f : 1.0f);
	constants[1].Set((pass == TORNADO_PASS_SWIRL) ? 1.0f : 0.0f, m_tornadoSwirlFacing, toSun.Z, 0.0f);
	DX8Wrapper::Set_Vertex_Shader_Constant(17, constants, 2);

	const bool cullClockwise = ShaderClass::Is_Backface_Culling_Inverted() != (pass != TORNADO_PASS_INNER);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_CULLMODE, cullClockwise ? D3DCULL_CW : D3DCULL_CCW);
	m_tornadoPass = pass;
#endif
}

// Texels across the cloud texture, which set the mip level the cyclone reads.
static const Real CYCLONE_CLOUD_TEXELS = 512.0f;

// The disc's lean swings this many radians to each side, this many times a second.
static const Real CYCLONE_SWING = 0.35f;
static const Real CYCLONE_SWING_RATE = 0.07f;

Bool W3DSoftParticles::bindCyclone(const CycloneShaderDraw &draw)
{
#if defined(BUILD_WITH_D3D9)
	if (draw.tuning == nullptr || draw.radius <= 0.0f || !cycloneEnabled())
	{
		return FALSE;
	}
	const CycloneShaderTuning &tuning = *draw.tuning;

	D3DMATRIX world;
	D3DMATRIX view;
	D3DMATRIX projection;
	Vector4 constants[9];
	Get_Mesh_Transforms(world, view, projection, constants);

	const Vector4 local(draw.center[0], draw.center[1], draw.center[2], 1.0f);
	const Vector3 center(constants[4] * local, constants[5] * local, constants[6] * local);
	const Vector3 camera(m_toWorld.m[3][0], m_toWorld.m[3][1], m_toWorld.m[3][2]);
	const Vector3 toCamera = camera - center;
	const Real distance = toCamera.Length();

	const Real strength = min(max(draw.strength, 0.0f), 1.0f);
	const Real startSize = min(max(tuning.startSize, 0.01f), 1.0f);
	const Real scale = Vector3(world.m[0][0], world.m[0][1], world.m[0][2]).Length();
	const Real growth = max(tuning.size, 0.01f) * (startSize + (1.0f - startSize) * strength);
	const Real radius = draw.radius * scale * growth;

	// The mesh only bounds the cyclone, so it grows and shrinks about its middle with it.
	for (Int row = 0; row < 3; row++)
	{
		constants[4 + row] *= growth;
		constants[4 + row].W += center[row] * (1.0f - growth);
	}

	DX8Wrapper::Set_Texture(SOFT_STAGE, nullptr);
	DX8Wrapper::Apply_Render_State_Changes();
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ZWRITEENABLE, FALSE);
	IDirect3DTexture8 *depthTexture = peekReadableSceneDepth();

	// With the scene's depth to read the test only drops what hides the whole ball, and without it the ball tests at its middle.
	// Nothing can hide a ball that holds the camera, nor one whose tested point lies behind it.
	Real testDepth = 0.0f;
	if (depthTexture == nullptr || distance > radius)
	{
		const Vector3 anchor = (depthTexture != nullptr) ? center + toCamera * (radius / distance) : center;
		const Vector4 tested(anchor.X, anchor.Y, anchor.Z, 1.0f);
		const Real ahead = constants[3] * tested;
		if (ahead > 0.0f)
		{
			testDepth = max((constants[2] * tested) / ahead, 0.0f);
		}
	}
	constants[7].Set(camera.X, camera.Y, camera.Z, 1.0f / radius);
	constants[8].Set(center.X, center.Y, center.Z, testDepth);
	DX8Wrapper::Set_Vertex_Shader_Constant(0, constants, 9);

	// The disc leans off the world's up axis, and which way it leans swings back and forth.
	const Real lean = (Real)tan(min(max(tuning.tilt, 0.0f), 1.4f));
	const Real heading = 1.1f + CYCLONE_SWING * (Real)sin(Cycle_Phase(CYCLONE_SWING_RATE) * 2.0f * PI);
	Vector3 axis((Real)cos(heading) * lean, (Real)sin(heading) * lean, 1.0f);
	axis.Normalize();
	Vector3 across;
	Vector3 along;
	Vector3::Cross_Product(axis, Vector3(1.0f, 0.0f, 0.0f), &across);
	across.Normalize();
	Vector3::Cross_Product(axis, across, &along);
	if (tuning.spin < 0.0f)
	{
		// Seen in a mirror the arms wind the other way too, so they still trail.
		along = -along;
	}

	// Every offset is a whole cycle, so none jumps where its count wraps. The layers drift past the arms at rates of their own.
	const Real spin = (Real)fabs(tuning.spin);
	const Int arms = max(tuning.arms, 1);
	const Real armAngle = Cycle_Phase(spin * arms) * 2.0f * PI;
	const Real pulse = 1.0f + 0.06f * (Real)sin(Cycle_Phase(0.64f) * 2.0f * PI);

	D3DVIEWPORT8 viewport;
	DX8Wrapper::Get_Viewport(viewport);
	const Vector4 middle(center.X, center.Y, center.Z, 1.0f);
	const Real pixel = 2.0f * (Real)fabs(constants[3] * middle) / ((Real)fabs(projection.m[1][1]) * max((Real)viewport.Height, 1.0f) * radius);
	const Real mip = max((Real)(log(CYCLONE_CLOUD_TEXELS * pixel) / log(2.0)), 0.0f);

	Vector4 pixelConstants[9];
	pixelConstants[0].Set(toCamera.X / radius, toCamera.Y / radius, toCamera.Z / radius, mip);
	pixelConstants[1].Set(across.X, across.Y, across.Z, armAngle);
	pixelConstants[2].Set(along.X, along.Y, along.Z, Cycle_Phase(spin * 4.0f));
	pixelConstants[3].Set(axis.X, axis.Y, axis.Z, Cycle_Phase(spin * 5.7f));
	pixelConstants[4].Set(Cycle_Phase(spin * 4.5f), max(tuning.coreSize, 0.0f), (Real)arms, max(tuning.glow, 0.0f) * pulse);
	pixelConstants[5].Set(tuning.color.red, tuning.color.green, tuning.color.blue, strength);
	pixelConstants[6].Set(0.0f, 0.0f, 0.0f, 0.0f);
	pixelConstants[7].Set(projection.m[3][2], projection.m[3][3], projection.m[2][3], projection.m[2][2]);
	pixelConstants[8].Set(projection.m[2][3], (depthTexture != nullptr) ? 1.0f : 0.0f, tuning.brightness, 0.0f);
	if (depthTexture != nullptr)
	{
		D3DSURFACE_DESC desc;
		depthTexture->GetLevelDesc(0, &desc);
		pixelConstants[6] = W3DShaderManager::getClipToTargetMapping((Real)desc.Width, (Real)desc.Height);

		DX8Wrapper::_Get_D3D_Device8()->SetTexture(SOFT_STAGE, depthTexture);
		DX8Wrapper::Set_DX8_Texture_Stage_State(SOFT_STAGE, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
		DX8Wrapper::Set_DX8_Texture_Stage_State(SOFT_STAGE, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
		DX8Wrapper::Set_DX8_Texture_Stage_State(SOFT_STAGE, D3DTSS_MINFILTER, D3DTEXF_POINT);
		DX8Wrapper::Set_DX8_Texture_Stage_State(SOFT_STAGE, D3DTSS_MAGFILTER, D3DTEXF_POINT);
		DX8Wrapper::Set_DX8_Texture_Stage_State(SOFT_STAGE, D3DTSS_MIPFILTER, D3DTEXF_NONE);
	}
	DX8Wrapper::Set_Pixel_Shader_Constant(0, pixelConstants, 9);

	// The shader's colour is already weighed by its opacity. The ball's far side covers each pixel once, from inside it too.
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ALPHABLENDENABLE, TRUE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_SRCBLEND, D3DBLEND_ONE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ALPHATESTENABLE, FALSE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_FOGENABLE, FALSE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_CULLMODE, ShaderClass::Is_Backface_Culling_Inverted() ? D3DCULL_CW : D3DCULL_CCW);
	DX8Wrapper::Bind_Vertex_Shader(Peek_D3D9_Vertex_Shader(m_cycloneVertexShader));
	DX8Wrapper::Set_Pixel_Shader(m_cyclonePixelShader);
	m_bound = EFFECT_CYCLONE;
	return TRUE;
#else
	return FALSE;
#endif
}

bool W3DSoftParticles::Next_Pass()
{
	if ((m_bound & EFFECT_TORNADO) == 0 || m_tornadoPass == TORNADO_PASS_OUTER)
	{
		return false;
	}
#if defined(BUILD_WITH_D3D9)
	if (m_tornadoPass == TORNADO_PASS_SWIRL)
	{
		DX8Wrapper::Set_Vertex_Shader_Constant(8, m_tornadoFunnel, 9);
	}
#endif
	setTornadoPass(m_tornadoPass + 1);
	return true;
}

bool W3DSoftParticles::Begin(const ShaderClass &shader, unsigned effects, const void *effectData)
{
	m_bound = 0;
	if ((effects & EFFECT_MIRROR) != 0)
	{
		if (TheW3DPlanarMirrors == nullptr || !TheW3DPlanarMirrors->beginTranslucent(shader, effectData))
		{
			return false;
		}
		m_bound = EFFECT_MIRROR;
		return true;
	}

	if ((effects & EFFECT_DISRUPT) != 0)
	{
		return effectData != nullptr && bindDisruption(shader, *static_cast<const DisruptionShaderInfo *>(effectData)) != FALSE;
	}

	if ((effects & EFFECT_TORNADO) != 0)
	{
		return effectData != nullptr && bindTornado(*static_cast<const TornadoShaderDraw *>(effectData)) != FALSE;
	}

	if ((effects & EFFECT_CYCLONE) != 0)
	{
		return effectData != nullptr && bindCyclone(*static_cast<const CycloneShaderDraw *>(effectData)) != FALSE;
	}

	if ((effects & EFFECT_SMUDGE) != 0)
	{
		return bindSmudge() != FALSE;
	}

#if RTS_ZEROHOUR
	if ((effects & EFFECT_FLUID) != 0)
	{
		if (TheW3DFluidPools == nullptr || !TheW3DFluidPools->bindDraw())
		{
			return false;
		}
		m_bound = EFFECT_FLUID;
		return true;
	}
#endif

	FlameShaderTuning tuning;
	if ((effects & (EFFECT_FLAME | EFFECT_HAZE)) != 0)
	{
		ParticleSystemTemplate::resolveFlameTuning(static_cast<const FlameShaderTuning *>(effectData), tuning);
	}

	if ((effects & EFFECT_HAZE) != 0)
	{
		return bindHaze(shader, tuning) != FALSE;
	}

	const Bool cryo = (effects & EFFECT_CRYO) != 0 && cryoEnabled();
	const Bool flame = !cryo && (effects & EFFECT_FLAME) != 0 && flameEnabled();
	const Bool electric = !cryo && !flame && (effects & EFFECT_ELECTRIC) != 0 && electricEnabled();
	const Bool laser = !cryo && !flame && !electric && (effects & EFFECT_LASER) != 0 && laserEnabled();
	const Bool beam = (effects & EFFECT_BEAM) != 0;
	const Bool mesh = (effects & EFFECT_MESH) != 0;
	const Bool terrain = (effects & EFFECT_TERRAIN) != 0;
	// A beam or streak fades only as part of its shaded look, so with its shader off it draws as it always has.
	const Bool soft = !terrain && (effects & EFFECT_SOFT) != 0 && SoftParticleMode != SOFT_PARTICLES_OFF &&
		TheGlobalData->m_useSoftParticles && TheGlobalData->m_softParticleDistance > 0.0f &&
		(flame || laser || electric || cryo || (effects & (EFFECT_LASER | EFFECT_BEAM)) == 0);
	if ((!soft && !flame && !electric && !laser && !cryo) || !loadShaders())
	{
		return false;
	}

	// Cleared through the wrapper, so its record of the stages matches the device once End unbinds them.
	DX8Wrapper::Set_Texture(SOFT_STAGE, nullptr);
	if (flame || electric || laser || cryo)
	{
		DX8Wrapper::Set_Texture(NOISE_STAGE, nullptr);
	}
	if (electric)
	{
		DX8Wrapper::Set_Texture(BOLT_STAGE, nullptr);
	}
	DX8Wrapper::Apply_Render_State_Changes();

	BeamShaderTuning beamTuning;
	if (electric || laser || cryo)
	{
		W3DLaserDrawModuleData::resolveShaderTuning((beam || mesh) ? static_cast<const BeamShaderTuning *>(effectData) : nullptr, beamTuning);

		// A particle system carries its style alone.
		if (electric && !beam && !mesh && effectData != nullptr)
		{
			beamTuning.electricStyle = *static_cast<const Real *>(effectData);
		}
	}

	DWORD depthShader = m_depthShader;
	DWORD heightShader = m_heightShader;
	DWORD shadedShader = 0;
	if (flame)
	{
		depthShader = m_flameDepthShader;
		heightShader = m_flameHeightShader;
		shadedShader = terrain ? m_flameTerrainShader : m_flameShader;
	}
	else if (electric)
	{
		const ElectricShaders &shaders = pickElectricShaders(beamTuning.electricStyle);
		depthShader = shaders.depth;
		heightShader = shaders.height;
		shadedShader = terrain ? shaders.terrain : shaders.plain;
	}
	else if (laser)
	{
		depthShader = m_laserDepthShader;
		heightShader = m_laserHeightShader;
		shadedShader = m_laserShader;
	}
	else if (cryo && beam)
	{
		depthShader = m_cryoBeamDepthShader;
		heightShader = m_cryoBeamHeightShader;
		shadedShader = m_cryoBeamShader;
	}
	else if (cryo)
	{
		depthShader = m_cryoDepthShader;
		heightShader = m_cryoHeightShader;
		shadedShader = m_cryoShader;
	}

	Bool bound = soft && (bindSceneDepth(depthShader) || bindTerrainHeight(heightShader));
	// Without the variants that also fade, shaded sprites keep their shading and lose the fade.
	if (!bound && shadedShader != 0)
	{
		DX8Wrapper::Set_Pixel_Shader(shadedShader);
		bound = TRUE;

		// Texture coordinates arrive packed by textured stage, so the camera position reaches TEXCOORD1 only with stage 1 filled.
		DX8Wrapper::_Get_D3D_Device8()->SetTexture(SOFT_STAGE, m_noise);
	}
	if (!bound)
	{
		return false;
	}

	if (flame)
	{
		bindFlame(tuning, beam, mesh || terrain);
		m_bound = EFFECT_FLAME;
	}
	else if (electric || laser || cryo)
	{
		if (cryo)
		{
			bindCryo(beamTuning, beam);
			m_bound = beam ? (EFFECT_CRYO | EFFECT_BEAM) : EFFECT_CRYO;
		}
		else if (electric)
		{
			bindElectric(beamTuning, beam, mesh || terrain);
			m_bound = EFFECT_ELECTRIC;
		}
		else
		{
			bindLaser(beamTuning);
			m_bound = EFFECT_LASER;

			// LaserDebug subtracts the beam from the scene, so its core, pulses and edges show dark on anything.
			if (TheGlobalData->m_laserDebug)
			{
				DX8Wrapper::Set_DX8_Render_State(D3DRS_BLENDOP, D3DBLENDOP_REVSUBTRACT);
			}
		}
	}
	Bind_Camera_Position();

	// Alpha blending fades alpha alone, adding fades colour too, and multiplying fades towards white.
	const Bool addsColor = shader.Get_Src_Blend_Func() == ShaderClass::SRCBLEND_ONE;
	const Bool multiplies = shader.Get_Dst_Blend_Func() == ShaderClass::DSTBLEND_SRC_COLOR;
	// The sign that makes depth along the view grow away from the camera, for perspective and ortho alike.
	const Real forward = (m_projection.m[2][2] < 0.0f) ? -1.0f : 1.0f;
	const Real fadeRate = soft ? 1.0f / TheGlobalData->m_softParticleDistance : 0.0f;
	const Vector4 params(fadeRate, addsColor ? 1.0f : 0.0f, multiplies ? 1.0f : 0.0f, forward);
	DX8Wrapper::Set_Pixel_Shader_Constant(5, &params, 1);
	return true;
}

void W3DSoftParticles::End()
{
	if ((m_bound & EFFECT_MIRROR) != 0)
	{
		TheW3DPlanarMirrors->endTranslucent();
		m_bound = 0;
		return;
	}
#if RTS_ZEROHOUR
	if ((m_bound & EFFECT_FLUID) != 0)
	{
		TheW3DFluidPools->endDraw();
		m_bound = 0;
		return;
	}
#endif

	IDirect3DDevice8 *device = DX8Wrapper::_Get_D3D_Device8();
	DX8Wrapper::Set_Pixel_Shader(0);
#if defined(BUILD_WITH_D3D9)
	if ((m_bound & EFFECT_TORNADO) != 0)
	{
		DX8Wrapper::Bind_Vertex_Shader(nullptr);
		device->SetTexture(NOISE_STAGE, nullptr);

		// Fog and culling are ShaderClass state, so the next shader set restores them.
		ShaderClass::Invalidate();
		m_bound = 0;
		return;
	}
	if ((m_bound & EFFECT_CYCLONE) != 0)
	{
		DX8Wrapper::Bind_Vertex_Shader(nullptr);
		device->SetTexture(SOFT_STAGE, nullptr);

		// Blend, depth write, fog and culling are ShaderClass state, so the next shader set restores them.
		ShaderClass::Invalidate();
		m_bound = 0;
		return;
	}
#endif
	device->SetTexture(SOFT_STAGE, nullptr);
	DX8Wrapper::Set_DX8_Texture_Stage_State(SOFT_STAGE, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
	DX8Wrapper::Set_DX8_Texture_Stage_State(SOFT_STAGE, D3DTSS_TEXCOORDINDEX, D3DTSS_TCI_PASSTHRU | SOFT_STAGE);

	if (m_bound != 0)
	{
		device->SetTexture(NOISE_STAGE, nullptr);
	}
	if ((m_bound & EFFECT_ELECTRIC) != 0)
	{
		device->SetTexture(BOLT_STAGE, nullptr);
	}
	if ((m_bound & (EFFECT_LASER | EFFECT_BEAM)) != 0)
	{
		DX8Wrapper::Set_DX8_Texture_Stage_State(NOISE_STAGE, D3DTSS_TEXCOORDINDEX, D3DTSS_TCI_PASSTHRU | NOISE_STAGE);

		// ShaderClass never sets the blend op, so it is put back here.
		DX8Wrapper::Set_DX8_Render_State(D3DRS_BLENDOP, D3DBLENDOP_ADD);
	}
	if ((m_bound & (EFFECT_HAZE | EFFECT_DISRUPT | EFFECT_SMUDGE)) != 0)
	{
		device->SetTexture(SCENE_STAGE, nullptr);

		// Blend and fog are ShaderClass state, so the next shader set restores them.
		ShaderClass::Invalidate();
	}
	m_bound = 0;
}
