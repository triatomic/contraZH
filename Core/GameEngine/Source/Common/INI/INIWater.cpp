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

// FILE: INIWater.cpp /////////////////////////////////////////////////////////////////////////////
// Author: Colin Day, December 2001
// Desc:   Water settings
///////////////////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#define DEFINE_TIME_OF_DAY_NAMES

#include "Common/INI.h"
#include "Common/GameType.h"

#include "GameClient/TerrainVisual.h"
#include "GameClient/Water.h"

///////////////////////////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS ///////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

//-------------------------------------------------------------------------------------------------
/** Water setting, note that this does not support override situations.  As the water
	* system becomes more complex we may want to change this */
//-------------------------------------------------------------------------------------------------
void INI::parseWaterSettingDefinition( INI* ini )
{
	AsciiString name;
	WaterSetting *waterSetting = nullptr;

	// read the name
	const char* token = ini->getNextToken();

	name.set( token );

	// get the water setting we want to load based on name
	const char *const *timeOfDayName = TimeOfDayNames;
	Int timeOfDayIndex = 0;  // TIME_OF_DAY_INVALID
	while( timeOfDayName && *timeOfDayName )
	{

		if( stricmp( *timeOfDayName, name.str() ) == 0 )
		{

			waterSetting = &WaterSettings[ timeOfDayIndex ];
			break;

		}

		// next name
		timeOfDayName++;
		timeOfDayIndex++;

	}

	// check for no time of day match
	if( waterSetting == nullptr )
		throw INI_INVALID_DATA;

	// parse the data
	ini->initFromINI( waterSetting, waterSetting->getFieldParse() );

}

// The setting reloadWaterINI is filling, or null outside a reload.
static WaterTransparencySetting *ReloadTarget = nullptr;

//-------------------------------------------------------------------------------------------------
// Bytes a key's parser stores, or 0 for a string or a retired key.
static size_t plainFieldSize( INIFieldParseProc parse )
{
	if (parse == INI::parseReal)
	{
		return sizeof(Real);
	}
	if (parse == INI::parseBool)
	{
		return sizeof(Bool);
	}
	if (parse == INI::parseInt)
	{
		return sizeof(Int);
	}
	if (parse == INI::parseRGBColor)
	{
		return sizeof(RGBColor);
	}
	return 0;
}

//-------------------------------------------------------------------------------------------------
static Bool sameField( const FieldParse &field, const WaterTransparencySetting *a, const WaterTransparencySetting *b )
{
	const char *storeA = (const char*)a + field.offset;
	const char *storeB = (const char*)b + field.offset;
	if (field.parse == INI::parseAsciiString)
	{
		return *(const AsciiString*)storeA == *(const AsciiString*)storeB;
	}
	return memcmp(storeA, storeB, plainFieldSize(field.parse)) == 0;
}

//-------------------------------------------------------------------------------------------------
static void copyField( const FieldParse &field, WaterTransparencySetting *to, const WaterTransparencySetting *from )
{
	char *storeTo = (char*)to + field.offset;
	const char *storeFrom = (const char*)from + field.offset;
	if (field.parse == INI::parseAsciiString)
	{
		*(AsciiString*)storeTo = *(const AsciiString*)storeFrom;
		return;
	}
	memcpy(storeTo, storeFrom, plainFieldSize(field.parse));
}

//-------------------------------------------------------------------------------------------------
void reloadWaterINI( const AsciiString& filename )
{
	WaterTransparencySetting *base = (WaterTransparencySetting*) (TheWaterTransparency.getNonOverloadedPointer());
	if (base == nullptr)
	{
		return;
	}

	// A key the map never set still holds the old Water.ini value, and only those keys follow the file.
	const FieldParse *fields = base->getFieldParse();
	const FieldParse *field;
	WaterTransparencySetting *setting;
	std::vector<Bool> follows;
	for (setting = (WaterTransparencySetting*) (base->friend_getNextOverride()); setting != nullptr; setting = (WaterTransparencySetting*) (setting->friend_getNextOverride()))
	{
		for (field = fields; field->token != nullptr; ++field)
		{
			follows.push_back(sameField(*field, setting, base));
		}
	}

	Bool failed = FALSE;
	ReloadTarget = base;
	try
	{
		INI ini;
		ini.load( filename, INI_LOAD_MULTIFILE, nullptr );
	}
	catch (...)
	{
		failed = TRUE;
	}
	ReloadTarget = nullptr;

	// A file that stopped at an error still changed the keys above it.
	size_t next = 0;
	for (setting = (WaterTransparencySetting*) (base->friend_getNextOverride()); setting != nullptr; setting = (WaterTransparencySetting*) (setting->friend_getNextOverride()))
	{
		for (field = fields; field->token != nullptr; ++field)
		{
			if (follows[next++])
			{
				copyField(*field, setting, base);
			}
		}
	}

	if (failed)
	{
		throw INI_INVALID_DATA;
	}
}

//-------------------------------------------------------------------------------------------------
void INI::parseWaterTransparencyDefinition( INI *ini )
{
	if (ReloadTarget != nullptr && ini->getLoadType() == INI_LOAD_MULTIFILE)
	{
		ini->initFromINI( ReloadTarget, ReloadTarget->getFieldParse() );
		return;
	}

	if (TheWaterTransparency == nullptr) {
		TheWaterTransparency = newInstance(WaterTransparencySetting);
	} else if (ini->getLoadType() == INI_LOAD_CREATE_OVERRIDES) {
		WaterTransparencySetting* wt = (WaterTransparencySetting*) (TheWaterTransparency.getNonOverloadedPointer());
		WaterTransparencySetting* wtOverride = newInstance(WaterTransparencySetting);
		*wtOverride = *wt;

		// Mark that it is an override.
		wtOverride->markAsOverride();

		wt->friend_getFinalOverride()->setNextOverride(wtOverride);
	} else {
		throw INI_INVALID_DATA;
	}

	WaterTransparencySetting* waterTrans = (WaterTransparencySetting*) (TheWaterTransparency.getNonOverloadedPointer());
	waterTrans = (WaterTransparencySetting*) (waterTrans->friend_getFinalOverride());
	// parse the data
	ini->initFromINI( waterTrans, TheWaterTransparency->getFieldParse() );

	// If we overrode any skybox textures, then call the W3D Water stuff.
	if (ini->getLoadType() == INI_LOAD_CREATE_OVERRIDES) {
		// Check to see if we overrode any skybox textures.
		// If we did, then we need to replace them in the model.
		// Copy/Paste monkeys PLEASE TAKE NOTE. This technique only works for the skybox because we
		// know that there will never be more than one sky box. If you were to use this technique for
		// technicals, for instance, it would make all technicals in the level have the same new
		// texture.

		const WaterTransparencySetting* wtOriginal = TheWaterTransparency.getNonOverloadedPointer();
		OVERRIDE<WaterTransparencySetting> wtOverride = TheWaterTransparency;

		if (wtOriginal == wtOverride)
			return;

		const AsciiString *oldTextures[5],*newTextures[5];

		//Copy current texture names into arrays
		oldTextures[0]=&wtOriginal->m_skyboxTextureN;
		newTextures[0]=&wtOverride->m_skyboxTextureN;
		oldTextures[1]=&wtOriginal->m_skyboxTextureE;
		newTextures[1]=&wtOverride->m_skyboxTextureE;
		oldTextures[2]=&wtOriginal->m_skyboxTextureS;
		newTextures[2]=&wtOverride->m_skyboxTextureS;
		oldTextures[3]=&wtOriginal->m_skyboxTextureW;
		newTextures[3]=&wtOverride->m_skyboxTextureW;
		oldTextures[4]=&wtOriginal->m_skyboxTextureT;
		newTextures[4]=&wtOverride->m_skyboxTextureT;

		// Adriane [Deathscythe] -- Worldbuilder dont have this shit
		if(TheTerrainVisual)
			TheTerrainVisual->replaceSkyboxTextures(oldTextures, newTextures);
	}
}


