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


// FILE: W3DShadow.cpp ///////////////////////////////////////////////////////////
//
// Real time shadow representations
//
// Author: Mark Wilczynski, February 2002
//
//

// USER INCLUDES //////////////////////////////////////////////////////////////
#include "WWLib/always.h"
#include <vector>
#include "WWLib/WBParallel.h"
#include "GameClient/View.h"
#include "WW3D2/camera.h"
#include "WW3D2/light.h"
#include "WW3D2/dx8instancing.h"
#include "WW3D2/dx8renderer.h"
#include "WW3D2/dx8wrapper.h"
#include "WW3D2/hlod.h"
#include "WW3D2/mesh.h"
#include "WW3D2/meshmdl.h"
#include "W3DDevice/GameClient/HeightMap.h"
#include "Common/GlobalData.h"
#include "W3DDevice/GameClient/W3DVolumetricShadow.h"
#include "W3DDevice/GameClient/W3DProjectedShadow.h"
#include "W3DDevice/GameClient/W3DShadow.h"
#include "WW3D2/statistics.h"
#include "Common/Debug.h"
#include "Common/PerfTimer.h"
#include "GameClient/Drawable.h"
#include "GameClient/DrawableInfo.h"
#include "W3DDevice/GameClient/W3DShadowMap.h"

#define SUN_DISTANCE_FROM_GROUND	10000.0f	//distance of sun (our only light source).

// Global Variables and Functions /////////////////////////////////////////////
W3DShadowManager *TheW3DShadowManager=nullptr;
const FrustumClass *shadowCameraFrustum;

Vector3 LightPosWorld[ MAX_SHADOW_LIGHTS ] =
{

	Vector3( 94.0161f, 50.499f, 200.0f)
};

void PrepareShadows()
{
	if (TheW3DProjectedShadowManager)
		TheW3DProjectedShadowManager->prepareShadows();
}

//DECLARE_PERF_TIMER(shadowsRender)
void DoShadows(RenderInfoClass & rinfo, Bool stencilPass)
{
	//USE_PERF_TIMER(shadowsRender)
	shadowCameraFrustum=&rinfo.Camera.Get_Frustum();
	Int projectionCount=0;

	//Projected shadows render first because they may fill the stencil buffer
	//which will be used by the shadow volumes
	if (stencilPass == FALSE  && TheW3DProjectedShadowManager)
	{
			if (TheW3DShadowManager->isShadowScene())
				projectionCount=TheW3DProjectedShadowManager->renderShadows(rinfo);
	}

	if (stencilPass == TRUE && TheW3DVolumetricShadowManager)
	{

//		TheW3DShadowManager->loadTerrainShadows();

			//This function gets called many times by the W3D renderer
			//so we use this flag to make sure shadows rendered only once per frame.
			if (TheW3DShadowManager->isShadowScene())
				TheW3DVolumetricShadowManager->renderShadows(projectionCount);
	}
	if (TheW3DShadowManager && stencilPass)	//reset so no more shadow processing this frame.
		TheW3DShadowManager->queueShadows(FALSE);

}

// Draw only the radius-decal list. Used to render radius decals AFTER the water pass so they
// appear over water (see TheGlobalData->m_radiusDecalsAboveWater).
// NOTE: does NOT gate on isShadowScene() - the stencil-shadow pass (DoShadows(...,true)) runs
// before water and resets that flag to FALSE, so it is already false by the time we get here.
void DoDecals(RenderInfoClass & rinfo)
{
	if (TheW3DProjectedShadowManager)
		TheW3DProjectedShadowManager->renderDecals(rinfo, true);	//above-water subset
}

Bool IsShadowMapActive()
{
	return TheW3DShadowMap != nullptr && TheW3DShadowMap->hasDepth();
}

static Bool isShadowMapCaster(RenderObjClass *robj, Bool shadowEnabled, W3DShadowMap::CasterStats &stats)
{
	if (!shadowEnabled || robj == nullptr)
	{
		++stats.disabled;
		return FALSE;
	}

	if (!robj->Is_Not_Hidden_At_All())
	{
		++stats.hidden;
		return FALSE;
	}

	// Same test the scene uses to hide drawables, so a unit under shroud or stealth
	// casts no shadow that would give it away.
	DrawableInfo *drawInfo = (DrawableInfo *)robj->Get_User_Data();
	if (drawInfo != nullptr && drawInfo->m_drawable != nullptr)
	{
		Drawable *draw = drawInfo->m_drawable;
		if (draw->isDrawableEffectivelyHidden() || draw->getFullyObscuredByShroud())
		{
			++stats.shrouded;
			return FALSE;
		}
	}

	if (!TheW3DShadowMap->isCasterInRange(robj->Get_Bounding_Sphere()))
	{
		++stats.outOfRange;
		return FALSE;
	}

	if (!TheW3DShadowMap->isCasterShadowInView(robj->Get_Bounding_Sphere()))
	{
		++stats.outOfView;
		return FALSE;
	}

	++stats.drawn;
	return TRUE;
}

// The bounds of an attached object update the skeleton that it hangs on, which other casters can share.
static Bool areBoundsThreadSafe(const RenderObjClass *robj)
{
	return robj->Get_Container() == nullptr &&
		(robj->Class_ID() != RenderObjClass::CLASSID_HLOD || ((const HLodClass *)robj)->Are_Bounds_Thread_Safe());
}

Int RenderShadowMapCasters(Int count, const std::function<ShadowMapCaster (Int)> &getCaster, RenderInfoClass &rinfo)
{
	if (TheW3DShadowMap == nullptr)
	{
		return 0;
	}

	struct Batch
	{
		std::vector<ShadowMapCaster> casters;
		std::vector<Bool> tested;	// false for a caster that only the main thread may test
		std::vector<DX8SolidCasterStruct> solidCasters;
		W3DShadowMap::CasterStats stats;
	};
	enum { BATCH_SIZE = 32 };
	static std::vector<Batch> batches;
	const Int batchCount = (count + BATCH_SIZE - 1) / BATCH_SIZE;
	if ((Int)batches.size() < batchCount)
	{
		batches.resize(batchCount);
	}

	const Bool solidCastersThreaded = DX8InstancingClass::Are_Solid_Casters_Threaded();
	HLodClass::Begin_Prepared_View(HLodClass::PREPARED_VIEW_SHADOW, rinfo.Camera);
	WBParallel::parallelFor(0, batchCount, [&](int begin, int end)
	{
		for (Int i = begin; i < end; ++i)
		{
			Batch &batch = batches[i];
			batch.casters.clear();
			batch.tested.clear();
			batch.solidCasters.clear();
			memset(&batch.stats, 0, sizeof(batch.stats));
			for (Int j = i * BATCH_SIZE; j < min((i + 1) * (Int)BATCH_SIZE, count); ++j)
			{
				const ShadowMapCaster caster = getCaster(j);
				if (caster.enabled && caster.object != nullptr && !areBoundsThreadSafe(caster.object))
				{
					batch.casters.push_back(caster);
					batch.tested.push_back(FALSE);
					continue;
				}
				if (!isShadowMapCaster(caster.object, caster.enabled, batch.stats))
				{
					continue;
				}
				if (caster.object->Class_ID() == RenderObjClass::CLASSID_HLOD && ((HLodClass *)caster.object)->Is_Animation_Thread_Safe() &&
					!((HLodClass *)caster.object)->Prepare_View(HLodClass::PREPARED_VIEW_SHADOW, rinfo, solidCastersThreaded ? &batch.solidCasters : nullptr))
				{
					continue;
				}
				batch.casters.push_back(caster);
				batch.tested.push_back(TRUE);
			}
		}
	}, 1);

	Int drawn = 0;
	W3DShadowMap::CasterStats &stats = TheW3DShadowMap->getCasterStats();
	for (Int i = 0; i < batchCount; ++i)
	{
		Batch &batch = batches[i];
		TheDX8MeshRenderer.Add_Solid_Casters(batch.solidCasters);
		for (size_t j = 0; j < batch.casters.size(); ++j)
		{
			const ShadowMapCaster &caster = batch.casters[j];
			if (batch.tested[j] || isShadowMapCaster(caster.object, caster.enabled, batch.stats))
			{
				caster.object->Render(rinfo);
			}
		}
		drawn += batch.stats.drawn;
		stats.disabled += batch.stats.disabled;
		stats.hidden += batch.stats.hidden;
		stats.shrouded += batch.stats.shrouded;
		stats.outOfRange += batch.stats.outOfRange;
		stats.outOfView += batch.stats.outOfView;
		stats.drawn += batch.stats.drawn;
	}
	HLodClass::End_Prepared_View(HLodClass::PREPARED_VIEW_SHADOW);
	return drawn;
}

W3DShadowManager::W3DShadowManager( void )
{
	DEBUG_ASSERTCRASH(TheW3DVolumetricShadowManager == nullptr && TheW3DProjectedShadowManager == nullptr,
		("Creating new shadow managers without deleting old ones"));

	m_shadowColor = 0x7fa0a0a0;
	m_isShadowScene = FALSE;
	m_stencilShadowMask = 0;	//all bits can be used for storing shadows.

	Vector3 lightRay(-TheGlobalData->m_terrainLightPos[0].x,
		-TheGlobalData->m_terrainLightPos[0].y, -TheGlobalData->m_terrainLightPos[0].z);
	lightRay.Normalize();

	LightPosWorld[0]=lightRay*SUN_DISTANCE_FROM_GROUND;

	TheW3DVolumetricShadowManager = NEW W3DVolumetricShadowManager;
	TheProjectedShadowManager = TheW3DProjectedShadowManager = NEW W3DProjectedShadowManager;
}

W3DShadowManager::~W3DShadowManager()
{
	delete TheW3DVolumetricShadowManager;
	TheW3DVolumetricShadowManager = nullptr;
	delete TheW3DProjectedShadowManager;
	TheProjectedShadowManager = TheW3DProjectedShadowManager = nullptr;
}

/** Do one-time initilalization of shadow systems that need to be
active for full duration of game*/
Bool W3DShadowManager::init()
{
	Bool result=TRUE;

	if	(TheW3DVolumetricShadowManager && TheW3DVolumetricShadowManager->init())
	{
		if (TheW3DVolumetricShadowManager->ReAcquireResources())
			result = TRUE;
	}
	if ( TheW3DProjectedShadowManager && TheW3DProjectedShadowManager->init())
	{
		if (TheW3DProjectedShadowManager->ReAcquireResources())
			result = TRUE;
	}

	return result;
}

/** Do per-map reset.  This frees up shadows from all objects since
they may not exist on the next map*/
void W3DShadowManager::Reset()
{

	if (TheW3DVolumetricShadowManager)
		TheW3DVolumetricShadowManager->reset();
	if (TheW3DProjectedShadowManager)
		TheW3DProjectedShadowManager->reset();
}

Bool W3DShadowManager::ReAcquireResources()
{
	Bool result = TRUE;

	if (TheW3DVolumetricShadowManager && !TheW3DVolumetricShadowManager->ReAcquireResources())
		result = FALSE;
	if (TheW3DProjectedShadowManager && !TheW3DProjectedShadowManager->ReAcquireResources())
		result = FALSE;

	return result;
}

void W3DShadowManager::ReleaseResources()
{
	if (TheW3DVolumetricShadowManager)
		TheW3DVolumetricShadowManager->ReleaseResources();
	if (TheW3DProjectedShadowManager)
		TheW3DProjectedShadowManager->ReleaseResources();
}

Shadow *W3DShadowManager::addShadow( RenderObjClass *robj, Shadow::ShadowTypeInfo *shadowInfo, Drawable *draw)
{
	ShadowType type = SHADOW_VOLUME;

	if (shadowInfo)
		type = shadowInfo->m_type;

	switch(type)
	{
		case	SHADOW_VOLUME:
			if (TheW3DVolumetricShadowManager)
				return (Shadow *)TheW3DVolumetricShadowManager->addShadow(robj, shadowInfo, draw);
			break;
		case	SHADOW_PROJECTION:
		case	SHADOW_DECAL:
			if (TheW3DProjectedShadowManager)
				return (Shadow *)TheW3DProjectedShadowManager->addShadow(robj, shadowInfo, draw);
			break;
		default:
			return nullptr;
	}

	return nullptr;
}

void W3DShadowManager::removeShadow(Shadow *shadow)
{
	shadow->release();
}

void W3DShadowManager::removeAllShadows()
{
	if (TheW3DVolumetricShadowManager)
		TheW3DVolumetricShadowManager->removeAllShadows();
	if (TheW3DProjectedShadowManager)
		TheW3DProjectedShadowManager->removeAllShadows();
}

/**Force update of all shadows even when light source and object have not moved*/
void W3DShadowManager::invalidateCachedLightPositions()
{
	if (TheW3DVolumetricShadowManager)
		TheW3DVolumetricShadowManager->invalidateCachedLightPositions();
	if (TheW3DProjectedShadowManager)
		TheW3DProjectedShadowManager->invalidateCachedLightPositions();
}

Vector3 &W3DShadowManager::getLightPosWorld(Int lightIndex)
{
	return LightPosWorld[lightIndex];
}

void W3DShadowManager::setLightPosition(Int lightIndex, Real x, Real y, Real z)
{
	if (lightIndex != 0)
		return;	///@todo: Add support for multiple lights

	LightPosWorld[lightIndex]=Vector3(x,y,z);
}

void W3DShadowManager::setLightDirection(const Vector3 &toLight)
{
	setLightPosition(0, toLight.X * SUN_DISTANCE_FROM_GROUND, toLight.Y * SUN_DISTANCE_FROM_GROUND, toLight.Z * SUN_DISTANCE_FROM_GROUND);
}

void W3DShadowManager::setTimeOfDay(TimeOfDay tod)
{
	//Ray to light source
	const GlobalData::TerrainLighting *ol=&TheGlobalData->m_terrainObjectsLighting[tod][0];

	Vector3 lightRay(-ol->lightPos.x,-ol->lightPos.y,-ol->lightPos.z);

	lightRay.Normalize();

	setLightDirection(lightRay);
}
