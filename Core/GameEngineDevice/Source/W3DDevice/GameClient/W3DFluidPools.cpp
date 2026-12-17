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

// W3DFluidPools.cpp //////////////////////////////////////////////////////////////////////////////
// Toxin, radiation and other ground liquids. Each frame sums the particles into a screen-sized depth
// field, then shades the terrain under them once, so overlapping particles read as one pool
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "Lib/BaseType.h"
#include "WWLib/always.h"
#include "W3DDevice/GameClient/W3DFluidPools.h"

#if RTS_ZEROHOUR

#include "W3DDevice/GameClient/BaseHeightMap.h"
#include "W3DDevice/GameClient/W3DNoiseTexture.h"
#include "W3DDevice/GameClient/W3DShaderManager.h"
#include "W3DDevice/GameClient/W3DShroud.h"
#include "W3DDevice/GameClient/W3DSoftParticles.h"
#include "Common/GlobalData.h"
#include "WW3D2/dx8wrapper.h"
#include "WW3D2/Renderer.h"
#include "WW3D2/dx8caps.h"
#include "WW3D2/formconv.h"
#include "WW3D2/shader.h"
#include "WW3D2/sortingrenderer.h"
#include "WW3D2/surfaceclass.h"
#include "WW3D2/texture.h"
#include "WW3D2/textureloader.h"
#include "WW3D2/rinfo.h"
#include "WW3D2/camera.h"
#include "WW3D2/vramtracker.h"
#include "WW3D2/ww3d.h"
#include <algorithm>
#include <functional>

W3DFluidPools *TheW3DFluidPools = nullptr;

// CONTRA_FLUIDSHADER bisects faults: 0 plain pool sprites, 1 liquid.
static const Int FluidShaderMode = (getenv("CONTRA_FLUIDSHADER") != nullptr) ? atoi(getenv("CONTRA_FLUIDSHADER")) : 1;

static const Int RIPPLE_SIZE = 256;
static const Int RIPPLE_CELLS = 12;
static const Int OUTLINE_SIZE = 64;

// A system with more particles than this skips the overlap search, which looks at every pair.
static const Int MAX_OVERLAP_PARTICLES = 128;

// A pool is full from this share of one particle at its brightest, so cross-fading particles do not make it breathe.
static const Real FULL_SHARE = 0.8f;

// Fading particles average their specks out, so a stack's specks gain up to this much. The field shader holds the same number.
static const Real MAX_SPECK_GAIN = 1.41f;

// The specks show in full from this peak colour, which the toxin pools use.
static const Real FULL_SPECK_COLOR = 0.41f;

// The liquid is draped over the terrain, so a flat pool this far above it, as on a bridge or a roof, keeps its sprites.
static const Real MAX_HEIGHT_OVER_TERRAIN = 12.0f;

// The shaders' clock starts over this often, before their noise lookups run out of float precision.
static const double CLOCK_SECONDS = 3600.0;

// The camera position reaches the field shader through this stage, which also holds the ripples.
static const Int RIPPLE_STAGE = 1;
static const Int OUTLINE_STAGE = 2;
static const Int SCENE_STAGE = 2;
static const Int SHROUD_STAGE = 3;

W3DFluidPools::W3DFluidPools()
	: m_loaded(FALSE),
	  m_fieldShader(0),
	  m_surfaceVertexShader(0),
	  m_surfacePixelShader(0),
	  m_ripples(nullptr),
	  m_white(nullptr),
	  m_field(nullptr),
	  m_fieldSurface(nullptr),
	  m_scene(nullptr),
	  m_draw(DRAW_NOTHING),
	  m_drawGroup(nullptr),
	  m_drawOutline(nullptr)
{
	Set_D3DMATRIX_Identity(m_view);
	Set_D3DMATRIX_Identity(m_toWorld);
	Set_D3DMATRIX_Identity(m_clip);
	m_posBuffer.Assign_No_Add_Ref(NEW_REF(ShareBufferClass<Vector3>, (MAX_POINTS, "W3DFluidPools::m_posBuffer")));
	m_colorBuffer.Assign_No_Add_Ref(NEW_REF(ShareBufferClass<Vector4>, (MAX_POINTS, "W3DFluidPools::m_colorBuffer")));
	m_sizeBuffer.Assign_No_Add_Ref(NEW_REF(ShareBufferClass<Real>, (MAX_POINTS, "W3DFluidPools::m_sizeBuffer")));
	m_angleBuffer.Assign_No_Add_Ref(NEW_REF(ShareBufferClass<UnsignedByte>, (MAX_POINTS, "W3DFluidPools::m_angleBuffer")));
	ReAcquireResources();
}

W3DFluidPools::~W3DFluidPools()
{
	ReleaseResources();
}

void W3DFluidPools::ReleaseResources()
{
	IDirect3DDevice8 *device = DX8Wrapper::_Get_D3D_Device8();
	if (device != nullptr)
	{
		DX8_DELETE_PIXEL_SHADER(device, m_fieldShader);
		DX8_DELETE_VERTEX_SHADER(device, m_surfaceVertexShader);
		DX8_DELETE_PIXEL_SHADER(device, m_surfacePixelShader);
	}
	m_fieldShader = 0;
	m_surfaceVertexShader = 0;
	m_surfacePixelShader = 0;
	REF_PTR_RELEASE(m_ripples);
	REF_PTR_RELEASE(m_white);
	for (std::vector<Outline>::iterator outline = m_outlines.begin(); outline != m_outlines.end(); ++outline)
	{
		REF_PTR_RELEASE(outline->texture);
	}
	m_outlines.clear();
	releaseField();
	m_loaded = FALSE;
}

// Making the ripples takes most of a frame, so it happens here and not when the next pool shows.
void W3DFluidPools::ReAcquireResources()
{
	if (isAllowed() && TheGlobalData->m_useFluidShaders)
	{
		loadShaders();
	}
}

Bool W3DFluidPools::isAllowed()
{
	return FluidShaderMode != 0;
}

static Real Hash01(Int x, Int y, Int seed)
{
	UnsignedInt h = (UnsignedInt)x * 374761393u + (UnsignedInt)y * 668265263u + (UnsignedInt)seed * 1274126177u;
	h = (h ^ (h >> 13)) * 1274126177u;
	h ^= h >> 16;
	return (Real)(h / 4294967296.0);
}

// Value noise with this many cells a tile. The quintic fade keeps its slope smooth, which the ripples read.
static Real Value_Noise(Real x, Real y, Int cells, Int seed)
{
	const Int x0 = (Int)x;
	const Int y0 = (Int)y;
	const Int x1 = (x0 + 1) % cells;
	const Int y1 = (y0 + 1) % cells;
	Real u = x - x0;
	Real v = y - y0;
	u = u * u * u * (u * (u * 6.0f - 15.0f) + 10.0f);
	v = v * v * v * (v * (v * 6.0f - 15.0f) + 10.0f);
	const Real low = Hash01(x0, y0, seed) * (1.0f - u) + Hash01(x1, y0, seed) * u;
	const Real high = Hash01(x0, y1, seed) * (1.0f - u) + Hash01(x1, y1, seed) * u;
	return low * (1.0f - v) + high * v;
}

// Red and green hold the slope, blue the height and alpha the distance to the nearest wall between scattered cells.
TextureClass *W3DFluidPools::createRipples()
{
	std::vector<Real> height(RIPPLE_SIZE * RIPPLE_SIZE);
	Real lowest = 9.0f;
	Real highest = -9.0f;
	for (Int y = 0; y < RIPPLE_SIZE; y++)
	{
		for (Int x = 0; x < RIPPLE_SIZE; x++)
		{
			const Real u = (Real)x / RIPPLE_SIZE;
			const Real v = (Real)y / RIPPLE_SIZE;
			const Real value = 0.56f * Value_Noise(u * 4.0f, v * 4.0f, 4, 11) + 0.29f * Value_Noise(u * 8.0f, v * 8.0f, 8, 12) +
				0.11f * Value_Noise(u * 16.0f, v * 16.0f, 16, 13);
			height[y * RIPPLE_SIZE + x] = value;
			lowest = min(lowest, value);
			highest = max(highest, value);
		}
	}

	const Int wrap = RIPPLE_SIZE - 1;
	std::vector<UnsignedInt> pixels(RIPPLE_SIZE * RIPPLE_SIZE);
	for (Int y = 0; y < RIPPLE_SIZE; y++)
	{
		for (Int x = 0; x < RIPPLE_SIZE; x++)
		{
			const Real slopeX = height[y * RIPPLE_SIZE + ((x + 1) & wrap)] - height[y * RIPPLE_SIZE + ((x - 1) & wrap)];
			const Real slopeY = height[((y + 1) & wrap) * RIPPLE_SIZE + x] - height[((y - 1) & wrap) * RIPPLE_SIZE + x];
			const Real level = (height[y * RIPPLE_SIZE + x] - lowest) / (highest - lowest);

			const Real cellX = (Real)(x * RIPPLE_CELLS) / RIPPLE_SIZE;
			const Real cellY = (Real)(y * RIPPLE_CELLS) / RIPPLE_SIZE;
			Real nearest = 9.0f;
			Real second = 9.0f;
			for (Int j = -1; j <= 1; j++)
			{
				for (Int i = -1; i <= 1; i++)
				{
					const Int column = (Int)cellX + i;
					const Int row = (Int)cellY + j;
					const Int hashX = (column + RIPPLE_CELLS) % RIPPLE_CELLS;
					const Int hashY = (row + RIPPLE_CELLS) % RIPPLE_CELLS;
					const Real dx = column + Hash01(hashX, hashY, 21) - cellX;
					const Real dy = row + Hash01(hashX, hashY, 22) - cellY;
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

			pixels[y * RIPPLE_SIZE + x] = (W3DNoiseTexture::toByte((second - nearest) * 1.25f) << 24) |
				(W3DNoiseTexture::toByte(0.5f + slopeX * 12.0f) << 16) | (W3DNoiseTexture::toByte(0.5f + slopeY * 12.0f) << 8) |
				W3DNoiseTexture::toByte(level);
		}
	}
	return W3DNoiseTexture::createTexture(&pixels[0], RIPPLE_SIZE);
}

// One pass of a box blur along a row or a column of the outline, with nothing past the texture's edge.
static void Box_Blur(std::vector<Real> &field, Int radius, Bool alongX)
{
	const std::vector<Real> source(field);
	for (Int y = 0; y < OUTLINE_SIZE; y++)
	{
		for (Int x = 0; x < OUTLINE_SIZE; x++)
		{
			const Int at = alongX ? x : y;
			Real sum = 0.0f;
			for (Int i = max(at - radius, 0); i <= min(at + radius, OUTLINE_SIZE - 1); i++)
			{
				sum += alongX ? source[y * OUTLINE_SIZE + i] : source[i * OUTLINE_SIZE + x];
			}
			field[y * OUTLINE_SIZE + x] = sum / (2 * radius + 1);
		}
	}
}

Int W3DFluidPools::findOutline(const AsciiString &name, TextureClass &source, Bool usesAlpha)
{
	for (size_t i = 0; i < m_outlines.size(); i++)
	{
		if (m_outlines[i].usesAlpha == usesAlpha && m_outlines[i].name == name)
		{
			return (Int)i;
		}
	}

	if (!source.Is_Initialized())
	{
		TextureLoader::Request_Foreground_Loading(&source);
	}
	const Int width = source.Get_Width();
	const Int height = source.Get_Height();
	if (source.Peek_D3D_Texture() == nullptr || width <= 0 || height <= 0)
	{
		return -1;
	}

	RefCountPtr<SurfaceClass> art;
	art.Assign_No_Add_Ref(source.Get_Surface_Level(0));
	RefCountPtr<SurfaceClass> plain;
	plain.Assign_No_Add_Ref(NEW_REF(SurfaceClass, (width, height, WW3D_FORMAT_A8R8G8B8)));
	plain->Copy(0, 0, 0, 0, width, height, art.Peek());
	Int pitch = 0;
	const UnsignedByte *pixels = (const UnsignedByte *)plain->Lock(&pitch);
	if (pixels == nullptr)
	{
		return -1;
	}

	const Int texels = OUTLINE_SIZE * OUTLINE_SIZE;
	std::vector<Real> channels[3];
	std::vector<Real> shape(texels);
	std::vector<Int> counts(texels);
	for (Int channel = 0; channel < 3; channel++)
	{
		channels[channel].resize(texels);
	}
	// Small art spreads over the outline and large art shrinks into it, so each side steps by the finer of the two.
	const Int columns = max(width, OUTLINE_SIZE);
	const Int rows = max(height, OUTLINE_SIZE);
	for (Int y = 0; y < rows; y++)
	{
		const UnsignedInt *row = (const UnsignedInt *)(pixels + (y * height / rows) * pitch);
		for (Int x = 0; x < columns; x++)
		{
			const UnsignedInt pixel = row[x * width / columns];
			const Real weight = (usesAlpha ? (pixel >> 24) / 255.0f : 1.0f) / 255.0f;
			const Int texel = (y * OUTLINE_SIZE / rows) * OUTLINE_SIZE + x * OUTLINE_SIZE / columns;
			for (Int channel = 0; channel < 3; channel++)
			{
				channels[channel][texel] += ((pixel >> (16 - channel * 8)) & 0xff) * weight;
			}
			counts[texel]++;
		}
	}
	plain->Unlock();

	Real average[3];
	for (Int channel = 0; channel < 3; channel++)
	{
		average[channel] = 0.0f;
		for (Int i = 0; i < texels; i++)
		{
			channels[channel][i] /= counts[i];
			shape[i] = max(shape[i], channels[channel][i]);
			average[channel] += channels[channel][i] / texels;
		}
		Box_Blur(channels[channel], 1, TRUE);
		Box_Blur(channels[channel], 1, FALSE);
	}
	for (Int pass = 0; pass < 3; pass++)
	{
		Box_Blur(shape, 4, TRUE);
		Box_Blur(shape, 4, FALSE);
	}

	// The art's brightness varies tenfold, so its brightest parts set what counts as full.
	std::vector<Real> sorted(shape);
	const Int top = texels * 6 / 100;
	std::nth_element(sorted.begin(), sorted.begin() + top, sorted.end(), std::greater<Real>());
	const Real full = max(sorted[top], 0.0001f);

	std::vector<UnsignedInt> texture(texels);
	for (Int i = 0; i < texels; i++)
	{
		texture[i] = (W3DNoiseTexture::toByte(shape[i] / full * 0.92f) << 24) | (W3DNoiseTexture::toByte(channels[0][i]) << 16) |
			(W3DNoiseTexture::toByte(channels[1][i]) << 8) | W3DNoiseTexture::toByte(channels[2][i]);
	}

	Outline outline;
	outline.name = name;
	outline.usesAlpha = usesAlpha;
	outline.average.Set(average[0], average[1], average[2], max(average[0], max(average[1], average[2])));
	outline.texture = W3DNoiseTexture::createTexture(&texture[0], OUTLINE_SIZE);
	if (outline.texture == nullptr)
	{
		return -1;
	}
	m_outlines.push_back(outline);
	return (Int)m_outlines.size() - 1;
}

#if defined(BUILD_WITH_D3D9)
// The field sums particles past 1, which needs a float target that blends and filters.
static Bool Supports_Field_Format()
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
			D3DUSAGE_RENDERTARGET | D3DUSAGE_QUERY_POSTPIXELSHADER_BLENDING | D3DUSAGE_QUERY_FILTER, D3DRTYPE_TEXTURE, D3DFMT_A16B16G16R16F));
	}
	d3d->Release();
	return supported;
}
#endif

Bool W3DFluidPools::loadShaders()
{
#if defined(BUILD_WITH_D3D9)
	if (!m_loaded)
	{
		m_loaded = TRUE;
		const DX8Caps *caps = DX8Wrapper::Get_Current_Caps();
		if (caps != nullptr && caps->Get_Vertex_Shader_Major_Version() >= 3 && caps->Get_Pixel_Shader_Major_Version() >= 3 && Supports_Field_Format())
		{
			// The draws keep their fixed-function vertex format bound, so the declaration only has to be valid.
			DWORD declaration[] =
			{
				D3DVSD_STREAM(0),
				D3DVSD_REG(0, D3DVSDT_FLOAT3),
				D3DVSD_END()
			};
			if (FAILED(W3DShaderManager::LoadAndCreateD3DShader("shaders\\fluidfield.pso", nullptr, 0, false, &m_fieldShader)))
			{
				m_fieldShader = 0;
			}
			if (FAILED(W3DShaderManager::LoadAndCreateD3DShader("shaders\\fluidsurface.vso", declaration, 0, true, &m_surfaceVertexShader)))
			{
				m_surfaceVertexShader = 0;
			}
			if (FAILED(W3DShaderManager::LoadAndCreateD3DShader("shaders\\fluidsurface.pso", nullptr, 0, false, &m_surfacePixelShader)))
			{
				m_surfacePixelShader = 0;
			}
			m_ripples = createRipples();
			const UnsignedInt white = 0xffffffffu;
			m_white = W3DNoiseTexture::createTexture(&white, 1);
		}
	}
	return m_fieldShader != 0 && m_surfaceVertexShader != 0 && m_surfacePixelShader != 0 && m_ripples != nullptr && m_white != nullptr;
#else
	return FALSE;
#endif
}

Bool W3DFluidPools::takes(ParticleSystem &system)
{
	const ParticleSystemInfo::ParticleShaderType shaderType = system.getShaderType();
	return system.getTemplate()->getFluidShader() != FLUID_SHADER_NO && system.isUsingParticles() && system.isFieldParticle() &&
		(shaderType == ParticleSystemInfo::ADDITIVE || shaderType == ParticleSystemInfo::ALPHA) && !system.getParticleTypeName().isEmpty() &&
		FluidShaderMode != 0 && TheGlobalData->m_useFluidShaders && TheW3DSoftParticles != nullptr && loadShaders();
}

Bool W3DFluidPools::add(ParticleSystem &system, TextureClass *texture)
{
	const Real peak = system.getPeakColor();
	if (texture == nullptr || peak <= 0.0f || TheTerrainRenderObject == nullptr)
	{
		return FALSE;
	}
	const Bool usesAlpha = system.getShaderType() == ParticleSystemInfo::ALPHA;
	const Int outline = findOutline(system.getParticleTypeName(), *texture, usesAlpha);
	if (outline < 0)
	{
		return FALSE;
	}

	const Int first = (Int)m_particles.size();
	for (Particle *p = system.getFirstParticle(); p; p = p->m_systemNext)
	{
		if (p->isCulled())
		{
			continue;
		}
		const RGBColor *color = p->getColor();
		const Real brightness = max(color->red, max(color->green, color->blue));
		Real share = min(brightness / peak, 1.0f);
		if (usesAlpha)
		{
			share *= clamp(0.0f, p->getAlpha(), 1.0f);
		}
		if (share < 0.004f)
		{
			continue;
		}

		const Coord3D *pos = p->getPosition();
		if (!system.shouldConformToTerrain() && (Int)m_particles.size() == first &&
			pos->z - TheTerrainRenderObject->getHeightMapHeight(pos->x, pos->y, nullptr) > MAX_HEIGHT_OVER_TERRAIN)
		{
			return FALSE;
		}
		PoolParticle particle;
		particle.pos.Set(pos->x, pos->y, pos->z);
		particle.color.Set(color->red / brightness, color->green / brightness, color->blue / brightness, share);
		particle.size = p->getSize();
		particle.angle = (UnsignedByte)(p->getAngle() * 255.0f / (2.0f * PI));
		m_particles.push_back(particle);
	}
	const Int count = (Int)m_particles.size() - first;
	if (count == 0)
	{
		return TRUE;
	}

	// The colour's length carries the strength of the specks, since only its hue colours the liquid.
	const Real strength = min(peak / FULL_SPECK_COLOR, 1.0f) / MAX_SPECK_GAIN;
	for (Int i = 0; i < count; i++)
	{
		Vector4 &color = m_particles[first + i].color;
		color.Set(color.X * strength, color.Y * strength, color.Z * strength, color.W);
	}

	// An emitter stacks anything from one to dozens of fading particles on a spot. They share out one pool's depth between them.
	if (count <= MAX_OVERLAP_PARTICLES)
	{
		Real stacked[MAX_OVERLAP_PARTICLES];
		Real squares[MAX_OVERLAP_PARTICLES];
		for (Int i = 0; i < count; i++)
		{
			const PoolParticle &own = m_particles[first + i];
			stacked[i] = 0.0f;
			squares[i] = 0.0f;
			for (Int j = 0; j < count; j++)
			{
				const PoolParticle &other = m_particles[first + j];
				const Real dx = other.pos.X - own.pos.X;
				const Real dy = other.pos.Y - own.pos.Y;
				const Real apart = sqrtf(dx * dx + dy * dy) / max(own.size, 0.01f);
				const Real share = other.color.W * max(1.0f - apart, 0.0f) * min(other.size / max(own.size, 0.01f), 1.0f);
				stacked[i] += share;
				squares[i] += share * share;
			}
		}
		for (Int i = 0; i < count; i++)
		{
			const Real total = max(stacked[i], 0.001f);
			const Real gain = clamp(1.0f, total / sqrtf(max(squares[i], 0.000001f)), MAX_SPECK_GAIN);
			Vector4 &color = m_particles[first + i].color;
			color.Set(color.X * gain, color.Y * gain, color.Z * gain, color.W * min(total / FULL_SHARE, 1.0f) / total);
		}
	}

	Group group;
	group.radiation = system.getTemplate()->getFluidShader() == FLUID_SHADER_RADIATION;
	system.getTemplate()->resolveFluidTuning(group.tuning);
	size_t index = 0;
	while (index < m_groups.size() && (m_groups[index].radiation != group.radiation ||
		memcmp(&m_groups[index].tuning, &group.tuning, sizeof(group.tuning)) != 0))
	{
		index++;
	}
	if (index == m_groups.size())
	{
		m_groups.push_back(group);
	}

	System entry;
	entry.texture = texture;
	entry.outline = outline;
	entry.group = (Int)index;
	entry.first = first;
	entry.count = count;
	m_systems.push_back(entry);
	return TRUE;
}

Bool W3DFluidPools::acquireField(UnsignedInt width, UnsignedInt height)
{
#if defined(BUILD_WITH_D3D9)
	if (m_field != nullptr)
	{
		D3DSURFACE_DESC desc;
		m_field->GetLevelDesc(0, &desc);
		if (desc.Width == width && desc.Height == height)
		{
			return TRUE;
		}
		releaseField();
	}

	if (FAILED(DX8Wrapper::_Get_D3D_Device8()->CreateTexture(width, height, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A16B16G16R16F, D3DPOOL_DEFAULT, &m_field, nullptr)) ||
		FAILED(m_field->GetSurfaceLevel(0, &m_fieldSurface)))
	{
		releaseField();
		return FALSE;
	}
	VramTrackerClass::Set_Label(m_field, "fluid field");
	return TRUE;
#else
	return FALSE;
#endif
}

void W3DFluidPools::releaseField()
{
	if (m_fieldSurface != nullptr)
	{
		m_fieldSurface->Release();
		m_fieldSurface = nullptr;
	}
	if (m_field != nullptr)
	{
		m_field->Release();
		m_field = nullptr;
	}
}

Bool W3DFluidPools::render(RenderInfoClass &rinfo, W3DTerrainParticles &terrainParticles, const AABoxClass &visible)
{
	Bool drawn = FALSE;
#if defined(BUILD_WITH_D3D9)
	if (!m_systems.empty())
	{
		IDirect3DDevice8 *device = DX8Wrapper::_Get_D3D_Device8();
		IDirect3DSurface8 *target = nullptr;
		IDirect3DSurface8 *depth = nullptr;
		m_scene = TheW3DSoftParticles->copyScene();
		if (m_scene != nullptr && SUCCEEDED(device->GetRenderTarget(0, &target)) && SUCCEEDED(device->GetDepthStencilSurface(&depth)))
		{
			// Supersampling would only blur the field's own detail, which is as fine as the screen.
			D3DSURFACE_DESC desc;
			target->GetDesc(&desc);
			const Real scale = max(DX8Wrapper::Get_Super_Sampling(), 1.0f);
			if (acquireField((UnsignedInt)(desc.Width / scale), (UnsignedInt)(desc.Height / scale)))
			{
				rinfo.Camera.Apply();

				// Apply defers the view to the next state flush, so it is read from the camera, not the device.
				D3DMATRIX projection;
				m_view = To_D3DMATRIX(rinfo.Camera.Get_View_Matrix());
				DX8Wrapper::_Get_DX8_Transform(D3DTS_PROJECTION, projection);
				m_clip = m_view * projection;
				float det;
				Invert_D3DMATRIX(m_toWorld, &det, m_view);

				// Nothing restores ZENABLE, so it is put back after.
				DWORD depthTest = D3DZB_TRUE;
				device->GetRenderState(D3DRS_ZENABLE, &depthTest);

				terrainParticles.setBoundingBox(visible);
				terrainParticles.setEffects(SoftParticleHookClass::EFFECT_FLUID, nullptr);
				for (size_t group = 0; group < m_groups.size(); group++)
				{
					drawGroup((Int)group, rinfo, terrainParticles, target, depth);
				}
				terrainParticles.setEffects(0, nullptr);

				DX8Wrapper::Set_DX8_Render_State(D3DRS_ZENABLE, depthTest);
				m_draw = DRAW_NOTHING;
				m_drawGroup = nullptr;
				drawn = TRUE;
			}
		}
		if (target != nullptr)
		{
			target->Release();
		}
		if (depth != nullptr)
		{
			depth->Release();
		}
		m_scene = nullptr;
	}
#else
	(void)rinfo;
	(void)terrainParticles;
	(void)visible;
#endif
	m_groups.clear();
	m_systems.clear();
	m_particles.clear();
	return drawn;
}

void W3DFluidPools::drawGroup(Int group, RenderInfoClass &rinfo, W3DTerrainParticles &terrainParticles, IDirect3DSurface8 *target, IDirect3DSurface8 *depth)
{
#if defined(BUILD_WITH_D3D9)
	m_drawGroup = &m_groups[group];
	m_patches.clear();

	D3DVIEWPORT8 screen;
	DX8Wrapper::Get_Viewport(screen);
	D3DSURFACE_DESC targetDesc;
	target->GetDesc(&targetDesc);
	D3DSURFACE_DESC fieldDesc;
	m_fieldSurface->GetDesc(&fieldDesc);

	if (FAILED(DX8Wrapper::Set_DX8_Render_Target_Surfaces(m_fieldSurface, nullptr)))
	{
		DX8Wrapper::Set_DX8_Render_Target_Surfaces(target, depth);
		rinfo.Camera.Apply();
		return;
	}

	// The scene keeps its alpha from being written, and the field holds the depth there.
	IDirect3DDevice8 *device = DX8Wrapper::_Get_D3D_Device8();
	DWORD colorWrite = 0x0000000f;
	device->GetRenderState(D3DRS_COLORWRITEENABLE, &colorWrite);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_COLORWRITEENABLE, 0x0000000f);
	device->Clear(0, nullptr, D3DCLEAR_TARGET, 0, 1.0f, 0);

	D3DVIEWPORT8 viewport = screen;
	viewport.X = screen.X * fieldDesc.Width / targetDesc.Width;
	viewport.Y = screen.Y * fieldDesc.Height / targetDesc.Height;
	viewport.Width = screen.Width * fieldDesc.Width / targetDesc.Width;
	viewport.Height = screen.Height * fieldDesc.Height / targetDesc.Height;
	DX8Wrapper::Set_Viewport(&viewport);
	m_fieldMap = W3DShaderManager::getClipToTargetMapping((Real)fieldDesc.Width, (Real)fieldDesc.Height);

	m_draw = DRAW_FIELD;
	terrainParticles.setShader(ShaderClass::_PresetAdditiveSpriteShader);
	for (std::vector<System>::iterator system = m_systems.begin(); system != m_systems.end(); ++system)
	{
		if (system->group != group)
		{
			continue;
		}

		m_drawOutline = &m_outlines[system->outline];
		terrainParticles.setTexture(system->texture);
		for (Int start = 0; start < system->count; start += MAX_POINTS)
		{
			const Int count = min(system->count - start, (Int)MAX_POINTS);
			for (Int i = 0; i < count; i++)
			{
				const PoolParticle &particle = m_particles[system->first + start + i];
				m_posBuffer->Get_Array()[i] = particle.pos;
				m_colorBuffer->Get_Array()[i] = particle.color;
				m_sizeBuffer->Get_Array()[i] = particle.size;
				m_angleBuffer->Get_Array()[i] = particle.angle;

				TerrainParticles::CoverPatch patch;
				patch.loc = particle.pos;
				patch.size = particle.size;
				patch.orientation = particle.angle;
				m_patches.push_back(patch);
			}
			terrainParticles.setArrays(m_posBuffer.Peek(), m_colorBuffer.Peek(), m_sizeBuffer.Peek(), m_angleBuffer.Peek(), count);
			terrainParticles.render();
		}
	}

	DX8Wrapper::Set_DX8_Render_State(D3DRS_COLORWRITEENABLE, colorWrite);
	DX8Wrapper::Set_DX8_Render_Target_Surfaces(target, depth);
	rinfo.Camera.Apply();

	m_draw = DRAW_SURFACE;
	terrainParticles.setTexture(m_ripples);
	terrainParticles.renderCover(m_patches);
#else
	(void)group;
	(void)rinfo;
	(void)terrainParticles;
	(void)target;
	(void)depth;
#endif
}

Bool W3DFluidPools::bindDraw()
{
	if (m_draw == DRAW_NOTHING || m_drawGroup == nullptr)
	{
		return FALSE;
	}
	if (m_draw == DRAW_FIELD)
	{
		bindField();
	}
	else
	{
		bindSurface();
	}
	return TRUE;
}

static double Clock_Seconds()
{
	return fmod(WW3D::Get_Sync_Time() / 1000.0, CLOCK_SECONDS);
}

// FluidFlow runs the shaders' clock at up to twice the pace the rates in them are written for.
static Real Flow_Rate(const FluidShaderTuning &tuning)
{
	return max(tuning.flow, 0.0f) * 2.0f;
}

static void Bind_Stage(Int stage, IDirect3DBaseTexture8 *texture, DWORD address, DWORD mipFilter)
{
	DX8Wrapper::_Get_D3D_Device8()->SetTexture(stage, texture);
	DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_ADDRESSU, address);
	DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_ADDRESSV, address);
	DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
	DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
	DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_MIPFILTER, mipFilter);
}

void W3DFluidPools::bindField()
{
#if defined(BUILD_WITH_D3D9)
	// Cleared through the wrapper, so its record of the stages matches the device once endDraw unbinds them.
	DX8Wrapper::Set_Texture(RIPPLE_STAGE, nullptr);
	DX8Wrapper::Set_Texture(OUTLINE_STAGE, nullptr);
	DX8Wrapper::Apply_Render_State_Changes();

	const FluidShaderTuning &tuning = m_drawGroup->tuning;
	const D3DMATRIX &w = m_toWorld;
	const Vector4 worldX(w.m[0][0], w.m[1][0], w.m[2][0], w.m[3][0]);
	const Vector4 worldY(w.m[0][1], w.m[1][1], w.m[2][1], w.m[3][1]);
	const double seconds = Clock_Seconds();
	const Real flow = Flow_Rate(tuning);
	const Vector4 field((Real)fmod(seconds * (0.05 + 0.10 * flow), 1.0), (Real)(seconds * (0.25 + flow)), max(tuning.ripples, 0.0f) * 1.43f,
		m_drawGroup->radiation ? 1.0f : 0.0f);
	DX8Wrapper::Set_Pixel_Shader_Constant(0, &worldX, 1);
	DX8Wrapper::Set_Pixel_Shader_Constant(1, &worldY, 1);
	DX8Wrapper::Set_Pixel_Shader_Constant(2, &field, 1);
	const Vector4 alpha(m_drawOutline->usesAlpha ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f);
	DX8Wrapper::Set_Pixel_Shader_Constant(3, &m_drawOutline->average, 1);
	DX8Wrapper::Set_Pixel_Shader_Constant(4, &alpha, 1);

	Bind_Stage(OUTLINE_STAGE, m_drawOutline->texture->Peek_D3D_Texture(), D3DTADDRESS_CLAMP, D3DTEXF_NONE);
	Bind_Stage(RIPPLE_STAGE, m_ripples->Peek_D3D_Texture(), D3DTADDRESS_WRAP, D3DTEXF_LINEAR);
	D3DMATRIX identity;
	Set_D3DMATRIX_Identity(identity);
	DX8Wrapper::_Set_DX8_Transform((D3DTRANSFORMSTATETYPE)(D3DTS_TEXTURE0 + RIPPLE_STAGE), identity);
	DX8Wrapper::Set_DX8_Texture_Stage_State(RIPPLE_STAGE, D3DTSS_TEXCOORDINDEX, D3DTSS_TCI_CAMERASPACEPOSITION);
	DX8Wrapper::Set_DX8_Texture_Stage_State(RIPPLE_STAGE, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_COUNT3);

	DX8Wrapper::Set_DX8_Render_State(D3DRS_ALPHABLENDENABLE, TRUE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_SRCBLEND, D3DBLEND_ONE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_DESTBLEND, D3DBLEND_ONE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ALPHATESTENABLE, FALSE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_FOGENABLE, FALSE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ZENABLE, FALSE);
	DX8Wrapper::Set_Pixel_Shader(m_fieldShader);
#endif
}

void W3DFluidPools::bindSurface()
{
#if defined(BUILD_WITH_D3D9)
	// Cleared through the wrapper, so its record of the stages matches the device once endDraw unbinds them.
	for (Int stage = 0; stage <= SHROUD_STAGE; stage++)
	{
		DX8Wrapper::Set_Texture(stage, nullptr);
	}
	DX8Wrapper::Apply_Render_State_Changes();

	const FluidShaderTuning &tuning = m_drawGroup->tuning;
	const D3DMATRIX &c = m_clip;
	Vector4 columns[4];
	for (Int column = 0; column < 4; column++)
	{
		columns[column].Set(c.m[0][column], c.m[1][column], c.m[2][column], c.m[3][column]);
	}
	DX8Wrapper::Set_Vertex_Shader_Constant(0, columns, 4);

	D3DSURFACE_DESC sceneDesc;
	m_scene->GetLevelDesc(0, &sceneDesc);

	// The sun stands ahead of the camera and to its left, so the ripples glint on every map and from every side.
	const D3DMATRIX &w = m_toWorld;
	Vector3 right(w.m[0][0], w.m[0][1], 0.0f);
	right.Normalize();
	const Vector3 ahead(-right.Y, right.X, 0.0f);
	Vector3 sun = ahead * 0.42f - right * 0.46f;
	sun.Z = 0.78f;
	sun.Normalize();

	const RGBColor &ambient = TheGlobalData->m_terrainAmbient[0];
	const RGBColor &diffuse = TheGlobalData->m_terrainDiffuse[0];

	W3DShroud *shroud = (TheTerrainRenderObject != nullptr) ? TheTerrainRenderObject->getShroud() : nullptr;
	TextureClass *shroudTexture = (shroud != nullptr) ? shroud->getShroudTexture() : nullptr;
	Vector4 shroudMap(0.0f, 0.0f, 0.0f, 0.0f);
	if (shroudTexture != nullptr)
	{
		const Real cellWidth = shroud->getCellWidth();
		const Real cellHeight = shroud->getCellHeight();
		const Real scaleX = 1.0f / (cellWidth * shroud->getTextureWidth());
		const Real scaleY = 1.0f / (cellHeight * shroud->getTextureHeight());
		shroudMap.Set(scaleX, scaleY, (cellWidth - (Real)shroud->getDrawOriginX()) * scaleX, (cellHeight - (Real)shroud->getDrawOriginY()) * scaleY);
	}

	Vector4 constants[11];
	constants[0] = m_fieldMap;
	constants[1] = W3DShaderManager::getClipToTargetMapping((Real)sceneDesc.Width, (Real)sceneDesc.Height);
	constants[2].Set(c.m[0][0], c.m[0][1], c.m[0][2], c.m[0][3]);
	constants[3].Set(c.m[1][0], c.m[1][1], c.m[1][2], c.m[1][3]);
	constants[4].Set(w.m[3][0], w.m[3][1], w.m[3][2], (Real)Clock_Seconds());
	constants[5].Set(sun.X, sun.Y, sun.Z, m_drawGroup->radiation ? 1.0f : 0.0f);
	constants[6].Set(min(ambient.red + diffuse.red, 1.0f), min(ambient.green + diffuse.green, 1.0f), min(ambient.blue + diffuse.blue, 1.0f), 0.0f);
	constants[7].Set(clamp(0.0f, tuning.level, 1.0f), clamp(0.0f, tuning.murkiness, 1.0f), Flow_Rate(tuning), max(tuning.ripples, 0.0f));
	constants[8].Set(max(tuning.bubbling, 0.0f), max(tuning.foam, 0.0f), max(tuning.gloss, 0.0f), max(tuning.light, 0.0f));
	constants[9] = shroudMap;
	constants[10].Set(clamp(0.0f, tuning.particle, 1.0f), 0.0f, 0.0f, 0.0f);
	DX8Wrapper::Set_Pixel_Shader_Constant(0, constants, 11);

	Bind_Stage(0, m_field, D3DTADDRESS_CLAMP, D3DTEXF_NONE);
	Bind_Stage(RIPPLE_STAGE, m_ripples->Peek_D3D_Texture(), D3DTADDRESS_WRAP, D3DTEXF_LINEAR);
	Bind_Stage(SCENE_STAGE, m_scene, D3DTADDRESS_CLAMP, D3DTEXF_NONE);
	Bind_Stage(SHROUD_STAGE, (shroudTexture != nullptr) ? shroudTexture->Peek_D3D_Texture() : m_white->Peek_D3D_Texture(), D3DTADDRESS_CLAMP, D3DTEXF_NONE);

	DX8Wrapper::Set_DX8_Render_State(D3DRS_ALPHABLENDENABLE, TRUE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_SRCBLEND, D3DBLEND_ONE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ALPHATESTENABLE, FALSE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_FOGENABLE, FALSE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ZENABLE, D3DZB_TRUE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ZWRITEENABLE, FALSE);
	DX8Wrapper::_Get_D3D_Device8()->SetVertexShader(Peek_D3D9_Vertex_Shader(m_surfaceVertexShader));
	DX8Wrapper::Set_Pixel_Shader(m_surfacePixelShader);
#endif
}

void W3DFluidPools::endDraw()
{
#if defined(BUILD_WITH_D3D9)
	IDirect3DDevice8 *device = DX8Wrapper::_Get_D3D_Device8();
	DX8Wrapper::Set_Pixel_Shader(0);
	device->SetTexture(RIPPLE_STAGE, nullptr);
	device->SetTexture(OUTLINE_STAGE, nullptr);
	if (m_draw == DRAW_FIELD)
	{
		DX8Wrapper::Set_DX8_Texture_Stage_State(RIPPLE_STAGE, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
		DX8Wrapper::Set_DX8_Texture_Stage_State(RIPPLE_STAGE, D3DTSS_TEXCOORDINDEX, D3DTSS_TCI_PASSTHRU | RIPPLE_STAGE);
	}
	else
	{
		device->SetVertexShader(nullptr);
		device->SetTexture(0, nullptr);
		device->SetTexture(SHROUD_STAGE, nullptr);
	}

	// Blend and fog are ShaderClass state, so the next shader set restores them.
	ShaderClass::Invalidate();
#endif
}

#endif
