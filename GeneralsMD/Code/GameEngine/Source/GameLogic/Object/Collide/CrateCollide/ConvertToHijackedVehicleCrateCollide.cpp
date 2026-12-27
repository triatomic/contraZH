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

///////////////////////////////////////////////////////////////////////////////////////////////////
//
// FILE: ConvertToHijackedVehicleCrateCollide.cpp
// Author: Mark Lorenzen, July 2002
// Desc:   A crate (actually a terrorist - mobile crate) that makes the target vehicle switch
//				 sides, and kills its driver
//	@todo	 Needs to set the science of that vehicle (dozer) so still can build same stuff as always
//
///////////////////////////////////////////////////////////////////////////////////////////////////



// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Radar.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"

#include "GameClient/Drawable.h"
#include "GameClient/Eva.h"
#include "GameClient/InGameUI.h"  // useful for printing quick debug strings when we need to

#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/ConvertToHijackedVehicleCrateCollide.h"
#include "GameLogic/Module/HijackerUpdate.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/Module/DozerAIUpdate.h"

#include <Utility/algorithm_adapter.h>


#include "Common/ActionManager.h"
#include "Common/GlobalData.h"
#include "GameLogic/AIStateMachine.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/ObjectIter.h"
#include <vector>
#include <algorithm>

namespace
{
std::vector<ConvertToHijackedVehicleCrateCollide *> captureAgents;
}

ConvertToHijackedVehicleCrateCollide *ConvertToHijackedVehicleCrateCollide::find(const Object *object)
{
	if (object)
	{
		for (BehaviorModule **m = object->getBehaviorModules(); *m; ++m)
		{
			CollideModuleInterface *collide = (*m)->getCollide();
			if (collide && collide->isHijackedVehicleCrateCollide())
			{
				return static_cast<ConvertToHijackedVehicleCrateCollide *>(*m);
			}
		}
	}
	return nullptr;
}

void ConvertToHijackedVehicleCrateCollide::cancelCapture()
{
	if (m_captureActive && getObject()->isKindOf(KINDOF_AIRCRAFT) && getObject()->getAI() && getObject()->getAI()->getCurLocomotor())
	{
		getObject()->getAI()->getCurLocomotor()->restorePreferredHeightFromTemplate();
	}
	m_captureActive = FALSE;
	m_captureTarget = INVALID_ID;
	m_flankUntil = 0;
	m_flankAttempts = 0;
}

Bool ConvertToHijackedVehicleCrateCollide::targetReserved(const Object *target) const
{
	for (size_t i = 0; i < captureAgents.size(); ++i)
	{
		const ConvertToHijackedVehicleCrateCollide *other = captureAgents[i];
		if (other != this && other->m_captureActive &&
			other->m_captureTarget == target->getID() && !other->getObject()->isEffectivelyDead() &&
			other->getObject()->getControllingPlayer() == getObject()->getControllingPlayer() &&
			!other->getObject()->getContainedBy() && !other->getObject()->testStatus(OBJECT_STATUS_MASKED))
		{
			return TRUE;
		}
	}
	return FALSE;
}

void ConvertToHijackedVehicleCrateCollide::beginCapture(const Coord3D &center, Object *preferred)
{
	Object *current = TheGameLogic->findObjectByID(m_captureTarget);
	const Real dx = center.x - m_captureCenter.x;
	const Real dy = center.y - m_captureCenter.y;
	if (m_captureActive && current && (!preferred || preferred == current) && dx * dx + dy * dy < 400.0f &&
		TheActionManager->canHijackVehicle(getObject(), current, CMD_FROM_PLAYER))
	{
		m_captureCenter = center;
		return;
	}
	cancelCapture();
	m_captureActive = TRUE;
	m_captureCenter = center;
	m_captureScanFrame = 0;
	m_failedTarget = INVALID_ID;
	m_failedUntil = 0;
	if (preferred && !targetReserved(preferred) &&
		TheActionManager->canHijackVehicle(getObject(), preferred, CMD_FROM_PLAYER))
	{
		m_captureTarget = preferred->getID();
		m_progressFrame = TheGameLogic->getFrame();
		m_progressPosition = *getObject()->getPosition();
		getObject()->getAIUpdateInterface()->aiEnter(preferred, CMD_FROM_AI);
	}
	updateCapture();
}

void ConvertToHijackedVehicleCrateCollide::updateCapture()
{
	if (!m_captureActive)
	{
		return;
	}
	Object *me = getObject();
	AIUpdateInterface *ai = me->getAIUpdateInterface();
	if (me->testStatus(OBJECT_STATUS_MASKED) || me->isEffectivelyDead() || me->getContainedBy() || !ai)
	{
		cancelCapture();
		return;
	}
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now < m_captureScanFrame)
	{
		return;
	}
	m_captureScanFrame = now + 3;
	Object *target = TheGameLogic->findObjectByID(m_captureTarget);
	if (target && (!TheActionManager->canHijackVehicle(me, target, CMD_FROM_PLAYER) || targetReserved(target)))
	{
		target = nullptr;
	}
	if (target && m_flankUntil)
	{
		const Real dx = me->getPosition()->x - m_flankPosition.x;
		const Real dy = me->getPosition()->y - m_flankPosition.y;
		if (dx * dx + dy * dy > 144.0f && now < m_flankUntil && !ai->isIdle())
		{
			return;
		}
		if (dx * dx + dy * dy <= 144.0f && m_flankStep < 2)
		{
			m_flankPosition = m_flankPath[++m_flankStep];
			m_flankUntil = now + 240;
			ai->aiIdle(CMD_FROM_AI);
			ai->aiMoveToPosition(&m_flankPosition, CMD_FROM_AI);
			return;
		}
		m_flankUntil = 0;
		m_progressFrame = now;
		m_progressPosition = *me->getPosition();
		ai->aiEnter(target, CMD_FROM_AI);
	}
	if (target)
	{
		const Real dx = me->getPosition()->x - m_progressPosition.x;
		const Real dy = me->getPosition()->y - m_progressPosition.y;
		if (dx * dx + dy * dy > 25.0f)
		{
			m_progressFrame = now;
			m_progressPosition = *me->getPosition();
		}
		else if (now - m_progressFrame > 60)
		{
			if (!me->isKindOf(KINDOF_AIRCRAFT) && m_flankAttempts < 2)
			{
				Real axisX = target->getPosition()->x - me->getPosition()->x;
				Real axisY = target->getPosition()->y - me->getPosition()->y;
				Real length = sqrt(axisX * axisX + axisY * axisY);
				if (length < 1.0f)
				{
					axisX = length = 1.0f;
					axisY = 0.0f;
				}
				axisX /= length;
				axisY /= length;
				Real rear = -length;
				Real left = -30.0f, right = 30.0f;
				PartitionFilterAlive alive;
				PartitionFilterSameMapStatus sameMap(me);
				PartitionFilter *filters[] = { &alive, &sameMap, nullptr };
				ObjectIterator *nearby = ThePartitionManager->iterateObjectsInRange(target->getPosition(), 150.0f,
					FROM_CENTER_2D, filters, ITER_SORTED_NEAR_TO_FAR);
				MemoryPoolObjectHolder hold(nearby);
				for (Object *obstacle = nearby->first(); obstacle; obstacle = nearby->next())
				{
					if ((!obstacle->isKindOf(KINDOF_VEHICLE) && !obstacle->isKindOf(KINDOF_STRUCTURE)) ||
						obstacle->getContainedBy() || obstacle->testStatus(OBJECT_STATUS_MASKED))
					{
						continue;
					}
					const Real ox = obstacle->getPosition()->x - target->getPosition()->x;
					const Real oy = obstacle->getPosition()->y - target->getPosition()->y;
					const Real radius = obstacle->getGeometryInfo().getBoundingCircleRadius();
					const Real side = -axisY * ox + axisX * oy;
					rear = MIN(rear, axisX * ox + axisY * oy - radius);
					left = MIN(left, side - radius);
					right = MAX(right, side + radius);
				}
				const Real clearance = me->getGeometryInfo().getBoundingCircleRadius() + 20.0f;
				rear -= clearance;
				const Bool useLeft = (fabs(left) < fabs(right)) != (m_flankAttempts != 0);
				const Real side = useLeft ? left - clearance : right + clearance;
				for (Int i = 0; i < 3; ++i)
				{
					m_flankPath[i] = *target->getPosition();
					m_flankPath[i].x += (i < 2 ? rear * axisX : 0.0f) - (i > 0 ? side * axisY : 0.0f);
					m_flankPath[i].y += (i < 2 ? rear * axisY : 0.0f) + (i > 0 ? side * axisX : 0.0f);
				}
				m_flankStep = 0;
				m_flankPosition = m_flankPath[0];
				m_flankUntil = now + 240;
				++m_flankAttempts;
				ai->aiIdle(CMD_FROM_AI);
				ai->aiMoveToPosition(&m_flankPosition, CMD_FROM_AI);
				return;
			}
			m_failedTarget = target->getID();
			m_failedUntil = now + 300;
			target = nullptr;
		}
	}
	if (target)
	{
		if (me->isKindOf(KINDOF_AIRCRAFT) && ai->getCurLocomotor())
		{
			const Real dx = me->getPosition()->x - target->getPosition()->x;
			const Real dy = me->getPosition()->y - target->getPosition()->y;
			if (dx * dx + dy * dy < 3600.0f)
			{
				ai->getCurLocomotor()->setPreferredHeight(0.0f);
			}
			else
			{
				ai->getCurLocomotor()->restorePreferredHeightFromTemplate();
			}
		}
		if (ai->getAIStateType() != AI_ENTER)
		{
			ai->aiEnter(target, CMD_FROM_AI);
		}
		return;
	}
	const Bool lostTarget = m_captureTarget != INVALID_ID;
	m_captureTarget = INVALID_ID;
	PartitionFilterAlive alive;
	PartitionFilterSameMapStatus sameMap(me);
	PartitionFilterStealthedAndUndetected visible(me, FALSE);
	PartitionFilterFreeOfFog inSight(me->getControllingPlayer()->getPlayerIndex());
	PartitionFilter *filters[] = { &alive, &sameMap, &visible, &inSight, nullptr };
	ObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&m_captureCenter, 180.0f,
		FROM_CENTER_2D, filters, ITER_SORTED_NEAR_TO_FAR);
	MemoryPoolObjectHolder hold(iter);
	Real bestDistance = 1.0e30f;
	Bool waitingForVehicle = FALSE;
	for (Object *candidate = iter->first(); candidate; candidate = iter->next())
	{
		if (!TheActionManager->canHijackVehicle(me, candidate, CMD_FROM_PLAYER))
		{
			continue;
		}
		waitingForVehicle = TRUE;
		if (candidate->getID() == m_failedTarget && now < m_failedUntil)
		{
			continue;
		}
		if (targetReserved(candidate))
		{
			continue;
		}
		const Real dx = candidate->getPosition()->x - me->getPosition()->x;
		const Real dy = candidate->getPosition()->y - me->getPosition()->y;
		const Real distance = dx * dx + dy * dy;
		if (distance < bestDistance || (distance == bestDistance && target && candidate->getID() < target->getID()))
		{
			target = candidate;
			bestDistance = distance;
		}
	}
	if (target)
	{
		m_captureTarget = target->getID();
		m_flankUntil = 0;
		m_flankAttempts = 0;
		m_progressFrame = now;
		m_progressPosition = *me->getPosition();
		ai->aiEnter(target, CMD_FROM_AI);
	}
	else
	{
		if (lostTarget || (waitingForVehicle && !ai->isIdle()))
		{
			ai->aiIdle(CMD_FROM_AI);
		}
		if (!waitingForVehicle && ai->isIdle())
		{
			cancelCapture();
		}
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
ConvertToHijackedVehicleCrateCollide::ConvertToHijackedVehicleCrateCollide( Thing *thing, const ModuleData* moduleData ) : CrateCollide( thing, moduleData )
{
	m_captureActive = FALSE;
	m_captureTarget = m_failedTarget = INVALID_ID;
	m_captureScanFrame = m_progressFrame = m_failedUntil = m_flankUntil = 0;
	m_flankAttempts = m_flankStep = 0;
	m_flankPosition.zero();
	for (Int i = 0; i < 3; ++i)
	{
		m_flankPath[i].zero();
	}
	m_captureCenter.zero();
	m_progressPosition.zero();
	captureAgents.push_back(this);
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
ConvertToHijackedVehicleCrateCollide::~ConvertToHijackedVehicleCrateCollide()
{
	captureAgents.erase(std::remove(captureAgents.begin(), captureAgents.end(), this), captureAgents.end());
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Bool ConvertToHijackedVehicleCrateCollide::isValidToExecute( const Object *other ) const
{
	return CrateCollide::isValidToExecute(other) && isEligibleVehicle(other);
}

Bool ConvertToHijackedVehicleCrateCollide::canPlanCapture(const Object *other) const
{
	return isValidPickup(other, TRUE) && isEligibleVehicle(other);
}

Bool ConvertToHijackedVehicleCrateCollide::isEligibleVehicle(const Object *other) const
{
	if( other->isEffectivelyDead() )
	{
		return FALSE;// can't hijack a dead vehicle
	}

	if( other->isKindOf( KINDOF_IMMUNE_TO_CAPTURE ) )
	{
		return FALSE; //Kris: Patch 1.03 -- Prevent hijackers from being able to hijack battle buses.
	}

	if( other->isKindOf( KINDOF_AIRCRAFT ) || other->isKindOf( KINDOF_BOAT ) )
	{
		//Can't hijack planes and boats!
		return FALSE;
	}

	if( other->isKindOf( KINDOF_DRONE ) )
	{
		//Can't hijack drones!
		return FALSE;
	}

	if( other->getStatusBits().test( OBJECT_STATUS_HIJACKED ) )
	{
		return FALSE;// oops, sorry, I'll jack the next one.
	}

	Relationship r = getObject()->getRelationship( other );
	//Only hijack enemy objects
	if( r != ENEMIES )
	{
		return FALSE;
	}

	// A disguised vehicle is visible as its disguise, so it stays a target.
	if( other->testStatus( OBJECT_STATUS_STEALTHED ) &&
			!other->testStatus( OBJECT_STATUS_DETECTED ) &&
			!other->testStatus( OBJECT_STATUS_DISGUISED ) )
	{
		return FALSE;
	}

	if( other->isKindOf( KINDOF_TRANSPORT ) )
	{
		//Kris: Allow empty transports to be hijacked.
		if( other->getContain() && other->getContain()->getContainCount() > 0 )
		{
			return FALSE;// dustin sez: do not jack vehicles that may carry hostile passengers
		}
	}

	//Kris: Make sure you can't hijack any aircraft (or hijack-enter).
	if( other->isKindOf( KINDOF_AIRCRAFT ) )
	{
		return FALSE;
	}

	//VeterancyLevel veterancyLevel = other->getVeterancyLevel();
	//if( veterancyLevel >= LEVEL_ELITE )
	//{
	//	return FALSE;
	//}

	return TRUE;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Bool ConvertToHijackedVehicleCrateCollide::executeCrateBehavior( Object *other )
{
	//Check to make sure that the other object is also the goal object in the AIUpdateInterface
	//in order to prevent an unintentional conversion simply by having the terrorist walk too close
	//to it.
	//Assume ai is valid because CrateCollide::isValidToExecute(other) checks it.
	Object *obj = getObject();
	AIUpdateInterface* ai = obj->getAIUpdateInterface();
	if (ai && ai->getGoalObject() != other)
	{
		return false;
	}

	cancelCapture();
	TheRadar->tryInfiltrationEvent( other );

	//Before the actual defection takes place, play the "vehicle stolen" EVA
	//event if the local player is the victim!
	if( other->isLocallyViewed() )
	{
		TheEva->setShouldPlay( EVA_VehicleStolen );
	}

	other->setTeam( obj->getControllingPlayer()->getDefaultTeam() );
	other->setStatus( MAKE_OBJECT_STATUS_MASK( OBJECT_STATUS_HIJACKED ) );// I claim this car in the name of the GLA

	AIUpdateInterface* targetAI = other->getAIUpdateInterface();
	targetAI->aiMoveToPosition( other->getPosition(), CMD_FROM_AI );
	targetAI->aiIdle( CMD_FROM_AI );


	//Just in case this target is a dozer, lets make him stop al his dozer tasks, like building and repairing,
	//So the previous owner does not benefit from these tasks
	DozerAIInterface * dozerAI = targetAI->getDozerAIInterface();
	if ( dozerAI )
	{
		dozerAI->cancelAllTasks();
	}

	AudioEventRTS hijackEvent( "HijackDriver", obj->getID() );
	TheAudio->addAudioEvent( &hijackEvent );

	//In order to make things easier for the designers, we are going to transfer the hijacker's name
	//to the car... so the designer can control the car with their scripts.
	TheScriptEngine->transferObjectName( obj->getName(), other );

	ExperienceTracker *targetExp = other->getExperienceTracker();
	ExperienceTracker *jackerExp = obj->getExperienceTracker();
	if ( targetExp && jackerExp )
	{
		VeterancyLevel highestLevel = std::max(jackerExp->getVeterancyLevel(), targetExp->getVeterancyLevel());
		jackerExp->setVeterancyLevel( highestLevel, FALSE );
		targetExp->setVeterancyLevel( highestLevel, FALSE );
	}


	Bool targetCanEject = FALSE;
	BehaviorModule **dmi = nullptr;
	for( dmi = other->getBehaviorModules(); *dmi; ++dmi )
	{
		if( (*dmi)->getEjectPilotDieInterface() )
		{
			targetCanEject = TRUE;
			break;
		}
	}

	if (!targetCanEject || !obj->findUpdateModule(NAMEKEY("HijackerUpdate")))
	{
		TheGameLogic->destroyObject( obj );
		return TRUE;
	}

	// I we have made it this far, we are going to ride in this vehicle for a while
	// get the name of the hijackerupdate
	static NameKeyType key_HijackerUpdate = NAMEKEY( "HijackerUpdate" );
	HijackerUpdate *hijackerUpdate = (HijackerUpdate*)obj->findUpdateModule( key_HijackerUpdate );
	if( hijackerUpdate )
	{
		hijackerUpdate->setTargetObject( other );
		hijackerUpdate->setIsInVehicle( TRUE );
		hijackerUpdate->setUpdate( TRUE );

		// flag bits so hijacker won't be selectible or collideable
		//while within the vehicle
		obj->setStatus( MAKE_OBJECT_STATUS_MASK3( OBJECT_STATUS_NO_COLLISIONS, OBJECT_STATUS_MASKED, OBJECT_STATUS_UNSELECTABLE ) );
	}

	// THIS BLOCK HIDES THE HIJACKER AND REMOVES HIM FROM PARTITION MANAGER
	// remove object from its group (if any)
	obj->leaveGroup();
	if( ai )
	{
		//By setting him to idle, we will prevent him from entering the target after this gets called.
		ai->aiIdle( CMD_FROM_AI );
	}

	//This is kinda special... we will endow our new ride with our vision and shroud range, since we are driving
	other->setVisionRange(getObject()->getVisionRange());
	other->setShroudClearingRange(getObject()->getShroudClearingRange());

	// remove rider from partition manager
	ThePartitionManager->unRegisterObject( obj );

	// hide the drawable associated with rider
	if( obj->getDrawable() )
		obj->getDrawable()->setDrawableHidden( true );

	// By returning FALSE, we will not remove the object (Hijacker)
	return FALSE;
//	return TRUE;
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void ConvertToHijackedVehicleCrateCollide::crc( Xfer *xfer )
{

	// extend base class
	CrateCollide::crc( xfer );
	xfer->xferBool(&m_captureActive);
	xfer->xferObjectID(&m_captureTarget);
	xfer->xferCoord3D(&m_captureCenter);
	xfer->xferUnsignedInt(&m_flankUntil);
	xfer->xferInt(&m_flankAttempts);

}

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
// ------------------------------------------------------------------------------------------------
void ConvertToHijackedVehicleCrateCollide::xfer( Xfer *xfer )
{

	// version
	XferVersion currentVersion = 4;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// extend base class
	CrateCollide::xfer( xfer );
	if (version >= 2)
	{
		xfer->xferBool(&m_captureActive);
		xfer->xferObjectID(&m_captureTarget);
		xfer->xferObjectID(&m_failedTarget);
		xfer->xferCoord3D(&m_captureCenter);
		xfer->xferCoord3D(&m_progressPosition);
		xfer->xferUnsignedInt(&m_captureScanFrame);
		xfer->xferUnsignedInt(&m_progressFrame);
		xfer->xferUnsignedInt(&m_failedUntil);
	}
	if (version >= 3)
	{
		xfer->xferCoord3D(&m_flankPosition);
		xfer->xferUnsignedInt(&m_flankUntil);
		xfer->xferInt(&m_flankAttempts);
	}
	if (version >= 4)
	{
		xfer->xferInt(&m_flankStep);
		for (Int i = 0; i < 3; ++i)
		{
			xfer->xferCoord3D(&m_flankPath[i]);
		}
	}

}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void ConvertToHijackedVehicleCrateCollide::loadPostProcess()
{

	// extend base class
	CrateCollide::loadPostProcess();

}
