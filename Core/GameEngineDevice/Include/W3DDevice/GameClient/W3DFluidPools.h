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

// FILE: W3DFluidPools.h //////////////////////////////////////////////////////////////////////////

#pragma once

#include "Lib/BaseType.h"
#include "WWMath/vector3.h"
#include "WWMath/vector4.h"
#include "WWLib/ref_ptr.h"
#include "WWLib/sharebuf.h"
#include "WW3D2/dx8compat.h"
#include "GameClient/ParticleSys.h"
#include "W3DDevice/GameClient/W3DTerrainParticles.h"
#include <vector>

class RenderInfoClass;
class TextureClass;
class AABoxClass;

#if RTS_ZEROHOUR
// Draws ground particles with FluidShader as pools of liquid through fluid.hlsl. Particles that overlap make one pool,
// and systems with the same settings share their draws.
class W3DFluidPools
{
public:
	W3DFluidPools();
	~W3DFluidPools();

	static Bool isAllowed();	///< whether CONTRA_FLUIDSHADER leaves the shader on
	Bool takes(ParticleSystem &system);	///< whether the system draws as a pool, loading the shaders on first ask
	Bool add(ParticleSystem &system, TextureClass *texture);	///< takes the system's visible particles for this frame, or returns false to leave them alone
	/// Draws the frame's pools and forgets them. False leaves the systems to draw their own sprites.
	Bool render(RenderInfoClass &rinfo, W3DTerrainParticles &terrainParticles, const AABoxClass &visible);

	Bool bindDraw();	///< called by the particle hook around each of render's draws
	void endDraw();

	void ReleaseResources();	///< drops the shaders and textures before a device reset; the next draw makes them again

private:
	enum { MAX_POINTS = 512 };

	struct Group
	{
		FluidShaderTuning tuning;
		Bool radiation;
	};

	// What the field shader needs to know of a particle texture beyond the texture itself. Most of them ship without mips.
	struct Outline
	{
		AsciiString name;
		Bool usesAlpha;
		TextureClass *texture;	///< rgb = the art slightly blurred, a = the pool's shape
		Vector4 average;				///< rgb = the art's mean colour, w = its brightest channel
	};

	struct System
	{
		TextureClass *texture;
		Int outline;
		Int group;
		Int first;	///< its particles in m_particles
		Int count;
	};

	struct PoolParticle
	{
		Vector3 pos;
		Vector4 color;	///< hue with its brightest channel at 1, and its share of the liquid
		Real size;
		UnsignedByte angle;
	};

	Bool loadShaders();
	TextureClass *createRipples();
	Int findOutline(const AsciiString &name, TextureClass &source, Bool usesAlpha);	///< makes it on first ask, -1 where the art cannot be read
	Bool acquireField(UnsignedInt width, UnsignedInt height);
	void releaseField();
	void drawGroup(Int group, RenderInfoClass &rinfo, W3DTerrainParticles &terrainParticles, IDirect3DSurface8 *target, IDirect3DSurface8 *depth);
	void bindField();
	void bindSurface();

	std::vector<Group> m_groups;
	std::vector<System> m_systems;
	std::vector<Outline> m_outlines;
	std::vector<PoolParticle> m_particles;
	std::vector<TerrainParticles::CoverPatch> m_patches;

	RefCountPtr<ShareBufferClass<Vector3>/**/> m_posBuffer;
	RefCountPtr<ShareBufferClass<Vector4>/**/> m_colorBuffer;
	RefCountPtr<ShareBufferClass<Real>/**/> m_sizeBuffer;
	RefCountPtr<ShareBufferClass<UnsignedByte>/**/> m_angleBuffer;

	Bool m_loaded;
	DWORD m_fieldShader;
	DWORD m_surfaceVertexShader;
	DWORD m_surfacePixelShader;
	TextureClass *m_ripples;
	TextureClass *m_white;
	IDirect3DTexture8 *m_field;
	IDirect3DSurface8 *m_fieldSurface;
	IDirect3DTexture8 *m_scene;	///< the particle hook's copy, held only while render runs

	enum { DRAW_NOTHING, DRAW_FIELD, DRAW_SURFACE } m_draw;	///< what bindDraw binds
	const Group *m_drawGroup;
	const Outline *m_drawOutline;
	D3DMATRIX m_view;
	D3DMATRIX m_toWorld;
	D3DMATRIX m_clip;			///< world to clip space
	Vector4 m_fieldMap;		///< clip space to the field's uv
};

extern W3DFluidPools *TheW3DFluidPools;
#endif
