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

// FILE: BuffUpgrade.cpp /////////////////////////////////////////////////////////////////////////////
// Desc:	 UpgradeModule that puts a buff on its object
///////////////////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameLogic/Module/BuffUpgrade.h"

#include "GameLogic/BuffSystem.h"
#include "GameLogic/Object.h"

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
BuffUpgradeModuleData::BuffUpgradeModuleData()
{
	m_buffDuration = 0;
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void BuffUpgradeModuleData::buildFieldParse(MultiIniFieldParse& p)
{
  UpgradeModuleData::buildFieldParse(p);

	static const FieldParse dataFieldParse[] =
	{
		{ "BuffTemplateName",	INI::parseAsciiString,					nullptr, offsetof( BuffUpgradeModuleData, m_buffTemplateName ) },
		{ "BuffDuration",			INI::parseDurationUnsignedInt,	nullptr, offsetof( BuffUpgradeModuleData, m_buffDuration ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
  p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
BuffUpgrade::BuffUpgrade( Thing *thing, const ModuleData* moduleData ) : UpgradeModule( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
BuffUpgrade::~BuffUpgrade()
{
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void BuffUpgrade::upgradeImplementation()
{
	const BuffUpgradeModuleData *data = getBuffUpgradeModuleData();

	const BuffTemplate *buff = TheBuffTemplateStore->findBuffTemplate( data->m_buffTemplateName );
	if( buff == nullptr )
	{
		DEBUG_CRASH( ("BuffUpgrade on '%s': unknown BuffTemplate '%s'", getObject()->getTemplate()->getName().str(), data->m_buffTemplateName.str()) );
		return;
	}

	getObject()->applyBuff( buff, data->m_buffDuration > 0 ? data->m_buffDuration : FOREVER, getObject() );
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void BuffUpgrade::crc( Xfer *xfer )
{

	// extend base class
	UpgradeModule::crc( xfer );

}

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
// ------------------------------------------------------------------------------------------------
void BuffUpgrade::xfer( Xfer *xfer )
{

	// version
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// extend base class
	UpgradeModule::xfer( xfer );

}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void BuffUpgrade::loadPostProcess()
{

	// extend base class
	UpgradeModule::loadPostProcess();

}
