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

// FILE: PropagandaTowerBehavior.cpp //////////////////////////////////////////////////////////////
// Author: Colin Day, August 2002
// Desc:   Behavior module for PropagandaTower
///////////////////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"
#include <map>
#include <vector>
#include "Common/GameState.h"
#include "Common/GameUtility.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Upgrade.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/FXList.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/AreaBonus.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/PropagandaTowerBehavior.h"
#include "GameLogic/Module/BodyModule.h"




// FORWARD REFERENCES /////////////////////////////////////////////////////////////////////////////
enum ObjectID CPP_11(: Int);

// ------------------------------------------------------------------------------------------------
/** This class is used to track objects as they exit our area of influence */
// ------------------------------------------------------------------------------------------------
class ObjectTracker : public MemoryPoolObject
{

	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( ObjectTracker, "ObjectTracker" );

public:

	ObjectTracker() { objectID = INVALID_ID; next = nullptr; }

	ObjectID objectID;
	ObjectTracker *next;

};
ObjectTracker::~ObjectTracker() { }

///////////////////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
PropagandaTowerBehaviorModuleData::PropagandaTowerBehaviorModuleData()
{

	m_scanRadius = 1.0f;
#if defined(GENONLINE)
	// GenOnline @bugfix arcticdolphin 09/12/2026 The default is given in base frames.
	m_scanDelayInFrames = ConvertBaseFramesToFrames(100);
#else
	m_scanDelayInFrames = 100;
#endif
	m_autoHealPercentPerSecond = 0.01f;
	m_upgradedAutoHealPercentPerSecond = 0.02f;
	m_pulseFX = nullptr;
	m_upgradeRequired = nullptr;
	m_upgradedPulseFX = nullptr;
	m_affectsSelf = FALSE;

}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
/*static*/ void PropagandaTowerBehaviorModuleData::buildFieldParse( MultiIniFieldParse &p )
{
  UpdateModuleData::buildFieldParse( p );

	static const FieldParse dataFieldParse[] =
	{
		{ "Radius",									INI::parseReal,									nullptr,	offsetof( PropagandaTowerBehaviorModuleData, m_scanRadius ) },
		{ "DelayBetweenUpdates",		INI::parseDurationUnsignedInt,	nullptr,	offsetof( PropagandaTowerBehaviorModuleData, m_scanDelayInFrames ) },
		{ "HealPercentEachSecond",	INI::parsePercentToReal,				nullptr,	offsetof( PropagandaTowerBehaviorModuleData, m_autoHealPercentPerSecond ) },
		{ "UpgradedHealPercentEachSecond",	INI::parsePercentToReal,nullptr,	offsetof( PropagandaTowerBehaviorModuleData, m_upgradedAutoHealPercentPerSecond ) },
		{ "PulseFX",								INI::parseFXList,								nullptr,	offsetof( PropagandaTowerBehaviorModuleData, m_pulseFX ) },
		{ "UpgradeRequired",				INI::parseAsciiString,					nullptr, offsetof( PropagandaTowerBehaviorModuleData, m_upgradeRequired ) },
		{ "UpgradedPulseFX",				INI::parseFXList,								nullptr, offsetof( PropagandaTowerBehaviorModuleData, m_upgradedPulseFX ) },
		{ "AffectsSelf",						INI::parseBool,									nullptr, offsetof( PropagandaTowerBehaviorModuleData, m_affectsSelf ) },
		{ nullptr, nullptr, nullptr, 0 }
	};

  p.add( dataFieldParse );

}

///////////////////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
static std::vector<PropagandaTowerBehavior *> propagandaSources;

PropagandaTowerBehavior::PropagandaTowerBehavior( Thing *thing, const ModuleData *modData )
											 : UpdateModule( thing, modData )
{
	m_upgradeRequired = nullptr;
	propagandaSources.push_back(this);
	m_lastScanFrame = 0;
	m_insideList = nullptr;
	setWakeFrame( getObject(), UPDATE_SLEEP_NONE );

}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
PropagandaTowerBehavior::~PropagandaTowerBehavior()
{
	for (size_t i = 0; i < propagandaSources.size(); ++i)
	{
		if (propagandaSources[i] == this)
		{
			propagandaSources.erase(propagandaSources.begin() + i);
			break;
		}
	}
}

// ------------------------------------------------------------------------------------------------
/** Module is being deleted */
// ------------------------------------------------------------------------------------------------
void PropagandaTowerBehavior::onDelete()
{

	// remove any benefits from anybody in our area of influence
	removeAllInfluence();

}

// ------------------------------------------------------------------------------------------------
/** Resolve */
// ------------------------------------------------------------------------------------------------
void PropagandaTowerBehavior::onObjectCreated()
{
	const PropagandaTowerBehaviorModuleData *modData = getPropagandaTowerBehaviorModuleData();

	// convert module upgrade name to a pointer
	m_upgradeRequired = TheUpgradeCenter->findUpgrade( modData->m_upgradeRequired );

}

// ------------------------------------------------------------------------------------------------
void PropagandaTowerBehavior::onCapture( Player *oldOwner, Player *newOwner )
{
	// We don't function for the neutral player.
	if( newOwner == ThePlayerList->getNeutralPlayer() )
	{
		removeAllInfluence();
		setWakeFrame( getObject(), UPDATE_SLEEP_FOREVER );
	}
	else
		setWakeFrame( getObject(), UPDATE_SLEEP_NONE );
}

// ------------------------------------------------------------------------------------------------
/** The update callback */
// ------------------------------------------------------------------------------------------------
UpdateSleepTime PropagandaTowerBehavior::update()
{
/// @todo srj use SLEEPY_UPDATE here

	//Sep 27, 2002 (Kris): Added this code to prevent the tower from working while under construction.
	Object *self = getObject();
	if( self->getStatusBits().test( OBJECT_STATUS_UNDER_CONSTRUCTION ) )
		return UPDATE_SLEEP_NONE;

	if( self->testStatus(OBJECT_STATUS_SOLD) )
	{
		removeAllInfluence();
		return UPDATE_SLEEP_FOREVER;
	}

	if( self->isEffectivelyDead() )
		return UPDATE_SLEEP_FOREVER;

	if( self->isDisabled() )
	{
		// We need to let go of everyone if we are EMPd or underpowered or yadda, but not if we are only held

		DisabledMaskType allButHeld = MAKE_DISABLED_MASK( DISABLED_HELD );
		FLIP_DISABLEDMASK(allButHeld);

		if( TEST_DISABLEDMASK_ANY(self->getDisabledFlags(), allButHeld) )
		{
			removeAllInfluence();
			return UPDATE_SLEEP_NONE;
		}
	}

	doScan();

	// go through any objects in our area of influence and do the effect logic on them
	Object *obj;
	ObjectTracker *curr = nullptr, *prev = nullptr, *next = nullptr;
	for( curr = m_insideList; curr; curr = next )
	{

		// get the next link
		next = curr->next;

		// find this object
		obj = TheGameLogic->findObjectByID( curr->objectID );
		if ((obj) &&
			 (obj->isKindOf(KINDOF_SCORE) || obj->isKindOf(KINDOF_SCORE_CREATE) || obj->isKindOf(KINDOF_SCORE_DESTROY) || obj->isKindOf(KINDOF_MP_COUNT_FOR_VICTORY)))
		{

			// give any bonus to this object
			effectLogic( obj, TRUE, getPropagandaTowerBehaviorModuleData() );

			// record this element as the previous one found in the list
			prev = curr;

		}
		else
		{

			//
			// actual object wasn't found, remove this entry from our inside list so we don't
			// have to search through it again
			//
			if( prev )
				prev->next = curr->next;
			else
				m_insideList = curr->next;
			deleteInstance(curr);

		}

	}

	return UPDATE_SLEEP_NONE;

}

// ------------------------------------------------------------------------------------------------
/** The death callback */
// ------------------------------------------------------------------------------------------------
void PropagandaTowerBehavior::onDie( const DamageInfo *damageInfo )
{

	// remove any benefits from anybody in our area of influence
	removeAllInfluence();

}

///////////////////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

// ------------------------------------------------------------------------------------------------
/** Grant or remove effect to this object */
// ------------------------------------------------------------------------------------------------
Bool PropagandaTowerBehavior::hasEffectUpgrade() const
{
	return m_upgradeRequired && (m_upgradeRequired->getUpgradeType() == UPGRADE_TYPE_OBJECT ?
		getObject()->hasUpgrade(m_upgradeRequired) : getObject()->getControllingPlayer()->hasUpgradeComplete(m_upgradeRequired));
}

Bool PropagandaTowerBehavior::canAffect(Object *target) const
{
	const Object *self = getObject();
	const PropagandaTowerBehaviorModuleData *data = getPropagandaTowerBehaviorModuleData();
	if (!target || self->isEffectivelyDead() || self->testStatus(OBJECT_STATUS_SOLD) ||
		self->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || !AreaBonus::shareSpace(self, target) ||
		self->getControllingPlayer() == ThePlayerList->getNeutralPlayer() ||
		(target == self && !data->m_affectsSelf) || target->isKindOf(KINDOF_STRUCTURE))
	{
		return FALSE;
	}
	DisabledMaskType mask = MAKE_DISABLED_MASK(DISABLED_HELD);
	FLIP_DISABLEDMASK(mask);
	if (TEST_DISABLEDMASK_ANY(self->getDisabledFlags(), mask))
	{
		return FALSE;
	}
	PartitionFilterRelationship relationship(self, PartitionFilterRelationship::ALLOW_ALLIES);
	PartitionFilterSameMapStatus mapStatus(self);
	PartitionFilterAlive alive;
	const Object *origin = AreaBonus::location(self), *dest = AreaBonus::location(target);
	const Real dx = dest->getPosition()->x - origin->getPosition()->x;
	const Real dy = dest->getPosition()->y - origin->getPosition()->y;
	return relationship.allow(target) && static_cast<PartitionFilter &>(mapStatus).allow(target) &&
		static_cast<PartitionFilter &>(alive).allow(target) &&
		(AreaBonus::inTunnel(self, origin) || dx * dx + dy * dy <= sqr(data->m_scanRadius));
}

void PropagandaTowerBehavior::effectLogic( Object *obj, Bool giving,
																					 const PropagandaTowerBehaviorModuleData *modData )
{
	Bool effectUpgraded = hasEffectUpgrade();

	// if giving the effect
	if( giving )
	{
		if ( obj->hasAnyDamageWeapon() == TRUE )
		{
			obj->setWeaponBonusCondition(WEAPONBONUSCONDITION_ENTHUSIASTIC);


			if (effectUpgraded)
			{
				obj->setWeaponBonusCondition(WEAPONBONUSCONDITION_SUBLIMINAL);
			}

		}


		// grant health to this object as well
		BodyModuleInterface *body = obj->getBodyModule();
		if( body )
		{
			Real healthPercent;
			if(effectUpgraded)
				healthPercent = modData->m_upgradedAutoHealPercentPerSecond;
			else
				healthPercent = modData->m_autoHealPercentPerSecond;

			Real amount = healthPercent / LOGICFRAMES_PER_SECOND * body->getMaxHealth();

			// One source heals per frame; a departed source cannot block the next one.
			obj->attemptHealingFromSoleBenefactor( amount, getObject(), 0 );

		}

	}
	else
	{

		Bool enthusiastic = FALSE, subliminal = FALSE;
		for (size_t i = 0; i < propagandaSources.size(); ++i)
		{
			PropagandaTowerBehavior *source = propagandaSources[i];
			if (source != this && source->canAffect(obj))
			{
				enthusiastic = TRUE;
				subliminal = subliminal || source->hasEffectUpgrade();
			}
		}
		if (!enthusiastic)
		{
			obj->clearWeaponBonusCondition(WEAPONBONUSCONDITION_ENTHUSIASTIC);
		}
		if (!subliminal)
		{
			obj->clearWeaponBonusCondition(WEAPONBONUSCONDITION_SUBLIMINAL);
		}

	}

}

// ------------------------------------------------------------------------------------------------
/** Remove all influence from objects we've given bonuses to */
// ------------------------------------------------------------------------------------------------
void PropagandaTowerBehavior::removeAllInfluence()
{
	ObjectTracker *o;

	// go through all objects we've given bonuses to and remove them
	Object *obj;
	for( o = m_insideList; o; o = o->next )
	{

		obj = TheGameLogic->findObjectByID( o->objectID );
		if( obj )
			effectLogic( obj, FALSE, getPropagandaTowerBehaviorModuleData() );

	}

	// delete the list of objects under our influence
	while( m_insideList )
	{

		o = m_insideList->next;
		deleteInstance(m_insideList);
		m_insideList = o;

	}

}

// ------------------------------------------------------------------------------------------------
/** Do a scan */
// ------------------------------------------------------------------------------------------------
void PropagandaTowerBehavior::doScan()
{
	const PropagandaTowerBehaviorModuleData *modData = getPropagandaTowerBehaviorModuleData();
	Object *us = getObject();
	ObjectTracker *newInsideList = nullptr;

	// The act of scanning is when we play our effect
	Bool upgradePresent = FALSE;
	if( m_upgradeRequired )
	{

		// see if we have the upgrade
		switch( m_upgradeRequired->getUpgradeType() )
		{

			// ------------------------------------------------------------------------------------------
			case UPGRADE_TYPE_PLAYER:
			{
				Player *player = us->getControllingPlayer();

				upgradePresent = player->hasUpgradeComplete( m_upgradeRequired );
				break;

			}

			// ------------------------------------------------------------------------------------------
			case UPGRADE_TYPE_OBJECT:
			{

				upgradePresent = us->hasUpgrade( m_upgradeRequired );
				break;

			}

			// ------------------------------------------------------------------------------------------
			default:
			{

				DEBUG_CRASH(( "PropagandaTowerBehavior::doScan - Unknown upgrade type '%d'",
											m_upgradeRequired->getUpgradeType() ));
				break;

			}

		}

	}


  Bool doFX = TRUE;
    // if it is us, or if it is he and we do see him
  Object *overlord = us->getContainedBy();
  if ( overlord )
  {
	  if ( us->getControllingPlayer() != rts::getObservedOrLocalPlayer() )// dealing with someone else's tower
    {
      if ( overlord->testStatus( OBJECT_STATUS_STEALTHED ) && !overlord->testStatus( OBJECT_STATUS_DETECTED ) )
        doFX = FALSE;// so they don't give up their position

    }

    // Sorry, this is a lot of hard coded mishmash, but it must be done... ship it!
    // Propaganda towers (proper) never get contained, so they don't care about this code
    // The PropTowers that ride on the backs of overlord tanks want to suppress their fx if the overlord is stealthed to the local player
    // The PropTowers that ride on the bellies of Helixes also suppress their fx when hiding stealthed (never happens?)
    // The PropTowers must do nothing, scanning-or-FX-wise when they are inside something... there are two cases
    //   1) When the prop tower is on an Overlord that is in a helicopter (likely a Helix II)
    //   2) When the prop tower is the EmperorTank, which is in a helicopter (likely a Helix II).

    if ( us->isKindOf( KINDOF_VEHICLE ) && !us->isKindOf( KINDOF_PORTABLE_STRUCTURE ) )//craptacular!
      // oh my dear Lord... I am not a propaganda tower, I am an emperorTank! that means the overlord is a helix or something!
      return; // proptowers that are riding IN things cannot do their scan!

    //okay this is wacky, but this proptower may be on an overlord thank that is riding in a helix... oy!
    Object *helix = overlord->getContainedBy();
    if ( helix )
      return; // proptowers that are riding ON things that are in-turn riding IN things cannot do their scan!

  }

	if ( us->getControllingPlayer() != rts::getObservedOrLocalPlayer() )// dealing with someone else's tower
	{
		if ( us->testStatus( OBJECT_STATUS_STEALTHED ) && !us->testStatus( OBJECT_STATUS_DETECTED ) )
		{
			doFX = FALSE;// Certainly don't play if we ourselves are stealthed.
		}
	}

  if ( doFX && TheGameLogic->getFrame() - m_lastScanFrame >= modData->m_scanDelayInFrames )
  {
	  m_lastScanFrame = TheGameLogic->getFrame();
    // play the right pulse
	  if( upgradePresent == TRUE )
		  FXList::doFXObj( modData->m_upgradedPulseFX, us );
	  else
		  FXList::doFXObj( modData->m_pulseFX, us );
  }

	// setup scan filters
	PartitionFilterRelationship relationship( us, PartitionFilterRelationship::ALLOW_ALLIES );
	PartitionFilterAlive filterAlive;
	PartitionFilterSameMapStatus filterMapStatus(us);
	PartitionFilterAcceptByKindOf filterOutBuildings(KINDOFMASK_NONE, MAKE_KINDOF_MASK(KINDOF_STRUCTURE));
	std::map<ObjectID, ObjectTracker *> previous;
	for (ObjectTracker *entry = m_insideList; entry; entry = entry->next)
	{
		previous[entry->objectID] = entry;
	}
	AreaBonus::forEachInRange(us, modData->m_scanRadius, FROM_CENTER_2D, [&](Object *obj)
	{
		if ((obj == us && !modData->m_affectsSelf) || !relationship.allow(obj) ||
			!static_cast<PartitionFilter &>(filterAlive).allow(obj) || !static_cast<PartitionFilter &>(filterMapStatus).allow(obj) ||
			!static_cast<PartitionFilter &>(filterOutBuildings).allow(obj))
			return;
		std::map<ObjectID, ObjectTracker *>::iterator old = previous.find(obj->getID());
		ObjectTracker *entry;
		if (old != previous.end())
		{
			entry = old->second;
			previous.erase(old);
		}
		else
		{
			entry = newInstance(ObjectTracker);
			entry->objectID = obj->getID();
		}
		entry->next = newInsideList;
		newInsideList = entry;
	});
	for (std::map<ObjectID, ObjectTracker *>::iterator old = previous.begin(); old != previous.end(); ++old)
	{
		Object *obj = TheGameLogic->findObjectByID(old->first);
		if (obj)
		{
			effectLogic(obj, FALSE, modData);
		}
		deleteInstance(old->second);
	}

	// set the new inside list to the one we're recording
	m_insideList = newInsideList;

}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void PropagandaTowerBehavior::crc( Xfer *xfer )
{

	// extend base class
	UpdateModule::crc( xfer );

}

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
// ------------------------------------------------------------------------------------------------
void PropagandaTowerBehavior::xfer( Xfer *xfer )
{

	// version
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// extend base class
	UpdateModule::xfer( xfer );

	// last scan frame
	xfer->xferUnsignedInt( &m_lastScanFrame );

	// inside list tracking
	ObjectTracker *trackerEntry;
	UnsignedShort insideCount = 0;
	for( trackerEntry = m_insideList; trackerEntry; trackerEntry = trackerEntry->next )
		insideCount++;
	xfer->xferUnsignedShort( &insideCount );
	if( xfer->getXferMode() == XFER_SAVE )
	{

		// write all entries
		for( trackerEntry = m_insideList; trackerEntry; trackerEntry = trackerEntry->next )
		{

			// object id
			xfer->xferObjectID( &trackerEntry->objectID );

		}

	}
	else
	{

		// sanity
		if( m_insideList != nullptr )
		{

			DEBUG_CRASH(( "PropagandaTowerBehavior::xfer - m_insideList should be empty but is not" ));
			throw SC_INVALID_DATA;

		}

		// read all entries
		for( UnsignedShort i = 0; i < insideCount; ++i )
		{

			// allocate new tracker entry and tie to list
			trackerEntry = newInstance(ObjectTracker);
			trackerEntry->next = m_insideList;
			m_insideList = trackerEntry;

			// read object id
			xfer->xferObjectID( &trackerEntry->objectID );

		}

	}

}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void PropagandaTowerBehavior::loadPostProcess()
{

	// extend base class
	UpdateModule::loadPostProcess();

}
