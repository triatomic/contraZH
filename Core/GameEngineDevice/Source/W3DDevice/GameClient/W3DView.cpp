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

// FILE: W3DView.cpp //////////////////////////////////////////////////////////////////////////////
//
// W3D implementation of the game view class.  This view allows us to have
// a "window" into the game world that can change its width, height as
// well as camera positioning controls
//
// Author: Colin Day, April 2001
//
///////////////////////////////////////////////////////////////////////////////////////////////////

// SYSTEM INCLUDES ////////////////////////////////////////////////////////////////////////////////
#include <stdlib.h>
#include <windows.h>

// USER INCLUDES //////////////////////////////////////////////////////////////////////////////////
#include "Lib/BaseType.h"

#include "Common/BuildAssistant.h"
#include "Common/FramePacer.h"
#include "Common/GameUtility.h"
#include "Common/GlobalData.h"
#include "Common/Module.h"
#include "Common/Radar.h"
#include "Common/RandomValue.h"
#include "Common/ThingTemplate.h"
#include "Common/ThingSort.h"
#include "Common/PerfTimer.h"
#include "Common/PlayerList.h"
#include "Common/Player.h"

#include "GameClient/Color.h"
#include "GameClient/CommandXlat.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameClient.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Image.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/InGameUI.h"
#include "GameClient/Module/BeaconClientUpdate.h"
#if defined(RTS_DEBUG) || defined(_ALLOW_DEBUG_CHEATS_IN_RELEASE)
#include "W3DDevice/GameClient/W3DShadow.h"
#endif
#include "GameClient/Keyboard.h"
#include "GameClient/Mouse.h"
#include "GameClient/Line2D.h"
#include "GameClient/SelectionInfo.h"
#include "GameClient/Shell.h"
#include "GameClient/TerrainVisual.h"
#include "GameClient/Water.h"

#include "GameLogic/AI.h"			///< For AI debug (yes, I'm cheating for now)
#include "GameLogic/AIPathfind.h"			///< For AI debug (yes, I'm cheating for now)
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/OpenContain.h"
#if defined(GENONLINE)
#include "GameLogic/VictoryConditions.h"
#endif
#include "GameLogic/Object.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/TerrainLogic.h"									///< @todo This should be TerrainVisual (client side)
#include "Common/AudioEventInfo.h"

#include "W3DDevice/Common/W3DConvert.h"
#include "W3DDevice/GameClient/HeightMap.h"
#include "W3DDevice/GameClient/WorldHeightMap.h"
#include "W3DDevice/GameClient/W3DAssetManager.h"
#include "W3DDevice/GameClient/W3DDisplay.h"
#include "W3DDevice/GameClient/W3DScene.h"
#include "W3DDevice/GameClient/W3DView.h"
#include "W3DDevice/GameClient/W3DShaderManager.h"
#include "W3DDevice/GameClient/W3DDistanceFog.h"
#include "W3DDevice/GameClient/W3DSmaa.h"
#include "W3DDevice/GameClient/Module/W3DModelDraw.h"
#include "W3DDevice/GameClient/W3DCustomScene.h"

#include "WW3D2/dx8renderer.h"
#include "WW3D2/light.h"
#include "WW3D2/predlod.h"
#include "WW3D2/ww3d.h"
#include "WW3D2/Renderer.h"

#include "W3DDevice/GameClient/CameraShakeSystem.h"

#include <Utility/algorithm_adapter.h>

#if defined(RTS_DEBUG) || defined(_ALLOW_DEBUG_CHEATS_IN_RELEASE)
extern HWND ApplicationHWnd; ///< the game window, for the camera cheat mouse capture
#endif

// 30 fps
Real TheW3DFrameLengthInMsec = MSEC_PER_LOGICFRAME_REAL; // default is 33msec/frame == 30fps. but we may change it depending on sys config.
static const Real DRAWABLE_OVERSCAN = 75.0f;  ///< 3D world coords of how much to overscan in the 3D screen region

constexpr const Real NearZ = MAP_XY_FACTOR; ///< Set the near to MAP_XY_FACTOR. Improves z buffer resolution.

#if defined(GENONLINE)
#if defined(GENONLINE)
#include "GameNetwork/GenOnline/GenOnlineInit.h"
#include "GameNetwork/GenOnline/GenOnlineForkMatchSettings.h"
#include "GameClient/GenOnlineInGamePanel.h"
class GenOnlineLobbyInterface;
#endif

#endif
//-------------------------------------------------------------------------------------------------
// Normalizes angle to +- PI.
//-------------------------------------------------------------------------------------------------
static void normAngle(Real &angle)
{
	angle = WWMath::Normalize_Angle(angle);
}


Real W3DView::getHeightAroundPos(Real x, Real y, Real terrainSampleSize) const
{
	Real terrainHeight = TheTerrainLogic->getGroundHeight(x, y);

#if PRESERVE_RETAIL_SCRIPTED_CAMERA
	// TheSuperHackers @info xezon 06/12/2025 To preserve the exact look of the original scripted camera
	// it is not possible to change the terrain height sampling method during cinematic scenes.
	const Bool useSmoothTerrainSample = m_isUserControlled;
#else
	const Bool useSmoothTerrainSample = true;
#endif
	if (useSmoothTerrainSample)
	{
		// TheSuperHackers @tweak Now finds approximation of average terrain height instead of maximum terrain height.
		// 4 additional sample points around the center point will be averaged.
		// (3)   (2)
		//    (1)   
		// (5)   (4)
		terrainHeight += TheTerrainLogic->getGroundHeight(x+terrainSampleSize, y-terrainSampleSize);
		terrainHeight += TheTerrainLogic->getGroundHeight(x-terrainSampleSize, y-terrainSampleSize);
		terrainHeight += TheTerrainLogic->getGroundHeight(x+terrainSampleSize, y+terrainSampleSize);
		terrainHeight += TheTerrainLogic->getGroundHeight(x-terrainSampleSize, y+terrainSampleSize);
		terrainHeight /= 5;
	}
	else
	{
		// find best approximation of max terrain height we can see
		terrainHeight = std::max(TheTerrainLogic->getGroundHeight(x+terrainSampleSize, y-terrainSampleSize), terrainHeight);
		terrainHeight = std::max(TheTerrainLogic->getGroundHeight(x-terrainSampleSize, y-terrainSampleSize), terrainHeight);
		terrainHeight = std::max(TheTerrainLogic->getGroundHeight(x+terrainSampleSize, y+terrainSampleSize), terrainHeight);
		terrainHeight = std::max(TheTerrainLogic->getGroundHeight(x-terrainSampleSize, y+terrainSampleSize), terrainHeight);
	}

	return terrainHeight;
}


//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
W3DView::W3DView()
{

	m_3DCamera = nullptr;
	m_2DCamera = nullptr;
#if defined(GENONLINE)
	m_defaultMaxHeightAboveGround = 0.0f;
	m_scrollStartHeight = 0.0f;
#endif

#if defined(RTS_DEBUG) || defined(_ALLOW_DEBUG_CHEATS_IN_RELEASE)
	m_cameraCheatMode = CAMERA_CHEAT_OFF;
	m_preCheatHeightAboveGround = 0.0f;
	m_preCheatZoomLimited = TRUE;
	m_preCheatOkToAdjustHeight = FALSE;
	m_preCheatFOV = 0.0f;
	m_preCheatControlBarHidden = FALSE;
	m_focusObjectID = INVALID_ID;
	m_focusYaw = 0.0f;
	m_focusPitch = 0.0f;
	m_focusDistance = 0.0f;
	m_focusOffset.x = 0.0f;
	m_focusOffset.y = 0.0f;
	m_perspYawOffset = 0.0f;
	m_perspPitchOffset = 0.0f;
	m_perspHidDrawable = FALSE;
	m_camCheatMouseLooking = FALSE;
	m_camCheatRoll = 0.0f;
	m_orthoViewHeight = 300.0f;
	m_sunMoved = FALSE;
	m_sunAzimuth = 0.0f;
	m_sunElevation = 0.0f;
	m_sunIntensity = 1.0f;
	m_sunSavedTerrainPos.x = m_sunSavedTerrainPos.y = m_sunSavedTerrainPos.z = 0.0f;
	m_sunSavedObjectPos.x = m_sunSavedObjectPos.y = m_sunSavedObjectPos.z = 0.0f;
	m_sunSavedTerrainDiffuse[0] = m_sunSavedTerrainDiffuse[1] = m_sunSavedTerrainDiffuse[2] = 0.0f;
	m_sunSavedObjectDiffuse[0] = m_sunSavedObjectDiffuse[1] = m_sunSavedObjectDiffuse[2] = 0.0f;
	m_lastInsertDown = FALSE;
	m_lastLeftDown = FALSE;
	m_pickedFocusID = INVALID_ID;
	m_lastSunMsgMs = 0;
	m_lastSunArrowMask = 0;
#endif

#if PRESERVE_RETAIL_SCRIPTED_CAMERA
	m_initialGroundLevel = 10.0f;
#endif

	m_viewFilterMode = FM_VIEW_DEFAULT;
	m_viewFilter = FT_VIEW_DEFAULT;
	m_isWireFrameEnabled = m_nextWireFrameEnabled = FALSE;
	m_shakeOffset.x = 0.0f;
	m_shakeOffset.y = 0.0f;
	m_shakeIntensity = 0.0f;
	m_FXPitch = 1.0f;
	m_freezeTimeForCameraMovement = false;
	m_lastScreenToTerrainValid = false;

	//Enhancements from CNC3 WST 4/15/2003. JSC Integrated 5/20/03.
	m_scriptedState = 0;
	m_CameraArrivedAtWaypointOnPathFlag = false;	// Scripts for polling camera reached targets
	m_isCameraSlaved = false;						// This is for 3DSMax camera playback
	m_useRealZoomCam = false;						// true;	//WST 10/18/2002
	m_shakerAngles.X =0.0f;							// Proper camera shake generator & sources
	m_shakerAngles.Y =0.0f;
	m_shakerAngles.Z =0.0f;

	m_cameraAreaConstraints.zero();
	m_recalcCamera = false;

}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
W3DView::~W3DView()
{

	REF_PTR_RELEASE( m_2DCamera );
	REF_PTR_RELEASE( m_3DCamera );

	// Empty the global shaker list while its pools are alive; its static destructor runs too late at exit.
	CameraShakerSystem.Reset();

}

//-------------------------------------------------------------------------------------------------
/** Sets the height of the viewport, while maintaining original camera perspective. */
//-------------------------------------------------------------------------------------------------
void W3DView::setHeight(Int height)
{
	// extend View functionality
	View::setHeight(height);

	Vector2 vMin,vMax;
	m_3DCamera->Set_Aspect_Ratio((Real)getWidth()/(Real)height);
 	m_3DCamera->Get_Viewport(vMin,vMax);
 	vMax.Y=(Real)(m_originY+height)/(Real)TheDisplay->getHeight();
 	m_3DCamera->Set_Viewport(vMin,vMax);

	// TheSuperHackers @bugfix Now recalculates the camera constraints because
	// showing or hiding the control bar will change the viewable area.
	m_cameraAreaConstraintsValid = false;
	m_recalcCamera = true;
	m_lastScreenToTerrainValid = false;
}

//-------------------------------------------------------------------------------------------------
/** Sets the width of the viewport, while maintaining original camera perspective. */
//-------------------------------------------------------------------------------------------------
void W3DView::setWidth(Int width)
{
	// extend View functionality
	View::setWidth(width);

	Vector2 vMin,vMax;
	m_3DCamera->Set_Aspect_Ratio((Real)width/(Real)getHeight());
 	m_3DCamera->Get_Viewport(vMin,vMax);
 	vMax.X=(Real)(m_originX+width)/(Real)TheDisplay->getWidth();
 	m_3DCamera->Set_Viewport(vMin,vMax);

	//we want to maintain the same scale, so we'll need to adjust the fov.
	//default W3D fov for full-screen is 50 degrees.
	m_3DCamera->Set_View_Plane((Real)width/(Real)TheDisplay->getWidth()*DEG_TO_RADF(50.0f),-1);

	m_cameraAreaConstraintsValid = false;
	m_recalcCamera = true;
	m_lastScreenToTerrainValid = false;
}

//-------------------------------------------------------------------------------------------------
/** Sets location of top-left view corner on display */
//-------------------------------------------------------------------------------------------------
void W3DView::setOrigin( Int x, Int y)
{
	// extend View functionality
	View::setOrigin(x,y);

	Vector2 vMin,vMax;

 	m_3DCamera->Get_Viewport(vMin,vMax);
 	vMin.X=(Real)x/(Real)TheDisplay->getWidth();
	vMin.Y=(Real)y/(Real)TheDisplay->getHeight();
 	m_3DCamera->Set_Viewport(vMin,vMax);

	// bottom-right border was also moved my this call, so force an update of extents.
	setWidth(m_width);
	setHeight(m_height);
}

//-------------------------------------------------------------------------------------------------
/** @todo This is inefficient. We should construct the matrix directly using vectors. */
//-------------------------------------------------------------------------------------------------
#define MIN_CAPPED_ZOOM (0.5f) //WST 10.19.2002. JSC integrated 5/20/03.
void W3DView::buildCameraPosition( Vector3& sourcePos, Vector3& targetPos )
{
#if defined(RTS_DEBUG) || defined(_ALLOW_DEBUG_CHEATS_IN_RELEASE)
	// Camera cheat: m_pos is the camera eye itself, aimed by m_angle/m_pitch. Positive pitch
	// looks down. The whole pivot/zoom model below is bypassed while a mode is active.
	if (m_cameraCheatMode != CAMERA_CHEAT_OFF)
	{
		sourcePos.X = m_pos.x + m_shakeOffset.x;
		sourcePos.Y = m_pos.y + m_shakeOffset.y;
		sourcePos.Z = m_pos.z;

		const Real sa = sin(m_angle);
		const Real ca = cos(m_angle);
		const Real sp = sin(m_pitch);
		const Real cp = cos(m_pitch);

		if (m_cameraCheatMode == CAMERA_CHEAT_ORTHO)
		{
			// The ortho view volume is a box, not a pyramid: the near plane is an infinite slab
			// that slices off everything on the eye side of it. Pull the eye far back along the
			// view direction -- parallel rays leave the framing untouched, only depth shifts --
			// so the whole world sits between the clip planes. The far plane adapts by itself,
			// being computed from the camera position.
			const Real ORTHO_EYE_PULLBACK = 8000.0f;
			sourcePos.X -= sa * cp * ORTHO_EYE_PULLBACK;
			sourcePos.Y -= ca * cp * ORTHO_EYE_PULLBACK;
			sourcePos.Z += sp * ORTHO_EYE_PULLBACK;
		}

		// Target is just ahead of the camera
		targetPos.X = sourcePos.X + sa * cp;
		targetPos.Y = sourcePos.Y + ca * cp;
		targetPos.Z = sourcePos.Z - sp;
		return;
	}
#endif

	const Real zoom = getZoom();
	const Real angle = getAngle();
	const Real pitch = getPitch();
	Coord3D pos = getPosition();

	// add in the camera shake, if any
	pos.x += m_shakeOffset.x;
	pos.y += m_shakeOffset.y;

	// TheSuperHackers @info The default pitch affects the look-at distance to the target.
	// This is strange math which would need special attention when changed.
	sourcePos.Z = getCameraOffsetZ();
	sourcePos.Y = -(sourcePos.Z / tan(ViewDefaultPitchRadians));
	sourcePos.X = -(sourcePos.Y * tan(ViewDefaultYawRadians));

	// set position of camera itself
	if (m_useRealZoomCam) //WST 10/10/2002 Real Zoom using FOV
	{
		Real cappedZoom = std::clamp(zoom, MIN_CAPPED_ZOOM, 1.0f);
		m_FOV = DEG_TO_RADF(50.0f) * cappedZoom * cappedZoom;
	}
	else
	{
		sourcePos.X *= zoom;
		sourcePos.Y *= zoom;
		sourcePos.Z *= zoom;
	}


	// TheSuperHackers @info Scales the source position later by this much
	// to achieve the intended camera height. Must not scale before pitching!
	const Real heightScale = 1.0f - (pos.z / sourcePos.Z);

	// construct a matrix to rotate around the up vector by the given angle
	const Matrix3D angleTransform( Vector3( 0.0f, 0.0f, 1.0f ), angle - ViewDefaultYawRadians );

	// construct a matrix to rotate around the left vector by the given angle
	const Matrix3D pitchTransform( Vector3( -1.0f, 0.0f, 0.0f ), pitch - ViewDefaultPitchRadians );

	// rotate camera position (pitch, then angle)
#ifdef ALLOW_TEMPORARIES
	sourcePos = pitchTransform * sourcePos;
	sourcePos = angleTransform * sourcePos;
#else
	pitchTransform.mulVector3(sourcePos);
	angleTransform.mulVector3(sourcePos);
#endif

	sourcePos *= heightScale;

	// set look at position
	targetPos.X = pos.x;
	targetPos.Y = pos.y;
	targetPos.Z = pos.z;

	// translate to world space
	sourcePos += targetPos;

	// do m_FXPitch adjustment.
	//WST Real height = sourcePos.Z - targetPos.Z;
	//WST height *= m_FXPitch;
	//WST targetPos.Z = sourcePos.Z - height;

	// The following code moves camera down and pitch up when player zooms in.
	// Use scripts to switch to useRealZoomCam
	if (m_useRealZoomCam)
	{
		Real pitchAdjust = 1.0f;

		if (!TheDisplay->isLetterBoxed())
		{
			Real cappedZoom = std::clamp(zoom, MIN_CAPPED_ZOOM, 1.0f);
			sourcePos.Z = sourcePos.Z * (0.5f + cappedZoom * 0.5f); // move camera down physically
			pitchAdjust = cappedZoom; // adjust camera to pitch up
		}
		m_FXPitch = 1.0f * (0.25f + pitchAdjust*0.75f);
		sourcePos.X = targetPos.X + ((sourcePos.X - targetPos.X) / m_FXPitch);
		sourcePos.Y = targetPos.Y + ((sourcePos.Y - targetPos.Y) / m_FXPitch);
	}
	else
	{
		// TheSuperHackers @todo Investigate whether the non Generals code is correct for Zero Hour.
		// It certainly is incorrect for Generals when m_FXPitch goes above 1:
		// Seen in USA mission 1 second cut scene with SCUD Storm.
#if RTS_GENERALS
		Real height = sourcePos.Z - targetPos.Z;
		height *= m_FXPitch;
		targetPos.Z = sourcePos.Z - height;
#else
		if (m_FXPitch <= 1.0f)
		{
			targetPos.Z = sourcePos.Z - ((sourcePos.Z - targetPos.Z) * m_FXPitch);
		}
		else
		{
			sourcePos.X = targetPos.X + ((sourcePos.X - targetPos.X) / m_FXPitch);
			sourcePos.Y = targetPos.Y + ((sourcePos.Y - targetPos.Y) / m_FXPitch);
		}
#endif
	}
}

void W3DView::buildCameraTransform( Matrix3D *transform, const Vector3 &sourcePos, const Vector3 &targetPos )
{
	//m_3DCamera->Set_View_Plane(DEG_TO_RADF(50.0f));

	// build new camera transform
	transform->Make_Identity();
#if defined(RTS_DEBUG) || defined(_ALLOW_DEBUG_CHEATS_IN_RELEASE)
	transform->Look_At( sourcePos, targetPos, (m_cameraCheatMode != CAMERA_CHEAT_OFF) ? m_camCheatRoll : 0 );
#else
	transform->Look_At( sourcePos, targetPos, 0 );
#endif

	//WST 11/12/2002 New camera shaker system
	// TheSuperHackers @tweak The camera shaker is now decoupled from the render update.
	// TheSuperHackers @todo Move Update_Camera_Shaker to the W3DView::update function.
	CameraShakerSystem.Timestep(TheFramePacer->getLogicTimeStepMilliseconds());
	CameraShakerSystem.Update_Camera_Shaker(sourcePos, &m_shakerAngles);
	transform->Rotate_X(m_shakerAngles.X);
	transform->Rotate_Y(m_shakerAngles.Y);
	transform->Rotate_Z(m_shakerAngles.Z);

	//if (m_shakerAngles.X >= 0.0f)
	//{
	//	DEBUG_LOG(("m_shakerAngles %f, %f, %f", m_shakerAngles.X, m_shakerAngles.Y, m_shakerAngles.Z));
	//}

	// (gth) check if the camera is being controlled by an animation
	if (m_isCameraSlaved) {
		// find object named m_cameraSlaveObjectName
		Object * obj = TheScriptEngine->getUnitNamed(m_cameraSlaveObjectName);

		if (obj != nullptr) {
			// dig out the drawable
			Drawable * draw = obj->getDrawable();
			if (draw != nullptr) {

				// dig out the first draw module with an ObjectDrawInterface
				for (DrawModule ** dm = draw->getDrawModules(); *dm; ++dm) {
					const ObjectDrawInterface* di = (*dm)->getObjectDrawInterface();
					if (di) {
						Matrix3D tm;
						di->clientOnly_getRenderObjBoneTransform(m_cameraSlaveObjectBoneName,&tm);

						// Ok, slam it into the camera!
						*transform = tm;

						//--------------------------------------------------------------------
						// WST 10.22.2002. Update the Listener positions used by audio system
						//--------------------------------------------------------------------
						Vector3 position = transform->Get_Translation();
						Coord2D coord = { position.X, position.Y };
						View::setPosition2D(coord);
						break;
					}
				}

			} else {
				m_isCameraSlaved = false;
			}
		} else {
			m_isCameraSlaved = false;
		}
	}
}

//-------------------------------------------------------------------------------------------------
// TheSuperHackers @info Original logic responsible for zooming the camera to the desired height.
Bool W3DView::zoomCameraToDesiredHeight()
{
	const Real desiredZoom = getDesiredZoom(m_pos.x, m_pos.y);
	const Real adjustZoom = desiredZoom - m_zoom;
	if (fabs(adjustZoom) >= 0.001f)
	{
		const Real fpsRatio = TheFramePacer->getBaseOverUpdateFpsRatio();
		const Real adjustFactor = std::min(TheGlobalData->m_cameraAdjustSpeed * fpsRatio, 1.0f);
		m_zoom += adjustZoom * adjustFactor;
		return true;
	}
	return false;
}

//-------------------------------------------------------------------------------------------------
// TheSuperHackers @bugfix New logic responsible for moving the camera pivot to the terrain ground.
// This is essential to correctly center the camera above the ground when playing.
Bool W3DView::movePivotToGround()
{
	const Real groundLevel = m_pos.z;
	const Real groundLevelDiff = m_terrainHeightAtPivot - groundLevel;
	if (fabs(groundLevelDiff) > 0.1f)
	{
		const Real fpsRatio = TheFramePacer->getBaseOverUpdateFpsRatio();
		const Real adjustFactor = std::min(TheGlobalData->m_cameraAdjustSpeed * fpsRatio, 1.0f);
		// Adjust the ground level. This will change the world height of the camera.
		m_pos.z += groundLevelDiff * adjustFactor;

		// Reposition the camera relative to its pitch.
		// This effectively zooms the camera in the view direction together with the ground level change.
		Vector3 sourcePos;
		Vector3 targetPos;
		buildCameraPosition(sourcePos, targetPos);
		const Vector3 delta = targetPos - sourcePos;

		if (fabs(delta.Z) > 0.1f)
		{
			Vector2 groundLevelCenter;
			Vector2 terrainHeightCenter;
			groundLevelCenter.X = Vector3::Find_X_At_Z(groundLevel, sourcePos, targetPos);
			groundLevelCenter.Y = Vector3::Find_Y_At_Z(groundLevel, sourcePos, targetPos);
			terrainHeightCenter.X = Vector3::Find_X_At_Z(m_terrainHeightAtPivot, sourcePos, targetPos);
			terrainHeightCenter.Y = Vector3::Find_Y_At_Z(m_terrainHeightAtPivot, sourcePos, targetPos);
			Vector2 posDiff = terrainHeightCenter - groundLevelCenter;

			// Adjust the strength of the repositioning for low camera pitch, because
			// it feels bad to move the camera around when it looks over the terrain.
			const Real pitch = asin(fabs(delta.Z) / delta.Length());
			constexpr const Real lowerPitch = DEG_TO_RADF(15.f);
			constexpr const Real upperPitch = DEG_TO_RADF(30.f);
			Real repositionStrength = WWMath::Inverse_Lerp(lowerPitch, upperPitch, pitch);
			repositionStrength = WWMath::Clamp(repositionStrength, 0.0f, 1.0f);
			posDiff *= repositionStrength;

			Coord2D pos = getPosition2D();
			pos.x += posDiff.X * adjustFactor;
			pos.y += posDiff.Y * adjustFactor;
			setPosition2D(pos);
		}

		return true;
	}
	return false;
}

void W3DView::updateCameraAreaConstraints()
{
#if defined(RTS_DEBUG)
	if (!TheGlobalData->m_useCameraConstraints)
		return;
#endif

	if (!m_cameraAreaConstraintsValid)
	{
		calcCameraAreaConstraints();
	}

	if (m_cameraAreaConstraintsValid && !isWithinCameraAreaConstraints())
	{
		clipCameraIntoAreaConstraints();
		m_recalcCamera = true;
	}
}

//-------------------------------------------------------------------------------------------------
/*
Note the following restrictions on camera constraints!

-- they assume that all maps are raised to the common ground level at the edges.
		(since you need to add some "buffer" around the edges of your map
		anyway, this shouldn't be an issue.)

-- for angles/pitches other than zero, it may show boundaries.
		since we currently plan the game to be restricted to this,
		it shouldn't be an issue.
*/
void W3DView::calcCameraAreaConstraints()
{
//	DEBUG_LOG(("*** rebuilding cam constraints"));

	// ok, now check to ensure that we can't see outside the map region,
	// and twiddle the camera if needed
	if (TheTerrainLogic)
	{
		Region3D mapRegion;
		TheTerrainLogic->getExtent( &mapRegion );

		// Update the 3D camera before using its transform to calculate the constraints with.
		Vector3 sourcePos;
		Vector3 targetPos;
		buildCameraPosition(sourcePos, targetPos);
		Matrix3D cameraTransform;
		buildCameraTransform(&cameraTransform, sourcePos, targetPos);

		Matrix3D prevCameraTransform = m_3DCamera->Get_Transform();
		m_3DCamera->Set_Transform(cameraTransform);

		Real offset = calcCameraAreaOffset(m_pos.z);
		offset = std::min(offset, (mapRegion.hi.x - mapRegion.lo.x) / 2);
		offset = std::min(offset, (mapRegion.hi.y - mapRegion.lo.y) / 2);

		// Revert the 3D camera transform.
		m_3DCamera->Set_Transform(prevCameraTransform);

		m_cameraAreaConstraints.lo.x = mapRegion.lo.x + offset;
		m_cameraAreaConstraints.hi.x = mapRegion.hi.x - offset;
		m_cameraAreaConstraints.lo.y = mapRegion.lo.y + offset;
		m_cameraAreaConstraints.hi.y = mapRegion.hi.y - offset;

		m_cameraAreaConstraintsValid = true;
	}
}

//-------------------------------------------------------------------------------------------------
Real W3DView::calcCameraAreaOffset(Real maxEdgeZ)
{
	Coord2D center;
	ICoord2D screen;
	Vector3 rayStart;
	Vector3 rayEnd;

	// Pick at the center
	screen.x = 0.5f * getWidth() + m_originX;
	screen.y = 0.5f * getHeight() + m_originY;
	getPickRay(&screen, &rayStart, &rayEnd);

	// Looking at the horizon would yield infinite numbers.
	if (fabs(rayStart.Z - rayEnd.Z) < 1.0f)
		return 1e+6f;

	center.x = Vector3::Find_X_At_Z(maxEdgeZ, rayStart, rayEnd);
	center.y = Vector3::Find_Y_At_Z(maxEdgeZ, rayStart, rayEnd);

	const Bool isLookingDown = rayStart.Z >= rayEnd.Z;
	const Real height = isLookingDown ? getHeight() : 0.0f;
	screen.y = height + m_originY;
	getPickRay(&screen, &rayStart, &rayEnd);

	Real bottomX = Vector3::Find_X_At_Z(maxEdgeZ, rayStart, rayEnd);
	Real bottomY = Vector3::Find_Y_At_Z(maxEdgeZ, rayStart, rayEnd);

	center.x -= bottomX;
	center.y -= bottomY;

	Real offset = center.length();

	// TheSuperHackers @tweak Reduces the offset to allow scrolling closer to the edges.
	offset *= 0.85f;

	if (TheGlobalData->m_debugAI) {
		offset -= 1000; // push out the constraints so we can look at staging areas.
	}

	return offset;
}

//-------------------------------------------------------------------------------------------------
void W3DView::clipCameraIntoAreaConstraints()
{
	constexpr const Real eps = 0.1f;
	Coord2D pos = getPosition2D();
	pos.x = clampLowFirst(pos.x, m_cameraAreaConstraints.lo.x + eps, m_cameraAreaConstraints.hi.x - eps);
	pos.y = clampLowFirst(pos.y, m_cameraAreaConstraints.lo.y + eps, m_cameraAreaConstraints.hi.y - eps);
	setPosition2D(pos);
}

//-------------------------------------------------------------------------------------------------
Bool W3DView::isWithinCameraAreaConstraints() const
{
	const Coord3D &pos = getPosition();
	return m_cameraAreaConstraints.containsWithin(pos.x, pos.y);
}

//-------------------------------------------------------------------------------------------------
Bool W3DView::isWithinCameraHeightConstraints() const
{
	const Bool isAboveMinHeight = m_currentHeightAboveGround >= m_minHeightAboveGround;
	const Bool isBelowMaxHeight = m_currentHeightAboveGround <= m_maxHeightAboveGround;
	return isAboveMinHeight && (isBelowMaxHeight || !TheGlobalData->m_enforceMaxCameraHeight);
}

//-------------------------------------------------------------------------------------------------
/** Returns a world-space ray originating at a given screen pixel position
	and ending at the far clip plane for current camera.  Screen coordinates
	assumed in absolute values relative to full display resolution.*/
//-------------------------------------------------------------------------------------------------
void W3DView::getPickRay(const ICoord2D *screen, Vector3 *rayStart, Vector3 *rayEnd)
{
	Real logX;
	Real logY;
	Real screenX = screen->x - m_originX;
	Real screenY = screen->y - m_originY;

	//W3D Screen coordinates are -1 to 1, so we need to do some conversion:
	PixelScreenToW3DLogicalScreen(screenX, screenY, &logX, &logY, getWidth(), getHeight());

	*rayStart = m_3DCamera->Get_Position();	//get camera location
	m_3DCamera->Un_Project(*rayEnd,Vector2(logX,logY));	//get world space point
	*rayEnd -= *rayStart;	//vector camera to world space point
	rayEnd->Normalize();	//make unit vector
	*rayEnd *= m_3DCamera->Get_Depth() * 2;	//adjust length to reach far clip plane and beyond
	*rayEnd += *rayStart;	//get point on far clip plane along ray from camera.
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Real W3DView::getCameraOffsetZ() const
{
#if PRESERVE_RETAIL_SCRIPTED_CAMERA
	// TheSuperHackers @info xezon 04/12/2025 It is necessary to use the initial ground level for the
	// scripted camera height to preserve the original look of it. Otherwise the forward distance
	// of the camera will slightly change the view pitch.
	if (!m_isUserControlled)
	{
		return m_initialGroundLevel + TheGlobalData->m_cameraHeight;
	}
#endif

	return m_pos.z + TheGlobalData->m_maxCameraHeight;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Real W3DView::getDesiredHeight(Real x, Real y) const
{
#if PRESERVE_RETAIL_SCRIPTED_CAMERA
	// TheSuperHackers @info xezon 06/12/2025 The height above ground must be relative to the current
	// terrain height because the ground level is not updated for it.
	if (!m_isUserControlled)
	{
		return getHeightAroundPos(x, y) + m_heightAboveGround;
	}
#endif

	return m_pos.z + m_heightAboveGround;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Real W3DView::getMaxHeight(Real x, Real y) const
{
#if PRESERVE_RETAIL_SCRIPTED_CAMERA
	if (!m_isUserControlled)
	{
		return getHeightAroundPos(x, y) + m_maxHeightAboveGround;
	}
#endif

	return m_pos.z + m_maxHeightAboveGround;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Real W3DView::getDesiredZoom(Real x, Real y) const
{
	return getDesiredHeight(x, y) / getCameraOffsetZ();
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Real W3DView::getMaxZoom(Real x, Real y) const
{
	return getMaxHeight(x, y) / getCameraOffsetZ();
}

#if defined(GENONLINE)
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Real W3DView::getDefaultMaxHeight(Real x, Real y) const
{
#if PRESERVE_RETAIL_SCRIPTED_CAMERA
	if (!m_isUserControlled)
	{
		return getHeightAroundPos(x, y) + m_defaultMaxHeightAboveGround;
	}
#endif

	return m_pos.z + m_defaultMaxHeightAboveGround;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Real W3DView::getDefaultMaxZoom(Real x, Real y) const
{
	return getDefaultMaxHeight(x, y) / getCameraOffsetZ();
}

#endif
//-------------------------------------------------------------------------------------------------
/** set the transform matrix of m_3DCamera, based on m_pos & m_angle */
//-------------------------------------------------------------------------------------------------
void W3DView::updateCameraTransform()
{
	if (TheGlobalData->m_headless)
		return;

	Vector3 sourcePos;
	Vector3 targetPos;
	buildCameraPosition(sourcePos, targetPos);

#if PRESERVE_RETAIL_SCRIPTED_CAMERA
	const Bool clipCameraAboveTerrain = m_isUserControlled;
#else
	const Bool clipCameraAboveTerrain = true;
#endif
	if (clipCameraAboveTerrain)
	{
		// TheSuperHackers @fix Moves the camera above the terrain.
		// Uses averaged terrain height sampling to reduce bumpy movements.
		const Real minAcceptableCameraHeight = getHeightAroundPos(sourcePos.X, sourcePos.Y, MAP_XY_FACTOR) + NearZ;
		if (sourcePos.Z < minAcceptableCameraHeight)
		{
			const Real repositionZ = minAcceptableCameraHeight - sourcePos.Z;
			sourcePos.Z += repositionZ;
			targetPos.Z += repositionZ;
		}
	}

	Matrix3D cameraTransform;
	buildCameraTransform(&cameraTransform, sourcePos, targetPos);

	setCameraTransform(cameraTransform);
}

//-------------------------------------------------------------------------------------------------
// TheSuperHackers @tweak The far clip plane is now generally aligned with the actual terrain
// draw size. This is most useful for low camera angles.
//-------------------------------------------------------------------------------------------------
void W3DView::updateCameraClipPlanes(const Matrix3D &transform)
{
	Real farZ;

	// Fit against the map bounds before updating the camera-dependent terrain draw region.
	if (TheTerrainRenderObject && TheTerrainRenderObject->getMap())
	{
		WorldHeightMap *heightMap = TheTerrainRenderObject->getMap();

		const Vector3 camPos = transform.Get_Translation();
		const Vector3 camDir = -transform.Get_Z_Vector();

#ifdef RTS_ZEROHOUR
		Region2D region;
		region.lo.x = region.lo.y = -heightMap->getBorderSizeInline() * MAP_XY_FACTOR;
		region.hi.x = (heightMap->getXExtent() - 1 - heightMap->getBorderSizeInline()) * MAP_XY_FACTOR;
		region.hi.y = (heightMap->getYExtent() - 1 - heightMap->getBorderSizeInline()) * MAP_XY_FACTOR;
#else
		const Region2D region = heightMap->getDrawRegion2D();
#endif
		const Real minZ = TheTerrainRenderObject->getMinHeight();

		// Bounding sphere
		Vector3 center;
		center.X = (region.lo.x + region.hi.x) * 0.5f;
		center.Y = (region.lo.y + region.hi.y) * 0.5f;
		center.Z = minZ - 1.0f; // -1 to avoid Z clipping when looking straight down

		// Half extents
		const Real dx = (region.hi.x - region.lo.x) * 0.5f;
		const Real dy = (region.hi.y - region.lo.y) * 0.5f;

		// Project center
		const Vector3 v = center - camPos;
		const Real projectedDistanceToCenter = fabs(Vector3::Dot_Product(v, camDir));

		// Project radius
		const Real projectedRadiusToEdge = fabs(dx * camDir.X) + fabs(dy * camDir.Y);

		// Final far plane
		farZ = std::max(projectedDistanceToCenter + projectedRadiusToEdge, 0.0f);
	}
	else
	{
		farZ = WorldHeightMap::NORMAL_DRAW_WIDTH * MAP_XY_FACTOR;
	}

	if (m_useRealZoomCam)	//WST 10.19.2002
	{
		if (m_FXPitch < 0.95f)
		{
			// Extend far Z when we pitch up for RealZoomCam
			farZ /= m_FXPitch;
		}
	}
	else
	{
		if (m_FXPitch < 0.95f)
		{
			// Extend far clip plane so entire terrain can be visible
			farZ *= 10.0f;
		}
	}

	m_3DCamera->Set_Clip_Planes(NearZ, farZ);
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DView::setCameraTransform(const Matrix3D &transform)
{
	m_lastScreenToTerrainValid = false;

#if defined(RTS_DEBUG)
	m_3DCamera->Set_View_Plane( m_FOV, -1 );
#endif

	m_3DCamera->Set_Transform(transform);

#ifdef RTS_ZEROHOUR
	// Fit the far plane to the map before computing the visible terrain footprint.
	updateCameraClipPlanes(transform);
#endif
	if (TheTerrainRenderObject)
	{
		updateTerrain();
	}
#ifndef RTS_ZEROHOUR
	updateCameraClipPlanes(transform);
#endif

	// TheSuperHackers @fix Notify the Radar about the changed view always.
	// This way the radar view box should always be in sync with the camera view.
	if (TheRadar)
	{
		TheRadar->notifyViewChanged();
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DView::init()
{
	// extend View functionality
	View::init();
	setName("W3DView");
	// set default camera "look at" point
	Coord3D pos;
	pos.x = 87.0f * MAP_XY_FACTOR;
	pos.y = 77.0f * MAP_XY_FACTOR;
	pos.z = 10.0f;

	setPosition(pos);

	// create our 3D camera
	m_3DCamera = NEW_REF( CameraClass, () );

	// create our 2D camera for the GUI overlay
	m_2DCamera = NEW_REF( CameraClass, () );
	m_2DCamera->Set_Position( Vector3( 0, 0, 1 ) );
	Vector2 min = Vector2( -1, -0.75f );
	Vector2 max = Vector2( +1, +0.75f );
	m_2DCamera->Set_View_Plane( min, max );
	m_2DCamera->Set_Clip_Planes( 0.995f, 2.0f );

	m_scrollAmountCutoffSqr = sqr(TheGlobalData->m_scrollAmountCutoff);

	m_cameraAreaConstraintsValid = false;
	m_recalcCameraConstraintsAfterScrolling = false;
	m_recalcCamera = true;
}

//-------------------------------------------------------------------------------------------------
Coord3D W3DView::get3DCameraPosition() const
{
	Vector3 camera = m_3DCamera->Get_Position();
	Coord3D pos = { camera.X, camera.Y, camera.Z };
	return pos;
}

//-------------------------------------------------------------------------------------------------
Coord3D W3DView::get3DCameraDirection() const
{
	Vector3 forward = m_3DCamera->Get_Forward_Dir();
	Coord3D dir = { forward.X, forward.Y, forward.Z };
	return dir;
}

//-------------------------------------------------------------------------------------------------
void W3DView::set3DCameraLookAt(const Coord3D &pos, const Coord3D &dir, Real roll)
{
	Vector3 camPos(pos.x, pos.y, pos.z);
	Vector3 camDir(dir.x, dir.y, dir.z);
	Matrix3D transform;
	transform.Look_At_Dir(camPos, camDir, roll);

	setCameraTransform(transform);

	m_recalcCamera = false;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DView::reset()
{
#if defined(RTS_DEBUG) || defined(_ALLOW_DEBUG_CHEATS_IN_RELEASE)
	// Leave the camera cheat before anything else: it restores the saved view and, when the
	// mouse look had captured the cursor, makes the cursor visible again. The sun override
	// lives in the global lighting tables and must not leak into the next game either.
	exitCameraCheatMode();
	resetCheatSun();
#endif

	View::reset();

	// Just in case...
	setTimeMultiplier(1); // Set time rate back to 1.

	stopDoingScriptedCamera();
	setUserControlled(true);

	// Just move the camera to zero. It'll get repositioned at the beginning of the next game anyways.
	Coord3D arbitraryPos = { 0, 0, 0 };
	setPosition(arbitraryPos);
	setAngleToDefault();
	setPitchToDefault();
	setZoomToDefault();

	setViewFilter(FT_VIEW_DEFAULT);

	Coord2D gb = { 0,0 };
	setGuardBandBias( &gb );

	m_recalcCameraConstraintsAfterScrolling = false;
}

//-------------------------------------------------------------------------------------------------
/** draw worker for drawables in the view region */
//-------------------------------------------------------------------------------------------------
static void drawDrawable( Drawable *draw, void *userData )
{

	draw->draw();

}

// ------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
static void drawTerrainNormal( Drawable *draw, void *userData )
{
	UnsignedInt color = GameMakeColor( 255, 255, 0, 255 );
  if (TheTerrainLogic)
  {
    Coord3D pos = *draw->getPosition();
    Coord3D normal;
    pos.z = TheTerrainLogic->getGroundHeight(pos.x, pos.y, &normal);
    const Real NORMLEN = 20;
    normal.x = pos.x + normal.x * NORMLEN;
    normal.y = pos.y + normal.y * NORMLEN;
    normal.z = pos.z + normal.z * NORMLEN;
    ICoord2D start, end;
		TheTacticalView->worldToScreen(&pos, &start);
		TheTacticalView->worldToScreen(&normal, &end);
		TheDisplay->drawLine(start.x, start.y, end.x, end.y, 1.0f, color);
  }
}

#if defined(RTS_DEBUG)
// ------------------------------------------------------------------------------------------------
// Draw a crude circle. Appears on top of any world geometry
// ------------------------------------------------------------------------------------------------
void drawDebugCircle( const Coord3D & center, Real radius, Real width, Color color )
{
  const Real inc = PI/4.0f;
  Real angle = 0.0f;
  Coord3D pnt, lastPnt;
  ICoord2D start, end;
  Bool endValid, startValid;

  lastPnt.x = center.x + radius * (Real)cos(angle);
  lastPnt.y = center.y + radius * (Real)sin(angle);
  lastPnt.z = center.z;
  endValid = ( TheTacticalView->worldToScreenTriReturn( &lastPnt, &end ) != View::WTS_INVALID );

  for( angle = inc; angle <= 2.0f * PI; angle += inc )
  {
    pnt.x = center.x + radius * (Real)cos(angle);
    pnt.y = center.y + radius * (Real)sin(angle);
    pnt.z = center.z;
    startValid = ( TheTacticalView->worldToScreenTriReturn( &pnt, &start ) != View::WTS_INVALID );

    if ( startValid && endValid )
      TheDisplay->drawLine( start.x, start.y, end.x, end.y, width, color );

    lastPnt = pnt;
    end = start;
    endValid = startValid;
  }
}

static void drawDrawableExtents( Drawable *draw, void *userData );  // FORWARD DECLARATION
// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
static void drawContainedDrawable( Object *obj, void *userData )
{
	Drawable *draw = obj->getDrawable();

	if( draw )
		drawDrawableExtents( draw, userData );

}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
static void drawDrawableExtents( Drawable *draw, void *userData )
{
	UnsignedInt color = GameMakeColor( 0, 255, 0, 255 );

	switch( draw->getDrawableGeometryInfo().getGeomType() )
	{

		//---------------------------------------------------------------------------------------------
		case GEOMETRY_BOX:
		{
			Real angle = draw->getOrientation();
			Real c = (Real)cos(angle);
			Real s = (Real)sin(angle);
			Real exc = draw->getDrawableGeometryInfo().getMajorRadius()*c;
			Real eyc = draw->getDrawableGeometryInfo().getMinorRadius()*c;
			Real exs = draw->getDrawableGeometryInfo().getMajorRadius()*s;
			Real eys = draw->getDrawableGeometryInfo().getMinorRadius()*s;
			Coord3D pts[4];
			pts[0].x = draw->getPosition()->x - exc - eys;
			pts[0].y = draw->getPosition()->y + eyc - exs;
			pts[0].z = 0;
			pts[1].x = draw->getPosition()->x + exc - eys;
			pts[1].y = draw->getPosition()->y + eyc + exs;
			pts[1].z = 0;
			pts[2].x = draw->getPosition()->x + exc + eys;
			pts[2].y = draw->getPosition()->y - eyc + exs;
			pts[2].z = 0;
			pts[3].x = draw->getPosition()->x - exc + eys;
			pts[3].y = draw->getPosition()->y - eyc - exs;
			pts[3].z = 0;
			Real z = draw->getPosition()->z;
			for( int i = 0; i < 2; i++ )
			{

				for (int corner = 0; corner < 4; corner++)
				{
					ICoord2D start, end;
					pts[corner].z = z;
					pts[(corner+1)&3].z = z;
					TheTacticalView->worldToScreen(&pts[corner], &start);
					TheTacticalView->worldToScreen(&pts[(corner+1)&3], &end);
					TheDisplay->drawLine(start.x, start.y, end.x, end.y, 1.0f, color);
				}

				z += draw->getDrawableGeometryInfo().getMaxHeightAbovePosition();

			}

			break;

		}

		//---------------------------------------------------------------------------------------------
		case GEOMETRY_SPHERE:	// not quite right, but close enough
		case GEOMETRY_CYLINDER:
		{
      Coord3D center = *draw->getPosition();
      const Real radius = draw->getDrawableGeometryInfo().getMajorRadius();

			// draw cylinder
			for( int i=0; i<2; i++ )
			{
        drawDebugCircle( center, radius, 1.0f, color );

        // next time 'round, draw the top of the cylinder
        center.z += draw->getDrawableGeometryInfo().getMaxHeightAbovePosition();
			}

			// draw centerline
      ICoord2D start, end;
      center = *draw->getPosition();
      TheTacticalView->worldToScreen( &center, &start );
      center.z += draw->getDrawableGeometryInfo().getMaxHeightAbovePosition();
      TheTacticalView->worldToScreen( &center, &end );
			TheDisplay->drawLine( start.x, start.y, end.x, end.y, 1.0f, color );

			break;

		}

	}

	// draw any extents for things that are contained by this
	Object *obj = draw->getObject();
	if( obj )
	{
		ContainModuleInterface *contain = obj->getContain();

		if( contain )
			contain->iterateContained( drawContainedDrawable, userData, FALSE );

	}

}


static void drawAudioLocations( Drawable *draw, void *userData );
// ------------------------------------------------------------------------------------------------
// Helper for drawAudioLocations
// ------------------------------------------------------------------------------------------------
static void drawContainedAudioLocations( Object *obj, void *userData )
{
  Drawable *draw = obj->getDrawable();

  if( draw )
    drawAudioLocations( draw, userData );

}


//-------------------------------------------------------------------------------------------------
// Draw the location of audio objects in the world
//-------------------------------------------------------------------------------------------------
static void drawAudioLocations( Drawable *draw, void *userData )
{
  // draw audio for things that are contained by this
  Object *obj = draw->getObject();
  if( obj )
  {
    ContainModuleInterface *contain = obj->getContain();

    if( contain )
      contain->iterateContained( drawContainedAudioLocations, userData, FALSE );

  }

  const ThingTemplate * thingTemplate = draw->getTemplate();

  if ( thingTemplate == nullptr || thingTemplate->getEditorSorting() != ES_AUDIO )
  {
    return; // All done
  }

  // Copied in hideously inappropriate code copying ways from DrawObject.cpp
  // Should definitely be a global, probably read in from an INI file <gasp>
  static const Int poleHeight = 20;
  static const Int flagHeight = 10;
  static const Int flagWidth = 10;
  const Color color = GameMakeColor(0x25, 0x25, 0xEF, 0xFF);

  // Draw flag for audio-only objects:
  //  *
  //  * *
  //  *   *
  //  *     *
  //  *   *
  //  * *
  //  *
  //  *
  //  *
  //  *
  //  *

  Coord3D worldPoint;
  ICoord2D start, end;

  worldPoint = *draw->getPosition();
  TheTacticalView->worldToScreen( &worldPoint, &start );
  worldPoint.z += poleHeight;
  TheTacticalView->worldToScreen( &worldPoint, &end );
  TheDisplay->drawLine( start.x, start.y, end.x, end.y, 1.0f, color );

  worldPoint.z -= flagHeight / 2;
  worldPoint.x += flagWidth;
  TheTacticalView->worldToScreen( &worldPoint, &start );
  TheDisplay->drawLine( start.x, start.y, end.x, end.y, 1.0f, color );

  worldPoint.z -= flagHeight / 2;
  worldPoint.x -= flagWidth;
  TheTacticalView->worldToScreen( &worldPoint, &end );
  TheDisplay->drawLine( start.x, start.y, end.x, end.y, 1.0f, color );
}

//-------------------------------------------------------------------------------------------------
// Draw the radii of sounds attached to any type of object.
//-------------------------------------------------------------------------------------------------
static void drawAudioRadii( const Drawable * drawable )
{

  // Draw radii, if sound is playing
  const AudioEventRTS * ambientSound = drawable->getAmbientSound();

  if ( ambientSound && ambientSound->isCurrentlyPlaying() )
  {
    const AudioEventInfo * ambientInfo = ambientSound->getAudioEventInfo();

    if ( ambientInfo == nullptr )
    {
      // I don't think that's right...
      OutputDebugString( ("Playing sound has null AudioEventInfo?\n" ) );

      if ( TheAudio != nullptr )
      {
        ambientInfo = TheAudio->findAudioEventInfo( ambientSound->getEventName() );
      }
    }

    if ( ambientInfo != nullptr )
    {
      // Colors match those used in WorldBuilder
      drawDebugCircle( *drawable->getPosition(), ambientInfo->m_minDistance, 1.0f, GameMakeColor(0x00, 0x00, 0xFF, 0xFF) );
      drawDebugCircle( *drawable->getPosition(), ambientInfo->m_maxDistance, 1.0f, GameMakeColor(0xFF, 0x00, 0xFF, 0xFF) );
    }
  }
}

#endif

//-------------------------------------------------------------------------------------------------
/** An opportunity to draw something after all drawables have been drawn once */
//-------------------------------------------------------------------------------------------------
static void drawablePostDraw( Drawable *draw, void *userData )
{
	Real FXPitch = TheTacticalView->getFXPitch();
	if (draw->isDrawableEffectivelyHidden() || FXPitch < 0.0f)
		return;
#if defined(GENONLINE)
	// GenOnline @feature arcticdolphin 01/12/2026 TOGGLE_ALL_INTERFACE hides the health bars and other unit icons with the interface.
	if (GenOnlineInGamePanelIsInterfaceHidden())
		return;
#endif

	Object* obj = draw->getObject();
	const Int localPlayerIndex = rts::getObservedOrLocalPlayerIndex_Safe();
#if ENABLE_CONFIGURABLE_SHROUD
	ObjectShroudStatus ss = (!obj || !TheGlobalData->m_shroudOn) ? OBJECTSHROUD_CLEAR : obj->getShroudedStatus(localPlayerIndex);
#else
	ObjectShroudStatus ss = (!obj) ? OBJECTSHROUD_CLEAR : obj->getShroudedStatus(localPlayerIndex);
#endif
	if (ss > OBJECTSHROUD_PARTIAL_CLEAR)
		return;

	// draw the any "icon" UI for a drawable (health bars, veterency, etc);

	//*****
	//@TODO: Create a way to reject this call easily -- like objects that have no compatible modules.
	//*****
	//if( draw->getStatusBits() )
	//{
			draw->drawIconUI();
	//}

#if defined(RTS_DEBUG)
	// debug collision extents
	if( TheGlobalData->m_showCollisionExtents )
	  drawDrawableExtents( draw, userData );

  if ( TheGlobalData->m_showAudioLocations )
    drawAudioLocations( draw, userData );
#endif

	// debug terrain normals at object positions
	if( TheGlobalData->m_showTerrainNormals )
	  drawTerrainNormal( draw, userData );

	TheGameClient->incrementRenderedObjectCount();

}

//-------------------------------------------------------------------------------------------------
// Display AI debug visuals
//-------------------------------------------------------------------------------------------------
static void renderAIDebug()
{
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
Bool W3DView::updateCameraMovements()
{
	Bool didUpdate = false;

	if (hasScriptedState(Scripted_Zoom))
	{
		zoomCameraOneFrame();
		didUpdate = true;
	}
	if (hasScriptedState(Scripted_Pitch))
	{
		pitchCameraOneFrame();
		didUpdate = true;
	}
	if (hasScriptedState(Scripted_Rotate))
	{
		m_previousLookAtPosition = getPosition();
		rotateCameraOneFrame();
		didUpdate = true;
	}
	else if (hasScriptedState(Scripted_MoveOnWaypointPath))
	{
		m_previousLookAtPosition = getPosition();
		// TheSuperHackers @tweak The scripted camera movement is now decoupled from the render update.
		// The scripted camera will still move when the time is frozen, but not when the game is halted.
		moveAlongWaypointPath(TheFramePacer->getLogicTimeStepMilliseconds(FramePacer::IgnoreFrozenTime));
		didUpdate = true;
	}
	if (hasScriptedState(Scripted_CameraLock))
	{
		didUpdate = true;
	}
	return didUpdate;
}


/** This function performs all actions which affect the camera transform or 3D objects
	rendered in this frame.

   MW: I moved this code out out W3DView::draw() so that we can get final camera and object
   positions before any rendering begins.  This was necessary so that reflection textures
   (which update before the main rendering loop) could get a correct version of the scene.
   Without this change, the reflections were always 1 frame behind the non-reflected view.
*/
void W3DView::updateView()
{
	UPDATE();
}

// TheSuperHackers @tweak xezon 12/08/2025 The camera shaker is no longer tied to the render
// update. The shake does sharp shakes on every fixed time step, and is not intended to have
// linear interpolation during the render update.
void W3DView::stepView()
{
	//
	// Process camera shake
	//
	if (m_shakeIntensity > 0.01f)
	{
		m_shakeOffset.x = m_shakeIntensity * m_shakeAngleCos;
		m_shakeOffset.y = m_shakeIntensity * m_shakeAngleSin;

		// fake a stiff spring/damper
		const Real dampingCoeff = 0.75f;
		m_shakeIntensity *= dampingCoeff;

		// spring is so "stiff", it pulls 180 degrees opposite each frame
		m_shakeAngleCos = -m_shakeAngleCos;
		m_shakeAngleSin = -m_shakeAngleSin;
	}
	else
	{
		m_shakeIntensity = 0.0f;
		m_shakeOffset.x = 0.0f;
		m_shakeOffset.y = 0.0f;
	}
}

//DECLARE_PERF_TIMER(W3DView_updateView)
void W3DView::update()
{
	//USE_PERF_TIMER(W3DView_updateView)
	Bool didScriptedMovement = false;

#if defined(RTS_DEBUG) || defined(_ALLOW_DEBUG_CHEATS_IN_RELEASE)
	// Insert restores the map sun. Polled outside the mode gate as well, because the sun
	// override deliberately outlives the camera modes. The Win32 fallback catches numpad
	// Insert and any scan code the engine keyboard table misses.
	{
		const Bool insertDown = TheKeyboard->isKeyDown(KEY_INS)
				|| ((GetAsyncKeyState(VK_INSERT) & 0x8000) != 0);
		if (insertDown && !m_lastInsertDown)
		{
			resetCheatSun();
		}
		m_lastInsertDown = insertDown;
	}

	if (m_cameraCheatMode != CAMERA_CHEAT_OFF)
	{
		updateCameraCheatSharedInput();
	}

	if (m_cameraCheatMode == CAMERA_CHEAT_FREE || m_cameraCheatMode == CAMERA_CHEAT_ORTHO)
	{
		// Scale by the render frame rate, so the camera travels at the same speed regardless
		// of how fast the game renders.
		Real speed = 10.0f * (TheFramePacer ? TheFramePacer->getBaseOverUpdateFpsRatio() : 1.0f);
		if (TheKeyboard->isShift())
		{
			speed *= 5.0f;
		}

		const Real sa = sin(m_angle);
		const Real ca = cos(m_angle);
		const Real sp = sin(m_pitch);
		const Real cp = cos(m_pitch);

		// Movement vectors based on the camera orientation
		const Vector3 forward(sa * cp, ca * cp, -sp);
		const Vector3 right(ca, -sa, 0);

		if (TheKeyboard->isKeyDown(KEY_W))
		{
			m_pos.x += forward.X * speed; m_pos.y += forward.Y * speed; m_pos.z += forward.Z * speed;
		}
		if (TheKeyboard->isKeyDown(KEY_S))
		{
			m_pos.x -= forward.X * speed; m_pos.y -= forward.Y * speed; m_pos.z -= forward.Z * speed;
		}
		if (TheKeyboard->isKeyDown(KEY_A))
		{
			m_pos.x -= right.X * speed; m_pos.y -= right.Y * speed;
		}
		if (TheKeyboard->isKeyDown(KEY_D))
		{
			m_pos.x += right.X * speed; m_pos.y += right.Y * speed;
		}
		if (TheKeyboard->isKeyDown(KEY_SPACE))
		{
			m_pos.z += speed;
		}
		if (TheKeyboard->isCtrl() && TheMouse->getMouseStatus()->rightState != MBS_Down
				&& TheMouse->getMouseStatus()->middleState != MBS_Down)
		{
			// Ctrl is a gesture modifier while either look button is held (roll on the right,
			// sun intensity on the middle); it only descends on its own.
			m_pos.z -= speed;
		}

		// Clamp to the terrain surface so the camera cannot clip underground.
		if (TheTerrainLogic)
		{
			const Real terrainFloor = TheTerrainLogic->getGroundHeight(m_pos.x, m_pos.y) + 2.0f;
			if (m_pos.z < terrainFloor)
			{
				m_pos.z = terrainFloor;
			}
		}

		updateCameraCheatMouseLook(&m_angle, &m_pitch);

		updateCameraTransform();
		if (m_cameraCheatMode == CAMERA_CHEAT_ORTHO)
		{
			// Orthographic: the view plane extents are the visible world size, aspect matched
			// to the screen. Alt+RMB scales it in place of the meaningless field of view.
			m_3DCamera->Set_Projection_Type(CameraClass::ORTHO);
			const Real orthoW = m_orthoViewHeight * (Real)TheDisplay->getWidth() / (Real)TheDisplay->getHeight();
			m_3DCamera->Set_View_Plane(Vector2(-orthoW * 0.5f, -m_orthoViewHeight * 0.5f),
																Vector2(orthoW * 0.5f, m_orthoViewHeight * 0.5f));
		}
		else
		{
			m_3DCamera->Set_View_Plane( m_FOV, -1 );
		}
		m_recalcCamera = false;

		// Update all drawables so transforms and bone attached particle systems stay current.
		// Without this, objects outside the previous RTS camera frustum have stale poses.
		{
			Region3D axisAlignedRegion;
			getAxisAlignedViewRegion(axisAlignedRegion);
			TheGameClient->iterateDrawablesInRegion(&axisAlignedRegion, drawDrawable, nullptr);
		}
		return;
	}

	if (m_cameraCheatMode == CAMERA_CHEAT_PERSPECTIVE)
	{
		Object *rideObj = TheGameLogic ? TheGameLogic->findObjectByID(m_focusObjectID) : NULL;
		if (rideObj == NULL)
		{
			exitCameraCheatMode();
		}
		else
		{
			// RMB looks away from the facing; the view otherwise turns with the object.
			updateCameraCheatMouseLook(&m_perspYawOffset, &m_perspPitchOffset);

			const Coord3D *ridePos = rideObj->getPosition();
			m_pos.x = ridePos->x;
			m_pos.y = ridePos->y;
			m_pos.z = ridePos->z + rideObj->getGeometryInfo().getMaxHeightAbovePosition() + 2.0f;
			m_angle = DEG_TO_RADF(90.0f) - rideObj->getOrientation() + m_perspYawOffset;
			m_pitch = std::clamp(m_perspPitchOffset, DEG_TO_RADF(-89.0f), DEG_TO_RADF(89.0f));

			// The ridden model would fill the view from inside; hide it, but never one the game
			// itself is hiding, and put it back the moment the mode ends.
			Drawable *rideDraw = rideObj->getDrawable();
			if (rideDraw && !m_perspHidDrawable && !rideDraw->isDrawableEffectivelyHidden())
			{
				rideDraw->setDrawableHidden(TRUE);
				m_perspHidDrawable = TRUE;
			}

			updateCameraTransform();
			m_3DCamera->Set_View_Plane( m_FOV, -1 );
			m_recalcCamera = false;

			{
				Region3D axisAlignedRegion;
				getAxisAlignedViewRegion(axisAlignedRegion);
				TheGameClient->iterateDrawablesInRegion(&axisAlignedRegion, drawDrawable, nullptr);
			}
			return;
		}
	}

	if (m_cameraCheatMode == CAMERA_CHEAT_FOCUS)
	{
		Object *focusObj = TheGameLogic ? TheGameLogic->findObjectByID(m_focusObjectID) : NULL;
		if (focusObj == NULL)
		{
			// The object died or left the world: give the camera back and run a normal update.
			exitCameraCheatMode();
		}
		else
		{
			updateCameraCheatMouseLook(&m_focusYaw, &m_focusPitch);

			// Arrow keys pan the view away from the object, relative to the orbit yaw, so the
			// camera follows the object without being nailed to it. While the middle button is
			// down the arrows belong to the sun stepping instead.
			if (TheMouse->getMouseStatus()->middleState != MBS_Down)
			{
				Real panSpeed = 10.0f * (TheFramePacer ? TheFramePacer->getBaseOverUpdateFpsRatio() : 1.0f);
				if (TheKeyboard->isShift())
				{
					panSpeed *= 5.0f;
				}
				const Real panSa = sin(m_focusYaw);
				const Real panCa = cos(m_focusYaw);
				if (TheKeyboard->isKeyDown(KEY_UP))
				{
					m_focusOffset.x += panSa * panSpeed; m_focusOffset.y += panCa * panSpeed;
				}
				if (TheKeyboard->isKeyDown(KEY_DOWN))
				{
					m_focusOffset.x -= panSa * panSpeed; m_focusOffset.y -= panCa * panSpeed;
				}
				if (TheKeyboard->isKeyDown(KEY_RIGHT))
				{
					m_focusOffset.x += panCa * panSpeed; m_focusOffset.y -= panSa * panSpeed;
				}
				if (TheKeyboard->isKeyDown(KEY_LEFT))
				{
					m_focusOffset.x -= panCa * panSpeed; m_focusOffset.y += panSa * panSpeed;
				}
			}

			// Spring arm: the eye sits behind and above the pan point along the orbit yaw/pitch,
			// and looking down that same yaw/pitch lands the view on the pivot exactly.
			Coord3D pivot = *focusObj->getPosition();
			pivot.x += m_focusOffset.x;
			pivot.y += m_focusOffset.y;
			pivot.z += focusObj->getGeometryInfo().getMaxHeightAbovePosition() * 0.65f;

			const Real sa = sin(m_focusYaw);
			const Real ca = cos(m_focusYaw);
			const Real sp = sin(m_focusPitch);
			const Real cp = cos(m_focusPitch);

			Coord3D eye;
			eye.x = pivot.x - sa * cp * m_focusDistance;
			eye.y = pivot.y - ca * cp * m_focusDistance;
			eye.z = pivot.z + sp * m_focusDistance;

			// Keep the eye out of the ground. When this clamps, the view aims slightly above
			// the pivot for a frame, which reads better than a camera under the terrain.
			if (TheTerrainLogic)
			{
				const Real terrainFloor = TheTerrainLogic->getGroundHeight(eye.x, eye.y) + 4.0f;
				if (eye.z < terrainFloor)
				{
					eye.z = terrainFloor;
				}
			}

			m_pos = eye;
			m_angle = m_focusYaw;
			m_pitch = m_focusPitch;

			updateCameraTransform();
			m_3DCamera->Set_View_Plane( m_FOV, -1 );
			m_recalcCamera = false;

			{
				Region3D axisAlignedRegion;
				getAxisAlignedViewRegion(axisAlignedRegion);
				TheGameClient->iterateDrawablesInRegion(&axisAlignedRegion, drawDrawable, nullptr);
			}
			return;
		}
	}
#endif
#ifdef LOG_FRAME_TIMES
	__int64 curTime64,freq64;
	static __int64 prevTime64=0;
	QueryPerformanceFrequency((LARGE_INTEGER *)&freq64);
	QueryPerformanceCounter((LARGE_INTEGER *)&curTime64);
	freq64 /= 1000;

	Int elapsedTimeMs = (curTime64 - prevTime64)/freq64;
	prevTime64 = curTime64;

#endif

//	Int elapsedTimeMs = TheW3DFrameLengthInMsec; // Assume a constant time flow.  It just works out better.  jba.

	if (TheTerrainRenderObject && TheTerrainRenderObject->doesNeedFullUpdate())
	{
		updateTerrain();
	}

	static Real followFactor = -1;
	ObjectID cameraLock = getCameraLock();
	if (cameraLock == INVALID_ID)
	{
		followFactor = -1;
	}
	if (cameraLock != INVALID_ID)
	{
		removeScriptedState(Scripted_MoveOnWaypointPath);
		m_CameraArrivedAtWaypointOnPathFlag = false;

		Object* cameraLockObj = TheGameLogic->findObjectByID(cameraLock);
		Bool loseLock = false;

		// check if object has been destroyed or is dead -> lose lock
		if (cameraLockObj == nullptr)
		{
			loseLock = true;
		}
#if 0
		else
		{
			AIUpdateInterface *ai = cameraLockObj->getAIUpdateInterface();
			if (ai && ai->isDead())
				loseLock = true;
		}
#endif


		if (loseLock)
		{
			setCameraLock(INVALID_ID);
			setCameraLockDrawable(nullptr);
			followFactor = -1;
		}
		else
		{
			if (followFactor<0) {
				followFactor = 0.05f;
			} else {
				followFactor += 0.05f;
				if (followFactor>1.0f) followFactor = 1.0f;
			}
			if (getCameraLockDrawable() != nullptr)
			{
				Drawable* cameraLockDrawable = (Drawable *)getCameraLockDrawable();

				if (!cameraLockDrawable)
				{
					setCameraLockDrawable(nullptr);
				}
				else
				{
					Coord3D pos;
					Real boundingSphereRadius;
					Matrix3D transform;
					// this method must ONLY be called from the client, NEVER From the logic, not even indirectly.
					if (cameraLockDrawable->clientOnly_getFirstRenderObjInfo(&pos, &boundingSphereRadius, &transform))
					{
						Vector3 zaxis(0,0,1);

						Vector3 objPos;
						objPos.X = pos.x;
						objPos.Y = pos.y;
						objPos.Z = pos.z;

						//get position of top of object, assuming world z roughly along local z.
						objPos += boundingSphereRadius * 1.0f * zaxis;
						Vector3 objview = transform.Get_X_Vector();	//get view vector of object
						//move camera back behind object far enough not to intersect bounding sphere
						Vector3 camtran = objPos - objview * boundingSphereRadius*4.5f;

						Vector3 prevCamTran = m_3DCamera->Get_Position();	//get current camera position.

						Vector3 tranDiff = (camtran - prevCamTran);	//vector old position to new position.

						camtran = prevCamTran + tranDiff * 0.1f;	//slowly move camera to new position.

						Matrix3D camXForm;
						camXForm.Look_At(camtran,objPos,0);
						m_3DCamera->Set_Transform(camXForm);
						m_lastScreenToTerrainValid = false;
					}
				}
			}
			else
			{	Coord3D objpos = *cameraLockObj->getPosition();
				Real objAngle = cameraLockObj->getOrientation();
#if RTS_ZEROHOUR
				// Follow the model where it is drawn, or it jitters against the camera.
				if (const Drawable *lockDraw = cameraLockObj->getDrawable())
				{
					const Matrix3D *drawnMtx = lockDraw->getDrawnTransformMatrix();
					const Vector3 drawnPos = drawnMtx->Get_Translation();
					objpos.set(drawnPos.X, drawnPos.Y, drawnPos.Z);
					objAngle = drawnMtx->Get_Z_Rotation();
				}
#endif
				Coord3D curpos = getPosition();
				// don't "snap" directly to the pos, but move there smoothly.
				Real snapThreshSqr = sqr(TheGlobalData->m_partitionCellSize);
				Real curDistSqr = sqr(curpos.x - objpos.x) + sqr(curpos.y - objpos.y);
				if ( m_snapImmediate)
				{
					// close enough.
					curpos.x = objpos.x;
					curpos.y = objpos.y;
				}
				else
				{
//					Real ratio = 1.0f - snapThreshSqr/curDistSqr;
					Real dx = objpos.x-curpos.x;
					Real dy = objpos.y-curpos.y;
					if (m_lockType == LOCK_TETHER)
					{
						//snapThreshSqr = sqr( m_lockDist * TheGlobalData->m_partitionCellSize );
						if (curDistSqr >= snapThreshSqr)
						{
							Real ratio = 1.0f - snapThreshSqr/curDistSqr;

							// move halfway there.
							curpos.x += dx*ratio*0.5f;
							curpos.y += dy*ratio*0.5f;
						}
						else
						{
							// we're inside our 'play' tolerance.  Move slowly to the obj
							Real ratio = 0.01f * m_lockDist;
							Real dx = objpos.x-curpos.x;
							Real dy = objpos.y-curpos.y;
							curpos.x += dx*ratio;
							curpos.y += dy*ratio;
						}
					}
					else
					{
						curpos.x += dx*followFactor;
						curpos.y += dy*followFactor;
					}
				}
				if (!(TheScriptEngine->isTimeFrozenDebug() || TheScriptEngine->isTimeFrozenScript()) && !TheGameLogic->isGamePaused()) {
					m_previousLookAtPosition = getPosition();
				}
				setPosition(curpos);

				if (m_lockType == LOCK_FOLLOW)
				{
					// camera follow objects if they are flying
					if (cameraLockObj->isUsingAirborneLocomotor() && cameraLockObj->isAboveTerrainOrWater())
					{
						Matrix3D camXForm;
						Real idealZRot = objAngle - WWMATH_HALF_PI;

						if (m_snapImmediate)
						{
							View::setAngle(idealZRot);
						}
						else
						{
							normAngle(idealZRot);
							Real oldZRot = m_angle;
							normAngle(oldZRot);
							Real diffRot = idealZRot - oldZRot;
							normAngle(diffRot);
							View::setAngle(m_angle + diffRot * 0.1f);
						}
					}
				}
				if (m_snapImmediate)
					m_snapImmediate = FALSE;

				m_pos.z = objpos.z;
				didScriptedMovement = true;
				m_recalcCamera = true;
			}
		}
	}

	if (!(TheScriptEngine->isTimeFrozenDebug()/* || TheScriptEngine->isTimeFrozenScript()*/) && !TheGameLogic->isGamePaused()) {
		// If we aren't frozen for debug, allow the camera to follow scripted movements.
		if (updateCameraMovements()) {
			didScriptedMovement = true;
			m_recalcCamera = true;
		}
	} else {
		if (isDoingScriptedCamera()) {
			didScriptedMovement = true; // don't mess up the scripted movement
		}
	}

	if (!m_isUserControlled)
	{
		didScriptedMovement = true;
	}

	//
	// Process camera shake
	//
	if (m_shakeIntensity > 0.01f)
	{
		m_recalcCamera = true;
	}

	//Process New C3 Camera Shaker system
	if (CameraShakerSystem.IsCameraShaking())
	{
		m_recalcCamera = true;
	}

	/*
	 * In order to have the camera follow the terrain in a non-dizzying way, we will have a
	 * "desired height" value that the user sets.  While scrolling, the actual height (set by
	 * zoom) will not get updated unless we are scrolling uphill and our view either goes
	 * underground or higher than the max allowed height.  When the camera is at rest (not
	 * scrolling), the zoom will move toward matching the desired height.
	 */
	// TheSuperHackers @tweak Can now also zoom when the game is paused.
	// TheSuperHackers @tweak The camera zoom speed is now decoupled from the render update.
	// TheSuperHackers @bugfix The camera terrain height adjustment now also works in replay playback.
	// TheSuperHackers @bugfix xezon 26/10/2025 The camera area constraints are now recalculated when
	// the camera zoom changes, for example because of terrain elevation changes in the camera's view.
	// Additionally, the camera can be smoothly pushed away from the constraints, but not while the user
	// is scrolling, to make the scrolling along the map border a pleasant experience. This behavior
	// ensures that the view can reach and see all areas of the map, and especially the bottom map border.

	m_terrainHeightAtPivot = getHeightAroundPos(m_pos.x, m_pos.y);
	m_currentHeightAboveGround = getCameraOffsetZ() * m_zoom - m_terrainHeightAtPivot;

	if (m_okToAdjustHeight)
	{

		if (didScriptedMovement)
		{
			// if we are in a scripted camera movement, take its height above ground as our desired height.
			m_heightAboveGround = m_currentHeightAboveGround;
		}

		const Real scrollLenSqr = m_scrollAmount.lengthSqr();
		const Bool isScrolling = scrollLenSqr > FLT_EPSILON;
		const Bool isScrollingTooFast = scrollLenSqr >= m_scrollAmountCutoffSqr;
		const Bool isWithinHeightConstraints = isWithinCameraHeightConstraints();

		// if scrolling, only adjust if we're too close or too far
		const Bool adjustZoomWhenScrolling = isScrolling && (!isScrollingTooFast || !isWithinHeightConstraints);

		// if not scrolling, settle toward desired height above ground
		const Bool adjustZoomWhenNotScrolling = !isScrolling && !didScriptedMovement;

		if (adjustZoomWhenScrolling || adjustZoomWhenNotScrolling)
		{
			// TheSuperHackers @info The camera zoom has two modes:
			// 1. Zoom by scaling the distance of the camera origin to the look-at target.
			//    Used by user zooming and the scripted camera.
			// 2. Zoom by moving the camera pivot to the ground while repositioning the
			//    camera origin towards the look-at target. Visually this looks identical
			//    to (1), but changes the pivot point which is important for the rotation
			//    origin and map border collisions.
			Bool isZoomingOrMovingPivot = false;

			if (zoomCameraToDesiredHeight())
			{
				isZoomingOrMovingPivot = true;
			}

			if (movePivotToGround())
			{
				isZoomingOrMovingPivot = true;
			}

			if (isZoomingOrMovingPivot)
			{
				m_recalcCamera = true;

				if (isScrolling)
				{
					// Does not update the constraints while scrolling to maintain consistent edge collisions.
					m_recalcCameraConstraintsAfterScrolling = true;
				}
				else
				{
					m_cameraAreaConstraintsValid = false;
				}
			}
		}

		if (m_recalcCameraConstraintsAfterScrolling && !isScrolling)
		{
			m_recalcCameraConstraintsAfterScrolling = false;
			m_cameraAreaConstraintsValid = false;
		}
	}

	if (TheScriptEngine->isTimeFast()) {
		return; // don't draw - makes it faster :) jba.
	}

	if (!didScriptedMovement)
	{
		updateCameraAreaConstraints();
	}

#if defined(GENONLINE)
	// GenOnline @bugfix arcticdolphin 28/11/2026 The terrain defers part of a large recenter to its next update, so a single camera jump such as a reset needs one more pass to fill the edge.
	if (TheTerrainRenderObject && TheTerrainRenderObject->hasPendingCenterUpdate())
	{
		m_recalcCamera = true;
	}

#endif
	// (gth) C&C3 if m_isCameraSlaved then force the camera to update each frame
	if (m_recalcCamera || m_isCameraSlaved)
	{
		updateCameraTransform();
		m_recalcCamera = false;
	}

#ifdef DO_SEISMIC_SIMULATIONS
	TheTerrainVisual->updateSeismicSimulations();
#endif

	Region3D axisAlignedRegion;
	getAxisAlignedViewRegion(axisAlignedRegion);

	// render all of the visible Drawables
	/// @todo this needs to use a real region partition or something
	TheGameClient->iterateDrawablesInRegion( &axisAlignedRegion, drawDrawable, nullptr );
}

//-------------------------------------------------------------------------------------------------
/** Find region which contains all drawables in 3D space. */
// TheSuperHackers @fix Now gives back a proper region on low camera pitch by falling back to
// the drawn terrain area or map extents.
//-------------------------------------------------------------------------------------------------
void W3DView::getAxisAlignedViewRegion(Region3D &axisAlignedRegion)
{
	Region3D mapExtent;
	TheTerrainLogic->getExtent( &mapExtent );

	//
	// get the 4 points in 3D space of the 4 corners of the view, we will use a z = 0.0f
	// value so that we can get everything ... even stuff below the terrain
	//
	//  1-------2
	//   \     /
	//    4---3
	Coord3D box[ 4 ];
	if( getScreenCornerWorldPointsAtZ( &box[ 0 ], &box[ 1 ], &box[ 2 ], &box[ 3 ], 0.0f ) == PlaneClass::INSIDE_SEGMENT )
	{
		//
		// take those 4 corners projected into the world and create an axis aligned bounding
		// box, we will use this box to iterate the drawables in 3D space
		//
		axisAlignedRegion.setXYFromPoints(box, ARRAY_SIZE(box));
	}
	else
	{
		if( WorldHeightMap *heightMap = TheTerrainRenderObject->getMap() )
		{
			const Region2D region = heightMap->getDrawRegion2D();
			axisAlignedRegion.setXY(region);
		}
		else
		{
			axisAlignedRegion = mapExtent;
		}
	}

	// low and high regions will be based of the extent of the map
	constexpr const Real safeValue = 999999;
	axisAlignedRegion.lo.z = mapExtent.lo.z - safeValue;
	axisAlignedRegion.hi.z = mapExtent.hi.z + safeValue;

	// we want to overscan a little bit so that we get objects that are partially offscreen
	axisAlignedRegion.lo.x -= (DRAWABLE_OVERSCAN + m_guardBandBias.x);
	axisAlignedRegion.lo.y -= (DRAWABLE_OVERSCAN + m_guardBandBias.y + 60.0f );
	axisAlignedRegion.hi.x += (DRAWABLE_OVERSCAN + m_guardBandBias.x);
	axisAlignedRegion.hi.y += (DRAWABLE_OVERSCAN + m_guardBandBias.y);

}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void W3DView::setFadeParameters(Int fadeFrames, Int direction)
{
	ScreenBWFilter::setFadeParameters(fadeFrames, direction);
	ScreenCrossFadeFilter::setFadeParameters(fadeFrames,direction);
}

void W3DView::set3DWireFrameMode(Bool enable)
{
	m_nextWireFrameEnabled = enable;
}

//-------------------------------------------------------------------------------------------------
/** Sets the view filter mode. */
//-------------------------------------------------------------------------------------------------
void W3DView::setViewFilterPos(const Coord3D *pos)
{
	ScreenMotionBlurFilter::setZoomToPos(pos);
}
//-------------------------------------------------------------------------------------------------
/** Sets the view filter mode. */
//-------------------------------------------------------------------------------------------------
Bool W3DView::setViewFilterMode(FilterModes filterMode)
{
	FilterModes oldMode = m_viewFilterMode;	//save previous mode in case setup fails.

	m_viewFilterMode = filterMode;
	if (m_viewFilterMode != FM_NULL_MODE &&
		m_viewFilter != FT_NULL_FILTER) {
		if (!W3DShaderManager::filterSetup(m_viewFilter, m_viewFilterMode))
		{
			//setup failed so restore previous mode.
			m_viewFilterMode = oldMode;
			return FALSE;
		}
	}
	return TRUE;
}
//-------------------------------------------------------------------------------------------------
/** Sets the view filter. */
//-------------------------------------------------------------------------------------------------
Bool W3DView::setViewFilter(FilterTypes filter)
{
	FilterTypes oldFilter = m_viewFilter;	//save previous filter in case setup fails.

	RENDER_LOG(("W3DView::setViewFilter: filter %d mode %d at frame %d", (Int)filter, (Int)m_viewFilterMode, TheGameLogic ? TheGameLogic->getFrame() : 0));
	m_viewFilter = filter;
	if (m_viewFilterMode != FM_NULL_MODE &&
		m_viewFilter != FT_NULL_FILTER) {
		if (!W3DShaderManager::filterSetup(m_viewFilter, m_viewFilterMode))
		{
			//setup failed so restore previous mode.
			m_viewFilter = oldFilter;
			return FALSE;
		};
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** Calculates how many pixels we scrolled since last frame for motion blur calculations. */
//-------------------------------------------------------------------------------------------------
void W3DView::calcDeltaScroll(Coord2D &screenDelta)
{
	screenDelta.x = 0;
	screenDelta.y = 0;
	Vector3 prevPos(m_previousLookAtPosition.x, m_previousLookAtPosition.y, m_pos.z);
	Vector3 prevScreen;
	if (m_3DCamera->Project( prevScreen, prevPos ) != CameraClass::INSIDE_FRUSTUM)
	{
		return;
	}
	Vector3 pos(m_pos.x, m_pos.y, m_pos.z);
	Vector3 screen;
	if (m_3DCamera->Project( screen, pos ) != CameraClass::INSIDE_FRUSTUM)
	{
		return;
	}
	screenDelta.x = screen.X-prevScreen.X;
	screenDelta.y = screen.Y-prevScreen.Y;
}


//-------------------------------------------------------------------------------------------------
/** Draw member for the W3D window, this will literally draw the window
  * for this view */
//-------------------------------------------------------------------------------------------------
void W3DView::drawView()
{
	DRAW();
}

//DECLARE_PERF_TIMER(W3DView_drawView)
void W3DView::draw()
{
	//USE_PERF_TIMER(W3DView_drawView)
	Bool skipRender = false;
	Bool doExtraRender = false;
	CustomScenePassModes customScenePassMode  = SCENE_PASS_DEFAULT;
	Bool preRenderResult = false;

	if (m_viewFilterMode &&
			m_viewFilter > FT_NULL_FILTER &&
			m_viewFilter < FT_MAX)
	{
		// Most likely will redirect rendering to a texture.
		preRenderResult=W3DShaderManager::filterPreRender(m_viewFilter, skipRender, customScenePassMode);
		if (!skipRender && getCameraLock())
		{
			Object* cameraLockObj = TheGameLogic->findObjectByID(getCameraLock());
			if (cameraLockObj)
			{
				Drawable *drawable = cameraLockObj->getDrawable();
				drawable->setDrawableHidden(true);
			}
		}
	}

	if (!skipRender)
	{
		// Render 3D scene from our camera
		W3DDisplay::m_3DScene->setCustomPassMode(customScenePassMode);
		if (m_isWireFrameEnabled)
			W3DDisplay::m_3DScene->Set_Extra_Pass_Polygon_Mode(SceneClass::EXTRA_PASS_CLEAR_LINE);
		W3DDisplay::m_3DScene->doRender( m_3DCamera );
		W3DDisplay::m_3DScene->Set_Extra_Pass_Polygon_Mode(SceneClass::EXTRA_PASS_DISABLE);
		m_isWireFrameEnabled = m_nextWireFrameEnabled;
	}

	if (m_viewFilterMode &&
			m_viewFilter > FT_NULL_FILTER &&
			m_viewFilter < FT_MAX)
	{
		Coord2D deltaScroll;
		calcDeltaScroll(deltaScroll);
		Bool continueTheEffect = false;
		if (preRenderResult)	//if prerender passed, do the post render.
			continueTheEffect = W3DShaderManager::filterPostRender(m_viewFilter, m_viewFilterMode, deltaScroll,doExtraRender);
		if (!skipRender && getCameraLock())
		{
			Object* cameraLockObj = TheGameLogic->findObjectByID(getCameraLock());
			if (cameraLockObj)
			{
				Drawable *drawable = cameraLockObj->getDrawable();
				drawable->setDrawableHidden(false);
				RenderInfoClass rinfo(*m_3DCamera);
				// Apply the camera and viewport (including depth range)
				m_3DCamera->Apply();
				TheDX8MeshRenderer.Set_Camera(&rinfo.Camera);
				W3DDisplay::m_3DScene->renderSpecificDrawables(rinfo, 1, &drawable);
				WW3D::Flush(rinfo);
			}
		}
		if (!continueTheEffect)
		{
			// shut it down.
			m_viewFilter = FT_VIEW_DEFAULT;
			m_viewFilterMode = FM_VIEW_DEFAULT;
		}
	}

	//Some effects require that we render a modified version of the scene into a texture but also require
	//an unaltered version in the framebuffer.  So we re-render again into framebuffer after texture rendering
	//was turned off by filterPostRender().
	if (doExtraRender)
	{
		//Reset to normal scene rendering.
		//The pass that rendered into a texture may have left the z-buffer in a weird state
		//so clear it before rendering normal scene.
		///@todo: Don't clear z-buffer unless shader uses z-bias or anything else that would cause <= z to fail on normal render.
		Renderer::Clear(false, true, Vector3(0.0f,0.0f,0.0f), TheWaterTransparency->m_minWaterOpacity);	// Clear z but not color
		W3DDisplay::m_3DScene->setCustomPassMode(SCENE_PASS_DEFAULT);
		W3DDisplay::m_3DScene->doRender( m_3DCamera );
		Coord2D deltaScroll;
		W3DShaderManager::filterPostRender(m_viewFilter, m_viewFilterMode, deltaScroll, doExtraRender);
	}

	// Fog parts near from far with a hard edge of its own, so it goes in before the smoothing.
	if (TheW3DDistanceFog != nullptr)
	{
		TheW3DDistanceFog->render(*m_3DCamera);
	}

	// Only the 3D scene is smoothed. The health bars, icons and captions drawn below stay sharp.
	if (TheW3DSmaa != nullptr)
	{
		TheW3DSmaa->render(*m_3DCamera);
	}

	if( TheGlobalData->m_debugAI )
	{
		if (TheAI->pathfinder()->getDebugPath())
		{
			// setup screen clipping region
			IRegion2D clipRegion;
			clipRegion.lo.x = 0;
			clipRegion.lo.y = 0;
			clipRegion.hi.x = getWidth();
			clipRegion.hi.y = getHeight();

			UnsignedInt color = 0xFFFFFF00;  //0xAARRGGBB
			ICoord2D start, end;
			PathNode *prevNode = TheAI->pathfinder()->getDebugPath()->getFirstNode();

			if (worldToScreen( prevNode->getPosition(), &start )) {
				TheDisplay->drawLine( start.x-3, start.y-3, start.x+3, start.y-3, 1.0f, color );
				TheDisplay->drawLine( start.x+3, start.y-3, start.x+3, start.y+3, 1.0f, color );
				TheDisplay->drawLine( start.x+3, start.y+3, start.x-3, start.y+3, 1.0f, color );
				TheDisplay->drawLine( start.x-3, start.y+3, start.x-3, start.y-3, 1.0f, color );
			}
			for( PathNode *node = prevNode->getNext(); node; node = node->getNext() )
			{
				Int k;
				Coord3D s, e;
				Coord3D delta;
				s = *node->getPosition();
				e = *prevNode->getPosition();
				delta.x = e.x-s.x;
				delta.y = e.y-s.y;
				delta.z = e.z-s.z;
				for (k = 0; k<10; k++) {
					Real factor1 = (k)/10.0;
					Real factor2 = (k+1)/10.0;
					s = *node->getPosition();
					e = *node->getPosition();
					s.x += delta.x*factor1;
					s.y += delta.y*factor1;
					s.z += delta.z*factor1;
					e.x += delta.x*factor2;
					e.y += delta.y*factor2;
					e.z += delta.z*factor2;
					Bool onScreen1 = worldToScreen( &e, &end );
					Bool onScreen2 = worldToScreen( &s, &start );
					if (!onScreen1 && !onScreen2) {
						continue; // neither point visible.
					}
					ICoord2D clipStart, clipEnd;

					if( ClipLine2D( &start, &end, &clipStart, &clipEnd, &clipRegion ) ) {
						TheDisplay->drawLine( clipStart.x, clipStart.y, clipEnd.x, clipEnd.y, 1.0f, color );
					}
				}
				prevNode = node;
				if (node->getNext()) {
					if (worldToScreen( node->getPosition(), &start )) {
 						TheDisplay->drawLine( start.x-4, start.y, start.x+3, start.y, 1.0f, color );
					}
				}
			}
			if (prevNode && worldToScreen( prevNode->getPosition(), &start )) {
 				TheDisplay->drawLine( start.x-4, start.y, start.x+3, start.y, 1.0f, color );
				TheDisplay->drawLine( start.x, start.y-4, start.x, start.y+3, 1.0f, color );
			}
			color = 0xFFFF0000;  //0xAARRGGBB
			if (worldToScreen( TheAI->pathfinder()->getDebugPathPosition(), &start )) {
				TheDisplay->drawLine( start.x-3, start.y, start.x+3, start.y, 1.0f, color );
				TheDisplay->drawLine( start.x, start.y-3, start.x, start.y+3, 1.0f, color );
			}
		}

	}

#if defined(RTS_DEBUG)
	if( TheGlobalData->m_debugCamera )
	{
		UnsignedInt c = 0xaaffffff;
		Coord3D worldPos = getPosition();
		worldPos.z = TheTerrainLogic->getGroundHeight(worldPos.x, worldPos.y);

		Coord3D p1, p2;
		ICoord2D s1, s2;
		p1 = worldPos;
		p1.x += TERRAIN_SAMPLE_SIZE;
		p1.y += TERRAIN_SAMPLE_SIZE;
		p1.z = TheTerrainLogic->getGroundHeight(p1.x, p1.y);
		p2 = worldPos;
		p2.x += TERRAIN_SAMPLE_SIZE;
		p2.y -= TERRAIN_SAMPLE_SIZE;
		p2.z = TheTerrainLogic->getGroundHeight(p2.x, p2.y);
		worldToScreen( &p1, &s1 );
		worldToScreen( &p2, &s2 );
		TheDisplay->drawLine(s1.x, s1.y, s2.x, s2.y, 1.0f, c);

		p1 = worldPos;
		p1.x += TERRAIN_SAMPLE_SIZE;
		p1.y -= TERRAIN_SAMPLE_SIZE;
		p1.z = TheTerrainLogic->getGroundHeight(p1.x, p1.y);
		p2 = worldPos;
		p2.x -= TERRAIN_SAMPLE_SIZE;
		p2.y -= TERRAIN_SAMPLE_SIZE;
		p2.z = TheTerrainLogic->getGroundHeight(p2.x, p2.y);
		worldToScreen( &p1, &s1 );
		worldToScreen( &p2, &s2 );
		TheDisplay->drawLine(s1.x, s1.y, s2.x, s2.y, 1.0f, c);

		p1 = worldPos;
		p1.x -= TERRAIN_SAMPLE_SIZE;
		p1.y -= TERRAIN_SAMPLE_SIZE;
		p1.z = TheTerrainLogic->getGroundHeight(p1.x, p1.y);
		p2 = worldPos;
		p2.x -= TERRAIN_SAMPLE_SIZE;
		p2.y += TERRAIN_SAMPLE_SIZE;
		p2.z = TheTerrainLogic->getGroundHeight(p2.x, p2.y);
		worldToScreen( &p1, &s1 );
		worldToScreen( &p2, &s2 );
		TheDisplay->drawLine(s1.x, s1.y, s2.x, s2.y, 1.0f, c);

		p1 = worldPos;
		p1.x -= TERRAIN_SAMPLE_SIZE;
		p1.y += TERRAIN_SAMPLE_SIZE;
		p1.z = TheTerrainLogic->getGroundHeight(p1.x, p1.y);
		p2 = worldPos;
		p2.x += TERRAIN_SAMPLE_SIZE;
		p2.y += TERRAIN_SAMPLE_SIZE;
		p2.z = TheTerrainLogic->getGroundHeight(p2.x, p2.y);
		worldToScreen( &p1, &s1 );
		worldToScreen( &p2, &s2 );
		TheDisplay->drawLine(s1.x, s1.y, s2.x, s2.y, 1.0f, c);

	}

  if ( TheGlobalData->m_showAudioLocations )
  {
    // Draw audio radii for ALL drawables, not just those on screen
    const Drawable * drawable = TheGameClient->getDrawableList();

    while ( drawable != nullptr )
    {
      drawAudioRadii( drawable );
      drawable = drawable->getNextDrawable();
    }
  }
#endif // RTS_DEBUG

	Region3D axisAlignedRegion;
	getAxisAlignedViewRegion(axisAlignedRegion);

	//
	// there are several things we might want to do as a post pass on the objects after
	// they are all drawn
	/// @todo we might want to consider wiping this iterate out if there is nothing to post draw
	//
	TheGameClient->resetRenderedObjectCount();

	TheDisplay->beginBatch();
	TheGameClient->iterateDrawablesInRegion( &axisAlignedRegion, drawablePostDraw, this );
	BeaconClientUpdate::drawBubbles( TheGameLogic->getDrawIconUI() && getFXPitch() >= 0.0f );
	TheDisplay->endBatch();

	TheGameClient->flushTextBearingDrawables();

	// Render 2D scene
	W3DDisplay::m_2DScene->doRender( m_2DCamera );
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void W3DView::setCameraLock(ObjectID id)
{
	// If we're disabling camera movements, don't lock onto the object.
	if (TheGlobalData->m_disableCameraMovement && id!=INVALID_ID) {
		return;
	}
	View::setCameraLock(id);
	removeScriptedState(Scripted_CameraLock);
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void W3DView::setSnapMode( CameraLockType lockType, Real lockDist )
{
	View::setSnapMode(lockType, lockDist);
	addScriptedState(Scripted_CameraLock);
}

#if defined(RTS_DEBUG) || defined(_ALLOW_DEBUG_CHEATS_IN_RELEASE)
//-------------------------------------------------------------------------------------------------
/** Camera cheat: default -> free camera -> chase the selected object -> default. */
//-------------------------------------------------------------------------------------------------
void W3DView::cycleCameraMode( ObjectID focusCandidate )
{
	if (m_cameraCheatMode == CAMERA_CHEAT_OFF)
	{
		getLocation(&m_preCheatLocation);
		m_preCheatHeightAboveGround = m_heightAboveGround;
		m_preCheatZoomLimited = m_zoomLimited;
		m_preCheatOkToAdjustHeight = m_okToAdjustHeight;
		m_preCheatFOV = m_FOV;

		// Seed the eye from the rendered transform. The RTS state stores a look-at pivot and can
		// still hold the destination of a smooth rotation in flight; mixing the position from one
		// representation with the angles of the other makes the view jump on entry.
		const Coord3D cameraPos = get3DCameraPosition();
		const Coord3D cameraDir = get3DCameraDirection();
		const Real horizontalDir = sqrt(cameraDir.x * cameraDir.x + cameraDir.y * cameraDir.y);
		m_pos = cameraPos;
		if (horizontalDir > 0.0001f)
		{
			m_angle = atan2(cameraDir.x, cameraDir.y);
		}
		m_pitch = std::clamp(atan2(-cameraDir.z, horizontalDir), DEG_TO_RADF(-89.0f), DEG_TO_RADF(89.0f));

		// The pivot machinery must not fight the free camera: no zoom driven height, no terrain
		// height adjustment, no scripted camera motion left running.
		m_zoomLimited = FALSE;
		m_okToAdjustHeight = FALSE;
		m_zoom = 0.0f;
		m_heightAboveGround = 0.0f;
		m_scriptedState = 0;
		// Cutting a scripted movement short skips the stepper that would have cleared
		// these on completion. Left set, the freeze flag makes the next scripted pan
		// freeze game time, and a mid-ease multiplier disables the FPS limit for good.
		m_freezeTimeForCameraMovement = false;
		m_timeMultiplier = 1;
		m_camCheatMouseLooking = FALSE;
		m_camCheatRoll = 0.0f;
		m_orthoViewHeight = 300.0f;

		m_cameraCheatMode = CAMERA_CHEAT_FREE;
		m_recalcCamera = true;

		// Hide the HUD, radar included, for a clean cinematic view. This is the same path the
		// scripted letterbox uses, so it also gives the view the full backbuffer height. A
		// script may have hidden it first (letterbox cinematic); remember that so leaving
		// the mode does not force the HUD back into the script's sequence.
		m_preCheatControlBarHidden = FALSE;
		if (TheWindowManager)
		{
			GameWindow *controlBarWindow = TheWindowManager->winGetWindowFromId(
					NULL, (Int)TheNameKeyGenerator->nameToKey("ControlBar.wnd:ControlBarParent"));
			if (controlBarWindow && controlBarWindow->winIsHidden())
			{
				m_preCheatControlBarHidden = TRUE;
			}
		}
		HideControlBar(TRUE);
		return;
	}

	if (m_cameraCheatMode == CAMERA_CHEAT_FOCUS)
	{
		// Fourth stage: ride the object it was chasing, first person from its viewpoint.
		Object *focusObj = TheGameLogic ? TheGameLogic->findObjectByID(m_focusObjectID) : NULL;
		if (focusObj != NULL)
		{
			m_perspYawOffset = 0.0f;
			m_perspPitchOffset = 0.0f;
			m_perspHidDrawable = FALSE;
			m_cameraCheatMode = CAMERA_CHEAT_PERSPECTIVE;
			return;
		}
	}

	if (m_cameraCheatMode == CAMERA_CHEAT_PERSPECTIVE)
	{
		// Last stage: orthographic free flight, continuing from the ride position. The ridden
		// model comes back the moment the camera detaches from it.
		unhideRiddenDrawable();
		m_cameraCheatMode = CAMERA_CHEAT_ORTHO;
		return;
	}

	if (m_cameraCheatMode == CAMERA_CHEAT_FREE)
	{
		// The selection is the primary source -- with CapsLock it can hold anything -- and
		// the click pick fills in only when nothing is selected.
		ObjectID candidate = focusCandidate;
		if (candidate == INVALID_ID && m_pickedFocusID != INVALID_ID && TheGameLogic && TheGameLogic->findObjectByID(m_pickedFocusID))
		{
			candidate = m_pickedFocusID;
		}
		Object *focusObj = (candidate != INVALID_ID && TheGameLogic)
				? TheGameLogic->findObjectByID(candidate)
				: NULL;
		if (focusObj != NULL)
		{
			m_focusObjectID = candidate;
			// View yaw uses (sin, cos) for forward while object orientation uses (cos, sin), so
			// this starts the camera directly behind the object, facing the way it faces.
			m_focusYaw = DEG_TO_RADF(90.0f) - focusObj->getOrientation();
			m_focusPitch = DEG_TO_RADF(20.0f);
			m_focusDistance = std::clamp(focusObj->getGeometryInfo().getBoundingSphereRadius() * 4.5f, 35.0f, 200.0f);
			m_focusOffset.x = 0.0f;
			m_focusOffset.y = 0.0f;
			m_cameraCheatMode = CAMERA_CHEAT_FOCUS;
			return;
		}

		// Nothing selected: skip the object stages, straight to orthographic flight.
		m_cameraCheatMode = CAMERA_CHEAT_ORTHO;
		return;
	}

	exitCameraCheatMode();
}

//-------------------------------------------------------------------------------------------------
/** Restore the pre cheat view and turn the camera cheat off. */
//-------------------------------------------------------------------------------------------------
void W3DView::exitCameraCheatMode()
{
	if (m_cameraCheatMode == CAMERA_CHEAT_OFF)
	{
		return;
	}

	unhideRiddenDrawable();

	m_cameraCheatMode = CAMERA_CHEAT_OFF;
	m_focusObjectID = INVALID_ID;
	m_pickedFocusID = INVALID_ID;

	TheMouse->setVisibility(TRUE);
	m_camCheatMouseLooking = FALSE;

	setLocation(&m_preCheatLocation);
	m_heightAboveGround = m_preCheatHeightAboveGround;
	m_zoomLimited = m_preCheatZoomLimited;
	m_okToAdjustHeight = m_preCheatOkToAdjustHeight;
	m_FOV = m_preCheatFOV;
	m_camCheatRoll = 0.0f;
	m_3DCamera->Set_Projection_Type(CameraClass::PERSPECTIVE);
	setWidth(getWidth());
	m_recalcCamera = true;

	if (!m_preCheatControlBarHidden)
	{
		ShowControlBar(TRUE);
	}
}

//-------------------------------------------------------------------------------------------------
/** Put the drawable the perspective ride hid back on screen. The hidden flag is shared with
	* the contain modules -- a unit that entered a transport or tunnel while ridden was hidden by
	* logic as well, and revealing it would draw it floating at its container. Logic re-shows it
	* on exit, so in that case only our claim on the flag is dropped. */
//-------------------------------------------------------------------------------------------------
void W3DView::unhideRiddenDrawable()
{
	if (!m_perspHidDrawable)
	{
		return;
	}

	Object *riddenObj = TheGameLogic ? TheGameLogic->findObjectByID(m_focusObjectID) : NULL;
	Drawable *riddenDraw = riddenObj ? riddenObj->getDrawable() : NULL;
	if (riddenDraw && riddenObj->getContainedBy() == NULL)
	{
		riddenDraw->setDrawableHidden(FALSE);
	}
	m_perspHidDrawable = FALSE;
}

//-------------------------------------------------------------------------------------------------
/** Mouse wheel zoom for the chase camera: scrolling up moves the eye closer to the object. */
//-------------------------------------------------------------------------------------------------
void W3DView::cameraCheatZoomBy( Real spin )
{
	if (m_cameraCheatMode != CAMERA_CHEAT_FOCUS)
	{
		return;
	}

	// A proportional step feels even across the whole range: fine when close, fast when far.
	const Real step = max(5.0f, m_focusDistance * 0.15f);
	m_focusDistance = std::clamp(m_focusDistance - spin * step, 10.0f, 400.0f);
}

//-------------------------------------------------------------------------------------------------
/** Shared RMB mouse look for the camera cheat: adjusts the given yaw/pitch while the right
	* button is held, capturing the cursor at the viewport centre for raw render rate deltas. */
//-------------------------------------------------------------------------------------------------
void W3DView::updateCameraCheatMouseLook( Real *yaw, Real *pitch )
{
	// Only when the game window has focus, or the captured cursor would fight other apps.
	const Bool hasFocus = (GetForegroundWindow() == ApplicationHWnd);
	const Bool capsPick = ((GetKeyState(VK_CAPITAL) & 0x0001) != 0);
	const Bool rightHeld = TheMouse->getMouseStatus()->rightState == MBS_Down;
	const Bool middleHeld = TheMouse->getMouseStatus()->middleState == MBS_Down;
	if (hasFocus && (rightHeld || middleHeld))
	{
		// Clear scripted states so no engine inertia or smoothing fights the look.
		removeScriptedState(Scripted_Rotate);
		removeScriptedState(Scripted_Pitch);
		removeScriptedState(Scripted_Zoom);

		TheMouse->setVisibility(FALSE);

		const Int centerX = m_originX + getWidth() / 2;
		const Int centerY = m_originY + getHeight() / 2;

		if (!m_camCheatMouseLooking)
		{
			// First frame: lock the cursor to the centre and skip rotation to prevent a jump.
			POINT pCenter = { centerX, centerY };
			ClientToScreen(ApplicationHWnd, &pCenter);
			SetCursorPos(pCenter.x, pCenter.y);
			m_camCheatMouseLooking = TRUE;
		}
		else
		{
			// Raw Win32 cursor deltas: the engine mouse path is resolution and rate limited.
			POINT p;
			GetCursorPos(&p);
			ScreenToClient(ApplicationHWnd, &p);

			const Int dx = p.x - centerX;
			const Int dy = p.y - centerY;

			if (dx != 0 || dy != 0)
			{
				const Bool altHeld = TheKeyboard->isAlt();
				const Bool ctrlHeld = TheKeyboard->isCtrl();
				if (!rightHeld)
				{
					// Middle button drags the sun: orbit with horizontal, raise and lower with
					// vertical, and Alt scales the intensity instead. Insert restores the map sun.
					grabCheatSunIfNeeded();
					// Velocity adaptive response: pixel-slow drags land fine adjustments, flicks
					// sweep, up to five times the base rate. Sign and feel mirror the RTS camera
					// rotate gesture, which moves 0.01 radians per pixel; a moderate drag here
					// lands about the same. Shift still forces a flat 4x on top.
					const Real sunRate = TheKeyboard->isShift() ? 4.0f : 1.0f;
					Real accelX = 1.0f + 0.05f * (Real)abs(dx);
					Real accelY = 1.0f + 0.05f * (Real)abs(dy);
					if (accelX > 5.0f)
					{
						accelX = 5.0f;
					}
					if (accelY > 5.0f)
					{
						accelY = 5.0f;
					}
					// One axis per gesture, so orbiting cannot drift the height and vice versa.
					// Alt raises and lowers, because Ctrl is the free camera descend key and must
					// stay out of the frequent gestures; intensity, the rare one, takes Ctrl.
					if (ctrlHeld)
					{
						m_sunIntensity = std::clamp(m_sunIntensity * (1.0f - dy * 0.0015f * accelY * sunRate), 0.05f, 3.0f);
					}
					else if (altHeld)
					{
						m_sunElevation = std::clamp(m_sunElevation - dy * 0.003f * accelY * sunRate, DEG_TO_RADF(5.0f), DEG_TO_RADF(90.0f));
					}
					else
					{
						m_sunAzimuth += dx * 0.004f * accelX * sunRate;
					}
					applyCheatSun();

					// Readout, throttled so it does not flood the message area.
					const UnsignedInt nowMs = GetTickCount();
					if (nowMs - m_lastSunMsgMs > 350)
					{
						showCheatSunReadout();
					}
				}
				else if (altHeld && ctrlHeld && m_cameraCheatMode == CAMERA_CHEAT_FOCUS)
				{
					// Dolly zoom, the vertigo shot: the field of view drags while the spring arm
					// compensates, keeping the chased object the same size on screen.
					const Real oldFOV = m_FOV;
					m_FOV = std::clamp(m_FOV + dy * 0.002f, DEG_TO_RADF(10.0f), DEG_TO_RADF(120.0f));
					m_focusDistance = std::clamp(m_focusDistance * tan(oldFOV * 0.5f) / tan(m_FOV * 0.5f), 10.0f, 400.0f);
				}
				else if (altHeld && m_cameraCheatMode == CAMERA_CHEAT_ORTHO)
				{
					// Ortho has no field of view; Alt scales the view volume instead. Down widens.
					m_orthoViewHeight = std::clamp(m_orthoViewHeight * (1.0f + dy * 0.002f), 20.0f, 4000.0f);
				}
				else if (altHeld)
				{
					// 3ds Max style: Alt with the right button drags the field of view. Down
					// widens, up narrows.
					m_FOV = std::clamp(m_FOV + dy * 0.002f, DEG_TO_RADF(10.0f), DEG_TO_RADF(120.0f));
				}
				else if (ctrlHeld)
				{
					// Ctrl with the right button banks the camera, a dutch angle.
					m_camCheatRoll = std::clamp(m_camCheatRoll + dx * 0.003f, DEG_TO_RADF(-180.0f), DEG_TO_RADF(180.0f));
				}
				else
				{
					const Real rotateSpeed = 0.003f;
					*yaw += dx * rotateSpeed;
					*pitch += dy * rotateSpeed;

					// Clamp pitch to avoid gimbal flip. Negative looks up, positive looks down.
					*pitch = std::clamp(*pitch, DEG_TO_RADF(-89.0f), DEG_TO_RADF(89.0f));
				}

				// Lock the cursor back to the centre so it never reaches the screen edges.
				POINT pCenter = { centerX, centerY };
				ClientToScreen(ApplicationHWnd, &pCenter);
				SetCursorPos(pCenter.x, pCenter.y);
			}
		}
	}
	else
	{
		// The cursor stays hidden for the whole camera session, not only while looking. It
		// returns when the game loses focus, when the cheat exits, and while CapsLock has
		// turned it into the pick-anything tool.
		TheMouse->setVisibility(!hasFocus || capsPick);
		m_camCheatMouseLooking = FALSE;
	}
}

//-------------------------------------------------------------------------------------------------
/** Per frame input shared by every camera mode: Insert restores the map sun, and with
	* CapsLock on the cursor picks any drawable, selectable or not, as the camera focus. */
//-------------------------------------------------------------------------------------------------
void W3DView::updateCameraCheatSharedInput()
{
	// Holding the middle button, the arrow keys step the sun in exact 5 degree notches:
	// Left and Right orbit, Up and Down raise and lower. The predictable complement to the
	// velocity scaled drag, whose speed depends on hand speed.
	if (TheMouse->getMouseStatus()->middleState == MBS_Down)
	{
		UnsignedInt arrows = 0;
		if (TheKeyboard->isKeyDown(KEY_LEFT))
		{
			arrows |= 1;
		}
		if (TheKeyboard->isKeyDown(KEY_RIGHT))
		{
			arrows |= 2;
		}
		if (TheKeyboard->isKeyDown(KEY_UP))
		{
			arrows |= 4;
		}
		if (TheKeyboard->isKeyDown(KEY_DOWN))
		{
			arrows |= 8;
		}

		const UnsignedInt pressed = arrows & ~m_lastSunArrowMask;
		m_lastSunArrowMask = arrows;
		if (pressed != 0)
		{
			grabCheatSunIfNeeded();
			if (pressed & 1)
			{
				m_sunAzimuth -= DEG_TO_RADF(5.0f);
			}
			if (pressed & 2)
			{
				m_sunAzimuth += DEG_TO_RADF(5.0f);
			}
			if (pressed & 4)
			{
				m_sunElevation = std::clamp(m_sunElevation + DEG_TO_RADF(5.0f), DEG_TO_RADF(5.0f), DEG_TO_RADF(90.0f));
			}
			if (pressed & 8)
			{
				m_sunElevation = std::clamp(m_sunElevation - DEG_TO_RADF(5.0f), DEG_TO_RADF(5.0f), DEG_TO_RADF(90.0f));
			}
			applyCheatSun();
			showCheatSunReadout();
		}
	}
	else
	{
		m_lastSunArrowMask = 0;
	}

	if ((GetKeyState(VK_CAPITAL) & 0x0001) != 0)
	{
		const Bool leftDown = TheMouse->getMouseStatus()->leftState == MBS_Down;
		if (leftDown && !m_lastLeftDown)
		{
			ICoord2D clickPos = TheMouse->getMouseStatus()->pos;
			Drawable *picked = pickDrawable(&clickPos, FALSE, (PickType)(PICK_TYPE_ALL_DRAWABLES | PICK_TYPE_CHEAT_ANYTHING));
			Object *pickedObj = picked ? picked->getObject() : NULL;
			if (pickedObj)
			{
				m_pickedFocusID = pickedObj->getID();

				if (m_cameraCheatMode == CAMERA_CHEAT_FOCUS)
				{
					// Retarget the chase on the spot.
					m_focusObjectID = m_pickedFocusID;
					m_focusYaw = DEG_TO_RADF(90.0f) - pickedObj->getOrientation();
					m_focusPitch = DEG_TO_RADF(20.0f);
					m_focusDistance = std::clamp(pickedObj->getGeometryInfo().getBoundingSphereRadius() * 4.5f, 35.0f, 200.0f);
					m_focusOffset.x = 0.0f;
					m_focusOffset.y = 0.0f;
				}
				else if (m_cameraCheatMode == CAMERA_CHEAT_PERSPECTIVE)
				{
					// Hop rides: put the old model back, the new one hides next frame.
					unhideRiddenDrawable();
					m_focusObjectID = m_pickedFocusID;
					m_perspYawOffset = 0.0f;
					m_perspPitchOffset = 0.0f;
				}

				UnicodeString pickMsg;
				pickMsg.format(L"Camera target: %hs", pickedObj->getTemplate()->getName().str());
				TheInGameUI->messageNoFormat(pickMsg);
			}
		}
		m_lastLeftDown = leftDown;
	}
	else
	{
		m_lastLeftDown = FALSE;
	}
}

//-------------------------------------------------------------------------------------------------
/** Where the sun is: azimuth, elevation, intensity. So a good angle can be noted and
	* dialled back in later. */
//-------------------------------------------------------------------------------------------------
void W3DView::showCheatSunReadout()
{
	m_lastSunMsgMs = GetTickCount();

	Real azDeg = fmod((Real)RAD_TO_DEGF(m_sunAzimuth), 360.0f);
	if (azDeg < 0.0f)
	{
		azDeg += 360.0f;
	}

	UnicodeString sunMsg;
	sunMsg.format(L"Sun: %d\u00B0 az  %d\u00B0 el  %.2fx",
			(Int)azDeg, (Int)RAD_TO_DEGF(m_sunElevation), m_sunIntensity);
	TheInGameUI->messageNoFormat(sunMsg);
}

//-------------------------------------------------------------------------------------------------
/** Capture the map sun the first time it is moved, and seed the drag parameters from it. */
//-------------------------------------------------------------------------------------------------
void W3DView::grabCheatSunIfNeeded()
{
	if (m_sunMoved)
	{
		return;
	}

	const TimeOfDay tod = TheGlobalData->m_timeOfDay;
	const GlobalData::TerrainLighting &tl = TheGlobalData->m_terrainLighting[tod][0];
	const GlobalData::TerrainLighting &ol = TheGlobalData->m_terrainObjectsLighting[tod][0];
	m_sunSavedTerrainPos = tl.lightPos;
	m_sunSavedObjectPos = ol.lightPos;
	m_sunSavedTerrainDiffuse[0] = tl.diffuse.red;
	m_sunSavedTerrainDiffuse[1] = tl.diffuse.green;
	m_sunSavedTerrainDiffuse[2] = tl.diffuse.blue;
	m_sunSavedObjectDiffuse[0] = ol.diffuse.red;
	m_sunSavedObjectDiffuse[1] = ol.diffuse.green;
	m_sunSavedObjectDiffuse[2] = ol.diffuse.blue;

	const Coord3D &p = tl.lightPos;
	const Real horiz = sqrt(p.x * p.x + p.y * p.y);
	m_sunAzimuth = (horiz > 0.0001f) ? (Real)atan2(p.x, p.y) : 0.0f;
	m_sunElevation = std::clamp((Real)atan2(-p.z, horiz), DEG_TO_RADF(5.0f), DEG_TO_RADF(90.0f));
	m_sunIntensity = 1.0f;
	m_sunMoved = TRUE;
}

//-------------------------------------------------------------------------------------------------
/** Push the dragged sun into the lighting tables and relight the world. setTimeOfDay is the
	* one entry point that cascades everywhere: scene lights, terrain bake, shadows, redraw. */
//-------------------------------------------------------------------------------------------------
void W3DView::applyCheatSun()
{
	const TimeOfDay tod = TheGlobalData->m_timeOfDay;

	Coord3D dir;
	dir.x = cos(m_sunElevation) * sin(m_sunAzimuth);
	dir.y = cos(m_sunElevation) * cos(m_sunAzimuth);
	dir.z = -sin(m_sunElevation);

	GlobalData::TerrainLighting &tl = TheWritableGlobalData->m_terrainLighting[tod][0];
	GlobalData::TerrainLighting &ol = TheWritableGlobalData->m_terrainObjectsLighting[tod][0];
	tl.lightPos = dir;
	ol.lightPos = dir;
	tl.diffuse.red = std::clamp(m_sunSavedTerrainDiffuse[0] * m_sunIntensity, 0.0f, 1.0f);
	tl.diffuse.green = std::clamp(m_sunSavedTerrainDiffuse[1] * m_sunIntensity, 0.0f, 1.0f);
	tl.diffuse.blue = std::clamp(m_sunSavedTerrainDiffuse[2] * m_sunIntensity, 0.0f, 1.0f);
	ol.diffuse.red = std::clamp(m_sunSavedObjectDiffuse[0] * m_sunIntensity, 0.0f, 1.0f);
	ol.diffuse.green = std::clamp(m_sunSavedObjectDiffuse[1] * m_sunIntensity, 0.0f, 1.0f);
	ol.diffuse.blue = std::clamp(m_sunSavedObjectDiffuse[2] * m_sunIntensity, 0.0f, 1.0f);

	TheDisplay->setTimeOfDay(tod);

	// The display path does not reach the shadow system: its sun position is separate, and
	// each shadow caches its projection until the light moves. Recompute and invalidate.
	if (TheW3DShadowManager)
	{
		TheW3DShadowManager->setTimeOfDay(tod);
		TheW3DShadowManager->invalidateCachedLightPositions();
	}
}

//-------------------------------------------------------------------------------------------------
/** Restore the sun the map defined. Bound to Insert while a camera mode is active, and runs
	* on match reset so the override cannot leak through the global tables into the next game. */
//-------------------------------------------------------------------------------------------------
void W3DView::resetCheatSun()
{
	if (!m_sunMoved)
	{
		return;
	}

	const TimeOfDay tod = TheGlobalData->m_timeOfDay;
	GlobalData::TerrainLighting &tl = TheWritableGlobalData->m_terrainLighting[tod][0];
	GlobalData::TerrainLighting &ol = TheWritableGlobalData->m_terrainObjectsLighting[tod][0];
	tl.lightPos = m_sunSavedTerrainPos;
	ol.lightPos = m_sunSavedObjectPos;
	tl.diffuse.red = m_sunSavedTerrainDiffuse[0];
	tl.diffuse.green = m_sunSavedTerrainDiffuse[1];
	tl.diffuse.blue = m_sunSavedTerrainDiffuse[2];
	ol.diffuse.red = m_sunSavedObjectDiffuse[0];
	ol.diffuse.green = m_sunSavedObjectDiffuse[1];
	ol.diffuse.blue = m_sunSavedObjectDiffuse[2];
	m_sunMoved = FALSE;

	TheDisplay->setTimeOfDay(tod);

	if (TheW3DShadowManager)
	{
		TheW3DShadowManager->setTimeOfDay(tod);
		TheW3DShadowManager->invalidateCachedLightPositions();
	}
}
#endif

//-------------------------------------------------------------------------------------------------
// Scroll the view by the given delta in SCREEN COORDINATES, this interface
// assumes we will be scrolling along the X,Y plane
//
// TheSuperHackers @bugfix Now rotates the view plane on the Z axis only to properly discard the
// camera pitch. The aspect ratio also no longer modifies the vertical scroll speed.
//-------------------------------------------------------------------------------------------------
void W3DView::scrollBy( const Coord2D *delta )
{
	if( delta && (delta->x != 0 || delta->y != 0) )
	{
		constexpr const Real SCROLL_RESOLUTION = 250.0f;

		Vector3 world, worldStart, worldEnd;
		Vector2 start, end;

		m_scrollAmount = *delta;

		start.X = getWidth();
		start.Y = getHeight();

		end.X = start.X + delta->x * SCROLL_RESOLUTION;
		end.Y = start.Y + delta->y * SCROLL_RESOLUTION;

		m_3DCamera->Device_To_View_Space( start, &worldStart );
		m_3DCamera->Device_To_View_Space( end, &worldEnd );

		const Real zRotation = m_3DCamera->Get_Transform().Get_Z_Rotation();
		worldStart.Rotate_Z(zRotation);
		worldEnd.Rotate_Z(zRotation);

		world.X = worldEnd.X - worldStart.X;
		world.Y = worldEnd.Y - worldStart.Y;
		world.Z = worldEnd.Z - worldStart.Z;

		// scroll by delta
		Coord2D pos = getPosition2D();
		pos.x += world.X;
		pos.y += world.Y;
		//DEBUG_LOG(("Delta %.2f, %.2f", world.X, world.Z));
		setPosition2D(pos);

		//m_cameraConstraintValid = false;	// pos change does NOT invalidate cam constraints

		removeScriptedState(Scripted_Rotate);
		m_recalcCamera = true;
	}
	else
	{
		m_scrollAmount.x = 0;
		m_scrollAmount.y = 0;
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DView::forceRedraw()
{
	m_cameraAreaConstraintsValid = false;
	m_recalcCamera = true;
}

//-------------------------------------------------------------------------------------------------
/** Rotate the view around the up axis to the given angle. */
//-------------------------------------------------------------------------------------------------
void W3DView::setAngle( Real radians )
{
	View::setAngle( radians );

	stopDoingScriptedCamera();
	m_CameraArrivedAtWaypointOnPathFlag = false;
	m_recalcCamera = true;
}

//-------------------------------------------------------------------------------------------------
/** Rotate the view around the horizontal (X) axis to the given angle. */
//-------------------------------------------------------------------------------------------------
void W3DView::setPitch( Real radians )
{
	View::setPitch( radians );

	stopDoingScriptedCamera();
	// TheSuperHackers @fix Now recalculates the camera constraints because
	// the camera pitch can change the camera distance towards the map border.
	m_cameraAreaConstraintsValid = false;
	m_recalcCamera = true;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DView::setDefaultPitch( Real radians )
{
	View::setDefaultPitch( radians );

	m_cameraAreaConstraintsValid = false;
	m_recalcCamera = true;
}

//-------------------------------------------------------------------------------------------------
/** Set the view angle back to default */
//-------------------------------------------------------------------------------------------------
void W3DView::setAngleToDefault()
{
	View::setAngleToDefault();

	m_recalcCamera = true;
}

//-------------------------------------------------------------------------------------------------
/** Set the view pitch back to default */
//-------------------------------------------------------------------------------------------------
void W3DView::setPitchToDefault()
{
	View::setPitchToDefault();

	m_FXPitch = 1.0f;

	// TheSuperHackers @fix Now recalculates the camera constraints because
	// the camera pitch can change the camera distance towards the map border.
	m_cameraAreaConstraintsValid = false;
	m_recalcCamera = true;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
#if defined(GENONLINE)
void W3DView::setDefaultView(Real pitch, Real angle, Real maxHeight, bool bForceDefaultCam)
#else
void W3DView::setDefaultView(Real pitch, Real angle, Real maxHeight)
#endif
{
	// MDC - we no longer want to rotate maps (design made all of them right to begin with)
	//	m_defaultAngle = angle * WWMATH_PI/180.0f;
	setDefaultPitch(pitch);
#if defined(GENONLINE)

	// GenOnline's camera heights and aspect scale apply in an online match only.
	if (!GenOnlineForkIsOnlineMatch())
	{
		m_maxHeightAboveGround = TheGlobalData->m_maxCameraHeight*maxHeight;
		if (m_minHeightAboveGround > m_maxHeightAboveGround)
		{
			m_maxHeightAboveGround = m_minHeightAboveGround;
		}
		m_defaultMaxHeightAboveGround = m_maxHeightAboveGround;
		m_scrollStartHeight = 0.0f;
		return;
	}
	GenOnlineForkSaveMatchSettings();

    // TODO_GENONLINE: Better way of doing this
#if defined(GENONLINE)
    if (bForceDefaultCam)
    {
        // safety for shellmap, etc
        TheWritableGlobalData->m_minCameraHeight = 120.f;
        TheWritableGlobalData->m_maxCameraHeight = 310.f;
    }
    else
    {
        TheWritableGlobalData->m_minCameraHeight = GenOnlineServicesManager::Settings.Camera_GetMinHeight();
        TheWritableGlobalData->m_maxCameraHeight = GenOnlineServicesManager::Settings.DetermineCameraMaxHeight();
    }

#endif

#if defined(GENONLINE)
    m_maxHeightAboveGround = GenOnlineForkShownCameraHeight((Int)TheGlobalData->m_maxCameraHeight) * maxHeight;
    // GenOnline @tweak arcticdolphin 01/12/2026 Scroll speed is referenced to the default lobby camera height so the launcher scroll ratio matches the legacy client in every lobby.
    m_scrollStartHeight = GENONLINE_DEFAULT_LOBBY_CAMERA_ZOOM * GenOnlineForkCameraAspectScale();
#else
    m_maxHeightAboveGround = TheGlobalData->m_maxCameraHeight * maxHeight;
#endif

	//m_maxHeightAboveGround = TheGlobalData->m_maxCameraHeight*maxHeight;
#else
	m_maxHeightAboveGround = TheGlobalData->m_maxCameraHeight*maxHeight;
#endif
	if (m_minHeightAboveGround > m_maxHeightAboveGround)
		m_maxHeightAboveGround = m_minHeightAboveGround;
#if defined(GENONLINE)

	m_defaultMaxHeightAboveGround = m_maxHeightAboveGround;
#endif
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DView::setHeightAboveGround(Real z)
{
#if defined(GENONLINE)
#if defined(GENONLINE)
	// GenOnline @bugfix arcticdolphin 11/12/2026 A player who surrendered or was defeated watches on like an observer, so the camera height limit lifts for them too.
	if (GenOnlineForkIsOnlineMatch() && ThePlayerList && ThePlayerList->getLocalPlayer() && (ThePlayerList->getLocalPlayer()->isPlayerObserver() || (TheVictoryConditions && TheVictoryConditions->isLocalDefeat())))
	{
		const Real cameraHeightForReset = 500.0f;
		m_maxHeightAboveGround = z > cameraHeightForReset ? (float)GENONLINE_MAX_LOBBY_CAMERA_ZOOM : cameraHeightForReset;
		// The aspect scale lifts a high lobby limit above both values.
		m_maxHeightAboveGround = std::max(m_maxHeightAboveGround, m_defaultMaxHeightAboveGround);
	}
#endif

#endif
	View::setHeightAboveGround(z);

	stopDoingScriptedCamera();
	m_CameraArrivedAtWaypointOnPathFlag = false;
	m_cameraAreaConstraintsValid = false;
	m_recalcCamera = true;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
// TheSuperHackers @bugfix xezon 18/09/2025 setZoom is no longer clamped by a min and max zoom.
// Instead the min and max camera height will be clamped elsewhere. Clamping the zoom would cause
// issues with camera playback in replay playback where changes in terrain elevation would not raise
// the camera height.
void W3DView::setZoom(Real z)
{
	m_heightAboveGround = m_maxHeightAboveGround * z;
	m_zoom = getDesiredZoom(m_pos.x, m_pos.y);

	stopDoingScriptedCamera();
	m_CameraArrivedAtWaypointOnPathFlag = false;
	m_cameraAreaConstraintsValid = false;
	m_recalcCamera = true;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DView::setZoomToDefault()
{
	// default zoom has to be max, otherwise players will just zoom to max always
#if defined(GENONLINE)
	m_heightAboveGround = m_defaultMaxHeightAboveGround;
	m_zoom = getDefaultMaxZoom(m_pos.x, m_pos.y);
#else
	m_heightAboveGround = m_maxHeightAboveGround;
	m_zoom = getMaxZoom(m_pos.x, m_pos.y);
#endif

	stopDoingScriptedCamera();
	m_CameraArrivedAtWaypointOnPathFlag = false;
	m_cameraAreaConstraintsValid = false;
	m_recalcCamera = true;
}

//-------------------------------------------------------------------------------------------------
/** Set the horizontal field of view angle */
//-------------------------------------------------------------------------------------------------
void W3DView::setFieldOfView( Real angle )
{
	View::setFieldOfView( angle );

#if defined(RTS_DEBUG)
	// this is only for testing, and recalculating the
	// camera every frame is wasteful
	m_cameraAreaConstraintsValid = false;
	m_recalcCamera = true;
#endif
}

//-------------------------------------------------------------------------------------------------
/** Using the W3D camera translate the world coordinate to a screen coord.
	Screen coordinates returned in absolute values relative to full display resolution.
  Returns if the point is on screen, off screen, or not transformable */
//-------------------------------------------------------------------------------------------------
View::WorldToScreenReturn W3DView::worldToScreenTriReturn( const Coord3D *w, ICoord2D *s )
{
	// sanity
	if( w == nullptr || s == nullptr )
    return WTS_INVALID;

	if( m_3DCamera )
	{
		Vector3 world;
		Vector3 screen;

		world.Set( w->x, w->y, w->z );
		enum CameraClass::ProjectionResType projection = m_3DCamera->Project( screen, world );
		if (projection != CameraClass::INSIDE_FRUSTUM && projection!=CameraClass::OUTSIDE_FRUSTUM)
		{
			// Can't get a valid number if it's beyond the clip planes.  jba
			s->x = 0;
			s->y = 0;
      return WTS_INVALID;
		}

		//
		// note that the screen coord returned from the project W3D camera
		// gave us a screen coords that range from (-1,-1) bottom left to
		// (1,1) top right ... we are turning that into (0,0) upper left
		// coords now
		//
		W3DLogicalScreenToPixelScreen( screen.X, screen.Y,
																	 &s->x, &s->y,
																	 getWidth(), getHeight());
		s->x += m_originX;	//convert viewport coordinates to full screen coordinates
		s->y += m_originY;

//		s->x = (getWidth()  * (screen.X + 1.0f)) / 2.0f;
//		s->y = (getHeight() * (-screen.Y + 1.0f)) / 2.0f;
		if (projection != CameraClass::INSIDE_FRUSTUM)
		{
      return WTS_OUTSIDE_FRUSTUM;
		}

    return WTS_INSIDE_FRUSTUM;

	}

  return WTS_INVALID;
}

//-------------------------------------------------------------------------------------------------
/** all the drawables in the view, that fall within the 2D screen region
	* will call the callback function.  The number of drawables that passed
	* the test are returned.
	Screen coordinates assumed in absolute values relative to full display resolution. */
//-------------------------------------------------------------------------------------------------
Int W3DView::iterateDrawablesInRegion( IRegion2D *screenRegion,
																			 Bool (*callback)( Drawable *draw, void *userData ),
																			 void *userData )
{
	Bool inside = FALSE;
	Int count = 0;
	Drawable *draw;
	Vector3 screen, world;
	Coord3D pos;
	Region2D normalizedRegion;

	/** @todo we need to have partitions of which drawables are in the
	view so we don't have to march through the whole list */

	//
	// to do this we are projecting the drawable centers onto the screen,
	// the W3D camera->project method is used to do this and that method
	// will return normalized screen coords from (-1,-1) bottom left to
	// (1,1) top right, normalize our screen region for comparison
	//
	/// @todo use fast int->real type casts here later

	Bool regionIsPoint = FALSE;

	if( screenRegion )
	{
		if (screenRegion->height() == 0 && screenRegion->width() == 0)
		{
			regionIsPoint = TRUE;
		}

		normalizedRegion.lo.x = ((Real)(screenRegion->lo.x - m_originX) / (Real)getWidth()) * 2.0f - 1.0f;
		normalizedRegion.lo.y = -(((Real)(screenRegion->hi.y - m_originY) / (Real)getHeight()) * 2.0f - 1.0f);
		normalizedRegion.hi.x = ((Real)(screenRegion->hi.x - m_originX) / (Real)getWidth()) * 2.0f - 1.0f;
		normalizedRegion.hi.y = -(((Real)(screenRegion->lo.y - m_originY) / (Real)getHeight()) * 2.0f - 1.0f);

	}


	Drawable *onlyDrawableToTest = nullptr;
	if (regionIsPoint)
	{
		// Allow all drawables to be picked.
		onlyDrawableToTest = pickDrawable(&screenRegion->lo, TRUE, (PickType) getPickTypesForContext(TheInGameUI->isInForceAttackMode()));
		if (onlyDrawableToTest == nullptr) {
			return 0;
		}
	}

	for( draw = TheGameClient->firstDrawable();
			 draw;
			 draw = draw->getNextDrawable() )
	{
		if (onlyDrawableToTest)
		{
		 draw = onlyDrawableToTest;
		 inside = TRUE;
		}
		else
		{

			// not inside
			inside = FALSE;

			// no screen region, means all drawbles
			if( screenRegion == nullptr )
				inside = TRUE;
			else
			{

				// project the center of the drawable to the screen
				/// @todo use a real 3D position in the drawable
				pos = *draw->getPosition();
				world.X = pos.x;
				world.Y = pos.y;
				world.Z = pos.z;

				// project the world point to the screen
				if( m_3DCamera->Project( screen, world ) == CameraClass::INSIDE_FRUSTUM &&
						screen.X >= normalizedRegion.lo.x &&
						screen.X <= normalizedRegion.hi.x &&
						screen.Y >= normalizedRegion.lo.y &&
						screen.Y <= normalizedRegion.hi.y )
				{

					inside = TRUE;

				}
			}

		}

		// if inside do the callback and count up
		if( inside )
		{

			if( callback( draw, userData ) )
				++count;

		}

		// If onlyDrawableToTest, then we should bail out now.
		if (onlyDrawableToTest != nullptr)
			break;

	}

	return count;

}

//-------------------------------------------------------------------------------------------------
/** cast a ray from the screen coords into the scene and return a drawable
  * there if present. Screen coordinates assumed in absolute values relative
  * to full display resolution. */
//-------------------------------------------------------------------------------------------------
Drawable *W3DView::pickDrawable( const ICoord2D *screen, Bool forceAttack, PickType pickType )
{
	RenderObjClass *renderObj = nullptr;
	Drawable *draw = nullptr;
	DrawableInfo *drawInfo = nullptr;

	// sanity
	if( screen == nullptr )
		return nullptr;

	// don't pick a drawable if there is a window under the cursor
	GameWindow *window = nullptr;
	if (TheWindowManager)
		window = TheWindowManager->getWindowUnderCursor(screen->x, screen->y);

	while (window)
	{
		// check to see if it or any of its parents are opaque.  If so, we can't select anything.
		if (!BitIsSet( window->winGetStatus(), WIN_STATUS_SEE_THRU ))
			return nullptr;

		window = window->winGetParent();
	}

	Vector3 rayStart,rayEnd;
	getPickRay(screen,&rayStart,&rayEnd);

	LineSegClass lineseg;
	lineseg.Set(rayStart,rayEnd);

	CastResultStruct result;

	if (forceAttack)
		result.ComputeContactPoint = true;

	//Don't check against translucent or hidden objects
	RayCollisionTestClass raytest(lineseg,&result,COLL_TYPE_ALL,false,false);

	if( W3DDisplay::m_3DScene->castRay( raytest, false, (Int)pickType ) )
		renderObj = raytest.CollidedRenderObj;

	// for right now there is no drawable data in a render object which is			 	// if we've found a render object, return our drawable associated with it,

	// the terrain, therefore the userdata is null
	/// @todo terrain and picking!
	if( renderObj )
		drawInfo = (DrawableInfo *)renderObj->Get_User_Data();
	if (drawInfo)
		draw=drawInfo->m_drawable;

	return draw;

}

//-------------------------------------------------------------------------------------------------
/** convert a pixel (x,y) to a location in the world on the terrain.
	Screen coordinates assumed in absolute values relative to full display resolution.  */
// TheSuperHackers @fix Now returns whether a terrain intersection exists to let callers handle the
// failure condition.
//-------------------------------------------------------------------------------------------------
Bool W3DView::screenToTerrain( const ICoord2D *screen, Coord3D *world )
{
	if( screen == nullptr || world == nullptr || TheTerrainRenderObject == nullptr )
		return false;

	if (m_lastScreenToTerrainValid &&
		m_lastScreenToTerrainScreen.x == screen->x && m_lastScreenToTerrainScreen.y == screen->y)
	{
		*world = m_lastScreenToTerrainWorld;
		return true;
	}

	Vector3 rayStart,rayEnd;
	LineSegClass lineseg;
	CastResultStruct result;
	Vector3 intersection(0,0,0);
	Bool hasIntersection = false;

	getPickRay(screen,&rayStart,&rayEnd);

	lineseg.Set(rayStart,rayEnd);

	RayCollisionTestClass raytest(lineseg,&result);

	// Get the point of intersection according to W3D
	if( TheTerrainRenderObject->Cast_Ray(raytest) )
	{
		intersection = result.ContactPoint;
		hasIntersection = true;
	}

	// Pick bridges.
	Vector3 bridgePt;
	Drawable *bridge = TheTerrainLogic->pickBridge(rayStart, rayEnd, &bridgePt);
	if (bridge && bridgePt.Z > intersection.Z) {
		intersection = bridgePt;
		hasIntersection = true;
	}

	if (!hasIntersection)
		return false;

	//Check for water height in this area, create a dummy plane around the point
	if (TheGlobalData->m_heightAboveTerrainIncludesWater) {
		Vector3 outPos{ 0,0,0 };
		if (TheTerrainLogic->pickWaterPlane(rayStart, rayEnd, intersection, outPos)) {
			if (outPos.Z > intersection.Z) {
				intersection = outPos;
			}
		}
	}

	world->x = intersection.X;
	world->y = intersection.Y;
	world->z = intersection.Z;

	m_lastScreenToTerrainScreen = *screen;
	m_lastScreenToTerrainWorld = *world;
	m_lastScreenToTerrainValid = true;

	return true;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DView::lookAt( const Coord3D *o )
{
	Coord3D pos = *o;

// no, don't call the super-lookAt, since it will munge our coords
// as for a 2d view. just call setPosition.
//View::lookAt(&pos);

	if (o->z > PATHFIND_CELL_SIZE_F+TheTerrainLogic->getGroundHeight(pos.x, pos.y)) {
		// Pos.z is not used, so if we want to look at something off the ground,
		// we have to look at the spot on the ground such that the object intersects
		// with the look at vector in the center of the screen.  jba.
		Vector3 rayStart,rayEnd;
		LineSegClass lineseg;
		CastResultStruct result;
		Vector3 intersection(0,0,0);

		rayStart = m_3DCamera->Get_Position();	//get camera location
		m_3DCamera->Un_Project(rayEnd,Vector2(0.0f,0.0f));	//get world space point
		rayEnd -= rayStart;	//vector camera to world space point
		rayEnd.Normalize();	//make unit vector
		rayEnd *= m_3DCamera->Get_Depth() * 2;	//adjust length to reach far clip plane and beyond
		rayStart.Set(pos.x, pos.y, pos.z);
		rayEnd += rayStart;	//get point on far clip plane along ray from camera.
		lineseg.Set(rayStart,rayEnd);

		RayCollisionTestClass raytest(lineseg,&result);

		if( TheTerrainRenderObject->Cast_Ray(raytest) )
		{
			// get the point of intersection according to W3D
			pos.x = result.ContactPoint.X;
			pos.y = result.ContactPoint.Y;

		}
	}

	setPosition2D(pos.asCoord2D());

	resetPivotToGround();

#if PRESERVE_RETAIL_SCRIPTED_CAMERA
	if (!m_isUserControlled)
	{
		m_zoom = getDesiredZoom(m_pos.x, m_pos.y);
	}
#endif

	removeScriptedState(Scripted_Rotate | Scripted_CameraLock | Scripted_MoveOnWaypointPath);
	m_CameraArrivedAtWaypointOnPathFlag = false;

	m_recalcCamera = true;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DView::initHeightForMap()
{
#if PRESERVE_RETAIL_SCRIPTED_CAMERA
	// jba - starting ground level can't exceed this height.
	constexpr const Real MAX_GROUND_LEVEL = 120.0f;
	const Real accurateGroundLevel = TheTerrainLogic->getGroundHeight(m_pos.x, m_pos.y);
	m_initialGroundLevel = std::min(accurateGroundLevel, MAX_GROUND_LEVEL);
#endif

	resetPivotToGround();
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DView::resetPivotToGround()
{
#if PRESERVE_RETAIL_SCRIPTED_CAMERA
	if (!m_isUserControlled)
	{
		m_pos.z = m_initialGroundLevel;
		m_cameraAreaConstraintsValid = false; // possible ground level change invalidates camera constraints
		m_recalcCamera = true;
		return;
	}
#endif
	m_pos.z = getHeightAroundPos(m_pos.x, m_pos.y);
	m_cameraAreaConstraintsValid = false; // possible ground level change invalidates camera constraints
	m_recalcCamera = true;
}

//-------------------------------------------------------------------------------------------------
/** Move camera to in an interesting fashion.  Sets up parameters that get
 * evaluated in draw(). */
//-------------------------------------------------------------------------------------------------
void W3DView::moveCameraTo(const Coord3D *o, Int milliseconds, Int shutter, Bool orient, Real easeIn, Real easeOut)
{
	m_mcwpInfo.waypoints[0] = getPosition();
	m_mcwpInfo.cameraAngle[0] = getAngle();
	m_mcwpInfo.waySegLength[0] = 0;

	m_mcwpInfo.waypoints[1] = getPosition();
	m_mcwpInfo.waySegLength[1] = 0;

	m_mcwpInfo.waypoints[2] = *o;
	m_mcwpInfo.waySegLength[2] = 0;

	m_mcwpInfo.numWaypoints = 2;
	if (milliseconds<1) milliseconds = 1;
	m_mcwpInfo.totalTimeMilliseconds = milliseconds;
	m_mcwpInfo.shutter = 1;
	m_mcwpInfo.ease.setEaseTimes(easeIn/milliseconds, easeOut/milliseconds);
	m_mcwpInfo.curSegment = 1;
	m_mcwpInfo.curSegDistance = 0;
	m_mcwpInfo.totalDistance = 0;

	setupWaypointPath(orient);
	if (m_mcwpInfo.totalTimeMilliseconds==1) {
		// do it instantly.
		moveAlongWaypointPath(1);
		addScriptedState(Scripted_MoveOnWaypointPath);
		m_CameraArrivedAtWaypointOnPathFlag = false;
	}
}

//-------------------------------------------------------------------------------------------------
/** Rotate the camera */
//-------------------------------------------------------------------------------------------------
void W3DView::rotateCamera(Real rotations, Int milliseconds, Real easeIn, Real easeOut)
{
	m_rcInfo.numHoldFrames = 0;
	m_rcInfo.trackObject = FALSE;

	if (milliseconds<1) milliseconds = 1;
	m_rcInfo.numFrames = milliseconds/TheW3DFrameLengthInMsec;
	if (m_rcInfo.numFrames < 1) {
		m_rcInfo.numFrames = 1;
	}
	m_rcInfo.curFrame = 0;
	addScriptedState(Scripted_Rotate);
	m_rcInfo.angle.startAngle = m_angle;
	m_rcInfo.angle.endAngle = m_angle + 2*PI*rotations;
	m_rcInfo.startTimeMultiplier = m_timeMultiplier;
	m_rcInfo.endTimeMultiplier = m_timeMultiplier;
	m_rcInfo.ease.setEaseTimes(easeIn/milliseconds, easeOut/milliseconds);

	removeScriptedState(Scripted_MoveOnWaypointPath);
	m_CameraArrivedAtWaypointOnPathFlag = false;
}

//-------------------------------------------------------------------------------------------------
/** Rotate the camera to follow a unit */
//-------------------------------------------------------------------------------------------------
void W3DView::rotateCameraTowardObject(ObjectID id, Int milliseconds, Int holdMilliseconds, Real easeIn, Real easeOut)
{
	m_rcInfo.trackObject = TRUE;
	if (holdMilliseconds<1) holdMilliseconds = 0;
	m_rcInfo.numHoldFrames = holdMilliseconds/TheW3DFrameLengthInMsec;
	if (m_rcInfo.numHoldFrames < 1) {
		m_rcInfo.numHoldFrames = 0;
	}

	if (milliseconds<1) milliseconds = 1;
	m_rcInfo.numFrames = milliseconds/TheW3DFrameLengthInMsec;
	if (m_rcInfo.numFrames < 1) {
		m_rcInfo.numFrames = 1;
	}
	m_rcInfo.curFrame = 0;
	addScriptedState(Scripted_Rotate);
	m_rcInfo.target.targetObjectID = id;
	m_rcInfo.startTimeMultiplier = m_timeMultiplier;
	m_rcInfo.endTimeMultiplier = m_timeMultiplier;
	m_rcInfo.ease.setEaseTimes(easeIn/milliseconds, easeOut/milliseconds);

	removeScriptedState(Scripted_MoveOnWaypointPath);
	m_CameraArrivedAtWaypointOnPathFlag = false;
}

//-------------------------------------------------------------------------------------------------
/** Rotate camera to face a location */
//-------------------------------------------------------------------------------------------------
void W3DView::rotateCameraTowardPosition(const Coord3D *pLoc, Int milliseconds, Real easeIn, Real easeOut, Bool reverseRotation)
{
	m_rcInfo.numHoldFrames = 0;
	m_rcInfo.trackObject = FALSE;

	if (milliseconds<1) milliseconds = 1;
	m_rcInfo.numFrames = milliseconds/TheW3DFrameLengthInMsec;
	if (m_rcInfo.numFrames < 1) {
		m_rcInfo.numFrames = 1;
	}
	Coord2D curPos = getPosition2D();
	Vector2 dir(pLoc->x-curPos.x, pLoc->y-curPos.y);
	const Real dirLength = dir.Length();
	if (dirLength<0.1f) return;
	Real angle = WWMath::Acos(dir.X/dirLength);
	if (dir.Y<0.0f) {
		angle = -angle;
	}
	// Default camera is rotated 90 degrees, so match.
	angle -= PI/2;
	normAngle(angle);

	if (reverseRotation) {
		if (m_angle < angle) {
			angle -= 2.0f*WWMATH_PI;
		} else {
			angle += 2.0f*WWMATH_PI;
		}
	}

	m_rcInfo.curFrame = 0;
	addScriptedState(Scripted_Rotate);
	m_rcInfo.angle.startAngle = m_angle;
	// TheSuperHackers @todo Investigate if the non Generals code is correct for Zero Hour.
	// It certainly is incorrect for Generals: Seen in GLA mission 1 opening cut scene.
#if RTS_GENERALS
	m_rcInfo.angle.endAngle = m_angle + angle;
#else
	m_rcInfo.angle.endAngle = angle;
#endif
	m_rcInfo.startTimeMultiplier = m_timeMultiplier;
	m_rcInfo.endTimeMultiplier = m_timeMultiplier;
	m_rcInfo.ease.setEaseTimes(easeIn/milliseconds, easeOut/milliseconds);

	removeScriptedState(Scripted_MoveOnWaypointPath);
	m_CameraArrivedAtWaypointOnPathFlag = false;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DView::zoomCamera( Real finalZoom, Int milliseconds, Real easeIn, Real easeOut )
{
	if (milliseconds<1) milliseconds = 1;
	m_zcInfo.numFrames = milliseconds/TheW3DFrameLengthInMsec;
	if (m_zcInfo.numFrames < 1) {
		m_zcInfo.numFrames = 1;
	}
	m_zcInfo.curFrame = 0;
	addScriptedState(Scripted_Zoom);
	m_zcInfo.startZoom = m_zoom;
	m_zcInfo.endZoom = finalZoom;
	m_zcInfo.ease.setEaseTimes(easeIn/milliseconds, easeOut/milliseconds);
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DView::pitchCamera( Real finalPitch, Int milliseconds, Real easeIn, Real easeOut )
{
	if (milliseconds<1) milliseconds = 1;
	m_pcInfo.numFrames = milliseconds/TheW3DFrameLengthInMsec;
	if (m_pcInfo.numFrames < 1) {
		m_pcInfo.numFrames = 1;
	}
	m_pcInfo.curFrame = 0;
	addScriptedState(Scripted_Pitch);
	m_pcInfo.startPitch = m_FXPitch;
	m_pcInfo.endPitch = finalPitch;
	m_pcInfo.ease.setEaseTimes(easeIn/milliseconds, easeOut/milliseconds);
}

//-------------------------------------------------------------------------------------------------
/** Sets the final zoom for a camera movement. */
//-------------------------------------------------------------------------------------------------
void W3DView::cameraModFinalZoom( Real finalZoom, Real easeIn, Real easeOut )
{
	if (hasScriptedState(Scripted_Rotate))
	{
		Real time = (m_rcInfo.numFrames + m_rcInfo.numHoldFrames - m_rcInfo.curFrame)*TheW3DFrameLengthInMsec;
#if defined(GENONLINE)
		zoomCamera( finalZoom*getDefaultMaxZoom(m_pos.x, m_pos.y), time, time*easeIn, time*easeOut );
#else
		zoomCamera( finalZoom*getMaxZoom(m_pos.x, m_pos.y), time, time*easeIn, time*easeOut );
#endif
	}
	if (hasScriptedState(Scripted_MoveOnWaypointPath))
	{
		Coord3D pos = m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints];
		Real time = m_mcwpInfo.totalTimeMilliseconds - m_mcwpInfo.elapsedTimeMilliseconds;
#if defined(GENONLINE)
		zoomCamera( finalZoom*getDefaultMaxZoom(pos.x, pos.y), time, time*easeIn, time*easeOut );
#else
		zoomCamera( finalZoom*getMaxZoom(pos.x, pos.y), time, time*easeIn, time*easeOut );
#endif
	}
}

//-------------------------------------------------------------------------------------------------
/** Sets the final zoom for a camera movement. */
//-------------------------------------------------------------------------------------------------
void W3DView::cameraModFreezeAngle()
{
	if (hasScriptedState(Scripted_Rotate))
	{
		if (m_rcInfo.trackObject) {
			m_rcInfo.target.targetObjectID = INVALID_ID;
		} else {
			m_rcInfo.angle.startAngle = m_rcInfo.angle.endAngle = m_angle; // Silly, but consistent.
		}
	}
	if (hasScriptedState(Scripted_MoveOnWaypointPath))
	{
		Int i;
//		Real curDistance = 0;
		for (i=0; i<m_mcwpInfo.numWaypoints; i++) {
			m_mcwpInfo.cameraAngle[i+1] = m_mcwpInfo.cameraAngle[0];
		}
	}
}

// ------------------------------------------------------------------------------------------------
/** Sets the look toward point for a camera movement. */
// ------------------------------------------------------------------------------------------------
void W3DView::cameraModLookToward(Coord3D *pLoc)
{
	if (hasScriptedState(Scripted_Rotate))
	{
		return; // Doesn't apply to rotate about a point.
	}
	if (hasScriptedState(Scripted_MoveOnWaypointPath))
	{
		Int i;
//		Real curDistance = 0;
		for (i=2; i<=m_mcwpInfo.numWaypoints; i++) {
			Coord3D start, mid, end;
			Real factor = 0.5;
			start = m_mcwpInfo.waypoints[i-1];
			start.x += m_mcwpInfo.waypoints[i].x;
			start.y += m_mcwpInfo.waypoints[i].y;
			start.x /= 2;
			start.y /= 2;
			mid = m_mcwpInfo.waypoints[i];
			end = m_mcwpInfo.waypoints[i];
			end.x += m_mcwpInfo.waypoints[i+1].x;
			end.y += m_mcwpInfo.waypoints[i+1].y;
			end.x /= 2;
			end.y /= 2;
			Coord3D result = start;
			result.x += factor*(end.x-start.x);
			result.y += factor*(end.y-start.y);
			result.x += (1-factor)*factor*(mid.x-end.x + mid.x-start.x);
			result.y += (1-factor)*factor*(mid.y-end.y + mid.y-start.y);
			result.z = 0;
			Vector2 dir(pLoc->x-result.x, pLoc->y-result.y);
			const Real dirLength = dir.Length();
			if (dirLength<0.1f) continue;
			Real angle = WWMath::Acos(dir.X/dirLength);
			if (dir.Y<0.0f) {
				angle = -angle;
			}
			// Default camera is rotated 90 degrees, so match.
			angle -= PI/2;
			normAngle(angle);
			m_mcwpInfo.cameraAngle[i] = angle;
		}
		if (m_mcwpInfo.totalTimeMilliseconds==1) {
			// do it instantly.
			moveAlongWaypointPath(1);
			addScriptedState(Scripted_MoveOnWaypointPath);
			m_CameraArrivedAtWaypointOnPathFlag = false;
		}
	}
}

// ------------------------------------------------------------------------------------------------
/** Sets the look toward point for the end of a camera movement. */
// ------------------------------------------------------------------------------------------------
void W3DView::cameraModFinalMoveTo(Coord3D *pLoc)
{
	if (hasScriptedState(Scripted_Rotate))
	{
		return; // Doesn't apply to rotate about a point.
	}
	if (hasScriptedState(Scripted_MoveOnWaypointPath))
	{
		Int i;
		Coord3D start, delta;
		start = m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints];
		delta.x = pLoc->x - start.x;
		delta.y = pLoc->y - start.y;
		for (i=2; i<=m_mcwpInfo.numWaypoints; i++) {
			Coord3D result = m_mcwpInfo.waypoints[i];
			result.x += delta.x;
			result.y += delta.y;
			m_mcwpInfo.waypoints[i] = result;
		}
	}
}

// ------------------------------------------------------------------------------------------------
/** Sets the look toward point for the end of a camera movement. */
// ------------------------------------------------------------------------------------------------
void W3DView::cameraModFinalLookToward(Coord3D *pLoc)
{
	if (hasScriptedState(Scripted_Rotate))
	{
		return; // Doesn't apply to rotate about a point.
	}
	if (hasScriptedState(Scripted_MoveOnWaypointPath))
	{
		Int i;
		Int min = m_mcwpInfo.numWaypoints-1;
		if (min<2) min=2;
//		Real curDistance = 0;
		for (i=min; i<=m_mcwpInfo.numWaypoints; i++) {
			Coord3D start, mid, end;
			Real factor = 0.5;
			start = m_mcwpInfo.waypoints[i-1];
			start.x += m_mcwpInfo.waypoints[i].x;
			start.y += m_mcwpInfo.waypoints[i].y;
			start.x /= 2;
			start.y /= 2;
			mid = m_mcwpInfo.waypoints[i];
			end = m_mcwpInfo.waypoints[i];
			end.x += m_mcwpInfo.waypoints[i+1].x;
			end.y += m_mcwpInfo.waypoints[i+1].y;
			end.x /= 2;
			end.y /= 2;
			Coord3D result = start;
			result.x += factor*(end.x-start.x);
			result.y += factor*(end.y-start.y);
			result.x += (1-factor)*factor*(mid.x-end.x + mid.x-start.x);
			result.y += (1-factor)*factor*(mid.y-end.y + mid.y-start.y);
			result.z = 0;
			Vector2 dir(pLoc->x-result.x, pLoc->y-result.y);
			const Real dirLength = dir.Length();
			if (dirLength<0.1f) continue;
			Real angle = WWMath::Acos(dir.X/dirLength);
			if (dir.Y<0.0f) {
				angle = -angle;
			}
			// Default camera is rotated 90 degrees, so match.
			angle -= PI/2;
			normAngle(angle);
			if (i==m_mcwpInfo.numWaypoints) {
				m_mcwpInfo.cameraAngle[i] = angle;
			} else {
				Real deltaAngle = angle - m_mcwpInfo.cameraAngle[i];
				normAngle(deltaAngle);
				angle = m_mcwpInfo.cameraAngle[i] + deltaAngle/2;
				normAngle(angle);
				m_mcwpInfo.cameraAngle[i] = angle;
			}
		}
	}
}

// ------------------------------------------------------------------------------------------------
/** Sets the final time multiplier for a camera movement. */
// ------------------------------------------------------------------------------------------------
void W3DView::cameraModFinalTimeMultiplier(Int finalMultiplier)
{
	if (hasScriptedState(Scripted_Zoom))
	{
		m_zcInfo.endTimeMultiplier = finalMultiplier;
	}
	if (hasScriptedState(Scripted_Pitch))
	{
		m_pcInfo.endTimeMultiplier = finalMultiplier;
	}
	if (hasScriptedState(Scripted_Rotate))
	{
		m_rcInfo.endTimeMultiplier = finalMultiplier;
	}
	else if (hasScriptedState(Scripted_MoveOnWaypointPath))
	{
		Int i;
		Real curDistance = 0;
		for (i=0; i<m_mcwpInfo.numWaypoints; i++) {
			curDistance += m_mcwpInfo.waySegLength[i];
			Real factor2 = curDistance / m_mcwpInfo.totalDistance;
			Real factor1 = 1.0-factor2;
			m_mcwpInfo.timeMultiplier[i+1] = REAL_TO_INT_FLOOR(0.5+m_mcwpInfo.timeMultiplier[i+1]*factor1 + finalMultiplier*factor2);
		}
	}
	else
	{
		// If we aren't doing a camera movement, just set the time.
		m_timeMultiplier = finalMultiplier;
	}
}

// ------------------------------------------------------------------------------------------------
/** Sets the number of frames to average motion for a camera movement */
// ------------------------------------------------------------------------------------------------
void W3DView::cameraModRollingAverage(Int framesToAverage)
{
	if (framesToAverage < 1) framesToAverage = 1;
	m_mcwpInfo.rollingAverageFrames = framesToAverage;
}

// ------------------------------------------------------------------------------------------------
/** Sets the final pitch for a camera movement. */
// ------------------------------------------------------------------------------------------------
void W3DView::cameraModFinalPitch(Real finalPitch, Real easeIn, Real easeOut)
{
	if (hasScriptedState(Scripted_Rotate))
	{
		Real time = (m_rcInfo.numFrames + m_rcInfo.numHoldFrames - m_rcInfo.curFrame)*TheW3DFrameLengthInMsec;
		pitchCamera( finalPitch, time, time*easeIn, time*easeOut );
	}
	if (hasScriptedState(Scripted_MoveOnWaypointPath))
	{
		Real time = m_mcwpInfo.totalTimeMilliseconds - m_mcwpInfo.elapsedTimeMilliseconds;
		pitchCamera( finalPitch, time, time*easeIn, time*easeOut );
	}
}

// ------------------------------------------------------------------------------------------------
/** Move camera to a waypoint, resetting the default angle, pitch & zoom along the way.. */
// ------------------------------------------------------------------------------------------------
void W3DView::resetCamera(const Coord3D *location, Int milliseconds, Real easeIn, Real easeOut)
{
	moveCameraTo(location, milliseconds, 0, false, easeIn, easeOut);
	m_mcwpInfo.cameraAngle[2] = 0.0f; // default angle.
	// m_mcwpInfo.cameraAngle[2] = m_defaultAngle;
	View::setAngle(m_mcwpInfo.cameraAngle[0]);

#if defined(GENONLINE)
	zoomCamera( getDefaultMaxZoom(location->x, location->y), milliseconds, easeIn, easeOut );
#else
	zoomCamera( getMaxZoom(location->x, location->y), milliseconds, easeIn, easeOut );
#endif

	pitchCamera( 1.0f, milliseconds, easeIn, easeOut );
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
Bool W3DView::isCameraMovementFinished()
{
	if (m_viewFilter == FT_VIEW_MOTION_BLUR_FILTER) {
		// Several of the motion blur effects are similar to camera movements.
		if (m_viewFilterMode == FM_VIEW_MB_IN_AND_OUT_ALPHA ||
				m_viewFilterMode == FM_VIEW_MB_IN_AND_OUT_SATURATE ||
				m_viewFilterMode == FM_VIEW_MB_IN_ALPHA ||
				m_viewFilterMode == FM_VIEW_MB_OUT_ALPHA ||
				m_viewFilterMode == FM_VIEW_MB_IN_SATURATE ||
				m_viewFilterMode == FM_VIEW_MB_OUT_SATURATE ) {
			return true;
		}
	}

	return !hasScriptedState(Scripted_Rotate | Scripted_Pitch | Scripted_Zoom | Scripted_MoveOnWaypointPath);
}


Bool W3DView::isCameraMovementAtWaypointAlongPath()
{
	Bool returnValue = m_CameraArrivedAtWaypointOnPathFlag;
	m_CameraArrivedAtWaypointOnPathFlag = false;
	return returnValue;
}

// ------------------------------------------------------------------------------------------------
/** Move camera along a waypoint path in an interesting fashion.  Sets up parameters that get
 * evaluated in draw(). */
 // ------------------------------------------------------------------------------------------------
void W3DView::moveCameraAlongWaypointPath(Waypoint *pWay, Int milliseconds, Int shutter, Bool orient, Real easeIn, Real easeOut)
{
	const Real MIN_DELTA = MAP_XY_FACTOR;

	m_mcwpInfo.waypoints[0] = getPosition();
	m_mcwpInfo.cameraAngle[0] = getAngle();
	m_mcwpInfo.waySegLength[0] = 0;
	m_mcwpInfo.waypoints[1] = getPosition();
	m_mcwpInfo.numWaypoints = 1;
	if (milliseconds<1) milliseconds = 1;
	m_mcwpInfo.totalTimeMilliseconds = milliseconds;
	m_mcwpInfo.shutter = shutter/TheW3DFrameLengthInMsec;
	if (m_mcwpInfo.shutter<1) m_mcwpInfo.shutter = 1;
	m_mcwpInfo.ease.setEaseTimes(easeIn/milliseconds, easeOut/milliseconds);

	while (pWay && m_mcwpInfo.numWaypoints <MAX_WAYPOINTS) {
		m_mcwpInfo.numWaypoints++;
		m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints] = *pWay->getLocation();
		if (pWay->getNumLinks()>0) {
			pWay = pWay->getLink(0);
		} else {
			pWay = nullptr;
		}
		Vector2 dir(m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints].x-m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints-1].x, m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints].y-m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints-1].y);
		if (dir.Length()<MIN_DELTA) {
			if (pWay) {
				m_mcwpInfo.numWaypoints--; // drop this one.
			} else {
				m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints-1] = m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints];
				m_mcwpInfo.numWaypoints--; // Push this one back.
			}
		}
	}
	setupWaypointPath(orient);
}

// ------------------------------------------------------------------------------------------------
/** Calculates angles and distances for moving along a waypoint path.  Sets up parameters that get
 * evaluated in draw(). */
// ------------------------------------------------------------------------------------------------
void W3DView::setupWaypointPath(Bool orient)
{
	m_mcwpInfo.curSegment = 1;
	m_mcwpInfo.curSegDistance = 0;
	m_mcwpInfo.totalDistance = 0;
	m_mcwpInfo.rollingAverageFrames = 1;
	Int i;
	Real angle = getAngle();
	for (i=1; i<m_mcwpInfo.numWaypoints; i++) {
		Vector2 dir(m_mcwpInfo.waypoints[i+1].x-m_mcwpInfo.waypoints[i].x, m_mcwpInfo.waypoints[i+1].y-m_mcwpInfo.waypoints[i].y);
		const Real dirLength = dir.Length();
		m_mcwpInfo.waySegLength[i] = dirLength;
		m_mcwpInfo.totalDistance += m_mcwpInfo.waySegLength[i];
		if (orient && dirLength >= 0.1f) {
			angle = WWMath::Acos(dir.X/dirLength);
			if (dir.Y<0.0f) {
				angle = -angle;
			}
			// Default camera is rotated 90 degrees, so match.
			angle -= PI/2;
			normAngle(angle);
		}
		//DEBUG_LOG(("Original Index %d, angle %.2f", i, angle*180/PI));
		m_mcwpInfo.cameraAngle[i] = angle;
	}
	m_mcwpInfo.cameraAngle[1] = getAngle();
	m_mcwpInfo.cameraAngle[m_mcwpInfo.numWaypoints] = m_mcwpInfo.cameraAngle[m_mcwpInfo.numWaypoints-1];
	for (i=m_mcwpInfo.numWaypoints-1; i>1; i--) {
		m_mcwpInfo.cameraAngle[i] = (m_mcwpInfo.cameraAngle[i] + m_mcwpInfo.cameraAngle[i-1]) / 2;
	}
	m_mcwpInfo.waySegLength[m_mcwpInfo.numWaypoints+1] = m_mcwpInfo.waySegLength[m_mcwpInfo.numWaypoints];

	// Prevent a possible divide by zero.
	if (m_mcwpInfo.totalDistance<1.0) {
		m_mcwpInfo.waySegLength[m_mcwpInfo.numWaypoints-1] += 1.0-m_mcwpInfo.totalDistance;
		m_mcwpInfo.totalDistance = 1.0;
	}

	Real curDistance = 0;
	Coord3D finalPos = m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints];
	Real newGround = TheTerrainLogic->getGroundHeight(finalPos.x, finalPos.y);
	for (i=0; i<=m_mcwpInfo.numWaypoints+1; i++) {
		Real factor2 = curDistance / m_mcwpInfo.totalDistance;
		Real factor1 = 1.0-factor2;
		m_mcwpInfo.timeMultiplier[i] = m_timeMultiplier;
		m_mcwpInfo.waypoints[i].z = m_pos.z*factor1 + newGround*factor2;
		curDistance += m_mcwpInfo.waySegLength[i];
		//DEBUG_LOG(("New Index %d, angle %.2f", i, m_mcwpInfo.cameraAngle[i]*180/PI));
	}

	// Pad the end.
	m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints+1] = m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints];
	Coord3D cur = m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints];
	Coord3D prev = m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints-1];
	m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints+1].x += cur.x-prev.x;
	m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints+1].y += cur.y-prev.y;
	m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints+1].z = newGround;
	m_mcwpInfo.cameraAngle[m_mcwpInfo.numWaypoints+1] = m_mcwpInfo.cameraAngle[m_mcwpInfo.numWaypoints];

	cur = m_mcwpInfo.waypoints[2];
	prev = m_mcwpInfo.waypoints[1];
	m_mcwpInfo.waypoints[0].x -= cur.x-prev.x;
	m_mcwpInfo.waypoints[0].y -= cur.y-prev.y;

	if (m_mcwpInfo.numWaypoints>1)
	{
		addScriptedState(Scripted_MoveOnWaypointPath);
	}
	else
	{
		removeScriptedState(Scripted_MoveOnWaypointPath);
	}

	m_CameraArrivedAtWaypointOnPathFlag = false;
	removeScriptedState(Scripted_Rotate);

	m_mcwpInfo.elapsedTimeMilliseconds = 0;
	m_mcwpInfo.curShutter = m_mcwpInfo.shutter;
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
static Real makeQuadraticS(Real t)
{
	// for t = linear 0-1, convert to quadratic s where 0==0, 0.5==0.5 && 1.0 == 1.0.
	Real tPrime = t;
	if (t<0.5) {
		tPrime = 0.5 * (2*t*2*t);
	} else {
		tPrime = (t-0.5)*2;
		tPrime = WWMath::Sqrt(tPrime);
		tPrime = 0.5 + 0.5*(tPrime);
	}
	return tPrime*0.5 + t*0.5;
}

// ------------------------------------------------------------------------------------------------
// Scripted rotate, zoom and pitch count logic frames of elapsed time, so they last as long as authored at any render rate.
// ------------------------------------------------------------------------------------------------
static Real cameraFrameStep()
{
	return TheFramePacer->getLogicTimeStepMilliseconds(FramePacer::IgnoreFrozenTime) / TheW3DFrameLengthInMsec;
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void W3DView::rotateCameraOneFrame()
{
	const Real frameStep = cameraFrameStep();
	m_rcInfo.curFrame += frameStep;
	if (TheGlobalData->m_disableCameraMovement) {
		if (m_rcInfo.curFrame >= m_rcInfo.numFrames + m_rcInfo.numHoldFrames) {
			removeScriptedState(Scripted_Rotate);
			m_freezeTimeForCameraMovement = false;
		}
		return;
	}

	if (m_rcInfo.trackObject)
	{
		const Object *obj = TheGameLogic->findObjectByID(m_rcInfo.target.targetObjectID);
		if (obj)
		{
			// object has not been destroyed
			m_rcInfo.target.targetObjectPos = *obj->getPosition();
		}

		const Vector2 dir(m_rcInfo.target.targetObjectPos.x - m_pos.x, m_rcInfo.target.targetObjectPos.y - m_pos.y);
		const Real dirLength = dir.Length();
		if (dirLength>=0.1f)
		{
			Real angle = WWMath::Acos(dir.X/dirLength);
			if (dir.Y<0.0f) {
				angle = -angle;
			}
			// Default camera is rotated 90 degrees, so match.
			angle -= PI/2;
			normAngle(angle);

			if (m_rcInfo.curFrame <= m_rcInfo.numFrames)
			{
				Real factor = m_rcInfo.ease(((Real)m_rcInfo.curFrame)/m_rcInfo.numFrames);
				Real angleDiff = angle - m_angle;
				normAngle(angleDiff);

				// The turn compounds on every call, so the factor is scaled to the part of a frame this call covers.
				Real blend = factor;
				if (factor < 1.0f)
				{
					blend = 1.0f - WWMath::Powf(1.0f - factor, frameStep);
				}

				angleDiff *= blend;
				View::setAngle(m_angle + angleDiff);
				m_timeMultiplier = m_rcInfo.startTimeMultiplier + REAL_TO_INT_FLOOR(0.5 + (m_rcInfo.endTimeMultiplier-m_rcInfo.startTimeMultiplier)*factor);
			}
			else
			{
				View::setAngle(angle);
			}
		}
	}
	else if (m_rcInfo.curFrame <= m_rcInfo.numFrames)
	{
		Real factor = m_rcInfo.ease(((Real)m_rcInfo.curFrame)/m_rcInfo.numFrames);
		Real angle = WWMath::Lerp(m_rcInfo.angle.startAngle, m_rcInfo.angle.endAngle, factor);
		View::setAngle(angle);
		m_timeMultiplier = m_rcInfo.startTimeMultiplier + REAL_TO_INT_FLOOR(0.5 + (m_rcInfo.endTimeMultiplier-m_rcInfo.startTimeMultiplier)*factor);
	}


	// A fractional step can pass the last eased frame.
	if (m_rcInfo.curFrame >= m_rcInfo.numFrames)
	{
		m_timeMultiplier = m_rcInfo.endTimeMultiplier;
	}

	if (m_rcInfo.curFrame >= m_rcInfo.numFrames + m_rcInfo.numHoldFrames) {
		removeScriptedState(Scripted_Rotate);
		m_freezeTimeForCameraMovement = false;
		if (! m_rcInfo.trackObject)
		{
			View::setAngle(m_rcInfo.angle.endAngle);
		}
	}
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void W3DView::zoomCameraOneFrame()
{
	m_zcInfo.curFrame += cameraFrameStep();
	if (TheGlobalData->m_disableCameraMovement) {
		if (m_zcInfo.curFrame >= m_zcInfo.numFrames) {
			removeScriptedState(Scripted_Zoom);
		}
		return;
	}
	if (m_zcInfo.curFrame <= m_zcInfo.numFrames)
	{
		// not just holding; do the camera adjustment
		Real factor = m_zcInfo.ease(((Real)m_zcInfo.curFrame)/m_zcInfo.numFrames);
		m_zoom = WWMath::Lerp(m_zcInfo.startZoom, m_zcInfo.endZoom, factor);
	}

	if (m_zcInfo.curFrame >= m_zcInfo.numFrames) {
		removeScriptedState(Scripted_Zoom);
		m_zoom = m_zcInfo.endZoom;
	}

	//DEBUG_LOG(("W3DView::zoomCameraOneFrame() - m_zoom = %g", m_zoom));
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void W3DView::pitchCameraOneFrame()
{
	m_pcInfo.curFrame += cameraFrameStep();
	if (TheGlobalData->m_disableCameraMovement) {
		if (m_pcInfo.curFrame >= m_pcInfo.numFrames) {
			removeScriptedState(Scripted_Pitch);
		}
		return;
	}
	if (m_pcInfo.curFrame <= m_pcInfo.numFrames)
	{
		// not just holding; do the camera adjustment
		Real factor = m_pcInfo.ease(((Real)m_pcInfo.curFrame)/m_pcInfo.numFrames);
		m_FXPitch = WWMath::Lerp(m_pcInfo.startPitch, m_pcInfo.endPitch, factor);
	}

	if (m_pcInfo.curFrame >= m_pcInfo.numFrames) {
		removeScriptedState(Scripted_Pitch);
		m_FXPitch = m_pcInfo.endPitch;
	}
}

//-------------------------------------------------------------------------------------------------
void W3DView::setUserControlled(Bool value)
{
	if (m_isUserControlled != value)
	{
		m_isUserControlled = value;
#if PRESERVE_RETAIL_SCRIPTED_CAMERA
		m_zoom = getDesiredZoom(m_pos.x, m_pos.y);
#endif
	}
}

// ------------------------------------------------------------------------------------------------
Bool W3DView::isDoingScriptedCamera()
{
	return m_scriptedState != 0;
}

// ------------------------------------------------------------------------------------------------
void W3DView::stopDoingScriptedCamera()
{
	m_scriptedState = 0;
}

// ------------------------------------------------------------------------------------------------
Bool W3DView::hasScriptedState(ScriptedState state) const
{
	return (m_scriptedState & state) != 0;
}

// ------------------------------------------------------------------------------------------------
void W3DView::addScriptedState(ScriptedState state)
{
	m_scriptedState |= state;
	setUserControlled(false);
}

// ------------------------------------------------------------------------------------------------
void W3DView::removeScriptedState(ScriptedState state)
{
	m_scriptedState &= ~state;
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void W3DView::moveAlongWaypointPath(Real milliseconds)
{
	m_mcwpInfo.elapsedTimeMilliseconds += milliseconds;
	if (TheGlobalData->m_disableCameraMovement) {
		if (m_mcwpInfo.elapsedTimeMilliseconds>m_mcwpInfo.totalTimeMilliseconds) {
			removeScriptedState(Scripted_MoveOnWaypointPath);
			m_freezeTimeForCameraMovement = false;
		}
		return;
	}
	if (m_mcwpInfo.elapsedTimeMilliseconds>m_mcwpInfo.totalTimeMilliseconds) {
		removeScriptedState(Scripted_MoveOnWaypointPath);
		m_CameraArrivedAtWaypointOnPathFlag = false;

		m_freezeTimeForCameraMovement = false;
		View::setAngle(m_mcwpInfo.cameraAngle[m_mcwpInfo.numWaypoints]);

		Coord3D pos = m_mcwpInfo.waypoints[m_mcwpInfo.numWaypoints];
		setPosition(pos);
		// Note - assuming that the scripter knows what he is doing, we adjust the constraints so that
		// the scripted action can occur.
		m_cameraAreaConstraints.lo.x = std::min(pos.x, m_cameraAreaConstraints.lo.x);
		m_cameraAreaConstraints.hi.x = std::max(pos.x, m_cameraAreaConstraints.hi.x);
		m_cameraAreaConstraints.lo.y = std::min(pos.y, m_cameraAreaConstraints.lo.y);
		m_cameraAreaConstraints.hi.y = std::max(pos.y, m_cameraAreaConstraints.hi.y);
		return;
	}

	const Real totalTime = m_mcwpInfo.totalTimeMilliseconds;
	const Real deltaTime = m_mcwpInfo.ease(m_mcwpInfo.elapsedTimeMilliseconds/totalTime) -
		m_mcwpInfo.ease((m_mcwpInfo.elapsedTimeMilliseconds - milliseconds)/totalTime);
	m_mcwpInfo.curSegDistance += deltaTime*m_mcwpInfo.totalDistance;
	// TheSuperHacker @todo Investigate which one is really correct.
	// The non Generals condition causes camera bug in Generals Shell Map.
#if RTS_GENERALS
	while (m_mcwpInfo.curSegDistance > m_mcwpInfo.waySegLength[m_mcwpInfo.curSegment])
#else
	while (m_mcwpInfo.curSegDistance >= m_mcwpInfo.waySegLength[m_mcwpInfo.curSegment])
#endif
	{
		if (hasScriptedState(Scripted_MoveOnWaypointPath))
		{
			//WWDEBUG_SAY(( "MBL TEST: Camera waypoint along path reached!" ));
			m_CameraArrivedAtWaypointOnPathFlag = true;
		}

		m_mcwpInfo.curSegDistance -= m_mcwpInfo.waySegLength[m_mcwpInfo.curSegment];
		m_mcwpInfo.curSegment++;
		if (m_mcwpInfo.curSegment >= m_mcwpInfo.numWaypoints) {
			m_mcwpInfo.totalTimeMilliseconds = 0; // Will end following next frame.
			return;
		}
	}
	Real avgFactor = 1.0/m_mcwpInfo.rollingAverageFrames;
	m_mcwpInfo.curShutter--;
	if (m_mcwpInfo.curShutter>0) {
		return;
	}
	m_mcwpInfo.curShutter = m_mcwpInfo.shutter;
	Real factor = m_mcwpInfo.curSegDistance / m_mcwpInfo.waySegLength[m_mcwpInfo.curSegment];
	if (m_mcwpInfo.curSegment == m_mcwpInfo.numWaypoints-1) {
		avgFactor = avgFactor + (1.0-avgFactor)*factor;
	}
	Real factor1;
	Real factor2;
	factor1 = 1.0-factor;
	//factor1 = makeQuadraticS(factor1);
	factor2 = 1.0-factor1;
	Real angle1 = m_mcwpInfo.cameraAngle[m_mcwpInfo.curSegment];
	Real angle2 = m_mcwpInfo.cameraAngle[m_mcwpInfo.curSegment+1];
	if (angle2-angle1 > PI) angle1 += 2*PI;
	if (angle2-angle1 < -PI) angle1 -= 2*PI;
	Real angle = angle1 * (factor1) + angle2 * (factor2);

	normAngle(angle);
	Real deltaAngle = angle-m_angle;
	normAngle(deltaAngle);
	if (fabs(deltaAngle) > PI/10) {
		DEBUG_LOG(("Huh."));
	}
	View::setAngle(m_angle + (avgFactor*deltaAngle));

	Real timeMultiplier = m_mcwpInfo.timeMultiplier[m_mcwpInfo.curSegment]*factor1 +
			m_mcwpInfo.timeMultiplier[m_mcwpInfo.curSegment+1]*factor2;
	m_timeMultiplier = REAL_TO_INT_FLOOR(0.5 + timeMultiplier);

	Coord3D start, mid, end;
	if (factor<0.5) {
		start = m_mcwpInfo.waypoints[m_mcwpInfo.curSegment-1];
		start.x += m_mcwpInfo.waypoints[m_mcwpInfo.curSegment].x;
		start.y += m_mcwpInfo.waypoints[m_mcwpInfo.curSegment].y;
		start.x /= 2;
		start.y /= 2;
		mid = m_mcwpInfo.waypoints[m_mcwpInfo.curSegment];
		end = m_mcwpInfo.waypoints[m_mcwpInfo.curSegment];
		end.x += m_mcwpInfo.waypoints[m_mcwpInfo.curSegment+1].x;
		end.y += m_mcwpInfo.waypoints[m_mcwpInfo.curSegment+1].y;
		end.x /= 2;
		end.y /= 2;
		factor += 0.5;
	} else {
		start = m_mcwpInfo.waypoints[m_mcwpInfo.curSegment];
		start.x += m_mcwpInfo.waypoints[m_mcwpInfo.curSegment+1].x;
		start.y += m_mcwpInfo.waypoints[m_mcwpInfo.curSegment+1].y;
		start.x /= 2;
		start.y /= 2;
		mid = m_mcwpInfo.waypoints[m_mcwpInfo.curSegment+1];
		end = m_mcwpInfo.waypoints[m_mcwpInfo.curSegment+1];
		end.x += m_mcwpInfo.waypoints[m_mcwpInfo.curSegment+2].x;
		end.y += m_mcwpInfo.waypoints[m_mcwpInfo.curSegment+2].y;
		end.x /= 2;
		end.y /= 2;
		factor -= 0.5;
	}

	Coord3D result = start;
	result.x += factor*(end.x-start.x);
	result.y += factor*(end.y-start.y);
	result.x += (1-factor)*factor*(mid.x-end.x + mid.x-start.x);
	result.y += (1-factor)*factor*(mid.y-end.y + mid.y-start.y);
	result.z = m_mcwpInfo.waypoints[m_mcwpInfo.curSegment].z*factor1 +
			m_mcwpInfo.waypoints[m_mcwpInfo.curSegment+1].z*factor2;
/*
	DEBUG_LOG(("Dx %.2f, dy %.2f, DeltaANgle = %.2f, %.2f DeltaGround %.2f", m_pos.x-result.x, m_pos.y-result.y, deltaAngle, result.z, result.z-m_pos.z));
*/
	setPosition(result);
	// Note - assuming that the scripter knows what he is doing, we adjust the constraints so that
	// the scripted action can occur.
	m_cameraAreaConstraints.lo.x = std::min(result.x, m_cameraAreaConstraints.lo.x);
	m_cameraAreaConstraints.hi.x = std::max(result.x, m_cameraAreaConstraints.hi.x);
	m_cameraAreaConstraints.lo.y = std::min(result.y, m_cameraAreaConstraints.lo.y);
	m_cameraAreaConstraints.hi.y = std::max(result.y, m_cameraAreaConstraints.hi.y);

}


// ------------------------------------------------------------------------------------------------
/** Add an impulse force to shake the camera.
 * The camera shake is a simple simulation of an oscillating spring/damper.
 * The idea is that some sort of shock has "pushed" the camera once, as an
 * impluse, after which the camera vibrates back to its rest position.
 * @todo This should be part of "View", not "W3DView". */
// ------------------------------------------------------------------------------------------------
void W3DView::shake( const Coord3D *epicenter, CameraShakeType shakeType )
{
	Real angle = GameClientRandomValueReal( 0, 2*PI );

	m_shakeAngleCos = (Real)cos( angle );
	m_shakeAngleSin = (Real)sin( angle );

	Real intensity = 0.0f;
	switch( shakeType )
	{
		case SHAKE_SUBTLE:
			intensity = TheGlobalData->m_shakeSubtleIntensity;
			break;

		case SHAKE_NORMAL:
			intensity = TheGlobalData->m_shakeNormalIntensity;
			break;

		case SHAKE_STRONG:
			intensity = TheGlobalData->m_shakeStrongIntensity;
			break;

		case SHAKE_SEVERE:
			intensity = TheGlobalData->m_shakeSevereIntensity;
			break;

		case SHAKE_CINE_EXTREME:
			intensity = TheGlobalData->m_shakeCineExtremeIntensity;
			break;

		case SHAKE_CINE_INSANE:
			intensity = TheGlobalData->m_shakeCineInsaneIntensity;
			break;
	}

	// intensity falls off with distance
	/// @todo make this 3D once we have the real "lookat" spot
	const Coord2D viewPos = getPosition2D();
	Coord2D d;
	d.x = epicenter->x - viewPos.x;
	d.y = epicenter->y - viewPos.y;

	Real dist = (Real)sqrt( d.x*d.x + d.y*d.y );

	if (dist > TheGlobalData->m_maxShakeRange)
		return;

	intensity *= 1.0f - (dist/TheGlobalData->m_maxShakeRange);

	// add intensity and clamp
	m_shakeIntensity += intensity;

	//const Real maxIntensity = 10.0f;
	const Real maxIntensity = 3.0f;
	if (m_shakeIntensity > TheGlobalData->m_maxShakeIntensity)
		m_shakeIntensity = maxIntensity;
}

//-------------------------------------------------------------------------------------------------
/** Transform the screen pixel coord passed in, to a world coordinate at the specified z value */
// TheSuperHackers @fix Now returns whether a Z plane intersection exists to let callers handle the
// failure condition.
//-------------------------------------------------------------------------------------------------
PlaneClass::IntersectionResType W3DView::screenToWorldAtZ( const ICoord2D *screen, Coord3D *world, Real z )
{
	Vector3 rayStart, rayEnd;

	getPickRay( screen, &rayStart, &rayEnd );

	PlaneClass plane;
	plane.N = Vector3(0, 0, 1);
	plane.D = z;
	float t;
	PlaneClass::IntersectionResType intersectionType = plane.Compute_Intersection(rayStart, rayEnd, &t);

	if (intersectionType != PlaneClass::NO_INTERSECTION)
	{
		Vector3 intersectPos;
		intersectPos = rayStart + (rayEnd-rayStart) * t;
		world->x = intersectPos.X;
		world->y = intersectPos.Y;
		world->z = z;
	}

	return intersectionType;
}

void W3DView::cameraEnableSlaveMode(const AsciiString & objectName, const AsciiString & boneName)
{
	m_isCameraSlaved = true;
	m_cameraSlaveObjectName = objectName;
	m_cameraSlaveObjectBoneName = boneName;
}

void W3DView::cameraDisableSlaveMode()
{
	m_isCameraSlaved = false;
}

void W3DView::cameraEnableRealZoomMode() //WST added 10/18/2002
{
	m_useRealZoomCam = true;
	m_FXPitch = 1.0f;	//Reset to default
	//m_zoom = 1.0f;
	updateView();
}

void W3DView::cameraDisableRealZoomMode() //WST added 10/18/2002
{
	m_useRealZoomCam = false;
	m_FXPitch = 1.0f;	//Reset to default
	//m_zoom = 1.0f;
	m_FOV = DEG_TO_RADF(50.0f);
	m_recalcCamera = true;
	updateView();
}

void W3DView::Add_Camera_Shake (const Coord3D & position,float radius,float duration,float power) //WST added 11/13/02
{
	Vector3 vpos;

	vpos.X = position.x;
	vpos.Y = position.y;
	vpos.Z = position.z;


	CameraShakerSystem.Add_Camera_Shake(vpos,radius,duration,power);
}

bool W3DView::getDesiredTerrainDrawSize(ICoord2D &dimensions, Vector2 &drawCenter, bool &useDrawCenter) const
{
	useDrawCenter = false;
	const WorldHeightMap *map = TheTerrainRenderObject->getMap();
	if (!map)
	{
		return false;
	}

	// Keep the map-sized fallback for invalid camera data and footprints larger than the map.
	dimensions.x = map->getXExtent();
	dimensions.y = map->getYExtent();
	if (TheGlobalData && TheGlobalData->m_drawEntireTerrain)
	{
		return true;
	}

#if defined(RTS_DEBUG) || defined(_ALLOW_DEBUG_CHEATS_IN_RELEASE)
	// A ground level camera looks across the map rather than down at it, so the regular draw
	// window around the pivot ends mid view. Use a much wider ring while the cheat is active.
	if (m_cameraCheatMode != CAMERA_CHEAT_OFF)
	{
		dimensions.x = WorldHeightMap::FREE_CAM_DRAW_WIDTH;
		dimensions.y = WorldHeightMap::FREE_CAM_DRAW_HEIGHT;
		return true;
	}
#endif

	// Both height limits keep the footprint wide enough for valleys and higher ground.
	const Matrix3D &cameraTransform = m_3DCamera->Get_Transform();
	const Vector3 cameraLocation = cameraTransform.Get_Translation();
	const Real cameraPitch = asin(fabs(cameraTransform[2][2]));
	ICoord2D minimumSize;
	if (cameraPitch > ViewDefaultLowPitchRadians || !m_isUserControlled)
	{
		minimumSize.x = WorldHeightMap::NORMAL_DRAW_WIDTH;
		minimumSize.y = WorldHeightMap::NORMAL_DRAW_HEIGHT;
	}
	else
	{
		// TheSuperHackers @tweak xezon 31/12/2025 Increases visible terrain area when lowering the camera pitch.
		// Note: The default camera pitch in Generals was 37.5, which we prefer to keep the normal draw size for.
		minimumSize.x = WorldHeightMap::LOW_ANGLE_DRAW_WIDTH;
		minimumSize.y = WorldHeightMap::LOW_ANGLE_DRAW_HEIGHT;
	}

	const Real groundZ[2] = {
		TheTerrainRenderObject->getMinHeight(),
		std::min(TheTerrainRenderObject->getMaxHeight(), cameraLocation.Z)
	};
	if (!cameraLocation.Is_Valid() || cameraLocation.Z <= groundZ[0])
	{
		return true;
	}

	Vector2 viewPlaneMin, viewPlaneMax;
	m_3DCamera->Get_View_Plane(viewPlaneMin, viewPlaneMax);
	const Int planeCount = groundZ[0] < groundZ[1] ? 2 : 1;
	Vector3 corners[8];
	Vector2 footprintMin, footprintMax;
	for (Int i = 0; i < 4; ++i)
	{
		const Vector3 ray((i & 1) ? viewPlaneMax.X : viewPlaneMin.X,
			(i & 2) ? viewPlaneMax.Y : viewPlaneMin.Y, -1.0f);
		const Real rayZ = cameraTransform[2][0]*ray.X + cameraTransform[2][1]*ray.Y - cameraTransform[2][2];
		if (!(rayZ < 0.0f))
		{
			return true;
		}

		const Real inverseRayZ = 1.0f/rayZ;
		for (Int plane = 0; plane < planeCount; ++plane)
		{
			Vector3 &corner = corners[plane*4 + i];
			corner = ray * ((groundZ[plane] - cameraLocation.Z)*inverseRayZ);
			if (!corner.Is_Valid())
			{
				return true;
			}
			const Vector2 offset(
				cameraTransform[0][0]*corner.X + cameraTransform[0][1]*corner.Y + cameraTransform[0][2]*corner.Z,
				cameraTransform[1][0]*corner.X + cameraTransform[1][1]*corner.Y + cameraTransform[1][2]*corner.Z);
			if (i == 0 && plane == 0)
			{
				footprintMin = footprintMax = offset;
			}
			footprintMin.Update_Min(offset);
			footprintMax.Update_Max(offset);
		}
	}

	// Camera-space XY distances keep allocation thresholds stable as the camera rotates.
	Real diameterSquared = 0.0f;
	const Real worldBound = std::max(map->getXExtent(), map->getYExtent())*MAP_XY_FACTOR;
	for (Int i = 0; i < planeCount*4; ++i)
	{
		for (Int j = 0; j < i; ++j)
		{
			const Vector3 delta = corners[i] - corners[j];
			const Real deltaZ = groundZ[i/4] - groundZ[j/4];
			const Real distanceSquared = delta.Length2() - deltaZ*deltaZ;
			if (!(distanceSquared < worldBound*worldBound))
			{
				return true;
			}
			diameterSquared = std::max(diameterSquared, distanceSquared);
		}
	}

	// CENTER_LIMIT permits two cells of origin drift per axis; nearest-cell centering adds half a cell.
	const Int footprintTiles = (Int)ceil(WWMath::Sqrt(diameterSquared)/MAP_XY_FACTOR) + 5;
	const Int blocks = (footprintTiles + VERTEX_BUFFER_TILE_LENGTH - 1)/VERTEX_BUFFER_TILE_LENGTH;
	const Int drawSize = 1 + blocks*VERTEX_BUFFER_TILE_LENGTH;
	dimensions.x = std::min(map->getXExtent(), std::max(minimumSize.x, drawSize));
	dimensions.y = std::min(map->getYExtent(), std::max(minimumSize.y, drawSize));
	if (dimensions.x > std::min(map->getXExtent(), minimumSize.x)
		|| dimensions.y > std::min(map->getYExtent(), minimumSize.y))
	{
		drawCenter.Set(cameraLocation.X + (footprintMin.X + footprintMax.X)*0.5f,
			cameraLocation.Y + (footprintMin.Y + footprintMax.Y)*0.5f);
		useDrawCenter = true;
	}
	return true;
}

void W3DView::updateTerrain()
{
	DEBUG_ASSERTCRASH(TheTerrainRenderObject != nullptr, ("TheTerrainRenderObject is null"));

	ICoord2D drawSize;
	Vector2 drawCenter;
	bool useDrawCenter;
	if (getDesiredTerrainDrawSize(drawSize, drawCenter, useDrawCenter))
	{
		TheTerrainRenderObject->setTerrainDrawSize(drawSize.x, drawSize.y);
	}

	RefRenderObjListClass* lightlist = W3DDisplay::m_3DScene->getLightList();
	RefRenderObjListIterator it(lightlist);

	const Vector3 cameraPivot(m_pos.x, m_pos.y, m_pos.z);
	TheTerrainRenderObject->updateCenter(m_3DCamera, &cameraPivot, &it, useDrawCenter ? &drawCenter : nullptr);
}
