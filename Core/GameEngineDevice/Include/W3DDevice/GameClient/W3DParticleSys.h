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

// FILE: W3DParticleSys.h /////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////

#pragma once

#include "GameClient/ParticleSys.h"
#include "WW3D2/pointgr.h"
#include "WW3D2/streak.h"
#include "WW3D2/rinfo.h"
#include "WWLib/bittype.h"
#include <vector>

//=============================================================================
/** W3D implementation of the game display which is responsible for creating
  * all interaction with the screen and updating the display
	*/
class W3DParticleSystemManager : public ParticleSystemManager
{

public:
	W3DParticleSystemManager();
	virtual ~W3DParticleSystemManager() override;

	virtual void reset() override;

	virtual void doParticles(RenderInfoClass &rinfo) override;
	virtual void queueParticleRender() override;
	///< returns the number of particles shown on screen per frame
	virtual Int getOnScreenParticleCount() override { return m_onScreenParticleCount; }

private:
	enum DrawPass
	{
		DRAW_MAIN,
		DRAW_BLOOM,		///< additive systems again, into the bloom target
		DRAW_HAZE,		///< flame systems as heat haze, before the main pass
		DRAW_DISRUPT	///< disrupting systems as masks for the disruption shader, before the haze
	};

	void drawSystems(RenderInfoClass &rinfo, DrawPass pass);	///< draws m_drawOrder
	void drawSmudges(RenderInfoClass &rinfo);	///< draws m_smudgeSystems' particles as sprites that shift the scene behind them
	void flushSmudgeBatch(RenderInfoClass &rinfo, UnsignedInt &pointCount);
	unsigned systemEffects(ParticleSystem &system, DrawPass pass);
	Bool disrupts(ParticleSystem &system);	///< whether the disruption pass draws the system
	Bool finishedBatch(const ParticleSystem& system, const RefCountPtr<TextureClass>& texture, Bool premultiplied, unsigned effects, const void *effectData);
	void initializeBatch(const ParticleSystem& system, const RefCountPtr<TextureClass>& texture, Bool premultiplied, unsigned effects, const void *effectData);
	void flushParticleBatch(RenderInfoClass& rinfo, UnsignedInt& pointCount);

	enum { MAX_POINTS_PER_GROUP = 512 };

	/// What drawing reads of a particle in view.
	struct VisibleParticle
	{
		Vector3 pos;
		Vector4 color;										///< with the alpha in W
		Real size;
		UnsignedInt personality;
		uint8 angle;
	};

	struct DrawEntry
	{
		ParticleSystem *sys;
		const std::vector<VisibleParticle> *particles;	///< in the system's order, empty for smudges
		Real depth;												///< view space Z of the visible particles' mean, only filled when ordering back to front
		RefCountPtr<TextureClass> texture;		///< the particle texture, null for smudges
		Bool pooled;											///< the fluid pools draw it in place of the main pass
	};
	static Bool isFarther(const DrawEntry &a, const DrawEntry &b);

	struct SystemVisibility
	{
		ParticleSystem *sys;
		UnsignedInt particleCount;				///< particles in view
		Vector3 sum;											///< sum of their positions
		std::vector<VisibleParticle> particles;	///< the same particles, empty for smudges
	};

	struct SmudgeSprite
	{
		Vector3 pos;
		Real size;
		Vector4 color;	///< red and green carry the shift to the shader, and alpha the opacity
	};

	// TheSuperHackers @feature renders ground aligned particles as terrain conforming meshes
	class W3DTerrainParticles *m_terrainParticles;
	std::vector<DrawEntry> m_drawOrder;			///< visible systems in the order they draw this frame
	std::vector<SystemVisibility> m_visibility;	///< every system in list order, kept to reuse the storage
	std::vector<ParticleSystem *> m_smudgeSystems;	///< visible heat systems in list order, which is the order retail drew them in
	std::vector<SmudgeSprite> m_smudgeSprites;	///< this frame's heat sprites, kept to reuse the storage
	RefCountPtr<TextureClass> m_batchTexture;		///< the texture used as the drawing surface for batched particle draws
	RefCountPtr<TextureClass> m_smudgeTexture;	///< never read, as point groups shade only textured sprites
	PointGroupClass *m_pointGroup;							///< the point group that contains all of the particles
	StreakLineClass *m_streakLine;							///< the streak class that contains all of the streaks
	ShareBufferClass<Vector3> *m_posBuffer;			///< array of particle positions
	ShareBufferClass<Vector4> *m_RGBABuffer;		///< array of particle color and alpha
	ShareBufferClass<float> *m_sizeBuffer;			///< array of particle sizes
	ShareBufferClass<uint8> *m_angleBuffer;			///< array of particle orientations
	ShareBufferClass<Vector4> *m_uvRectBuffer;		///< array of particle rectangles in an atlas page
	AABoxClass m_currentBoundingBox;

	ParticleSystemInfo::ParticleShaderType m_batchShaderType;
	Bool m_readyToRender;											///< if true, it is OK to render
	ParticleSystemInfo::ParticleAlignmentType m_batchParticleAlignment;
	Bool m_batchPremultiplied;								///< the batch draws from an atlas page, so its shader type is only that of its first system
	unsigned m_batchEffects;									///< SoftParticleHookClass effects beyond soft fading
	const void *m_batchEffectData;						///< what the hook gets with the effects: a template with flame settings of its own, a DisruptionShaderInfo, or null
};
