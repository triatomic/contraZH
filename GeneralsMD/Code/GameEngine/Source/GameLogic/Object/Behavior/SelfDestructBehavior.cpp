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

// FILE: SelfDestructBehavior.cpp
// Desc: Drains the object's health while toggled on, until the object dies.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/NameKeyGenerator.h"
#include "Common/Xfer.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/SelfDestructBehavior.h"

//-------------------------------------------------------------------------------------------------
SelfDestructBehaviorModuleData::SelfDestructBehaviorModuleData()
{
	m_healthPercentToDrainPerSecond = 0.0f;
}

//-------------------------------------------------------------------------------------------------
/*static*/ void SelfDestructBehaviorModuleData::buildFieldParse( MultiIniFieldParse &p )
{
	UpdateModuleData::buildFieldParse( p );

	static const FieldParse dataFieldParse[] =
	{
		{ "HealthPercentToDrainPerSecond", INI::parsePercentToReal, nullptr, offsetof( SelfDestructBehaviorModuleData, m_healthPercentToDrainPerSecond ) },
		{ nullptr, nullptr, nullptr, 0 }
	};

	p.add( dataFieldParse );
}

//-------------------------------------------------------------------------------------------------
SelfDestructBehavior::SelfDestructBehavior( Thing *thing, const ModuleData *moduleData )
	: UpdateModule( thing, moduleData )
{
	m_active = FALSE;

	setWakeFrame( getObject(), UPDATE_SLEEP_FOREVER );
}

//-------------------------------------------------------------------------------------------------
SelfDestructBehavior::~SelfDestructBehavior()
{
}

//-------------------------------------------------------------------------------------------------
/*static*/ SelfDestructBehavior *SelfDestructBehavior::find( const Object *obj )
{
	static NameKeyType key = NAMEKEY( "SelfDestructBehavior" );
	return (SelfDestructBehavior *)obj->findUpdateModule( key );
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime SelfDestructBehavior::update()
{
	// A sale pays out only at its end, so the drain must not kill the object first.
	if( !m_active || getObject()->testStatus( OBJECT_STATUS_SOLD ) )
	{
		return UPDATE_SLEEP_FOREVER;
	}

	Object *us = getObject();

	DamageInfo damageInfo;
	damageInfo.in.m_amount = us->getBodyModule()->getMaxHealth() * getSelfDestructBehaviorModuleData()->m_healthPercentToDrainPerSecond / LOGICFRAMES_PER_SECOND;
	damageInfo.in.m_sourceID = us->getID();
	damageInfo.in.m_damageType = DAMAGE_PENALTY;
	damageInfo.in.m_deathType = DEATH_NORMAL;
	us->attemptDamage( &damageInfo );

	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void SelfDestructBehavior::setActive( Bool active )
{
	if( m_active == active )
	{
		return;
	}

	m_active = active;
	setWakeFrame( getObject(), active ? UPDATE_SLEEP_NONE : UPDATE_SLEEP_FOREVER );
}

//-------------------------------------------------------------------------------------------------
void SelfDestructBehavior::crc( Xfer *xfer )
{
	UpdateModule::crc( xfer );
}

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
// ------------------------------------------------------------------------------------------------
void SelfDestructBehavior::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	UpdateModule::xfer( xfer );

	xfer->xferBool( &m_active );
}

//-------------------------------------------------------------------------------------------------
void SelfDestructBehavior::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}
