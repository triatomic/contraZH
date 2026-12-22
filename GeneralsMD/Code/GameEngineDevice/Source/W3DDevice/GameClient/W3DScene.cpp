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

// FILE: W3DScene.cpp /////////////////////////////////////////////////////////
//
// Scene manger for display using W3DDispaly.  A scene manager can customize
// the rendering process, culling, material passes ...
//
// Author: Colin Day, April 2001
//
///////////////////////////////////////////////////////////////////////////////

// SYSTEM INCLUDES ////////////////////////////////////////////////////////////
#include <stdlib.h>
#include <algorithm>
#include <vector>

// USER INCLUDES //////////////////////////////////////////////////////////////
#include "Common/GameUtility.h"
#include "Common/GlobalData.h"
#include "Common/PerfTimer.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "GameLogic/Object.h"
#include "GameLogic/GameLogic.h"
#include "GameClient/Drawable.h"
#include "GameClient/ParticleSys.h"
#include "GameClient/Color.h"
#include "GameClient/View.h"
#include "GameClient/GlobalLightingModifier.h"
#include "W3DDevice/GameClient/HeightMap.h"
#include "W3DDevice/GameClient/W3DScene.h"
#include "W3DDevice/GameClient/W3DDynamicLight.h"
#include "W3DDevice/GameClient/W3DShadow.h"
#include "W3DDevice/GameClient/W3DShadowMap.h"
#include "W3DDevice/GameClient/W3DShaderManager.h"
#include "W3DDevice/GameClient/W3DStatusCircle.h"
#include "W3DDevice/GameClient/W3DCustomScene.h"
#include "W3DDevice/GameClient/W3DShroud.h"
#include "W3DDevice/GameClient/W3DAmbientOcclusion.h"
#include "W3DDevice/GameClient/W3DDeferredLights.h"
#include "W3DDevice/GameClient/W3DGpuLights.h"
#include "W3DDevice/GameClient/W3DLaserGlow.h"
#include "W3DDevice/GameClient/W3DPlanarMirror.h"
#include "W3DDevice/GameClient/W3DWater.h"
#include "WW3D2/camera.h"
#include "WW3D2/dx8renderer.h"
#include "WW3D2/dx8instancing.h"
#include "WW3D2/dx8skinning.h"
#include "WW3D2/statistics.h"
#include "WW3D2/sortingrenderer.h"
#include "WW3D2/dx8wrapper.h"
#include "WW3D2/Renderer.h"
#include "WW3D2/light.h"
#include "WW3D2/matpass.h"
#include "WW3D2/shader.h"
#include "WW3D2/dx8caps.h"
#include "WW3D2/colorspace.h"
#include "WW3D2/assetmgr.h"
#include "WW3D2/hlod.h"
#include "WW3D2/mapper.h"
#include "WW3D2/texture.h"
#include "WW3D2/vertmaterial.h"
#include "WWLib/WBParallel.h"
#if defined(GENONLINE)
#include "GameNetwork/GenOnline/GenOnlineInit.h"
#endif

#include "WW3D2/shdlib.h"

///////////////////////////////////////////////////////////////////////////////
// DEFINITIONS ////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////
///@todo: Remove these globals since we no longer need W3D to call them for us.
extern void PrepareShadows();
extern void DoTrees(RenderInfoClass & rinfo);
extern void DoShadows(RenderInfoClass & rinfo, Bool stencilPass);
extern void DoDecals(RenderInfoClass & rinfo);
extern void DoParticles(RenderInfoClass & rinfo);

// No texturing, no zbuffer reading/writing, primary gradient, no
// blending, no fogging - mostly for use in solid-colored opaque objects.
#define SC_PLAYER_COLOR ( SHADE_CNST(ShaderClass::PASS_ALWAYS, ShaderClass::DEPTH_WRITE_DISABLE, ShaderClass::COLOR_WRITE_ENABLE, \
	ShaderClass::SRCBLEND_ONE, ShaderClass::DSTBLEND_ZERO, ShaderClass::FOG_DISABLE, ShaderClass::GRADIENT_MODULATE, ShaderClass::SECONDARY_GRADIENT_DISABLE, \
	ShaderClass::TEXTURING_DISABLE, ShaderClass::ALPHATEST_DISABLE, ShaderClass::CULL_MODE_ENABLE, \
	ShaderClass::DETAILCOLOR_DISABLE, ShaderClass::DETAILALPHA_DISABLE) )
static ShaderClass PlayerColorShader(SC_PLAYER_COLOR);

//=============================================================================
// RTS3DScene::RTS3DScene
//=============================================================================
/** */
//=============================================================================
RTS3DScene::RTS3DScene()
{
	setName("RTS3DScene");
	m_drawTerrainOnly = false;
	m_numGlobalLights=0;
	Int i=0;
	for (; i<LightEnvironmentClass::MAX_LIGHTS; i++)
	{
		m_globalLight[i]=nullptr;
		m_infantryLight[i]=NEW_REF( LightClass, (LightClass::DIRECTIONAL) );
	}

	m_scratchLight = NEW_REF( LightClass, (LightClass::DIRECTIONAL) );
//	REF_PTR_SET(m_globalLight[lightIndex], pLight);

#if ENABLE_CONFIGURABLE_SHROUD
	if (TheGlobalData->m_shroudOn)
		m_shroudMaterialPass = NEW_REF(W3DShroudMaterialPassClass,());
	else
		m_shroudMaterialPass = nullptr;
#else
	m_shroudMaterialPass = NEW_REF(W3DShroudMaterialPassClass,());
#endif

	m_maskMaterialPass = NEW_REF(W3DMaskMaterialPassClass,());
	m_customPassMode = SCENE_PASS_DEFAULT;
	m_planarMirrorPass = FALSE;
	m_planarMirrorZ = 0.0f;
	m_planarMirrorRegion.zero();

	m_heatVisionMaterialPass = NEW_REF(MaterialPassClass,());
	m_heatVisionOnlyPass = NEW_REF(MaterialPassClass,());
	VertexMaterialClass *heatVisionMtl = NEW_REF(VertexMaterialClass,());
	heatVisionMtl->Set_Lighting(true);
	heatVisionMtl->Set_Ambient(0,0,0);
	heatVisionMtl->Set_Diffuse(0.02f,0.01f,0.00f);
	heatVisionMtl->Set_Emissive(0.5f,0.2f,0.0f);
	m_heatVisionMaterialPass->Set_Material(heatVisionMtl);
	ShaderClass heatVisionShader=ShaderClass::_PresetAdditiveSolidShader;
	heatVisionShader.Set_Depth_Compare(ShaderClass::PASS_EQUAL);
	m_heatVisionMaterialPass->Set_Shader(heatVisionShader);
	heatVisionMtl->Release_Ref();
	heatVisionShader.Set_Depth_Compare(ShaderClass::PASS_LEQUAL);
	heatVisionShader.Set_Depth_Mask(ShaderClass::DEPTH_WRITE_DISABLE);
	m_heatVisionOnlyPass->Set_Material(heatVisionMtl);
	m_heatVisionOnlyPass->Set_Shader(heatVisionShader);

	// Built lazily: the asset manager does not exist yet when the scene is constructed.
	m_jammingOverlayPass = nullptr;
	m_jammingOverlayPassChecked = FALSE;
	m_frozenOverlayPass = nullptr;
	m_frozenOverlayPassChecked = FALSE;


//	VertexMaterialClass *frenzyMtl = NEW_REF(VertexMaterialClass,());
//	frenzyMtl->Set_Lighting(TRUE);
//	frenzyMtl->Set_Ambient(  0, 0, 0 );
//	frenzyMtl->Set_Diffuse(  1.0f, 0.0f, 0.0f );
//	frenzyMtl->Set_Emissive( 1.0f, 0.0f, 0.0f );
//	m_frenzyMaterialPass = NEW_REF(MaterialPassClass,());
//	m_frenzyMaterialPass->Set_Material(frenzyMtl);
//	frenzyMtl->Release_Ref();
//	ShaderClass frenzyShader=ShaderClass::_PresetMultiplicativeShader;
//	frenzyShader.Set_Depth_Compare(ShaderClass::PASS_EQUAL);
//	frenzyShader.Set_Depth_Mask(ShaderClass::DEPTH_WRITE_DISABLE);
//	m_frenzyMaterialPass->Set_Shader(frenzyShader);


	//Allocate memory to hold queue of visible render objects that need to be drawn last
	//because they are forced translucent.
	m_translucentObjectsCount = 0;
	if (TheGlobalData->m_maxVisibleTranslucentObjects > 0)
		m_translucentObjectsBuffer = NEW RenderObjClass* [TheGlobalData->m_maxVisibleTranslucentObjects];
	else
		m_translucentObjectsBuffer = nullptr;

	m_numPotentialOccluders=0;
	m_numPotentialOccludees=0;
	m_numNonOccluderOrOccludee=0;
	m_occludedObjectsCount=0;

	if (TheGlobalData->m_maxVisibleOccluderObjects > 0)
		m_potentialOccluders = NEW RenderObjClass* [TheGlobalData->m_maxVisibleOccluderObjects];
	else
		m_potentialOccluders = nullptr;

	if (TheGlobalData->m_maxVisibleOccludeeObjects > 0)
		m_potentialOccludees = NEW RenderObjClass* [TheGlobalData->m_maxVisibleOccludeeObjects];
	else
		m_potentialOccludees = nullptr;

	if (TheGlobalData->m_maxVisibleNonOccluderOrOccludeeObjects > 0)
		m_nonOccludersOrOccludees = NEW RenderObjClass* [TheGlobalData->m_maxVisibleNonOccluderOrOccludeeObjects];
	else
		m_nonOccludersOrOccludees = nullptr;

	//Modify the shader to make occlusion transparent
	ShaderClass shader = PlayerColorShader;
	shader.Set_Src_Blend_Func(ShaderClass::SRCBLEND_SRC_ALPHA);
	shader.Set_Dst_Blend_Func(ShaderClass::DSTBLEND_ONE_MINUS_SRC_ALPHA);

#ifdef USE_NON_STENCIL_OCCLUSION
	for (i=0; i<MAX_PLAYER_COUNT; i++)
	{
		m_occludedMaterialPass[i]=NEW_REF(MaterialPassClass,());
		VertexMaterialClass * vmtl = NEW_REF(VertexMaterialClass,());
		vmtl->Set_Lighting(true);
		vmtl->Set_Ambient(0,0,0);	//we're only using emissive so kill all other lights.
		vmtl->Set_Diffuse(0,0,0);
		m_occludedMaterialPass[i]->Set_Material(vmtl);
		m_occludedMaterialPass[i]->Set_Shader(shader);
		vmtl->Release_Ref();	//material pass is holding the pointer so release ref.
	}
#else
	for (i=0; i<MAX_PLAYER_COUNT; i++)
		m_occludedMaterialPass[i]=nullptr;
#endif

}

//=============================================================================
// RTS3DScene::~RTS3DScene
//=============================================================================
/** */
//=============================================================================
RTS3DScene::~RTS3DScene()
{
	Int i=0;
	for (; i<LightEnvironmentClass::MAX_LIGHTS; i++)
	{
		REF_PTR_RELEASE(m_globalLight[i]);
		REF_PTR_RELEASE(m_infantryLight[i]);
	}

	REF_PTR_RELEASE(m_scratchLight);

	REF_PTR_RELEASE(m_shroudMaterialPass);

	REF_PTR_RELEASE(m_maskMaterialPass);

	REF_PTR_RELEASE(m_heatVisionMaterialPass);

	REF_PTR_RELEASE(m_heatVisionOnlyPass);

	REF_PTR_RELEASE(m_jammingOverlayPass);
	REF_PTR_RELEASE(m_frozenOverlayPass);

	delete [] m_translucentObjectsBuffer;
	delete [] m_nonOccludersOrOccludees;
	delete [] m_potentialOccludees;
	delete [] m_potentialOccluders;

	for (i=0; i<MAX_PLAYER_COUNT; i++)
	{
		REF_PTR_RELEASE(m_occludedMaterialPass[i]);
	}
}


void	RTS3DScene::setGlobalLight(LightClass *pLight, Int lightIndex)
{
	if (m_numGlobalLights < (lightIndex+1))
		m_numGlobalLights=(lightIndex+1);
	REF_PTR_SET(m_globalLight[lightIndex], pLight);
}

/**Find all objects which need to be drawn in a special way because they are occluded by other
objects.
@todo:  Need some kind of scene subdivision or find way to use Partition manger to speed up the ray
intersection tests.  Maybe truncate the ray to terrain length before using it?
*/
void RTS3DScene::flagOccludedObjects(CameraClass * camera)
{
	Vector3 camPosition=camera->Get_Position();

	//Find which objects are actually occluded
	RenderObjClass **occludee=m_potentialOccludees;
	LineSegClass lineseg;
	CastResultStruct result;
	Bool hit=FALSE;
	Vector3 newEndPoint;
	result.ComputeContactPoint=false;
	RayCollisionTestClass raytest(lineseg,&result,COLL_TYPE_ALL,false,false);
	raytest.CollisionType=COLL_TYPE_ALL;

	m_occludedObjectsCount=0;

	for (Int i=0; i<m_numPotentialOccludees; i++,occludee++)
	{
		raytest.Ray.Set(camPosition,(*occludee)->Get_Position());

		RenderObjClass **occluder=m_potentialOccluders;

		//Check this object against all other possible blocking objects
		for (Int j=0; j<m_numPotentialOccluders; j++,occluder++)
		{
			// Do a quick ray-sphere test (Graphics Gems I,  p388)
			RenderObjClass *robj=*occluder;

			const SphereClass *sphere = &robj->Get_Bounding_Sphere();

			// make a vector from the ray origin to the sphere center
			Vector3 sphere_vector(sphere->Center - raytest.Ray.Get_P0());

			// get the dot product between the sphere_vector and the ray vector
			Real Alpha = Vector3::Dot_Product(sphere_vector, raytest.Ray.Get_Dir());

			Real Beta = sphere->Radius * sphere->Radius - (Vector3::Dot_Product(sphere_vector, sphere_vector) - Alpha * Alpha);

			if(Beta < 0.0f)
				continue;	//no intersection

			//Do a more accurate test against object geometry
			if (robj->Cast_Ray(raytest))
			{
				//Found an object closer than last closest object
				//Adjust our results and refine search
				raytest.CollidedRenderObj = robj;
				hit=TRUE;
				//reset the result space for next test
				result.StartBad = false;
				result.Fraction = 1.0f;
				break;
			}
		}
		if (hit)
		{
			//occludee was blocked by something so flag it for custom rendering
			DrawableInfo *drawInfo=(DrawableInfo *)(*occludee)->Get_User_Data();
			drawInfo->m_flags |= DrawableInfo::ERF_IS_OCCLUDED;
			m_potentialOccludees[m_occludedObjectsCount++] = *occludee;
		}
	}
}

//=============================================================================
// RTS3DScene::castRay
//=============================================================================
/** Does a ray intersection test against objects in our scene.
	By default, it only tests objects determined to be visible to the user.
	Setting testAll forces it to test all objects in the scene.
	CollisionType is used as a mask to ignore certain types of objects.
 */
//=============================================================================
Bool RTS3DScene::castRay(RayCollisionTestClass & raytest, Bool testAll, Int collisionType)
{
// this shouldn't be necessary here, and would be an undesirable performance hit.
// if you ever add or modify code here, it MIGHT become necessary... so do so with caution. (srj)
//#ifdef DIRTY_CONDITION_FLAGS
//	StDrawableDirtyStuffLocker lockDirtyStuff;
//#endif

	//temporary results for each object tested
	CastResultStruct result;
	RayCollisionTestClass tempRayTest(raytest.Ray,&result);
	Vector3 newEndPoint;
	Bool hit=FALSE;

	tempRayTest.CollisionType = COLL_TYPE_ALL;
	//check if a mesh is translucent before colliding with it. Skips headlights, etc.
	tempRayTest.CheckTranslucent = true;

	RefRenderObjListIterator it(&RenderList);

	// select the first object
	it.First();

	while (!it.Is_Done())
	{
		// get the render object
		RenderObjClass * robj = it.Peek_Obj();
		it.Next();

		// only intersect if it was visible or if we must test all
		if(robj->Get_Collision_Type() & collisionType && (testAll || robj->Is_Really_Visible()))
		{
			// Do a quick ray-sphere test (Graphics Gems I,  p388)
			const SphereClass *sphere = &robj->Get_Bounding_Sphere();

			// make a vector from the ray origin to the sphere center
			Vector3 sphere_vector(sphere->Center - tempRayTest.Ray.Get_P0());

			// get the dot product between the sphere_vector and the ray vector
			Real Alpha = Vector3::Dot_Product(sphere_vector, tempRayTest.Ray.Get_Dir());

			Real Beta = sphere->Radius * sphere->Radius - (Vector3::Dot_Product(sphere_vector, sphere_vector) - Alpha * Alpha);

			if(Beta < 0.0f)
				continue;	//no intersection

			//Do a more accurate test against object geometry
			if (robj->Cast_Ray(tempRayTest))
			{
				//Found an object closer than last closest object
				//Adjust our results and refine search
				raytest.CollidedRenderObj = robj;
				hit=TRUE;
				//Refine search by making ray shorter
				tempRayTest.Ray.Compute_Point(tempRayTest.Result->Fraction,&newEndPoint);
				tempRayTest.Ray.Set(raytest.Ray.Get_P0(),newEndPoint);
				//intersection point is at the end of shortened ray, so adjust fraction to 1.0
				tempRayTest.Result->Fraction=1.0f;
			}
		}
	}

	//Store results of ray intersection test including a clipped ray that ends on object.
	raytest.Ray=tempRayTest.Ray;
	return hit;
}

//=============================================================================
// RTS3DScene::Visibility_Check
//=============================================================================
/** Custom visibility check method for the RTS3DScene, we can put optimized
  * culling methods in here */
//=============================================================================
void RTS3DScene::Visibility_Check(CameraClass * camera)
{
#ifdef DIRTY_CONDITION_FLAGS
	StDrawableDirtyStuffLocker lockDirtyStuff;
#endif

	RefRenderObjListIterator it(&RenderList);
	DrawableInfo *drawInfo = nullptr;
	Drawable	*draw = nullptr;
	RenderObjClass * robj;

	m_numPotentialOccluders=0;
	m_numPotentialOccludees=0;
	m_translucentObjectsCount=0;
	m_numNonOccluderOrOccludee=0;

	Int currentFrame = TheGameLogic ? TheGameLogic->getFrame() : 0;
	if (currentFrame <= TheGlobalData->m_defaultOcclusionDelay)
		currentFrame = TheGlobalData->m_defaultOcclusionDelay+1;	//make sure occlusion is enabled when game starts (frame 0).

	if (m_planarMirrorPass)
	{
		for (it.First(); !it.Is_Done(); it.Next()) {

			robj = it.Peek_Obj();

			if (robj->Is_Force_Visible()) {
				robj->Set_Visible(true);
				continue;
			}

			const SphereClass &sphere = robj->Get_Bounding_Sphere();
			Bool isVisible = !robj->Is_Hidden() && sphere.Center.Z + sphere.Radius > m_planarMirrorZ && !camera->Cull_Sphere(sphere) &&
				(TheWaterRenderObj == nullptr || TheWaterRenderObj->canReflectOnWater(sphere, camera->Get_Position()));

			drawInfo = (DrawableInfo *)robj->Get_User_Data();
			if (drawInfo && (draw=drawInfo->m_drawable) != nullptr)
			{
				// The main pass flags occluders for delayed drawing, which this pass never does.
				drawInfo->m_flags = DrawableInfo::ERF_IS_NORMAL;
				if (isVisible && (draw->isDrawableEffectivelyHidden() || draw->getFullyObscuredByShroud() || !m_planarMirrorRegion.containsWithin(draw->getPosition()->asCoord2D())))
				{
					isVisible = FALSE;
				}
				if (isVisible && draw->getEffectiveOpacity() != 1.0f && m_translucentObjectsCount < TheGlobalData->m_maxVisibleTranslucentObjects)
				{
					drawInfo->m_flags |= DrawableInfo::ERF_IS_TRANSLUCENT;
					m_translucentObjectsBuffer[m_translucentObjectsCount++] = robj;
				}
			}
			robj->Set_Visible(isVisible);
		}
	}
	else if (ShaderClass::Is_Backface_Culling_Inverted())
	{
		//we are rendering reflections
		///@todo: Have better flag to detect reflection pass

		// Loop over all top-level RenderObjects in this scene. If the bounding sphere is not in front
		// of all the frustum planes, it is invisible.
		for (it.First(); !it.Is_Done(); it.Next()) {

			robj = it.Peek_Obj();

			draw=nullptr;
			drawInfo = (DrawableInfo *)robj->Get_User_Data();
			if (drawInfo)
				draw=drawInfo->m_drawable;

			if( draw )
			{
				if (robj->Is_Force_Visible()) {
					robj->Set_Visible(true);
				} else {
					robj->Set_Visible(draw->getDrawsInMirror() && !camera->Cull_Sphere(robj->Get_Bounding_Sphere()));
				}
			}
			else
			{
				//perform normal culling on non-drawables
				if (robj->Is_Force_Visible()) {
					robj->Set_Visible(true);
				} else {
					robj->Set_Visible(!camera->Cull_Sphere(robj->Get_Bounding_Sphere()));
				}
			}
		}
	}
	else
	{

		// Loop over all top-level RenderObjects in this scene. If the bounding sphere is not in front
		// of all the frustum planes, it is invisible.
		for (it.First(); !it.Is_Done(); it.Next()) {

			robj = it.Peek_Obj();

			if (robj->Is_Force_Visible()) {
				robj->Set_Visible(true);
			} else if (robj->Is_Hidden()) {
				robj->Set_Visible(false);
			} else {

				bool isVisible=!camera->Cull_Sphere(robj->Get_Bounding_Sphere());

				if (isVisible)
				{
					//need to keep track of occluders and occludees for subsequent code.
					drawInfo = (DrawableInfo *)robj->Get_User_Data();
					if (drawInfo && (draw=drawInfo->m_drawable) != nullptr)
					{
						if (draw->isDrawableEffectivelyHidden() || draw->getFullyObscuredByShroud())
						{
							isVisible = FALSE;
						  robj->Set_Visible(isVisible);
            }
						//assume normal rendering.
						drawInfo->m_flags = DrawableInfo::ERF_IS_NORMAL;	//clear any rendering flags that may be in effect.

            if ( ! isVisible )
              continue;

						if (draw->getEffectiveOpacity() != 1.0f && m_translucentObjectsCount < TheGlobalData->m_maxVisibleTranslucentObjects)
						{
							drawInfo->m_flags |= DrawableInfo::ERF_IS_TRANSLUCENT;
							m_translucentObjectsBuffer[m_translucentObjectsCount++] = robj;
						}
						if (TheGlobalData->m_enableBehindBuildingMarkers && TheGameLogic && TheGameLogic->getShowBehindBuildingMarkers())
						{
							const Bool isTranslucent = (drawInfo->m_flags & DrawableInfo::ERF_IS_TRANSLUCENT) != 0;
							//visible drawable. Check if it's either an occluder or occludee
							if (draw->isKindOf(KINDOF_STRUCTURE) && m_numPotentialOccluders < TheGlobalData->m_maxVisibleOccluderObjects)
							{
								//object which could occlude other objects that need to be visible.
								//Make sure this object is not translucent so it's not rendered twice (from m_potentialOccluders and m_translucentObjectsBuffer)
								if (!isTranslucent)
									m_potentialOccluders[m_numPotentialOccluders++]=robj;
								drawInfo->m_flags |= DrawableInfo::ERF_POTENTIAL_OCCLUDER;
							}
							else if (draw->getObject() &&
									(draw->isKindOf(KINDOF_SCORE) || draw->isKindOf(KINDOF_SCORE_CREATE) || draw->isKindOf(KINDOF_SCORE_DESTROY) || draw->isKindOf(KINDOF_MP_COUNT_FOR_VICTORY)) &&
									(draw->getObject()->getSafeOcclusionFrame()) <= currentFrame && m_numPotentialOccludees < TheGlobalData->m_maxVisibleOccludeeObjects)
							{
								//object which could be occluded but still needs to be visible.
								//We process translucent units twice (also in m_translucentObjectsBuffer) because we need to see them when occluded.
								m_potentialOccludees[m_numPotentialOccludees++]=robj;
								drawInfo->m_flags |= DrawableInfo::ERF_POTENTIAL_OCCLUDEE;
							}
							else if (drawInfo->m_flags == DrawableInfo::ERF_IS_NORMAL && m_numNonOccluderOrOccludee < TheGlobalData->m_maxVisibleNonOccluderOrOccludeeObjects)
							{
								//regular object with no custom effects but still needs to be delayed to get the occlusion feature to work correctly.
								//Make sure this object is not translucent so it's not rendered twice (from m_nonOccludersOrOccludees and m_translucentObjectsBuffer)
								if (!isTranslucent)
									m_nonOccludersOrOccludees[m_numNonOccluderOrOccludee++]=robj;
								drawInfo->m_flags |= DrawableInfo::ERF_IS_NON_OCCLUDER_OR_OCCLUDEE;
							}
						}
					}
				}

				robj->Set_Visible(isVisible);
			}

			///@todo: We're not using LOD yet so I disabled this code. MW
			// Also, should check how multiple passes (reflections) get along
			// with the LOD manager - we're rendering double the load it thinks we are.
			// Prepare visible objects for LOD:
			//	if (robj->Is_Really_Visible()) {
			//			robj->Prepare_LOD(*camera);
			//		}
		}
	}

   Visibility_Checked = true;
}

//============================================================================
// RTS3DScene::renderSingleDrawable
//=============================================================================
/** Renders a single drawable entity. */
//=============================================================================
void RTS3DScene::renderSpecificDrawables(RenderInfoClass &rinfo, Int numDrawable, Drawable **theDrawables)
{
#ifdef DIRTY_CONDITION_FLAGS
	StDrawableDirtyStuffLocker lockDirtyStuff;
#endif
	const Int localPlayerIndex = rts::getObservedOrLocalPlayerIndex_Safe();
	RefRenderObjListIterator it(&UpdateList);
	// loop through all render objects in the list:
	for (it.First(&RenderList); !it.Is_Done();)
	{
		RenderObjClass *robj;
		// get the render object
		robj = it.Peek_Obj();

		it.Next();	//advance to next object in case this one gets deleted during renderOneObject().

		DrawableInfo *drawInfo = (DrawableInfo *)robj->Get_User_Data();
		Drawable *draw=nullptr;
		if (drawInfo)
			draw = drawInfo->m_drawable;
		if (!draw) continue;
		Bool match = false;
		for (Int i = 0; i<numDrawable; i++) {
			if (theDrawables[i] == draw) {
				match = true;
				break;
			}
		}
		if (match) {
			renderOneObject(rinfo, robj, localPlayerIndex);
		}
	}
}

//============================================================================
// buildOverlayPass
//=============================================================================
/** Builds a scrolling textured pass for the subdual overlays. Returns null when the texture
	* name is empty or the asset manager is not up yet. */
//=============================================================================
static MaterialPassClass *buildOverlayPass(const char *keyName, const AsciiString &textureName,
	Real scrollU, Real scrollV, Real scale, const RGBColor &color, Bool additive)
{
	if (textureName.isEmpty() || WW3DAssetManager::Get_Instance() == nullptr)
		return nullptr;

	// Get_Texture hands back a lazy handle even for a name that does not resolve, so a bad name
	// shows up as the magenta placeholder rather than a null here.
	TextureClass *texture = WW3DAssetManager::Get_Instance()->Get_Texture(textureName.str());
	if (texture == nullptr)
		return nullptr;

	DEBUG_ASSERTCRASH(textureName.find('.') != nullptr,
		("%s '%s' has no file extension; texture names need one (e.g. .tga or .dds)",
		keyName, textureName.str()));

	MaterialPassClass *pass = NEW_REF(MaterialPassClass,());

	// Lighting must stay on: with it off D3D ignores emissive, and the intensity carried by
	// materialPassEmissiveOverride would have no effect.
	VertexMaterialClass *mtl = NEW_REF(VertexMaterialClass,());
	mtl->Set_Lighting(true);
	mtl->Set_Ambient(0,0,0);
	mtl->Set_Diffuse(0,0,0);
	mtl->Set_Emissive(color.red, color.green, color.blue);
	mtl->Set_UV_Source(0, 0);

	// Self-driving scroll; the mapper advances itself off the render sync time.
	LinearOffsetTextureMapperClass *mapper = NEW_REF(LinearOffsetTextureMapperClass,
		(Vector2(scrollU, scrollV), Vector2(0.0f, 0.0f), false, Vector2(scale, scale), 0));
	mtl->Set_Mapper(mapper, 0);
	mapper->Release_Ref();

	pass->Set_Material(mtl);
	mtl->Release_Ref();

	// Wrap so the scrolling offset tiles instead of smearing the border pixels.
	texture->Get_Filter().Set_U_Addr_Mode(TextureFilterClass::TEXTURE_ADDRESS_REPEAT);
	texture->Get_Filter().Set_V_Addr_Mode(TextureFilterClass::TEXTURE_ADDRESS_REPEAT);

	pass->Set_Texture(texture);
	texture->Release_Ref();

	// Must be the textured presets; the "Solid" variants set TEXTURING_DISABLE.
	ShaderClass shader = additive
		? ShaderClass::_PresetAdditiveShader
		: ShaderClass::_PresetAlphaShader;
	shader.Set_Depth_Compare(ShaderClass::PASS_EQUAL);
	pass->Set_Shader(shader);

	return pass;
}

//============================================================================
// RTS3DScene::getJammingOverlayPass
//=============================================================================
/** Builds the jamming overlay pass on first use. The asset manager is created after the
	* scene, so the texture cannot be loaded in the constructor. Returns null when disabled. */
//=============================================================================
MaterialPassClass *RTS3DScene::getJammingOverlayPass(void)
{
	if (m_jammingOverlayPassChecked)
		return m_jammingOverlayPass;

	m_jammingOverlayPassChecked = TRUE;
	m_jammingOverlayPass = buildOverlayPass("JammingOverlayTexture", TheGlobalData->m_jammingOverlayTexture,
		TheGlobalData->m_jammingOverlayScrollU, TheGlobalData->m_jammingOverlayScrollV,
		TheGlobalData->m_jammingOverlayScale, TheGlobalData->m_jammingOverlayColor,
		TheGlobalData->m_jammingOverlayAdditive);

	return m_jammingOverlayPass;
}

//============================================================================
// RTS3DScene::getFrozenOverlayPass
//=============================================================================
MaterialPassClass *RTS3DScene::getFrozenOverlayPass(void)
{
	if (m_frozenOverlayPassChecked)
		return m_frozenOverlayPass;

	m_frozenOverlayPassChecked = TRUE;
	m_frozenOverlayPass = buildOverlayPass("FrozenOverlayTexture", TheGlobalData->m_frozenOverlayTexture,
		TheGlobalData->m_frozenOverlayScrollU, TheGlobalData->m_frozenOverlayScrollV,
		TheGlobalData->m_frozenOverlayScale, TheGlobalData->m_frozenOverlayColor,
		TheGlobalData->m_frozenOverlayAdditive);

	return m_frozenOverlayPass;
}

//============================================================================
// RTS3DScene::renderOneObject
//=============================================================================
/** Renders a single drawable entity. */
//=============================================================================
void RTS3DScene::renderOneObject(RenderInfoClass &rinfo, RenderObjClass *robj, Int localPlayerIndex)
{
	Drawable *draw = nullptr;
	DrawableInfo *drawInfo = nullptr;
	Bool drawableHidden=FALSE;
	Object* obj = nullptr;
	ObjectShroudStatus ss=OBJECTSHROUD_INVALID;
	Int extraMaterialPops=0;
	Bool doExtraFlagsPop=FALSE;

	// Shared by every call, which spares each object an allocation. Nothing reads it once the object renders.
	static std::vector<Int> pixelLights;
	if ((Int)pixelLights.size() < max(W3DShaderManager::getPixelLightCount(), 1))
	{
		pixelLights.resize(max(W3DShaderManager::getPixelLightCount(), 1));
	}

	Int pixelLightCount=0;
	LightClass **sceneLights=m_globalLight;

	if (robj->Class_ID() == RenderObjClass::CLASSID_IMAGE3D	)
	{
		robj->Render(rinfo);	//notify decals system that this track is visible
		return;	//decals are not lit by this system yet so skip rest of lighting
	}

	LightEnvironmentClass lightEnv;
	SphereClass sph = robj->Get_Bounding_Sphere();
	drawInfo = (DrawableInfo *)robj->Get_User_Data();
	if (drawInfo)
	{
		draw = drawInfo->m_drawable;
		//If we have a drawInfo but not drawable, we must be dealing with
		//a ghost object which is always fogged.
		if (!draw)
			ss = OBJECTSHROUD_FOGGED;
	}

	if (draw != nullptr)
	{
		robj->Set_Emission_Disabled(draw->areLightsDisabled());
	}

	// all this ambient business no longer handles the tinting and flashing stuff,
	// but it does still light the drawable explicitly, and can be fudged like this
	// infantry test does, here...
	// the tint has been delegated to the getTint() stuff, below... MLorenzen
	Vector3 ambient = Get_Ambient_Light();
	if (draw && (drawableHidden=draw->isDrawableEffectivelyHidden()) != TRUE)
	{
#ifdef NOT_IN_USE
		const Vector3* drawAmbient = draw->getAmbientLight();
		if (drawAmbient)
			ambient.Add(ambient, *drawAmbient, &ambient);
#endif
		obj = draw->getObject();
		if (obj) {
			ss = obj->getShroudedStatus(localPlayerIndex);
			// For objects like planes, that pop out of the shroud, fire, then head back,
			// we keep drawing them for 2 seconds after they return to the fogged area,
			// so the player can see them and missiles chasing them.  jba.
			if (ss == OBJECTSHROUD_CLEAR) {
				draw->setShroudClearFrame(TheGameLogic->getFrame());
			}	else if (ss >= OBJECTSHROUD_FOGGED && draw->getShroudClearFrame() != InvalidShroudClearFrame) {
				UnsignedInt limit = 2*LOGICFRAMES_PER_SECOND;
				if (obj->isEffectivelyDead()) {
					limit += 3*LOGICFRAMES_PER_SECOND;
				}
				if (TheGameLogic->getFrame() < limit + draw->getShroudClearFrame()) {
					// It's been less than 2 seconds since we could see them clear, so keep showing them.
					ss = OBJECTSHROUD_PARTIAL_CLEAR;
				}
			}
 			if (!robj->Peek_Scene())
 				return;	//this object was removed by the getShroudedStatus() call.
		}
		else
		{
			//drawable with no object so no way to know if it's shrouded.
			ss = OBJECTSHROUD_CLEAR;	//assume not shrouded/fogged.
			//Check to see if there is another unrelated object which controls the shroud status
			//(Hack for prison camps which contain enemy prisoner drawables)
			if (drawInfo->m_shroudStatusObjectID != INVALID_ID)
			{
				Object *shroudObject=TheGameLogic->findObjectByID(drawInfo->m_shroudStatusObjectID);
				if (shroudObject && shroudObject->getShroudedStatus(localPlayerIndex) >= OBJECTSHROUD_FOGGED)
					ss = OBJECTSHROUD_SHROUDED;	//we will assume that drawables without objects are 'particle' like and therefore don't need drawing if fogged/shrouded.
			}
		}

		if ((draw->isKindOf(KINDOF_INFANTRY) && !draw->isKindOf(KINDOF_DISABLE_INFANTRY_LIGHTING)) ||
			  draw->isKindOf(KINDOF_ENABLE_INFANTRY_LIGHTING))
		{
			//ambient = m_infantryAmbient;  //has no effect - see comment on m_infantryAmbient
			sceneLights = m_infantryLight;
		}

		lightEnv.Reset(sph.Center, ambient);


		// HANDLE THE SPECIAL DRAWABLE-LEVEL COLORING SETTINGS FIRST

		const Vector3 *tintColor = nullptr;
		const Vector3 *selectionColor = nullptr;

		tintColor			 = draw->getTintColor();
		selectionColor = draw->getSelectionColor();

		if ( tintColor || selectionColor )
		{
			Vector3 sumTint, temp, restore;

			sumTint.Set(0,0,0);

			if (tintColor)
				Vector3::Add(sumTint, *tintColor, &sumTint);
			if (selectionColor)
				Vector3::Add(sumTint, *selectionColor, &sumTint);

			for (Int globalLightIndex = 0; globalLightIndex < m_numGlobalLights; globalLightIndex++)
			{
				sceneLights[globalLightIndex]->Get_Diffuse( &temp );
				restore = temp;

				Vector3::Add(temp, sumTint, &temp);

				sceneLights[globalLightIndex]->Set_Diffuse( temp );
				lightEnv.Add_Light(*sceneLights[globalLightIndex]);
				sceneLights[globalLightIndex]->Set_Diffuse( restore );

			}

			temp = lightEnv.Get_Equivalent_Ambient();
			Vector3::Add(sumTint, temp, &temp );

			lightEnv.Set_Output_Ambient( temp );

		}
		else // no funny coloring going on, so just add the lights normally
		{
			for (Int globalLightIndex = 0; globalLightIndex < m_numGlobalLights; globalLightIndex++)
			{
				lightEnv.Add_Light(*sceneLights[globalLightIndex]);
			}
		}

		// The subdual overlays stack and take the passes ahead of heat vision. materialPassEmissiveOverride
		// is one float for the whole render call, so every pushed pass shares the strongest intensity.
		const Real jammingIntensity = draw->getJammingOverlayIntensity();
		const Real frozenIntensity = draw->getFrozenOverlayIntensity();
		MaterialPassClass *jammingPass = (jammingIntensity > 0.0f) ? getJammingOverlayPass() : nullptr;
		MaterialPassClass *frozenPass = (frozenIntensity > 0.0f) ? getFrozenOverlayPass() : nullptr;
		if (jammingPass || frozenPass)
		{
			Real overlayIntensity = 0.0f;
			if (jammingPass)
			{
				overlayIntensity = jammingIntensity;
				rinfo.Push_Material_Pass(jammingPass);
				extraMaterialPops++;
			}
			if (frozenPass)
			{
				overlayIntensity = max(overlayIntensity, frozenIntensity);
				rinfo.Push_Material_Pass(frozenPass);
				extraMaterialPops++;
			}

			// Alpha mode blends by alpha, so intensity has to reach that channel too.
			rinfo.materialPassEmissiveOverride = overlayIntensity;
			rinfo.materialPassAlphaOverride = overlayIntensity;
		}
		//Apply custom render pass for any drawables with heatvision enabled
		else if (draw->getSecondMaterialPassOpacity() != 0 )
		{
			rinfo.materialPassEmissiveOverride = draw->getSecondMaterialPassOpacity();

      //if ( draw->testTintStatus( TINT_STATUS_FRENZY ) )
      //{
			//	rinfo.Push_Material_Pass(m_heatVisionMaterialPass);
      //}
			//else
      if (draw->getStealthLook() == STEALTHLOOK_VISIBLE_DETECTED )
			{
			  rinfo.materialPassEmissiveOverride = draw->getSecondMaterialPassOpacity();
				// THIS WILL EXPLICITLY SKIP THE FIRST PASS SO THAT HEATVISION ONLY WILL RENDER
				rinfo.Push_Override_Flags(RenderInfoClass::RINFO_OVERRIDE_ADDITIONAL_PASSES_ONLY);
				rinfo.Push_Material_Pass(m_heatVisionOnlyPass);
        doExtraFlagsPop = TRUE;
			}
			else
			{
				//THIS CALLS FOR THE HEATVISION TO RENDER
			  rinfo.materialPassEmissiveOverride = draw->getSecondMaterialPassOpacity();
				rinfo.Push_Material_Pass(m_heatVisionMaterialPass);
			}

			extraMaterialPops++;
		}

		// Receive the sun's shadow on opaque drawables. Skipped where the base pass is
		// suppressed, since the pass only darkens pixels the base pass drew.
		MaterialPassClass *shadowPass = (TheW3DShadowMap != nullptr) ? TheW3DShadowMap->getReceivePass() : nullptr;
		const Bool takesSunPasses = m_customPassMode == SCENE_PASS_DEFAULT && !doExtraFlagsPop && !m_planarMirrorPass &&
			draw->getEffectiveOpacity() == 1.0f;
		const Bool receivesShadow = shadowPass != nullptr && takesSunPasses;

		// Vehicles and structures catch a per-pixel sun highlight and bumps. Infantry and the rest stay
		// matte, and take the pass only for the dynamic lights it draws.
		MaterialPassClass *specularPass = nullptr;
		Bool specularTakesShadow = receivesShadow && W3DShaderManager::canSpecularReceiveShadow();
		if (takesSunPasses)
		{
			if (draw->getReceivesDynamicLights() && W3DShaderManager::supportsUnitPixelLights())
			{
				pixelLightCount = pickObjectPixelLights(sph, &pixelLights[0]);
			}
			const Bool lightsOnly = !draw->isKindOf(KINDOF_VEHICLE) && !draw->isKindOf(KINDOF_STRUCTURE);
			specularPass = W3DShaderManager::getSpecularPass(&pixelLights[0], pixelLightCount, lightsOnly, specularTakesShadow);
			if (specularPass == nullptr)
			{
				pixelLightCount = 0;
			}
		}

		// Where the specular pass does the receiver's work, the mesh draws once less.
		if (receivesShadow && !specularTakesShadow)
		{
			rinfo.Push_Material_Pass(shadowPass);
			extraMaterialPops++;
		}
		if (specularPass != nullptr)
		{
			rinfo.Push_Material_Pass(specularPass);
			extraMaterialPops++;
		}
	}
	else
	{
		//either no drawable or it is hidden
		if (drawableHidden)
			return;	//don't bother with anything else

		//Render object without a drawable.  Must be either some fluff/debug object or a ghostObject.
		if (ss == OBJECTSHROUD_FOGGED)
		{
			//Must be ghost object because we don't fog normal things.  Fogged objects always have a predefined
			//lighting environment applied which emulates the look of fog.
			rinfo.light_environment = &m_foggedLightEnv;
			// A reflection would light a ghost's mirrors past the fog, so they draw plain.
			const Bool mirrors = TheW3DPlanarMirrors != nullptr && TheW3DPlanarMirrors->suspendScenePass();
			robj->Render(rinfo);
			if (mirrors)
			{
				TheW3DPlanarMirrors->beginScenePass(FALSE);
			}
			rinfo.light_environment = nullptr;
			return;
		}
		else
		{
			lightEnv.Reset(sph.Center, ambient);
			for (Int globalLightIndex = 0; globalLightIndex < m_numGlobalLights; globalLightIndex++)
				lightEnv.Add_Light(*m_globalLight[globalLightIndex]);
		}
		if (TheGlobalData->m_isWorldBuilder && TheGlobalData->m_usePathTracing &&
			TheGlobalData->m_useDynamicLights && TheGlobalData->m_usePixelLights &&
			m_customPassMode == SCENE_PASS_DEFAULT && !m_planarMirrorPass && !m_drawTerrainOnly &&
			(robj->Class_ID() == RenderObjClass::CLASSID_MESH || robj->Class_ID() == RenderObjClass::CLASSID_HLOD) &&
			W3DShaderManager::supportsUnitPixelLights())
		{
			pixelLightCount = pickObjectPixelLights(sph, &pixelLights[0]);
			Bool receivesShadow = FALSE;
			MaterialPassClass *pass = W3DShaderManager::getSpecularPass(&pixelLights[0], pixelLightCount, TRUE, receivesShadow);
			if (pass != nullptr)
			{
				rinfo.Push_Material_Pass(pass);
				extraMaterialPops++;
			}
		}
	}

	if (!drawableHidden)
	{
		//standard scene lights
		RefRenderObjListIterator it2(&LightList);
		for (it2.First(); !it2.Is_Done(); it2.Next())
		{
			LightClass *pLight = (LightClass*)it2.Peek_Obj();
			SphereClass lSph = pLight->Get_Bounding_Sphere();
			Bool cull = (pLight->Get_Type() == LightClass::POINT && !Spheres_Intersect(sph, lSph));
			if (!cull) {
				lightEnv.Add_Light(*pLight);
			}
		}

    if( draw && draw->getReceivesDynamicLights() )
    {
		  // dynamic lights
		  RefRenderObjListIterator dynaLightIt(&m_dynamicLightList);
		  for (dynaLightIt.First(); !dynaLightIt.Is_Done(); dynaLightIt.Next())
		  {
			  W3DDynamicLight* pDyna = (W3DDynamicLight*)dynaLightIt.Peek_Obj();
			  if (!pDyna->isEnabled() || pDyna->isTerrainOnly()) {
				  continue;
			  }
			  // the specular pass adds this one per pixel
			  if (std::find(pixelLights.begin(), pixelLights.begin() + pixelLightCount, pDyna->getPixelIndex()) != pixelLights.begin() + pixelLightCount) {
				  continue;
			  }
			  // under PathTracing the list holds only the first light, and the meshes draw every pixel light per pixel
			  if (pixelLightCount > 0 && TheGlobalData->m_usePathTracing && pDyna->getPixelIndex() >= 0 &&
				  W3DShaderManager::getPixelLight(pDyna->getPixelIndex()).outerRadius > 0.0f) {
				  continue;
			  }
			  SphereClass lSph = pDyna->Get_Bounding_Sphere();
			  if (pDyna->Get_Type() == LightClass::POINT && !Spheres_Intersect(sph, lSph)) {
				  continue;
			  }
			  lightEnv.Add_Light(*(LightClass*)dynaLightIt.Peek_Obj());
		  }
    }

		lightEnv.Pre_Render_Update(rinfo.Camera.Get_Transform());
		rinfo.light_environment = &lightEnv;

		if (drawInfo)
		{
#if ENABLE_CONFIGURABLE_SHROUD
			if (!TheGlobalData->m_shroudOn)
				ss = OBJECTSHROUD_CLEAR;
#endif

			if (m_customPassMode == SCENE_PASS_DEFAULT)
			{
#if defined(GENONLINE)
				// TheSuperHackers @bugfix arcticdolphin 15/10/2026 Clear objects that reach into shroud or fog keep the shroud pass
				Bool partlyShrouded = FALSE;
				if (ss <= OBJECTSHROUD_CLEAR && m_shroudMaterialPass && TheTerrainRenderObject)
				{
					const W3DShroud *shroud = TheTerrainRenderObject->getShroud();
					if (shroud)
					{
						partlyShrouded = !shroud->isClearAt(sph.Center.X, sph.Center.Y, sph.Radius);
					}
				}

				if (ss <= OBJECTSHROUD_CLEAR && !partlyShrouded)
#else
				if (ss <= OBJECTSHROUD_CLEAR)
#endif
				{
					robj->Render(rinfo);
				}
				else
				{
					rinfo.Push_Material_Pass(m_shroudMaterialPass);
					robj->Render(rinfo);
					rinfo.Pop_Material_Pass();
				}
			}
			else if (m_maskMaterialPass)
			{
				rinfo.Push_Material_Pass(m_maskMaterialPass);
				rinfo.Push_Override_Flags(RenderInfoClass::RINFO_OVERRIDE_ADDITIONAL_PASSES_ONLY);
				robj->Render(rinfo);
				rinfo.Pop_Override_Flags();
				rinfo.Pop_Material_Pass();
			}
		}
		else
		{
			robj->Render(rinfo);
		}
	}

	rinfo.light_environment = nullptr;
	while (extraMaterialPops-- > 0)	//pop the overlay or heat vision passes pushed above.
		rinfo.Pop_Material_Pass();
	if (doExtraFlagsPop)
		rinfo.Pop_Override_Flags();	//flags used to disable base pass and only render custom heat vision pass.

	// The overrides belong to this object's overlay and heat vision passes. Left set, every later mesh would
	// carry them, scaling its own passes and falling out of instancing and batched passes.
	rinfo.materialPassEmissiveOverride = 1.0f;
	rinfo.materialPassAlphaOverride = 1.0f;
}

//DECLARE_PERF_TIMER(translucentRender)

// True while this render's object flushes mark their pixels in stencil for the full-screen shadow receiver.
static Bool MarkShadowReceivers = FALSE;

// Sets the receiver bit on every pixel drawn until the end call, or clears it where mark is false.
static void Begin_Receiver_Mark(Bool mark)
{
	DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILENABLE, TRUE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILFUNC, D3DCMP_ALWAYS);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILREF, mark ? W3DShadowMap::SCREEN_RECEIVER_STENCIL_BIT : 0);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILMASK, 0xffffffff);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILWRITEMASK, W3DShadowMap::SCREEN_RECEIVER_STENCIL_BIT);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILZFAIL, D3DSTENCILOP_KEEP);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILFAIL, D3DSTENCILOP_KEEP);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILPASS, D3DSTENCILOP_REPLACE);
}

static void End_Receiver_Mark()
{
	DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILENABLE, FALSE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILWRITEMASK, 0xffffffff);
}

/**Draw everything that was submitted from this scene*/
void RTS3DScene::Flush(RenderInfoClass & rinfo)
{
	// TheSuperHackers @bugfix Now always prepares shadows to guarantee correct state before doing any
	// shadow draw calls. Originally just drawing shadows for trees would not properly prepare shadows.
	PrepareShadows();

	//don't draw shadows in this mode because they interfere with destination alpha or are invisible (wireframe)
	if (m_customPassMode == SCENE_PASS_DEFAULT && Get_Extra_Pass_Polygon_Mode() == EXTRA_PASS_DISABLE && !m_planarMirrorPass)
		DoShadows(rinfo, false);	//draw all non-stencil shadows (decals) since they fall under other objects.

	// Special passes change vertex state behind the mesh renderer's back, which the instancing shader would not see.
	// Most units and structures draw in the occlusion flushes, which only change stencil state.
	if (m_customPassMode == SCENE_PASS_DEFAULT && Get_Extra_Pass_Polygon_Mode() == EXTRA_PASS_DISABLE)
	{
		DX8InstancingClass::Begin_Lit_Pass();
		DX8SkinningClass::Begin_Lit_Pass();
	}
	MarkShadowReceivers = m_customPassMode == SCENE_PASS_DEFAULT && Get_Extra_Pass_Polygon_Mode() == EXTRA_PASS_DISABLE && !m_planarMirrorPass &&
		TheW3DShadowMap != nullptr && TheW3DShadowMap->usesScreenReceiver();
	if (MarkShadowReceivers)
	{
		Begin_Receiver_Mark(TRUE);
	}
	TheDX8MeshRenderer.Flush();	//draw all non-translucent objects.
	if (MarkShadowReceivers)
	{
		End_Receiver_Mark();
	}

	//draw all non-translucent objects which were separated because they are hidden and need custom rendering.
#ifdef USE_NON_STENCIL_OCCLUSION
	flushOccludedObjects(rinfo);
#else
	if (Renderer::Has_Stencil())
		flushOccludedObjectsIntoStencil(rinfo);
#endif
	DX8InstancingClass::End_Pass();
	DX8SkinningClass::End_Pass();

	// (gth) CNC3 Flush the shader meshes
	SHD_FLUSH;

	// Draw the trees last so they alpha blend onto everything correctly.
	// A tree over an object takes that pixel out of the receiver, since trees take no map shadow.
	if (MarkShadowReceivers)
	{
		Begin_Receiver_Mark(FALSE);
	}
	DoTrees(rinfo);
	if (MarkShadowReceivers)
	{
		End_Receiver_Mark();
	}

	//don't draw shadows in this mode because they interfere with destination alpha
	if (m_customPassMode == SCENE_PASS_DEFAULT && Get_Extra_Pass_Polygon_Mode() == EXTRA_PASS_DISABLE && !m_planarMirrorPass)
		DoShadows(rinfo, true);	//draw all stencil shadows

	// The sun's shadow lands on the scene's finished objects, under the water, decals and particles drawn next.
	if (TheW3DShadowMap && m_customPassMode == SCENE_PASS_DEFAULT && Get_Extra_Pass_Polygon_Mode() == EXTRA_PASS_DISABLE && !m_planarMirrorPass)
	{
		TheW3DShadowMap->renderScreenReceiver(rinfo);
	}

	// Water, decals and particles come after, so the occlusion darkens only opaque surfaces.
	if (TheW3DAmbientOcclusion && m_customPassMode == SCENE_PASS_DEFAULT && Get_Extra_Pass_Polygon_Mode() == EXTRA_PASS_DISABLE && !m_planarMirrorPass)
	{
		TheW3DAmbientOcclusion->render(rinfo);
	}

	// The small lights land on the finished opaque scene, under the water, decals and particles drawn next.
	if (TheW3DDeferredLights && m_customPassMode == SCENE_PASS_DEFAULT && Get_Extra_Pass_Polygon_Mode() == EXTRA_PASS_DISABLE && !m_planarMirrorPass)
	{
		TheW3DDeferredLights->render(rinfo);
	}

	if (TheW3DGpuLights && m_customPassMode == SCENE_PASS_DEFAULT && Get_Extra_Pass_Polygon_Mode() == EXTRA_PASS_DISABLE && !m_planarMirrorPass)
	{
		TheW3DGpuLights->renderDebug(rinfo);
	}

	// Laser light lands on the finished ground, and water drawn next covers what lies under it.
	if (TheW3DLaserGlow && m_customPassMode == SCENE_PASS_DEFAULT && Get_Extra_Pass_Polygon_Mode() == EXTRA_PASS_DISABLE && !m_planarMirrorPass)
	{
		TheW3DLaserGlow->render(rinfo);
	}

	WW3D::Render_And_Clear_Static_Sort_Lists(rinfo);	//draws things like water

	//draw the above-water decal subset AFTER water so those decals show over it (still depth-tested, so
	//objects stay on top). Which decals qualify is decided per-decal (global flag + per-decal water mode).
	if (m_customPassMode == SCENE_PASS_DEFAULT && Get_Extra_Pass_Polygon_Mode() == EXTRA_PASS_DISABLE && !m_planarMirrorPass)
		DoDecals(rinfo);

	if (m_customPassMode == SCENE_PASS_DEFAULT && Get_Extra_Pass_Polygon_Mode() == EXTRA_PASS_DISABLE)
		flushTranslucentObjects(rinfo);	//draw all translucent meshes which don't need per-polygon sorting.

	{
		//USE_PERF_TIMER(translucentRender)

		//don't draw transparent in this mode because they interfere with destination alpha
		if (m_customPassMode == SCENE_PASS_DEFAULT && Get_Extra_Pass_Polygon_Mode() == EXTRA_PASS_DISABLE && !m_planarMirrorPass)
			DoParticles(rinfo);	//queue up particles for rendering.

		SortingRendererClass::Flush();	//draw sorted translucent polygons like particles.
	}
	TheDX8MeshRenderer.Clear_Pending_Delete_Lists();
	HLodClass::End_Prepared_View(HLodClass::PREPARED_VIEW_SCENE);

	if (TheW3DPlanarMirrors != nullptr)
	{
		TheW3DPlanarMirrors->suspendScenePass();
	}
}

/**Generate a predefined light environment(s) that will be applied to many objects.  Useful for things like totally fogged
objects and most generic map objects that are not lit by dynamic lights.*/
void RTS3DScene::updateFixedLightEnvironments(RenderInfoClass & rinfo)
{
	//Figure out how dimly lit fogged objects should be compared to fully lit.
	Real foggedLightFrac = (Real)TheGlobalData->m_fogAlpha/(Real)TheGlobalData->m_clearAlpha;
	Real infantryLightScale;
	if( TheGlobalData->m_scriptOverrideInfantryLightScale != -1.0f )
		infantryLightScale = TheGlobalData->m_scriptOverrideInfantryLightScale;
	else
		infantryLightScale = TheGlobalData->m_infantryLightScale[TheGlobalData->m_timeOfDay];

	//Generate the default light environment
	m_defaultLightEnv.Reset(Vector3(0,0,0), Get_Ambient_Light());
	m_foggedLightEnv.Reset(Vector3(0,0,0), Get_Ambient_Light()*foggedLightFrac);
#if defined(GENONLINE)
	// GenOnline @bugfix arcticdolphin 19/12/2026 Unlit player colors dim with the fogged lights, so a fogged object does not show its house color at full strength.
	m_foggedLightEnv.Set_Emissive_Scale(GenOnlineServicesManager::Settings.Graphics_UnlitPlayerColors() ? foggedLightFrac : 1.0f);
#endif

	Vector3 oldDiffuse, oldAmbient;
	for (Int globalLightIndex = 0; globalLightIndex < m_numGlobalLights; globalLightIndex++)
	{
		m_defaultLightEnv.Add_Light(*m_globalLight[globalLightIndex]);
		//copy default lighting for infantry so we can tweak it.
		*m_infantryLight[globalLightIndex]=*m_globalLight[globalLightIndex];
		m_infantryLight[globalLightIndex]->Set_Transform(m_globalLight[globalLightIndex]->Get_Transform());

		m_globalLight[globalLightIndex]->Get_Diffuse(&oldDiffuse);
		m_globalLight[globalLightIndex]->Get_Ambient(&oldAmbient);
    oldDiffuse *= infantryLightScale;
    oldAmbient *= infantryLightScale;
    static Vector3 id (1.0f, 1.0f, 1.0f);
    oldDiffuse.Cap_Absolute_To(id);
    oldAmbient.Cap_Absolute_To(id);
		m_infantryLight[globalLightIndex]->Set_Ambient(oldAmbient);//CLAMPED
		m_infantryLight[globalLightIndex]->Set_Diffuse(oldDiffuse);//CLAMPED

		//copy the normal light for fog so we can modify it
		m_scratchLight->Set_Transform(m_globalLight[globalLightIndex]->Get_Transform());
		//modify light with attenuated value to adjust for fog.
		m_globalLight[globalLightIndex]->Get_Diffuse(&oldDiffuse);
		m_scratchLight->Set_Diffuse(oldDiffuse*foggedLightFrac);
		m_globalLight[globalLightIndex]->Get_Ambient(&oldAmbient);
		m_scratchLight->Set_Ambient(oldAmbient*foggedLightFrac);
		m_foggedLightEnv.Add_Light(*m_scratchLight);
	}

	m_defaultLightEnv.Pre_Render_Update(rinfo.Camera.Get_Transform());
	m_foggedLightEnv.Pre_Render_Update(rinfo.Camera.Get_Transform());

	m_infantryAmbient = Get_Ambient_Light();// * infantryLightScale;	//for now don't adjust ambient so that we don't lose directional lighting.
}

/**Generate custom rendering passes for each potential player color.  This is currently only used
to render occluded objects using the color of the player*/
void RTS3DScene::updatePlayerColorPasses()
{
#ifdef USE_NON_STENCIL_OCCLUSION
	Vector3 hsv,rgb;

	if (TheGlobalData->m_enableBehindBuildingMarkers && TheGameLogic->getShowBehindBuildingMarkers())
	{
		Int numPlayers=ThePlayerList->getPlayerCount();

		for (Int i=0; i<numPlayers; i++)
		{	Player *player=ThePlayerList->getNthPlayer(i);
			Int playerIndex=player->getPlayerIndex();
			Real red,green,blue,alpha;
			GameGetColorComponentsReal(player->getPlayerColor(),&red,&green,&blue,&alpha);
			RGB_To_HSV(hsv,Vector3(red,green,blue));
			hsv.Z*=TheGlobalData->m_occludedLuminanceScale;
			HSV_To_RGB(rgb,hsv);
			VertexMaterialClass *vmat=m_occludedMaterialPass[playerIndex]->Peek_Material();
			vmat->Set_Emissive(rgb);
		}
	}
#endif
}

#define ZBias 0.0001f

//DECLARE_PERF_TIMER(NonTerrainRender)
void RTS3DScene::Render(RenderInfoClass & rinfo)
{
	//USE_PERF_TIMER(NonTerrainRender)
	Renderer::Set_Fog(FogEnabled, FogColor, FogStart, FogEnd);

	//Override the behind building selection if it's not available on current hardware (needs stencil).
	TheWritableGlobalData->m_enableBehindBuildingMarkers = TheWritableGlobalData->m_enableBehindBuildingMarkers && Renderer::Has_Stencil();

	if (Get_Extra_Pass_Polygon_Mode() == EXTRA_PASS_DISABLE)
	{
		if (m_customPassMode == SCENE_PASS_DEFAULT)
		{
			// Global lighting modifier (Phase 1: object lighting). If any modifier objects are active,
			// tint the global directional lights + scene ambient for this frame's object lighting, then
			// restore afterward. Terrain (baked) is not affected in Phase 1.
			GlobalLightingModifierManager& lmMgr = GlobalLightingModifierManager::get();
			Bool lmActive = lmMgr.hasActiveContributors();
			Vector3 lmSavedAmbient;
			Vector3 lmSavedDiffuse[LightEnvironmentClass::MAX_LIGHTS];
			Vector3 lmSavedLightAmbient[LightEnvironmentClass::MAX_LIGHTS];
			if (lmActive)
			{
				RGBColor lmMul, lmAdd;
				lmMgr.computeCombined(lmMul, lmAdd);

				lmSavedAmbient = Get_Ambient_Light();
				Vector3 amb = lmSavedAmbient;
				amb.X = amb.X * lmMul.red   + lmAdd.red;    if (amb.X < 0.0f) amb.X = 0.0f;
				amb.Y = amb.Y * lmMul.green + lmAdd.green;  if (amb.Y < 0.0f) amb.Y = 0.0f;
				amb.Z = amb.Z * lmMul.blue  + lmAdd.blue;   if (amb.Z < 0.0f) amb.Z = 0.0f;
				Set_Ambient_Light(amb);

				for (Int lmi = 0; lmi < m_numGlobalLights; lmi++)
				{
					LightClass* lmL = m_globalLight[lmi];
					if (lmL == NULL)
						continue;
					lmL->Get_Diffuse(&lmSavedDiffuse[lmi]);
					lmL->Get_Ambient(&lmSavedLightAmbient[lmi]);

					Vector3 d = lmSavedDiffuse[lmi];
					d.X = d.X * lmMul.red   + lmAdd.red;    if (d.X < 0.0f) d.X = 0.0f;
					d.Y = d.Y * lmMul.green + lmAdd.green;  if (d.Y < 0.0f) d.Y = 0.0f;
					d.Z = d.Z * lmMul.blue  + lmAdd.blue;   if (d.Z < 0.0f) d.Z = 0.0f;
					lmL->Set_Diffuse(d);

					Vector3 a = lmSavedLightAmbient[lmi];
					a.X = a.X * lmMul.red   + lmAdd.red;    if (a.X < 0.0f) a.X = 0.0f;
					a.Y = a.Y * lmMul.green + lmAdd.green;  if (a.Y < 0.0f) a.Y = 0.0f;
					a.Z = a.Z * lmMul.blue  + lmAdd.blue;   if (a.Z < 0.0f) a.Z = 0.0f;
					lmL->Set_Ambient(a);
				}
			}

			//Regular rendering pass with no effects
			updatePlayerColorPasses();///@todo: this probably doesn't need to be done each frame.
			updateFixedLightEnvironments(rinfo);
			Customized_Render(rinfo);
			Flush(rinfo);

			if (lmActive)
			{
				Set_Ambient_Light(lmSavedAmbient);
				for (Int lmi = 0; lmi < m_numGlobalLights; lmi++)
				{
					LightClass* lmL = m_globalLight[lmi];
					if (lmL == NULL)
						continue;
					lmL->Set_Diffuse(lmSavedDiffuse[lmi]);
					lmL->Set_Ambient(lmSavedLightAmbient[lmi]);
				}
			}
		}
		else if (m_customPassMode == SCENE_PASS_ALPHA_MASK)
		{
			//a projected alpha texture which will later be used to determine where
			//wireframe should be visible.
			///@todo: Clearing to black may not be needed if the scene already did the clear.
			Renderer::Set_Color_Write_Mask(RenderColorWrite_Alpha);
			DX8Wrapper::Set_DX8_Render_State (D3DRS_ZBIAS, 0);
			//Since all objects will be rendered with same material, disable resetting until all are done.
			m_maskMaterialPass->setAllowUninstall(FALSE);

			Customized_Render(rinfo);	//render mask into alpha channel and fill z-buffer with depth values.
			Flush(rinfo);
			m_maskMaterialPass->setAllowUninstall(TRUE);
			m_maskMaterialPass->UnInstall_Materials();

			Renderer::Set_Color_Write_Mask(RenderColorWrite_RGB);

			ShaderClass::Invalidate();
		}
	}
	else
	{
		Bool old_enable=WW3D::Is_Texturing_Enabled();
		if (Get_Extra_Pass_Polygon_Mode() == EXTRA_PASS_CLEAR_LINE)
		{
			//render scene with solid black color but have destination alpha store
			//a projected alpha texture which will later be used to determine where
			//wireframe should be visible.
			///@todo: Clearing to black may not be needed if the scene already did the clear.
			Renderer::Clear(true, false, Vector3(0.0f,0.0f,0.0f),1.0f);	// Clear color but not z
			Renderer::Set_Color_Write_Mask(RenderColorWrite_Alpha);
			DX8Wrapper::Set_DX8_Render_State (D3DRS_ZBIAS, 0);

			//We're only filling the z-buffer so ignore normal textures and state changes to speed things up.
			m_customPassMode = SCENE_PASS_ALPHA_MASK;
			m_maskMaterialPass->setAllowUninstall(FALSE);

			Customized_Render(rinfo);	//render mask into alpha channel and fill z-buffer with depth values.
			Flush(rinfo);

			m_maskMaterialPass->setAllowUninstall(TRUE);
			m_maskMaterialPass->UnInstall_Materials();

			Renderer::Set_Color_Write_Mask(RenderColorWrite_RGB);
			WW3D::Enable_Coloring(0xff008000);
			WW3D::Enable_Texturing(false);
			Renderer::Set_Fill_Mode(RenderFillMode_Wireframe);

			//Move maximum z-buffer value in a little to shift all z-values closer
			//and thus forcing line to appear on top of previous pass.
			Real nearZ,farZ;
			rinfo.Camera.Get_Zbuffer_Range(nearZ, farZ);
			rinfo.Camera.Set_Zbuffer_Range(nearZ, farZ-ZBias);
			rinfo.Camera.Apply();

//			DX8Wrapper::Set_DX8_Render_State (D3DRS_ZBIAS, 4);
			Customized_Render(rinfo);	//render wireframe where z-test passes
			Flush(rinfo);
			Renderer::Set_Fill_Mode(RenderFillMode_Solid);

			rinfo.Camera.Set_Zbuffer_Range(nearZ, farZ);
			rinfo.Camera.Apply();

//			DX8Wrapper::Set_DX8_Render_State (D3DRS_ZBIAS, 0);
			WW3D::Enable_Texturing(old_enable);
			WW3D::Enable_Coloring(0);

			ShaderClass::Invalidate();
		}
		else
		{
			//old W3D custom rendering code.

			//Disable writes to color buffer to save memory bandwidth - we only need Z.
			Renderer::Set_Color_Write_Mask(RenderColorWrite_None);
			DX8Wrapper::Set_DX8_Render_State (D3DRS_ZBIAS, 0);
			Customized_Render(rinfo);
			Flush(rinfo);
			//Re-enable writes to color buffer.
			Renderer::Set_Color_Write_Mask(RenderColorWrite_RGB);

			switch (Get_Extra_Pass_Polygon_Mode()) {
			case EXTRA_PASS_LINE:
				WW3D::Enable_Texturing(false);
				Renderer::Set_Fill_Mode(RenderFillMode_Wireframe);
				DX8Wrapper::Set_DX8_Render_State (D3DRS_ZBIAS, 7);
				Customized_Render(rinfo);
				break;
			case EXTRA_PASS_CLEAR_LINE:
				Renderer::Clear(true, false, Vector3(0.0f,0.0f,0.0f), 0.0f);	// Clear color but not z
				WW3D::Enable_Texturing(false);
				WW3D::Enable_Coloring(0xff008000);
				Renderer::Set_Fill_Mode(RenderFillMode_Wireframe);
				DX8Wrapper::Set_DX8_Render_State (D3DRS_ZBIAS, 7);
				Customized_Render(rinfo);
				break;
			}
			Flush(rinfo);
			Renderer::Set_Fill_Mode(RenderFillMode_Solid);
			DX8Wrapper::Set_DX8_Render_State (D3DRS_ZBIAS, 0);
			WW3D::Enable_Texturing(old_enable);
			WW3D::Enable_Coloring(0);
			ShaderClass::Invalidate();
		}
	}
}

//=============================================================================
// RTS3DScene::Customized_Renderer
//=============================================================================
/** Custom render method for the RTS3DScene, custom render properties for our
  * particular game go here */
//=============================================================================
void RTS3DScene::Customized_Render( RenderInfoClass &rinfo )
{
#ifdef DIRTY_CONDITION_FLAGS
	StDrawableDirtyStuffLocker lockDirtyStuff;
#endif

	RenderObjClass *terrainObject=nullptr,*robj;
	m_translucentObjectsCount = 0;	//start of new frame so no translucent objects
	m_occludedObjectsCount = 0;

	const Int localPlayerIndex = rts::getObservedOrLocalPlayerIndex_Safe();

#define USE_LIGHT_ENV 1

   if (!Visibility_Checked) {
      // set the visibility bit in all render objects in all layers.
	   Visibility_Check(&rinfo.Camera);
#ifdef USE_NON_STENCIL_OCCLUSION
	   flagOccludedObjects(&rinfo.Camera);
#endif
   }
   Visibility_Checked = false;


	// The terrain's vertex lighting reads the choice as it updates below.
	if (!ShaderClass::Is_Backface_Culling_Inverted())
	{
		updateAnimations(rinfo);
		updatePixelLights(rinfo.Camera);
	}

	RefRenderObjListIterator it(&UpdateList);
	// allow all objects in the update list to do their "every frame" processing
	for (it.First(); !it.Is_Done(); it.Next()) {
		RenderObjClass * robj = it.Peek_Obj();
		if (robj->Class_ID() == RenderObjClass::CLASSID_TILEMAP)
			terrainObject=robj;	//found terrain object, store for later.
		if (!ShaderClass::Is_Backface_Culling_Inverted()) {
			// If we are doing water mirror, we draw with backface culling inverted.  In this case,
			// we only want to call On_Frame_Update if we aren't drawing water, as otherwise
			// we get 2 frame updates per frame, and it screws up the particle emitters.
			it.Peek_Obj()->On_Frame_Update();
		}
	}

	// The specular pass lights with the map's own sun, not the shadow map's lifted one, so
	// highlights and bumps sit where the object lighting says the sun is.
	if (TheW3DShadowManager != nullptr)
	{
		const GlobalData::TerrainLighting &sun = TheGlobalData->m_terrainObjectsLighting[TheGlobalData->m_timeOfDay][0];
		W3DShaderManager::setSpecularLight(TheW3DShadowManager->getLightPosWorld(0),
			Vector3(sun.diffuse.red, sun.diffuse.green, sun.diffuse.blue),
			TheGlobalData->m_useSpecular ? TheGlobalData->m_unitSpecularIntensity : 0.0f,
			TheGlobalData->m_unitSpecularPower, TheGlobalData->m_specularDebug);
		W3DShaderManager::setSurfaceBumps(TheGlobalData->m_useNormalMaps,
			Vector3(sun.ambient.red, sun.ambient.green, sun.ambient.blue),
			TheGlobalData->m_unitBumpHeight, TheGlobalData->m_unitNormalMapStrength);
		W3DShaderManager::setTerrainBumps(TheGlobalData->m_useNormalMaps, TheGlobalData->m_terrainNormalMapStrength,
			TheGlobalData->m_normalMapDebug, TheGlobalData->m_roadBumpHeight);
		W3DShaderManager::setTerrainGlint(TheGlobalData->m_useSpecular, TheGlobalData->m_terrainGlintIntensity,
			TheGlobalData->m_terrainGlintGloss, TheGlobalData->m_terrainGlintAlbedo);
		// Glow masks ride the specular pass, so turning highlights off drops them rather than keeping the pass alive.
		W3DShaderManager::setEmissive(!TheGlobalData->m_useSpecular ? 0.0f : TheGlobalData->useNightModels()
			? TheGlobalData->m_unitEmissiveNightIntensity : TheGlobalData->m_unitEmissiveIntensity);

		// Sampled rather than every frame, so a whole match stays readable.
		static Int specularFrames = 0;
		Int specularDraws, derivedGroups, normalMapGroups, emissiveGroups, clusteredGroups;
		W3DShaderManager::takeSpecularCounts(specularDraws, derivedGroups, normalMapGroups, emissiveGroups, clusteredGroups);
		const Int terrainBumpDraws = W3DShaderManager::takeTerrainBumpCount();
		const Int roadBumpDraws = W3DShaderManager::takeRoadBumpCount();
		if (specularFrames % 300 == 0 && specularFrames <= 300 * 15)
		{
			RENDER_LOG(("Specular: frame %d, %d mesh draws, %d groups bumped from brightness, %d from normal maps, %d glowing, %d lit by the GPU light grid, pass %s, %d terrain draws bumped, %d road draws bumped",
				specularFrames, specularDraws, derivedGroups, normalMapGroups, emissiveGroups, clusteredGroups,
				W3DShaderManager::getSpecularPass() != nullptr ? "available" : "unavailable", terrainBumpDraws, roadBumpDraws));
		}
		++specularFrames;
	}

	// The shadow receiver and the specular highlight are the passes the instanced main scene redraws itself, and the shroud under full coverage.
	DX8InstancingClass::Set_Instanced_Material_Passes(
		(TheW3DShadowMap != nullptr) ? TheW3DShadowMap->getReceivePass() : nullptr, W3DShaderManager::getSpecularPassKey(),
		DX8InstancingClass::Is_Full_Coverage() ? m_shroudMaterialPass : nullptr);

	// Shows how many draws hardware instancing could merge and how many skins the GPU deformed.
	// Water reflections render the scene again, so the counts add up every render of the interval.
	{
		static Int instancingFrames = 0;
		static DX8InstancingStatsStruct::SceneStruct scenes[DX8InstancingStatsStruct::SCENE_COUNT];
		static Int receiveDraws = 0;
		static Int specularDraws = 0;
		static Int otherPassDraws = 0;
		static Int rejections[DX8InstancingClass::REJECT_COUNT];
		static DX8SkinningClass::StatsStruct skinning;
		static Int passPaths[DX8InstancingStatsStruct::PASS_PATH_COUNT];
		static Int passWindows = 0;
		static Int passPeakAlone = 0;

		DX8InstancingStatsStruct stats;
		DX8MeshRendererClass::Take_Instancing_Stats(stats);
		Int frameRejections[DX8InstancingClass::REJECT_COUNT];
		DX8InstancingClass::Take_Rejections(frameRejections);
		DX8SkinningClass::StatsStruct frameSkinning;
		DX8SkinningClass::Take_Stats(frameSkinning);

		const MaterialPassClass *receivePass = (TheW3DShadowMap != nullptr) ? TheW3DShadowMap->getReceivePass() : nullptr;
		const MaterialPassClass *specularPass = W3DShaderManager::getSpecularPassKey();
		otherPassDraws += stats.OtherPassDraws;
		for (Int i = 0; i < DX8InstancingStatsStruct::MAX_PASSES; ++i)
		{
			if (stats.Passes[i] == nullptr)
			{
				continue;
			}
			if (stats.Passes[i] == receivePass)
			{
				receiveDraws += stats.PassDraws[i];
			}
			else if (stats.Passes[i] == specularPass)
			{
				specularDraws += stats.PassDraws[i];
			}
			else
			{
				otherPassDraws += stats.PassDraws[i];
			}
		}
		for (Int scene = 0; scene < DX8InstancingStatsStruct::SCENE_COUNT; ++scene)
		{
			scenes[scene].RigidDraws += stats.Scenes[scene].RigidDraws;
			for (Int size = 0; size < DX8InstancingStatsStruct::SIZE_CLASSES; ++size)
			{
				scenes[scene].EligibleDraws[size] += stats.Scenes[scene].EligibleDraws[size];
			}
			scenes[scene].InstancedCalls += stats.Scenes[scene].InstancedCalls;
			scenes[scene].InstancedMeshes += stats.Scenes[scene].InstancedMeshes;
		}
		for (Int i = 0; i < DX8InstancingClass::REJECT_COUNT; ++i)
		{
			rejections[i] += frameRejections[i];
		}
		Int renderAlone = 0;
		for (Int i = 0; i < DX8InstancingStatsStruct::PASS_PATH_COUNT; ++i)
		{
			passPaths[i] += stats.PassPaths[i];
			if (i != DX8InstancingStatsStruct::PASS_PATH_WINDOW)
			{
				renderAlone += stats.PassPaths[i];
			}
		}
		passWindows += stats.PassWindows;
		passPeakAlone = max(passPeakAlone, renderAlone);
		skinning.SkinnedMeshes[0] += frameSkinning.SkinnedMeshes[0];
		skinning.SkinnedMeshes[1] += frameSkinning.SkinnedMeshes[1];
		for (Int i = 0; i < DX8SkinningClass::REJECT_COUNT; ++i)
		{
			skinning.Rejections[i] += frameSkinning.Rejections[i];
		}

		if (instancingFrames % 600 == 0)
		{
			const DX8InstancingStatsStruct::SceneStruct &mainScene = scenes[DX8InstancingStatsStruct::SCENE_MAIN];
			const DX8InstancingStatsStruct::SceneStruct &depthScene = scenes[DX8InstancingStatsStruct::SCENE_SHADOW_DEPTH];
			RENDER_LOG(("Instancing: render %d, %d draw calls, %d skins; main %d rigid, eligible by group 1:%d 2-3:%d 4-15:%d 16+:%d, instanced %d meshes in %d calls; depth %d rigid, eligible 1:%d 2-3:%d 4-15:%d 16+:%d, instanced %d meshes in %d calls; passes receive %d specular %d other %d; fallbacks clip %d fog %d resource %d lights %d",
				instancingFrames, Debug_Statistics::Get_Draw_Calls(), Debug_Statistics::Get_DX8_Skin_Renders(),
				mainScene.RigidDraws, mainScene.EligibleDraws[0], mainScene.EligibleDraws[1], mainScene.EligibleDraws[2], mainScene.EligibleDraws[3],
				mainScene.InstancedMeshes, mainScene.InstancedCalls,
				depthScene.RigidDraws, depthScene.EligibleDraws[0], depthScene.EligibleDraws[1], depthScene.EligibleDraws[2], depthScene.EligibleDraws[3],
				depthScene.InstancedMeshes, depthScene.InstancedCalls,
				receiveDraws, specularDraws, otherPassDraws,
				rejections[DX8InstancingClass::REJECT_CLIP_PLANE], rejections[DX8InstancingClass::REJECT_FOG],
				rejections[DX8InstancingClass::REJECT_RESOURCE],
				rejections[DX8InstancingClass::REJECT_LIGHTS]));
			RENDER_LOG(("Skinning: render %d, skinned %d main %d depth; left to the CPU by state %d model %d mesh %d category %d pass %d",
				instancingFrames, skinning.SkinnedMeshes[0], skinning.SkinnedMeshes[1],
				skinning.Rejections[DX8SkinningClass::REJECT_STATE], skinning.Rejections[DX8SkinningClass::REJECT_MODEL],
				skinning.Rejections[DX8SkinningClass::REJECT_MESH], skinning.Rejections[DX8SkinningClass::REJECT_CATEGORY],
				skinning.Rejections[DX8SkinningClass::REJECT_PASS]));
			// Each pass drawn alone installs and removes its shader state for that one mesh.
			RENDER_LOG(("Material passes: render %d, %d batched in %d windows; alone outside the lit scene %d, sorting %d, unbound %d, not a window pass %d, override %d, skin %d, delayed %d; most alone in one render %d",
				instancingFrames, passPaths[DX8InstancingStatsStruct::PASS_PATH_WINDOW], passWindows,
				passPaths[DX8InstancingStatsStruct::PASS_PATH_NOT_LIT], passPaths[DX8InstancingStatsStruct::PASS_PATH_SORTING],
				passPaths[DX8InstancingStatsStruct::PASS_PATH_UNBOUND], passPaths[DX8InstancingStatsStruct::PASS_PATH_NOT_WINDOW_PASS],
				passPaths[DX8InstancingStatsStruct::PASS_PATH_OVERRIDE], passPaths[DX8InstancingStatsStruct::PASS_PATH_SKIN],
				passPaths[DX8InstancingStatsStruct::PASS_PATH_DELAYED], passPeakAlone));

			memset(scenes, 0, sizeof(scenes));
			memset(passPaths, 0, sizeof(passPaths));
			passWindows = 0;
			passPeakAlone = 0;
			receiveDraws = 0;
			specularDraws = 0;
			otherPassDraws = 0;
			memset(rejections, 0, sizeof(rejections));
			memset(&skinning, 0, sizeof(skinning));
		}
		++instancingFrames;
	}

	// Fill the shadow map before anything is queued for the main scene, because the
	// depth pass flushes the mesh renderer and would otherwise consume those objects.
	if (TheW3DShadowMap != nullptr && m_customPassMode == SCENE_PASS_DEFAULT)
	{
		TheW3DShadowMap->followResolution();
	}
	if (TheW3DShadowMap != nullptr && TheW3DShadowMap->isAvailable() &&
		TheW3DShadowManager != nullptr &&
		m_customPassMode == SCENE_PASS_DEFAULT &&
		Get_Extra_Pass_Polygon_Mode() == EXTRA_PASS_DISABLE &&
		!ShaderClass::Is_Backface_Culling_Inverted())
	{
		// The 3D and 2D options still decide which objects cast, and this one how they are drawn.
		if (TheGlobalData->m_useShadowMap && (TheGlobalData->m_useShadowVolumes || TheGlobalData->m_useShadowDecals))
		{
			TheW3DShadowMap->setShadowColor(TheW3DShadowManager->getShadowColor());
			TheW3DShadowMap->updateFrustum(rinfo.Camera, TheW3DShadowManager->getLightPosWorld(0),
				TheGlobalData->m_shadowMapMinSunElevation);
			TheW3DShadowMap->renderDepthPass(rinfo);
		}
		else
		{
			TheW3DShadowMap->clearDepth();
		}
	}

	// Mirrors shade only in the main scene's own draws, which start once the shadow map has its casters.
	if (TheW3DPlanarMirrors != nullptr && m_customPassMode == SCENE_PASS_DEFAULT && Get_Extra_Pass_Polygon_Mode() == EXTRA_PASS_DISABLE &&
		!m_planarMirrorPass && !ShaderClass::Is_Backface_Culling_Inverted())
	{
		TheW3DPlanarMirrors->beginScenePass();
	}

	//terrain needs to be rendered first
	if (terrainObject)	// Don't check visibility - terrain is always visible. jba.
	{
		// Terrain stays culled in the mirror, where its undersides would cover shallow water with ground.
		const bool doubleSided = ShaderClass::Is_Double_Sided_Forced();
		if (doubleSided)
		{
			ShaderClass::Force_Double_Sided(false);
		}
		robj=terrainObject;
		rinfo.light_environment = nullptr;		// Terrain is self lit.
		rinfo.Camera.Set_User_Data(this);	//pass the scene to terrain via user data.
		if (m_customPassMode == SCENE_PASS_DEFAULT && m_shroudMaterialPass)
		{
			rinfo.Push_Material_Pass(m_shroudMaterialPass);
			robj->Render(rinfo);
			rinfo.Pop_Material_Pass();
		}
		else if (m_customPassMode == SCENE_PASS_ALPHA_MASK && m_maskMaterialPass)
		{
			rinfo.Push_Material_Pass(m_maskMaterialPass);
			robj->Render(rinfo);
			rinfo.Pop_Material_Pass();
		}
		else
		robj->Render(rinfo);
		if (doubleSided)
		{
			ShaderClass::Force_Double_Sided(true);
		}
	}

	if (m_drawTerrainOnly) {
		return;
	}
#ifdef EXTENDED_STATS
	if (DX8Wrapper::stats.m_disableObjects) {
		return;
	}
#endif

	// loop through all render objects in the list:
	for (it.First(&RenderList); !it.Is_Done();)
	{
		// get the render object
		robj = it.Peek_Obj();
 		it.Next();	//advance to next object in case this one gets deleted during renderOneObject().

		if (robj->Class_ID() == RenderObjClass::CLASSID_TILEMAP)
			continue;	//we already rendered terrain

		if (robj->Is_Really_Visible()) {
			DrawableInfo *drawInfo = (DrawableInfo *)robj->Get_User_Data();
			Drawable *draw=nullptr;
			if (drawInfo)
				draw = drawInfo->m_drawable;
#ifdef USE_NON_STENCIL_OCCLUSION
			if (!(draw && drawInfo->m_flags & DrawableInfo::ERF_DELAYED_RENDER))	//model rendering is delayed for some reason until end of normal scene
#else
			if (!(draw && drawInfo->m_flags & (DrawableInfo::ERF_DELAYED_RENDER|DrawableInfo::ERF_POTENTIAL_OCCLUDER|DrawableInfo::ERF_IS_NON_OCCLUDER_OR_OCCLUDEE)))	//in this mode we delay almost all objects in order to do correct sorting with stencil.
#endif
				renderOneObject(rinfo, robj, localPlayerIndex);
		}
	}

	//Tell shadow manager to render shadows at the end of this frame
	//Don't draw shadows if there is no terrain present.
	if (TheW3DShadowManager && terrainObject && !ShaderClass::Is_Backface_Culling_Inverted() &&
		Get_Extra_Pass_Polygon_Mode() == EXTRA_PASS_DISABLE)
	{
		TheW3DShadowManager->queueShadows(TRUE);
	}

	// only render particles once per frame
	if (terrainObject != nullptr && TheParticleSystemManager != nullptr &&
		Get_Extra_Pass_Polygon_Mode() == EXTRA_PASS_DISABLE && !m_planarMirrorPass)
	{
		TheParticleSystemManager->queueParticleRender();
	}
}

/**Convert a player index to a color index, we use this because color indices are
assigned in left-right binary flipped fashion so as not to occupy lower bits unless
necessary.  This is used because lower bits are free for use by stencil shadow
rendering*/
#define NUMBER_PLAYER_COLOR_BITS 4	//need 4 bits to encode 8 players because indices start at 1 (not 0).
Int playerIndexToColorIndex(Int playerIndex)
{
	Int tmp=playerIndex;
	Int result=0;
	Int flippedPosition;

	//Player index is stored in 4 bits
	for (Int i=0; i<NUMBER_PLAYER_COLOR_BITS; i++)
	{
		flippedPosition = NUMBER_PLAYER_COLOR_BITS-1-i;	//correct position of bit after it's flipped left/right

		if (flippedPosition > i)
		{
			//shifting left
			result |= (tmp & (1<<i))<<(flippedPosition-i);
		}
		else
		{
			//shifting right
			result |= (tmp & (1<<i))>>(i-flippedPosition);
		}
	}
	return result;
}

/**Utility function used to render a full screen quad with the specified color and
stencil mask*/
void renderStenciledPlayerColor( UnsignedInt color, UnsignedInt stencilRef, Bool clear=FALSE)
{
	struct _TRANSLITVERTEX {
	    Vector4 p;
		DWORD color;   // diffuse color
	} v[4];

	Int xpos, ypos, width, height;

	TheTacticalView->getOrigin(&xpos,&ypos);
	width=TheTacticalView->getWidth();
	height=TheTacticalView->getHeight();
	const Real targetScale = W3DShaderManager::getScreenToTargetScale();

    v[0].p.Set((xpos+width)*targetScale, (ypos+height)*targetScale, 0.0f, 1.0f );
    v[1].p.Set((xpos+width)*targetScale, 0, 0.0f, 1.0f );
    v[2].p.Set(xpos*targetScale, (ypos+height)*targetScale, 0.0f, 1.0f );
    v[3].p.Set(xpos*targetScale,  0, 0.0f, 1.0f );
    v[0].color = color;
    v[1].color = color;
    v[2].color = color;
    v[3].color = color;

	Renderer::Set_Shader(PlayerColorShader);
	VertexMaterialClass *vmat=VertexMaterialClass::Get_Preset(VertexMaterialClass::PRELIT_DIFFUSE);
	Renderer::Set_Material(vmat);
	REF_PTR_RELEASE(vmat);
	Renderer::Apply_Render_State_Changes();	//force update all render states

	LPDIRECT3DDEVICE8 m_pDev=DX8Wrapper::_Get_D3D_Device8();

	if (!m_pDev)
		return;	//need device to render anything.

	//draw polygons like this is very inefficient but for only 2 triangles, it's
	//not worth bothering with index/vertex buffers.
	DX8_SET_FVF(m_pDev, D3DFVF_XYZRHW | D3DFVF_DIFFUSE);

	// Set stencil states
	DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILENABLE, TRUE );
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ZENABLE, TRUE );
	DWORD	oldColorWriteEnable=0x12345678;
	if (clear)
	{
		//we want to clear the stencil buffer to some known value wherever a player index is stored
		Int occludedMask=TheW3DShadowManager->getStencilShadowMask();
		DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILREF,      0x80808080 );
		DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILMASK,     occludedMask );	//isolate bits containing occluder|playerIndex
		DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILWRITEMASK,0xffffffff );
		DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILFUNC,  D3DCMP_LESS );	//only draw to pixels that match the reference value
		DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILZFAIL, D3DSTENCILOP_REPLACE );
		DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILPASS,  D3DSTENCILOP_REPLACE );	//pixels which had occluded player colors, get MSB set.
		DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILFAIL,  D3DSTENCILOP_ZERO );	//pixels which had no occluded player colors are cleared.
		DX8Wrapper::Set_DX8_Render_State(D3DRS_ZFUNC, D3DCMP_NEVER  );	//fail all access to the frame buffer to improve memory bandwidth

		//disable writes to color buffer
		if (DX8Wrapper::Get_Current_Caps()->Get_DX8_Caps().PrimitiveMiscCaps & D3DPMISCCAPS_COLORWRITEENABLE)
		{
			DX8Wrapper::_Get_D3D_Device8()->GetRenderState(D3DRS_COLORWRITEENABLE, &oldColorWriteEnable);
			DX8Wrapper::Set_DX8_Render_State(D3DRS_COLORWRITEENABLE,0);
		}
		else
		{
			//device does not support disabling writes to color buffer so fake it through alpha blending
			Renderer::Set_Alpha_Blend_Enable(true);
			Renderer::Set_Blend_Factors(RenderBlend_Zero, RenderBlend_One);
		}
	}
	else
	{
		DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILREF,      stencilRef );
		DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILMASK,     MarkShadowReceivers ? ~(DWORD)W3DShadowMap::SCREEN_RECEIVER_STENCIL_BIT : 0xffffffff );
		DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILWRITEMASK,0xffffffff );
		DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILFUNC,  D3DCMP_EQUAL );
		DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILZFAIL, D3DSTENCILOP_KEEP );
		DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILPASS,  D3DSTENCILOP_KEEP );
		DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILFAIL,  D3DSTENCILOP_KEEP );

		//Make occluded pixels transparent
		Renderer::Set_Alpha_Blend_Enable(true);
		Renderer::Set_Blend_Factors(RenderBlend_SrcAlpha, RenderBlend_InvSrcAlpha);
	}

	if (DX8Wrapper::_Is_Triangle_Draw_Enabled())
		m_pDev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, v, sizeof(_TRANSLITVERTEX));

	// turn off the stencil buffer
	DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILENABLE, FALSE );
	Renderer::Set_Alpha_Blend_Enable(false);	//restore shader state
	Renderer::Set_Blend_Factors(RenderBlend_One, RenderBlend_Zero);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ZFUNC, D3DCMP_ALWAYS);

	if (oldColorWriteEnable != 0x12345678)
		DX8Wrapper::Set_DX8_Render_State(D3DRS_COLORWRITEENABLE,oldColorWriteEnable);

}

#define MAX_VISIBLE_OCCLUDED_PLAYER_OBJECTS	512 //maximum number of occluded objects permitted per player
void RTS3DScene::flushOccludedObjectsIntoStencil(RenderInfoClass & rinfo)
{
	RenderObjClass *robj;
	Drawable *draw;
	RenderObjClass *playerObjects[MAX_PLAYER_COUNT][MAX_VISIBLE_OCCLUDED_PLAYER_OBJECTS];
	RenderObjClass **lastPlayerObject[MAX_PLAYER_COUNT];
	Int playerColorIndex[MAX_PLAYER_COUNT];
	Int visiblePlayerColors[MAX_PLAYER_COUNT];	///<color assigned to each of the visible players
	Int numObjects;
	Vector3 hsv,rgb;

	Int usedPlayerColorIndex=1;
	Int numVisiblePlayerColors=0;

	//Clear pointers into temporary arrays where each player's objects will be stored.
	//We do this so that all objects are sorted by color which reduces the number of
	//state changes needed when drawing them.
	for (Int i=0; i<MAX_PLAYER_COUNT; i++)
	{
		lastPlayerObject[i]=&playerObjects[i][0];
		playerColorIndex[i]=-1;
	}

	// Occludees and occluders are objects too, so their stencil writes carry the receiver bit.
	const Int receiverBit = MarkShadowReceivers ? W3DShadowMap::SCREEN_RECEIVER_STENCIL_BIT : 0;

	//Assume no player colors are visible and all stencil bits are free for use by shadows.
	TheW3DShadowManager->setStencilShadowMask(receiverBit);

	const Int localPlayerIndex = rts::getObservedOrLocalPlayerIndex_Safe();

	if (m_numPotentialOccludees && m_numPotentialOccluders)
	{
		//bucket sort all possibly occluded objects by player index/color.
		Int k=0;
		for (; k<m_numPotentialOccludees; k++)
		{
			robj=m_potentialOccludees[k];

			draw = ((DrawableInfo *)robj->Get_User_Data())->m_drawable;
			Object *object=draw->getObject();

			Int index=object->getControllingPlayer()->getPlayerIndex();

			if ((lastPlayerObject[index]-&playerObjects[index][0]) >= MAX_VISIBLE_OCCLUDED_PLAYER_OBJECTS)
			{
				DEBUG_CRASH(("Exceeded Maximum Number of potentially occluded models"));
				continue;
			}

			*lastPlayerObject[index] = robj;
			lastPlayerObject[index]++;	//increment to next object
		}

		DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILENABLE, TRUE );
		DX8Wrapper::Set_DX8_Render_State(D3DRS_ZENABLE, TRUE );
		DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILMASK, 0xffffffff);
		DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILWRITEMASK, 0xffffffff);
		//Always store player index into stencil unless it is occluded by another
		//player's potentially occluded objects.
		DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILFUNC,  D3DCMP_ALWAYS );
		DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILZFAIL, D3DSTENCILOP_KEEP );
		DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILFAIL,  D3DSTENCILOP_KEEP );
		DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILPASS,  D3DSTENCILOP_REPLACE );

		//Find out which player indices are actually used and remap them to
		//a color index.  Render all objects using the same color index at once.
		//We render potential occludees first because this allows them to z-sort correctly
		//when they are behind an occluder.
		for (k=0; k<MAX_PLAYER_COUNT; k++)
		{
			if ((numObjects=lastPlayerObject[k]-&playerObjects[k][0]) != 0)
			{
				//this player has some objects so draw them using his color index.
				if (playerColorIndex[k]==-1)	//color index not assigned yet?
				{
					//assign a new color index to this player
					playerColorIndex[k]=playerIndexToColorIndex(usedPlayerColorIndex++);
					//assign a color to this index by copying it from the controlling player
					//of all objects in this list.
					draw = ((DrawableInfo *)playerObjects[k][0]->Get_User_Data())->m_drawable;
					Object *object=draw->getObject();

					Int color=object->getControllingPlayer()->getPlayerColor();
					RGB_To_HSV(hsv,Vector3(((color>>16)&0xff)/255.0f,((color>>8)&0xff)/255.0f,(color &0xff)/255.0f));
					hsv.Z*=TheGlobalData->m_occludedLuminanceScale;
					HSV_To_RGB(rgb,hsv);
					visiblePlayerColors[numVisiblePlayerColors++]=DX8Wrapper::Convert_Color(rgb,0.5f);
				}

				Int thisPlayerColorIndex=playerColorIndex[k];

				//Store this object's color index into bits 3-6 of stencil buffer
				DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILREF, (thisPlayerColorIndex<<3) | receiverBit);

				//Render all of this player's objects for which we care when they are occluded.
				RenderObjClass **renderList=&playerObjects[k][0];
				for (Int j=0; j<numObjects; j++)
				{
					DrawableInfo *drawInfo=((DrawableInfo *)(*renderList)->Get_User_Data());
					if (drawInfo->m_flags & DrawableInfo::ERF_IS_TRANSLUCENT)
					{
						// TheSuperHackers @info This only draws the occlusion of translucent objects.
						TheDX8MeshRenderer.Flush();	//render all the submitted meshes using current stencil function
						SHD_FLUSH;
						//Disable writing to color buffer since translucent objects are rendered at end of frame.
						// Nothing is drawn here yet, so the pixel keeps the receiver bit of what shows through.
						DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILWRITEMASK, ~(DWORD)receiverBit);
						DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILFUNC,  D3DCMP_NEVER );	//never allow frame buffer writes.
						DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILFAIL,  D3DSTENCILOP_REPLACE );	//always replace existing stencil value
						renderOneObject(rinfo, (*renderList), localPlayerIndex);
						TheDX8MeshRenderer.Flush();	//render all the submitted meshes using current stencil function
						SHD_FLUSH;
						DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILFAIL,  D3DSTENCILOP_KEEP );
						DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILFUNC,  D3DCMP_ALWAYS );
						DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILWRITEMASK, 0xffffffff);
					}
					else
					{
						renderOneObject(rinfo, (*renderList), localPlayerIndex);
					}
					renderList++;	//advance to next object
				}

				TheDX8MeshRenderer.Flush();	//render all the submitted meshes using current stencil function
			}
		}
		//Stencil buffer is now filled with color indices of potentially occluded objects.  We now draw
		//non-occluder or occludee objects such as small rocks, shrubs, etc. which we don't care about
		//but need to render here so that they don't interfere with building occlusion.
		DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILENABLE, FALSE );	//these objects are not stored in stencil
		if (MarkShadowReceivers)
		{
			Begin_Receiver_Mark(TRUE);
		}
		RenderObjClass **nonOccluderOrOccludeeList=m_nonOccludersOrOccludees;
		for (k=0; k<m_numNonOccluderOrOccludee; k++)
		{
			renderOneObject(rinfo, (*nonOccluderOrOccludeeList), localPlayerIndex);
			nonOccluderOrOccludeeList++;	//advance to next one
		}
		TheDX8MeshRenderer.Flush();	//render all the submitted meshes using current stencil function

		//Stencil buffer is now filled with color indices of potentially occluded objects.  We now draw
		//occluder objects so they cover up and modify stencil MSB wherever they are in front of other objects.
		DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILENABLE, TRUE );
		DX8Wrapper::Set_DX8_Render_State(D3DRS_ZENABLE, TRUE );
		DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILREF, 0xffffffff);
		DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILMASK, 0xffffffff);	//isolate lowest player color
		DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILWRITEMASK, 0x80 | receiverBit);	//only write to MSB
		DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILFUNC,  D3DCMP_ALWAYS );	//check if player colors stored in pixel
		DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILZFAIL, D3DSTENCILOP_KEEP );
		DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILFAIL,  D3DSTENCILOP_KEEP );
		DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILPASS,  D3DSTENCILOP_REPLACE );

		//Render all potential occluders on top of already rendered potential occludees.
		RenderObjClass **occluderList=m_potentialOccluders;
		for (k=0; k<m_numPotentialOccluders; k++)
		{
			renderOneObject(rinfo, (*occluderList), localPlayerIndex);
			occluderList++;	//advance to next one
		}

		TheDX8MeshRenderer.Flush();	//render all the submitted meshes using current stencil function

		//We now have a stencil buffer where pixels that are occluded have a bit pattern of 1INDX000.
		//INDX contains the occluded player's color index.  We walk through all the player colors and
		//draw them wherever the stencil matches the color's index.
		Int usedPlayerColorBits=0;
		for (k=0; k<numVisiblePlayerColors; k++)
		{
			Int color=visiblePlayerColors[k];
			Int stencilRef=(playerIndexToColorIndex(k+1)<<3)|0x80;
			renderStenciledPlayerColor(color,stencilRef);
			usedPlayerColorBits |= stencilRef;	//keep track of all bits used for occlusion/player colors.
		}

		TheW3DShadowManager->setStencilShadowMask(usedPlayerColorBits | receiverBit);
		if (numVisiblePlayerColors >= 8 && TheGlobalData->m_useShadowVolumes && !MarkShadowReceivers)
		{
			//for cases where we have 8 or more visible players, we're only left with 3 bits to store
			//stencil shadows.  That's probably not enough since it will only allow 7 overlapping shadows.
			//So we clear the stencil buffer, leaving only the MSB set on any occluded player pixels so that
			//shadow code knows not to overwrite these pixels.
			renderStenciledPlayerColor(0,0, TRUE);
			TheW3DShadowManager->setStencilShadowMask(0x80808080);	//msb indicates occluded player pixels so ignore it when filling screen with shadow
		}

		DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILENABLE, FALSE );
	}
	else
	if (m_numNonOccluderOrOccludee || m_numPotentialOccluders || m_numPotentialOccludees)
	{
		//no occluded objects so don't need to render anything special.  Just draw the queued up
		//objects like normal because they were skipped in the main scene traversal.

		RenderObjClass **occludeeList=m_potentialOccludees;
		Int k=0;
		for (; k<m_numPotentialOccludees; k++)
		{
			// TheSuperHackers @bugfix xezon 18/10/2025 No longer draws translucent objects
			// as non-translucent ones here. They are drawn in another pass.
			DrawableInfo *drawInfo = static_cast<DrawableInfo *>((*occludeeList)->Get_User_Data());
			if ((drawInfo->m_flags & DrawableInfo::ERF_IS_TRANSLUCENT) == 0)
			{
				renderOneObject(rinfo, (*occludeeList), localPlayerIndex);
			}
			occludeeList++;	//advance to next one
		}

		RenderObjClass **occluderList=m_potentialOccluders;
		for (k=0; k<m_numPotentialOccluders; k++)
		{
			renderOneObject(rinfo, (*occluderList), localPlayerIndex);
			occluderList++;	//advance to next one
		}

		RenderObjClass **nonOccluderOrOccludeeList=m_nonOccludersOrOccludees;
		for (k=0; k<m_numNonOccluderOrOccludee; k++)
		{
			renderOneObject(rinfo, (*nonOccluderOrOccludeeList), localPlayerIndex);
			nonOccluderOrOccludeeList++;	//advance to next one
		}
		if (MarkShadowReceivers)
		{
			Begin_Receiver_Mark(TRUE);
		}
		TheDX8MeshRenderer.Flush();	//render all the submitted meshes using current stencil function
		if (MarkShadowReceivers)
		{
			End_Receiver_Mark();
		}
	}

	//Reset scene ambient because we sometimes mess around with it to make objects
	//glow, etc. when processing drawables.  This is a good place to do it because this
	//function gets called right after we flush regular render objects.
	DX8Wrapper::Set_DX8_Render_State(D3DRS_AMBIENT,DX8Wrapper::Convert_Color(this->Get_Ambient_Light(),0.0f));
}

/*Version which does not require stencil buffer*/
void RTS3DScene::flushOccludedObjects(RenderInfoClass & rinfo)
{
	RenderObjClass *robj;
	Drawable *draw;

	TheW3DShadowManager->setStencilShadowMask(0);

	if (m_occludedObjectsCount)
	{
		const Int localPlayerIndex = rts::getObservedOrLocalPlayerIndex_Safe();

		if (Renderer::Has_Stencil())	//just in case we have shadows, disable them over occluded pixels.
		{
			//Set all stencil pixels of potentially occluded objects to 128.
			DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILENABLE, TRUE );
			DX8Wrapper::Set_DX8_Render_State(D3DRS_ZENABLE, TRUE );
			DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILREF,      128 );
			DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILMASK,     0xffffffff );
			DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILWRITEMASK,0xffffffff );
			DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILZFAIL, D3DSTENCILOP_KEEP );
			DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILFAIL,  D3DSTENCILOP_KEEP );
			DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILPASS,  D3DSTENCILOP_REPLACE );
			DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILFUNC,  D3DCMP_ALWAYS );
		}

		//First draw all the solid colored models
		///@todo: Optimize this so that the extra passes don't actually install the material since it's all the same.
		rinfo.Push_Override_Flags(RenderInfoClass::RINFO_OVERRIDE_ADDITIONAL_PASSES_ONLY);	//disable textures
		Int i=0;
		for (; i<m_occludedObjectsCount; i++)
		{
			robj=m_potentialOccludees[i];

			draw = ((DrawableInfo *)robj->Get_User_Data())->m_drawable;
			Object *object=draw->getObject();

			Int index=object->getControllingPlayer()->getPlayerIndex();

			rinfo.Push_Material_Pass(m_occludedMaterialPass[index]);
			robj->Render(rinfo);
			rinfo.Pop_Material_Pass();
		}
		rinfo.Pop_Override_Flags();
		TheDX8MeshRenderer.Flush();

		//Now draw the normal models so they cover up the colored models on any pixels that

		//Now draw the normal models so they cover up the colored models on any pixels that
		//Normal models will clear stencil value from 128 back to 0 where the object pixels are
		//not occluded but will leave  128 in stencil where still occluded.
		if (Renderer::Has_Stencil())
			DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILREF,      0 );

		for (i=0; i<m_occludedObjectsCount; i++)
		{
			robj=m_potentialOccludees[i];
			renderOneObject(rinfo, robj, localPlayerIndex);//WW3D::Render(*robj,rinfo);
		}

		//Flush all the submitted translucent objects.
		TheDX8MeshRenderer.Flush();
		m_occludedObjectsCount = 0;
		DX8Wrapper::Set_DX8_Render_State(D3DRS_STENCILENABLE, FALSE );
		TheW3DShadowManager->setStencilShadowMask(0x80808080);	//upper MSB always contains flag indicating occluded player color.
	}

	//Reset scene ambient because we sometimes mess around with it to make objects
	//glow, etc. when processing drawables.  This is a good place to do it because this
	//function gets called right after we flush regular render objects.
	DX8Wrapper::Set_DX8_Render_State(D3DRS_AMBIENT,DX8Wrapper::Convert_Color(this->Get_Ambient_Light(),0.0f));
}

void RTS3DScene::flushTranslucentObjects(RenderInfoClass & rinfo)
{
	RenderObjClass *robj;
	Drawable *draw;

	if (m_translucentObjectsCount)
	{
		const Int localPlayerIndex = rts::getObservedOrLocalPlayerIndex_Safe();

		for (Int i=0; i<m_translucentObjectsCount; i++)
		{
			robj=m_translucentObjectsBuffer[i];
			draw = ((DrawableInfo *)robj->Get_User_Data())->m_drawable;

			rinfo.alphaOverride = draw->getEffectiveOpacity();
			rinfo.emissiveOverride = draw->getEmissiveOpacity();

			renderOneObject(rinfo, robj, localPlayerIndex);//WW3D::Render(*robj,rinfo);
		}

		//Flush all the submitted translucent objects.
		TheDX8MeshRenderer.Flush();
		WW3D::Render_And_Clear_Static_Sort_Lists(rinfo);	//draws things like water
		rinfo.alphaOverride = 1.0f;	//disable forced alpha
		rinfo.emissiveOverride = 1.0f;	//disable forced alpha
		m_translucentObjectsCount = 0;
	}

	//Reset scene ambient because we sometimes mess around with it to make objects
	//glow, etc. when processing drawables.  This is a good place to do it because this
	//function gets called right after we flush regular render objects.
	DX8Wrapper::Set_DX8_Render_State(D3DRS_AMBIENT,DX8Wrapper::Convert_Color(this->Get_Ambient_Light(),0.0f));
}

//=============================================================================
// RTS3DScene::addDynamicLight
//=============================================================================
/** Adds a dynamic light. */
//=============================================================================
void RTS3DScene::addDynamicLight(W3DDynamicLight * obj)
{
	m_dynamicLightList.Add(obj);
	UpdateList.Add(obj);
}

// The lights nearest the middle of the view may be drawn per pixel. Each draw then takes its own
// share of them, and the terrain's vertex lighting keeps what its tiles have no room for.
namespace
{
	struct PixelLightCandidate
	{
		W3DDynamicLight *light;
		W3DShaderManager::PixelLight value;
		Real gap;		///< how far outside the light's reach the screen centre is, in screen units
		Real score;		///< reach times brightness, for lights at an equal gap
	};

	bool Pixel_Light_Before(const PixelLightCandidate &a, const PixelLightCandidate &b)
	{
		if (a.gap != b.gap)
		{
			return a.gap < b.gap;
		}
		return a.score > b.score;
	}

	Bool Tune_Emissive_Light(W3DShaderManager::PixelLight &light, Real maxRadius, Real brightness)
	{
		if (!(brightness > 0.0f))
		{
			return FALSE;
		}
		if (maxRadius > 0.0f && light.outerRadius > maxRadius)
		{
			light.innerRadius *= maxRadius / light.outerRadius;
			light.outerRadius = maxRadius;
		}
		light.diffuse = light.diffuse * brightness;
		return TRUE;
	}
}

// The lights, the shadow map and the main pass all read the skeletons, and find them done. The rest update as they draw.
void RTS3DScene::updateAnimations(RenderInfoClass &rinfo)
{
	CameraClass &camera = rinfo.Camera;
	static std::vector<HLodClass *> objects;
	objects.clear();

	RefRenderObjListIterator it(&RenderList);
	for (it.First(); !it.Is_Done(); it.Next())
	{
		RenderObjClass *object = it.Peek_Obj();
		if (object->Class_ID() != RenderObjClass::CLASSID_HLOD || !object->Is_Not_Hidden_At_All())
		{
			continue;
		}
		const SphereClass &bounds = object->Get_Bounding_Sphere();
		if (!camera.Cull_Sphere(SphereClass(bounds.Center, bounds.Radius + 120.0f)))
		{
			objects.push_back((HLodClass *)object);
		}
	}

	// An object writes only its own skeleton and sub-objects.
	HLodClass::Begin_Prepared_View(HLodClass::PREPARED_VIEW_SCENE, camera);
	WBParallel::parallelFor(0, (Int)objects.size(), [&rinfo](int begin, int end)
	{
		for (Int i = begin; i < end; ++i)
		{
			if (!objects[i]->Is_Animation_Thread_Safe())
			{
				continue;
			}
			if (objects[i]->Is_Really_Visible())
			{
				objects[i]->Prepare_View(HLodClass::PREPARED_VIEW_SCENE, rinfo);
			}
			else
			{
				objects[i]->Update_Animation();
			}
		}
	}, 8);
}

void RTS3DScene::updatePixelLights(CameraClass &camera)
{
	static std::vector<PixelLightCandidate> candidates;
	candidates.clear();

	const Bool enabled = W3DShaderManager::supportsPixelLights() && TheGlobalData->m_usePixelLights;
	Vector3 cameraRight;
	camera.Get_Transform().Get_X_Vector(&cameraRight);

	RefRenderObjListIterator it(&m_dynamicLightList);
	for (it.First(); !it.Is_Done(); it.Next())
	{
		W3DDynamicLight *light = (W3DDynamicLight *)it.Peek_Obj();
		light->setPixelIndex(-1);
		if (!enabled || !light->isEnabled() || light->Get_Type() != LightClass::POINT)
		{
			continue;
		}

		// The terrain's vertex lighting skips lights with an inner radius this small.
		double innerRadius, outerRadius;
		light->Get_Far_Attenuation_Range(innerRadius, outerRadius);
		if (innerRadius < 0.1 || outerRadius <= innerRadius || camera.Cull_Sphere(light->Get_Bounding_Sphere()))
		{
			continue;
		}

		Vector3 diffuse;
		Vector3 ambient;
		light->Get_Diffuse(&diffuse);
		light->Get_Ambient(&ambient);
		const Vector3 total = diffuse + ambient;
		const Real score = (Real)outerRadius * max(total.X, max(total.Y, total.Z));
		if (score <= 0.0f)
		{
			continue;
		}

		// Reach covering the screen centre, or a light too near to project, counts as sitting on it.
		PixelLightCandidate candidate;
		candidate.light = light;
		candidate.score = score;
		candidate.gap = 0.0f;
		const Vector3 position = light->Get_Position();
		Vector3 center;
		Vector3 edge;
		if (camera.Project(center, position) != CameraClass::OUTSIDE_NEAR_CLIP &&
			camera.Project(edge, position + cameraRight * (Real)outerRadius) != CameraClass::OUTSIDE_NEAR_CLIP)
		{
			const Real distance = sqrt(center.X * center.X + center.Y * center.Y);
			const Real reach = sqrt((edge.X - center.X) * (edge.X - center.X) + (edge.Y - center.Y) * (edge.Y - center.Y));
			candidate.gap = max(distance - reach, 0.0f);
		}
		candidates.push_back(candidate);
	}

	if (enabled && TheGlobalData->m_useDynamicLights && TheGlobalData->m_usePathTracing &&
		TheGlobalData->m_pathTracingLightBrightness > 0.0f &&
		m_customPassMode == SCENE_PASS_DEFAULT && !m_drawTerrainOnly)
	{
		m_emissiveLights.begin(camera);
		static std::vector<W3DEmissiveLights::Source> lightSources;
		lightSources.clear();
		const Int localPlayerIndex = rts::getObservedOrLocalPlayerIndex_Safe();
		RefRenderObjListIterator objects(&RenderList);
		for (objects.First(); !objects.Is_Done(); objects.Next())
		{
			RenderObjClass *object = objects.Peek_Obj();
			DrawableInfo *info = (DrawableInfo *)object->Get_User_Data();
			Drawable *draw = info != nullptr ? info->m_drawable : nullptr;
			if ((draw == nullptr && (!TheGlobalData->m_isWorldBuilder || info != nullptr)) ||
				(draw != nullptr && (draw->testDrawableStatus(DRAWABLE_STATUS_NO_SHADERS) ||
				draw->isDrawableEffectivelyHidden() || draw->getFullyObscuredByShroud() ||
				(draw->getObject() != nullptr && draw->getObject()->getShroudedStatus(localPlayerIndex) >= OBJECTSHROUD_FOGGED))))
			{
				continue;
			}
			const SphereClass &bounds = object->Get_Bounding_Sphere();
			if (!camera.Cull_Sphere(SphereClass(bounds.Center, bounds.Radius + 120.0f)))
			{
				W3DEmissiveLights::Source source;
				source.object = object;
				source.drawable = draw;
				lightSources.push_back(source);
			}
		}
		m_emissiveLights.addSources(camera, lightSources);
		const std::vector<W3DShaderManager::PixelLight> &emissive = m_emissiveLights.finish(camera);
		std::vector<W3DShaderManager::PixelLight> sources(emissive);
		if (TheW3DLaserGlow != nullptr)
		{
			TheW3DLaserGlow->appendObjectLights(sources);
		}
		// In fast mode one deferred draw takes every light meant for ground and objects alike, which spares each surface a pass per group.
		const Bool deferred = TheGlobalData->m_pathTracingFast && TheW3DDeferredLights != nullptr && TheW3DDeferredLights->isEnabled();
		static std::vector<W3DShaderManager::PixelLight> deferredLights;
		deferredLights.clear();
		for (size_t i = 0; i < sources.size(); i++)
		{
			W3DShaderManager::PixelLight light = sources[i];
			if (!Tune_Emissive_Light(light, TheGlobalData->m_pathTracingLightMaxRadius, TheGlobalData->m_pathTracingLightBrightness) ||
				camera.Cull_Sphere(SphereClass(light.position, light.outerRadius)))
			{
				continue;
			}
			if (deferred && (light.splitAtGround || (!light.terrainOnly && !light.objectsOnly)))
			{
				deferredLights.push_back(light);
				continue;
			}
			PixelLightCandidate candidate;
			candidate.light = nullptr;
			candidate.value = light;
			candidate.score = light.outerRadius * max(light.diffuse.X, max(light.diffuse.Y, light.diffuse.Z));
			candidate.gap = 0.0f;
			Vector3 center;
			Vector3 edge;
			if (camera.Project(center, light.position) != CameraClass::OUTSIDE_NEAR_CLIP &&
				camera.Project(edge, light.position + cameraRight * light.outerRadius) != CameraClass::OUTSIDE_NEAR_CLIP)
			{
				candidate.gap = max(sqrtf(center.X * center.X + center.Y * center.Y) - (edge - center).Length(), 0.0f);
			}
			candidates.push_back(candidate);
		}
		if (TheW3DDeferredLights != nullptr)
		{
			TheW3DDeferredLights->setLights(deferredLights);
		}
	}

	std::sort(candidates.begin(), candidates.end(), Pixel_Light_Before);
	const Int count = TheGlobalData->m_usePathTracing ? (Int)candidates.size()
		: min((Int)candidates.size(), (Int)W3DShaderManager::MAX_PIXEL_LIGHT_CANDIDATES);

	std::vector<W3DShaderManager::PixelLight> lights(max(count, 1));
	for (Int i = 0; i < count; i++)
	{
		W3DDynamicLight *light = candidates[i].light;
		if (light == nullptr)
		{
			lights[i] = candidates[i].value;
			continue;
		}
		light->setPixelIndex(i);

		double innerRadius, outerRadius;
		light->Get_Far_Attenuation_Range(innerRadius, outerRadius);
		Vector3 ambient;
		light->Get_Diffuse(&lights[i].diffuse);
		light->Get_Ambient(&ambient);

		// Every game light's ambient is a share of its diffuse, taken here by brightness.
		const Real diffuseBrightness = max(lights[i].diffuse.X, max(lights[i].diffuse.Y, lights[i].diffuse.Z));
		const Real ambientBrightness = max(ambient.X, max(ambient.Y, ambient.Z));
		if (diffuseBrightness > 0.0f)
		{
			lights[i].ambientScale = ambientBrightness / diffuseBrightness;
		}
		else
		{
			lights[i].diffuse = ambient;
			lights[i].ambientScale = 1.0f;
		}

		lights[i].position = light->Get_Position();
		lights[i].innerRadius = (Real)innerRadius;
		lights[i].outerRadius = (Real)outerRadius;
		lights[i].terrainOnly = light->isTerrainOnly();
	}
	W3DShaderManager::setPixelLights(&lights[0], count);
	if (TheW3DGpuLights != nullptr)
	{
		TheW3DGpuLights->update();
	}

	// Sampled every 300 frames, and only when an interval had lights, so quiet stretches stay out of the log.
	static Int pixelLightFrames = 0;
	static Int framesLit = 0;
	static Int peakCount = 0;
	framesLit += (count > 0) ? 1 : 0;
	peakCount = max(peakCount, count);
	if (++pixelLightFrames % 300 == 0)
	{
		if (framesLit > 0)
		{
			RENDER_LOG(("PixelLights: frame %d, terrain %s, units %s, %d of 300 frames lit, at most %d lights at once",
				pixelLightFrames, W3DShaderManager::supportsTerrainPixelLights() ? "per pixel" : "per vertex",
				W3DShaderManager::supportsUnitPixelLights() ? "per pixel" : "fixed function", framesLit, peakCount));
		}
		framesLit = 0;
		peakCount = 0;
	}
}

// Picks the lights that reach the sphere, keeping the strongest first when their count is limited.
Int RTS3DScene::pickObjectPixelLights(const SphereClass &sphere, Int *lights)
{
	const Bool allLights = TheGlobalData->m_usePathTracing;
	const Int limit = W3DShaderManager::MAX_UNIT_PIXEL_LIGHTS;
	Real scores[W3DShaderManager::MAX_UNIT_PIXEL_LIGHTS];
	Int count = 0;

	static std::vector<Int> nearby;
	W3DShaderManager::gatherPixelLights(sphere.Center.X - sphere.Radius, sphere.Center.Y - sphere.Radius,
		sphere.Center.X + sphere.Radius, sphere.Center.Y + sphere.Radius, nearby);
	for (size_t candidate = 0; candidate < nearby.size(); candidate++)
	{
		const Int index = nearby[candidate];
		const W3DShaderManager::PixelLight &pixelLight = W3DShaderManager::getPixelLight(index);
		if (pixelLight.terrainOnly)
		{
			continue;
		}

		// Compared squared, so a light out of reach costs no square root.
		const Real reach = pixelLight.outerRadius + sphere.Radius;
		const Real distanceSquared = (pixelLight.position - sphere.Center).Length2();
		if (pixelLight.outerRadius <= 0.0f || distanceSquared >= reach * reach)
		{
			continue;
		}
		// Each mesh then picks its own lights at draw time, so the object only learns whether one reaches it.
		if (allLights)
		{
			lights[0] = index;
			return 1;
		}

		// Brightness at the sphere's nearest point, with the shader's falloff.
		const Real distance = max(WWMath::Sqrt(distanceSquared) - sphere.Radius, 0.0f);
		const Real ramp = WWMath::Clamp((pixelLight.outerRadius - distance) / (pixelLight.outerRadius - pixelLight.innerRadius), 0.0f, 1.0f);
		const Real falloff = ramp * ramp * (3.0f - 2.0f * ramp);
		const Real brightness = max(pixelLight.diffuse.X, max(pixelLight.diffuse.Y, pixelLight.diffuse.Z)) * (1.0f + pixelLight.ambientScale);
		const Real score = falloff * brightness;

		// Kept sorted, so a full list drops its weakest. Equal scores go by index, whatever order the lights come in.
		Int slot = count;
		while (slot > 0 && (scores[slot - 1] < score || (scores[slot - 1] == score && lights[slot - 1] > index)))
		{
			slot--;
		}
		if (slot >= limit)
		{
			continue;
		}
		const Int last = min(count, limit - 1);
		for (Int i = last; i > slot; i--)
		{
			scores[i] = scores[i - 1];
			lights[i] = lights[i - 1];
		}
		scores[slot] = score;
		lights[slot] = index;
		count = min(count + 1, limit);
	}
	return count;
}

//=============================================================================
// RTS3DScene::addDynamicLight
//=============================================================================
/** Adds a dynamic light. */
//=============================================================================
W3DDynamicLight * RTS3DScene::getADynamicLight()
{
	RefRenderObjListIterator dynaLightIt(&m_dynamicLightList);
	W3DDynamicLight *pLight;
	for (dynaLightIt.First(); !dynaLightIt.Is_Done(); dynaLightIt.Next())
	{
		pLight = (W3DDynamicLight*)dynaLightIt.Peek_Obj();
		if (!pLight->isEnabled()) {
			pLight->setEnabled(true);
			return(pLight);
		}
	}
	pLight = NEW_REF(W3DDynamicLight, ());
	addDynamicLight( pLight );
	pLight->Release_Ref();
	pLight->setEnabled(true);
	return(pLight);
}

//=============================================================================
// RTS3DScene::removeDynamicLight
//=============================================================================
/** Removes a dynamic light. */
//=============================================================================
void RTS3DScene::removeDynamicLight(W3DDynamicLight * obj)
{
	m_dynamicLightList.Remove(obj);
}

//=============================================================================
// RTS3DScene::doRender
//=============================================================================
/** Render the scene */
//=============================================================================
void RTS3DScene::doRender( CameraClass * cam )
{
	m_camera = cam;
	DRAW();
	m_camera = nullptr;

}

//=============================================================================
// RTS3DScene::draw
//=============================================================================
/** Customized render for the 2d scene management */
//=============================================================================
void RTS3DScene::draw()
{
	if (m_camera == nullptr) {
		DEBUG_CRASH(("Null m_camera in RTS3DScene::draw"));
		return;
	}
	WW3D::Render( this, m_camera );
}


///////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////

//=============================================================================
// RTS2DScene::RTS2DScene
//=============================================================================
/** */
//=============================================================================
RTS2DScene::RTS2DScene()
{
	setName("RTS2DScene");
	m_status = NEW_REF( W3DStatusCircle, () );
	Add_Render_Object( m_status );
}

//=============================================================================
// RTS2DScene::~RTS2DScene
//=============================================================================
/** */
//=============================================================================
RTS2DScene::~RTS2DScene()
{
	this->Remove_Render_Object(m_status);
	REF_PTR_RELEASE(m_status);
}

//=============================================================================
// RTS2DScene::Custimized_Render
//=============================================================================
/** Customized render for the 2d scene management */
//=============================================================================
void RTS2DScene::Customized_Render( RenderInfoClass &rinfo )
{
	// call simple scene class renderer
	SimpleSceneClass::Customized_Render( rinfo );
}

//=============================================================================
// RTS2DScene::doRender
//=============================================================================
/** Render the scene */
//=============================================================================
void RTS2DScene::doRender( CameraClass * cam )
{
	m_camera = cam;
	DRAW();
	m_camera = nullptr;
}

//=============================================================================
// RTS2DScene::draw
//=============================================================================
/** Customized render for the 2d scene management */
//=============================================================================
void RTS2DScene::draw()
{
	if (m_camera == nullptr) {
		DEBUG_CRASH(("Null m_camera in RTS2DScene::draw"));
		return;
	}
	WW3D::Render( this, m_camera );
}



///////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////

//=============================================================================
// RTS3DInterfaceScene::RTS3DInterfaceScene
//=============================================================================
/** */
//=============================================================================
RTS3DInterfaceScene::RTS3DInterfaceScene()
{
}

//=============================================================================
// RTS3DInterfaceScene::~RTS3DInterfaceScene
//=============================================================================
/** */
//=============================================================================
RTS3DInterfaceScene::~RTS3DInterfaceScene()
{
}

//=============================================================================
// RTS3DInterfaceScene::Custimized_Render
//=============================================================================
/** Customized render for the 3d interface scene management */
//=============================================================================
void RTS3DInterfaceScene::Customized_Render( RenderInfoClass &rinfo )
{
	// call simple scene class renderer
	SimpleSceneClass::Customized_Render( rinfo );
}



/// The following is an :archive" of a partial attempt at detecting the mapshroud hack
/*
 *

void RTS3DScene::Visibility_Check(CameraClass * camera)
{
#ifdef DIRTY_CONDITION_FLAGS
	StDrawableDirtyStuffLocker lockDirtyStuff;
#endif

	RefRenderObjListIterator it(&RenderList);
	DrawableInfo *drawInfo = nullptr;
	Drawable	*draw = nullptr;
	RenderObjClass * robj;

	m_numPotentialOccluders=0;
	m_numPotentialOccludees=0;
	m_translucentObjectsCount=0;
	m_numNonOccluderOrOccludee=0;

	Int currentFrame=0;
	if (TheGameLogic) currentFrame = TheGameLogic->getFrame();
	if (currentFrame <= TheGlobalData->m_defaultOcclusionDelay)
		currentFrame = TheGlobalData->m_defaultOcclusionDelay+1;	//make sure occlusion is enabled when game starts (frame 0).


	if (ShaderClass::Is_Backface_Culling_Inverted())
	{
		//we are rendering reflections
		///@todo: Have better flag to detect reflection pass

		// Loop over all top-level RenderObjects in this scene. If the bounding sphere is not in front
		// of all the frustum planes, it is invisible.
		for (it.First(); !it.Is_Done(); it.Next()) {

			robj = it.Peek_Obj();

			draw=nullptr;
			drawInfo = (DrawableInfo *)robj->Get_User_Data();
			if (drawInfo)
				draw=drawInfo->m_drawable;

			if( draw )
			{
				if (robj->Is_Force_Visible()) {
					robj->Set_Visible(true);
				} else {
					robj->Set_Visible(draw->getDrawsInMirror() && !camera->Cull_Sphere(robj->Get_Bounding_Sphere()));
				}
			}
			else
			{
				//perform normal culling on non-drawables
				if (robj->Is_Force_Visible()) {
					robj->Set_Visible(true);
				} else {
					robj->Set_Visible(!camera->Cull_Sphere(robj->Get_Bounding_Sphere()));
				}
			}
		}
	}
	else
	{

		// Loop over all top-level RenderObjects in this scene. If the bounding sphere is not in front
		// of all the frustum planes, it is invisible.
		for (it.First(); !it.Is_Done(); it.Next()) {

			robj = it.Peek_Obj();

			if (robj->Is_Force_Visible()) {
				robj->Set_Visible(true);
			} else if (robj->Is_Hidden()) {
				robj->Set_Visible(false);
			} else {

				UnsignedByte isVisible = 0;


        //Cheater Foil
        isVisible |= (UnsignedByte)(camera->Cull_Sphere(robj->Get_Bounding_Sphere()) == FALSE);
        isVisible |= (UnsignedByte)(draw->isDrawableEffectivelyHidden());
        isVisible |= (draw->getFullyObscuredByShroudWithCheatSpy());
				robj->Set_VisibleWithCheatSpy(isVisible);
				if (robj->Is_VisibleWithCheatSpy())//this will clear for the bit set above

				{
					//need to keep track of occluders and ocludees for subsequent code.
					drawInfo = (DrawableInfo *)robj->Get_User_Data();
					if (drawInfo && (draw=drawInfo->m_drawable) != nullptr)
					{

//            now handled above in the cheater foil <<<<<<<<<<<<
//						if (draw->isDrawableEffectivelyHidden() || draw->getFullyObscuredByShroud())
//						{	robj->Set_Visible(false);
//							continue;
//						}
						//assume normal rendering.
						drawInfo->m_flags = DrawableInfo::ERF_IS_NORMAL;	//clear any rendering flags that may be in effect.


						if (draw->getEffectiveOpacity() != 1.0f && m_translucentObjectsCount < TheGlobalData->m_maxVisibleTranslucentObjects)
						{	drawInfo->m_flags |= DrawableInfo::ERF_IS_TRANSLUCENT;	//object is translucent
							m_translucentObjectsBuffer[m_translucentObjectsCount++] = robj;
						}
						if (TheGlobalData->m_enableBehindBuildingMarkers && TheGameLogic->getShowBehindBuildingMarkers())
						{
							//visible drawable. Check if it's either an occluder or occludee
							if (draw->isKindOf(KINDOF_STRUCTURE) && m_numPotentialOccluders < TheGlobalData->m_maxVisibleOccluderObjects)
							{
								//object which could occlude other objects that need to be visible.
								//Make sure this object is not translucent so it's not rendered twice (from m_potentialOccluders and m_translucentObjectsBuffer)
								if (drawInfo->m_flags ^ DrawableInfo::ERF_IS_TRANSLUCENT)
									m_potentialOccluders[m_numPotentialOccluders++]=robj;
								drawInfo->m_flags |= DrawableInfo::ERF_POTENTIAL_OCCLUDER;
							}
							else
							if (draw->getObject() &&
									(draw->isKindOf(KINDOF_SCORE) || draw->isKindOf(KINDOF_SCORE_CREATE) || draw->isKindOf(KINDOF_SCORE_DESTROY) || draw->isKindOf(KINDOF_MP_COUNT_FOR_VICTORY)) &&
									(draw->getObject()->getSafeOcclusionFrame()) <= currentFrame && m_numPotentialOccludees < TheGlobalData->m_maxVisibleOccludeeObjects)
							{
								//object which could be occluded but still needs to be visible.
								//We process transucent units twice (also in m_translucentObjectsBuffer) because we need to see them when occluded.
								m_potentialOccludees[m_numPotentialOccludees++]=robj;
								drawInfo->m_flags |= DrawableInfo::ERF_POTENTIAL_OCCLUDEE;
							}
							else
							if (drawInfo->m_flags == DrawableInfo::ERF_IS_NORMAL && m_numNonOccluderOrOccludee < TheGlobalData->m_maxVisibleNonOccluderOrOccludeeObjects)
							{
								//regular object with no custom effects but still needs to be delayed to get the occlusion feature to work correctly.
								//Make sure this object is not translucent so it's not rendered twice (from m_potentialOccluders and m_translucentObjectsBuffer)
								if (drawInfo->m_flags ^ DrawableInfo::ERF_IS_TRANSLUCENT)	//make sure not translucent
									m_nonOccludersOrOccludees[m_numNonOccluderOrOccludee++]=robj;
								drawInfo->m_flags |= DrawableInfo::ERF_IS_NON_OCCLUDER_OR_OCCLUDEE;
							}
						}


					}
				}

//				robj->Set_Visible(isVisible); //now handled above in the cheater foil
			}

			///@todo: We're not using LOD yet so I disabled this code. MW
			// Also, should check how multiple passes (reflections) get along
			// with the LOD manager - we're rendering double the load it thinks we are.
			// Prepare visible objects for LOD:
			//	if (robj->Is_Really_Visible()) {
			//			robj->Prepare_LOD(*camera);
			//		}
		}
	}

   Visibility_Checked = true;
}


 *
 */

