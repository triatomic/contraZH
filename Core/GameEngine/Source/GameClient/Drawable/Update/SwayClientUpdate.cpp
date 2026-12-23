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

// FILE: SwayClientUpdate.cpp //////////////////////////////////////////////////////////////////
// Author: Matthew D. Campbell, May 2002
// Desc:   Tree sway client update module
///////////////////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameClient/Drawable.h"
#include "GameClient/Module/SwayClientUpdate.h"
#if RTS_ZEROHOUR
#include "GameClient/WindField.h"
#endif
#include "Common/DrawModule.h"
#include "Common/FramePacer.h"
#include "Common/GlobalData.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/RandomValue.h"
#include "Common/PerfTimer.h"
#include "Common/Xfer.h"
#include "GameLogic/Object.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/GameLogic.h"

#if defined(GENONLINE)
#include "../GenOnlineDefines.h"
#include "WW3D2/ww3d.h"

#endif

#if RTS_ZEROHOUR
// Seconds a plant takes to follow most of a change in the wind.
static const Real SWAY_EASE_SECONDS = 0.15f;

// The furthest a plant leans, in radians, however strong the wind and SwayAmount.
static const Real MAX_SWAY_TILT = 80.0f * PI / 180.0f;

// The furthest the leaves bend past the plant's own lean, in radians.
static const Real MAX_LEAF_BEND = 35.0f * PI / 180.0f;

// Leaves flutter this much in still air, and gain a full flutter for each LEAF_FLUTTER_TILT radians the wind leans the plant.
static const Real LEAF_STILL_FLUTTER = 0.3f;
static const Real LEAF_FLUTTER_TILT = 6.0f * PI / 180.0f;
static const Real MAX_LEAF_FLUTTER = 2.5f;

//-------------------------------------------------------------------------------------------------
void SwayClientUpdateModuleData::buildFieldParse(MultiIniFieldParse& p)
{
	ClientUpdateModuleData::buildFieldParse(p);

	static const FieldParse dataFieldParse[] =
	{
		{ "SwayAmount",	INI::parsePercentToReal,	nullptr,	offsetof( SwayClientUpdateModuleData, m_swayAmount ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}
#endif

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
SwayClientUpdate::SwayClientUpdate( Thing *thing, const ModuleData* moduleData ) :
	ClientUpdateModule( thing, moduleData ),
#if RTS_ZEROHOUR
	m_strengthJitter(GameClientRandomValueReal(-1.0f, 1.0f)),
	m_phaseJitter(GameClientRandomValueReal(-1.0f, 1.0f)),
	m_swaying(true),
	m_snap(true)
{
	m_tilt.x = m_tilt.y = 0.0f;
}
#else
	m_curDelta(0),
	m_curValue(0),
	m_curAngle(0),
	m_curAngleLimit(0),
	m_leanAngle(0),
	m_swaying(true),
	m_unused(false),
	m_curVersion(-1)	// so that we never match the first time
{

	// don't do updateSway here; wait till the first time we go thru our update loop.
	//updateSway();

}
#endif

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
SwayClientUpdate::~SwayClientUpdate()
{

}

#if RTS_ZEROHOUR
//-------------------------------------------------------------------------------------------------
/** The client update callback. */
//-------------------------------------------------------------------------------------------------
void SwayClientUpdate::clientUpdate()
{
	if (!m_swaying && m_tilt.x == 0.0f && m_tilt.y == 0.0f)
	{
		return;
	}

	Drawable *draw = getDrawable();
	if (!draw || !draw->isVisible())
	{
		m_snap = true;
		return;
	}

	Coord2D target;
	target.x = target.y = 0.0f;
	if (m_swaying)
	{
		WindField::get().getTilt(*draw->getPosition(), m_strengthJitter, m_phaseJitter, target);
		target.x *= getSwayClientUpdateModuleData()->m_swayAmount;
		target.y *= getSwayClientUpdateModuleData()->m_swayAmount;
	}

	const Real ease = m_snap ? 1.0f : min(TheFramePacer->getActualLogicTimeScaleOverFpsRatio() / (SWAY_EASE_SECONDS * LOGICFRAMES_PER_SECONDS_REAL), 1.0f);
	m_snap = false;
	m_tilt.x += (target.x - m_tilt.x) * ease;
	m_tilt.y += (target.y - m_tilt.y) * ease;

	blowLeaves(draw);

	const Real tilt = (Real)sqrt(m_tilt.x * m_tilt.x + m_tilt.y * m_tilt.y);
	if (tilt < 0.0005f)
	{
		draw->setInstanceMatrix(nullptr);
		if (!m_swaying)
		{
			m_tilt.x = m_tilt.y = 0.0f;
		}
	}
	else
	{
		// The instance matrix applies before the plant's own facing, so the world's lean is turned back by it.
		const Real c = Cos(draw->getOrientation());
		const Real s = Sin(draw->getOrientation());
		const Real leanX = (m_tilt.x * c + m_tilt.y * s) / tilt;
		const Real leanY = (m_tilt.y * c - m_tilt.x * s) / tilt;
		const Matrix3D xfrm(Vector3(-leanY, leanX, 0.0f), min(tilt, MAX_SWAY_TILT));
		draw->setInstanceMatrix(&xfrm);
	}

	// burned things don't sway.
	const Object *obj = draw->getObject();
	if (obj && obj->getStatusBits().test(OBJECT_STATUS_BURNED))
	{
		stopSway();
	}
}

//-------------------------------------------------------------------------------------------------
/** Hands the plant's wind to its leaves, which bend past the plant's own lean and flutter. */
//-------------------------------------------------------------------------------------------------
void SwayClientUpdate::blowLeaves(Drawable *draw)
{
	const Real tilt = (Real)sqrt(m_tilt.x * m_tilt.x + m_tilt.y * m_tilt.y);
	const Real bend = min(tilt * TheGlobalData->m_treeLeafBend, MAX_LEAF_BEND);
	const Real scale = (tilt > 0.0f) ? bend / tilt : 0.0f;

	Real flutter = 0.0f;
	if (m_swaying)
	{
		flutter = min(LEAF_STILL_FLUTTER + tilt / LEAF_FLUTTER_TILT, MAX_LEAF_FLUTTER) * TheGlobalData->m_treeLeafFlutter;
	}
	const Real phase = WindField::get().getFlutterPhase() + m_phaseJitter * PI;

	for (DrawModule **dm = draw->getDrawModules(); *dm; ++dm)
	{
		(*dm)->setFoliageWind(m_tilt.x * scale, m_tilt.y * scale, flutter, phase);
	}
}
#else
//-------------------------------------------------------------------------------------------------
// Update the sway parameters.
//-------------------------------------------------------------------------------------------------
void SwayClientUpdate::updateSway()
{
	const BreezeInfo& info = TheScriptEngine->getBreezeInfo();
	if (info.m_randomness == 0.0f)
	{
		m_curValue = 0;
	}
	Real delta				= info.m_randomness * 0.5f;
	m_curAngleLimit		= info.m_intensity * GameClientRandomValueReal(1.0f-delta, 1.0f+delta);
	m_curDelta				= 2*PI/info.m_breezePeriod * GameClientRandomValueReal(1.0f-delta, 1.0f+delta);
	m_leanAngle				= info.m_lean * GameClientRandomValueReal(1.0f-delta, 1.0f+delta);
	m_curVersion			= info.m_breezeVersion;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------

//-------------------------------------------------------------------------------------------------
/** The client update callback. */
//-------------------------------------------------------------------------------------------------
void SwayClientUpdate::clientUpdate()
{
	if( !m_swaying )
		return;

	Drawable *draw = getDrawable();

	// if breeze changes, always process the full update, even if not visible,
	// so that things offscreen won't 'pop' when first viewed
	const BreezeInfo& info = TheScriptEngine->getBreezeInfo();
	if (info.m_breezeVersion != m_curVersion)
	{
		updateSway();
	}
	else
	{
		// Otherwise, only update visible drawables
		if (!draw || !draw->isVisible())
			return;
	}

	// TheSuperHackers @tweak The tree sway time step is now decoupled from the render update.
	const Real timeScale = TheFramePacer->getActualLogicTimeScaleOverFpsRatio();

	m_curValue += m_curDelta * timeScale;
	if (m_curValue > 2*PI)
		m_curValue -= 2*PI;
	Real cosine = Cos(m_curValue);

	Real targetAngle = cosine * m_curAngleLimit + m_leanAngle;
	Real deltaAngle = targetAngle - m_curAngle;

	Matrix3D xfrm = *draw->getInstanceMatrix();
	xfrm.In_Place_Pre_Rotate_X(-deltaAngle * info.m_directionVec.x);
	xfrm.In_Place_Pre_Rotate_Y(deltaAngle * info.m_directionVec.y);
	draw->setInstanceMatrix(&xfrm);

	m_curAngle = targetAngle;

	// burned things don't sway.
	Object* obj = draw->getObject();
	if( obj && obj->getStatusBits().test( OBJECT_STATUS_BURNED ) )
		stopSway();

}
#endif

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void SwayClientUpdate::crc( Xfer *xfer )
{

	// extend base class
	ClientUpdateModule::crc( xfer );

}

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
// ------------------------------------------------------------------------------------------------
void SwayClientUpdate::xfer( Xfer *xfer )
{

	// version
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// extend base class
	ClientUpdateModule::xfer( xfer );

#if RTS_ZEROHOUR
	// Version 1's sway state, which the wind now supplies.
	Real unusedReal = 0.0f;
	for (Int i = 0; i < 5; ++i)
	{
		xfer->xferReal( &unusedReal );
	}
	Short unusedVersion = -1;
	xfer->xferShort( &unusedVersion );
#else
	// cur value
	xfer->xferReal( &m_curValue );

	// cur angle
	xfer->xferReal( &m_curAngle );

	// cur delta
	xfer->xferReal( &m_curDelta );

	// cur angle limit
	xfer->xferReal( &m_curAngleLimit );

	// lean angle
	xfer->xferReal( &m_leanAngle );

	// cur version
	xfer->xferShort( &m_curVersion );
#endif

	// swaying
	xfer->xferBool( &m_swaying );

}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void SwayClientUpdate::loadPostProcess()
{

	// extend base class
	ClientUpdateModule::loadPostProcess();

#if RTS_ZEROHOUR
	// The saved instance matrix may hold a lean this module no longer tracks.
	if (!m_swaying && getDrawable() != nullptr)
	{
		getDrawable()->setInstanceMatrix(nullptr);
	}
#else
	updateSway();
#endif

}
