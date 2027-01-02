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

// FILE: BuffUpdate.cpp /////////////////////////////////////////////////
//-----------------------------------------------------------------------------
//
//                       Electronic Arts Pacific.
//
//                       Confidential Information
//                Copyright (C) 2002-2003 - All Rights Reserved
//
//-----------------------------------------------------------------------------
//
//	created:	Oct 25
//
//	Filename: 	BuffUpdate.cpp
//
//	author:		Andi W
//
//	purpose:	apply a buff/debuff effect to units in an area
//
//-----------------------------------------------------------------------------
///////////////////////////////////////////////////////////////////////////////

//-----------------------------------------------------------------------------
// SYSTEM INCLUDES ////////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
// USER INCLUDES //////////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------
#include "PreRTS.h"	// This must go first in EVERY cpp file int the GameEngine

#include "GameLogic/Module/BuffUpdate.h"
#include "GameLogic/BuffSystem.h"
#include "GameLogic/Object.h"
#include "GameLogic/AreaBonus.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/Module/ContainModule.h"

//-----------------------------------------------------------------------------
BuffUpdateModuleData::BuffUpdateModuleData()
{
	m_requiredAffectKindOf.clear();
	m_forbiddenAffectKindOf.clear();
	m_targetsMask = WEAPON_AFFECTS_ALLIES;
	m_isAffectAirborne = true;
	m_requiresAllKindOfs = FALSE;
	m_buffDuration = 0;
	m_buffDelay = 0;
	m_initialDelay = 0;
	m_buffRange = 0;
	m_buffTemplateName.clear();
}

//-----------------------------------------------------------------------------
void BuffUpdateModuleData::buildFieldParse(MultiIniFieldParse& p)
{
  UpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "RequiredAffectKindOf",		KindOfMaskType::parseFromINI,		NULL, offsetof( BuffUpdateModuleData, m_requiredAffectKindOf ) },
		{ "RequiresAllKindOfs", INI::parseBool, NULL, offsetof(BuffUpdateModuleData, m_requiresAllKindOfs) },
		{ "ForbiddenAffectKindOf",	KindOfMaskType::parseFromINI,		NULL, offsetof( BuffUpdateModuleData, m_forbiddenAffectKindOf ) },
		{ "AffectsTargets", INI::parseBitString32,	TheWeaponAffectsMaskNames, offsetof(BuffUpdateModuleData, m_targetsMask) },
		{ "AffectAirborne", INI::parseBool, NULL, offsetof(BuffUpdateModuleData, m_isAffectAirborne) },
		{ "BuffDuration",					INI::parseDurationUnsignedInt,	NULL, offsetof( BuffUpdateModuleData, m_buffDuration) },
		{ "BuffDelay",							INI::parseDurationUnsignedInt,	NULL, offsetof( BuffUpdateModuleData, m_buffDelay) },
		{ "InitialDelay",						INI::parseDurationUnsignedInt,	nullptr, offsetof( BuffUpdateModuleData, m_initialDelay) },
		{ "BuffRange",							INI::parseReal,									NULL, offsetof( BuffUpdateModuleData, m_buffRange) },
		{ "BuffTemplateName",			INI::parseAsciiString,	NULL, offsetof( BuffUpdateModuleData, m_buffTemplateName) },
		{ nullptr, nullptr, nullptr, 0 }
	};
  p.add(dataFieldParse);
}

//-----------------------------------------------------------------------------
// PUBLIC FUNCTIONS ///////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------
BuffUpdate::BuffUpdate( Thing *thing, const ModuleData* moduleData ) : UpdateModule( thing, moduleData )
{
	const UnsignedInt initialDelay = getBuffUpdateModuleData()->m_initialDelay;
	setWakeFrame(getObject(), initialDelay > 0 ? UPDATE_SLEEP(initialDelay) : UPDATE_SLEEP_NONE);
}
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
BuffUpdate::~BuffUpdate( void )
{

}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
UpdateSleepTime BuffUpdate::update( void )
{
	DEBUG_LOG(("BuffUpdate::update 0"));

	const BuffUpdateModuleData * data = getBuffUpdateModuleData();
	const BuffTemplate* buffTemp = TheBuffTemplateStore->findBuffTemplate(data->m_buffTemplateName);

	if (!buffTemp) {
		DEBUG_LOG(("BuffUpdate::update -- Could not find BuffTemplate '%s'", data->m_buffTemplateName.str()));
		return UPDATE_SLEEP_FOREVER;
	}

	Object *me = getObject();

	Int targetFlags = 0;
	if (data->m_targetsMask & WEAPON_AFFECTS_ALLIES) targetFlags |= PartitionFilterRelationship::ALLOW_ALLIES;
	if (data->m_targetsMask & WEAPON_AFFECTS_ENEMIES) targetFlags |= PartitionFilterRelationship::ALLOW_ENEMIES;
	if (data->m_targetsMask & WEAPON_AFFECTS_NEUTRALS) targetFlags |= PartitionFilterRelationship::ALLOW_NEUTRAL;

	PartitionFilterRelationship relationship(me, targetFlags);
	PartitionFilterSameMapStatus filterMapStatus(me);
	PartitionFilterAlive filterAlive;

	AreaBonus::forEachInRange(me, data->m_buffRange, FROM_CENTER_2D, [&](Object *currentObj)
	{
		if (!relationship.allow(currentObj) || !static_cast<PartitionFilter &>(filterMapStatus).allow(currentObj) ||
			!static_cast<PartitionFilter &>(filterAlive).allow(currentObj))
			return;
		const Bool match = data->m_requiresAllKindOfs
			? currentObj->isKindOfMulti(data->m_requiredAffectKindOf, data->m_forbiddenAffectKindOf)
			: currentObj->isAnyKindOf(data->m_requiredAffectKindOf) && !currentObj->isAnyKindOf(data->m_forbiddenAffectKindOf);
		if (match && (data->m_isAffectAirborne || !AreaBonus::location(currentObj)->isAirborneTarget()))
			currentObj->applyBuff(buffTemp, data->m_buffDuration, me);
	});

	return UPDATE_SLEEP(data->m_buffDelay); // Only need an internal timer if there are external hooks for wakning us up, or a second thing we can do
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void BuffUpdate::crc( Xfer *xfer )
{

	// extend base class
	UpdateModule::crc( xfer );

}  // end crc

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
// ------------------------------------------------------------------------------------------------
void BuffUpdate::xfer( Xfer *xfer )
{

	// version
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// extend base class
	UpdateModule::xfer( xfer );

}  // end xfer

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void BuffUpdate::loadPostProcess( void )
{

	// extend base class
	UpdateModule::loadPostProcess();

}  // end loadPostProcess
