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

// FILE: DamageFX.cpp ///////////////////////////////////////////////////////////////////////////////
// Author: Steven Johnson, November 2001
// Desc:   DamageFX descriptions
///////////////////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/INI.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/DamageFX.h"
#include "Common/GameAudio.h"

#include "GameClient/FXList.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameClient/GameClient.h"
#include "GameClient/InGameUI.h"

///////////////////////////////////////////////////////////////////////////////////////////////////
// PUBLIC DATA ////////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

DamageFXStore *TheDamageFXStore = nullptr;					///< the DamageFX store definition

///////////////////////////////////////////////////////////////////////////////////////////////////
// PRIVATE DATA ///////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

///////////////////////////////////////////////////////////////////////////////////////////////////
// PRIVATE CLASSES ///////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

///////////////////////////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS ///////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

//-------------------------------------------------------------------------------------------------
DamageFX::DamageFX()
{
	// not necessary.
	//clear();
}

//-------------------------------------------------------------------------------------------------
void DamageFX::clear()
{
	for (Int dt = 0; dt < DFX_COUNT; ++dt)
	{
		for (Int v = LEVEL_FIRST; v <= LEVEL_LAST; ++v)
		{
			m_dfx[dt][v].clear();
		}
	}
}

//-------------------------------------------------------------------------------------------------
DamageFX::DFX DamageFX::getDFX(DamageType t, const Object* source, ObjectStatusTypes status) const
{
	const VeterancyLevel level = source ? source->getVeterancyLevel() : LEVEL_REGULAR;
	DFX dfx = m_dfx[t][level];

	if (t == DAMAGE_STATUS)
	{
		const DFX& own = m_dfx[DAMAGE_NUM_TYPES + status][level];
		if (own.m_hasAmountForMajorFX)
		{
			dfx.m_amountForMajorFX = own.m_amountForMajorFX;
		}
		if (own.m_hasMajorDamageFXList)
		{
			dfx.m_majorDamageFXList = own.m_majorDamageFXList;
		}
		if (own.m_hasMinorDamageFXList)
		{
			dfx.m_minorDamageFXList = own.m_minorDamageFXList;
		}
		if (own.m_hasDamageFXThrottleTime)
		{
			dfx.m_damageFXThrottleTime = own.m_damageFXThrottleTime;
		}
	}

	return dfx;
}

//-------------------------------------------------------------------------------------------------
ObjectStatusTypes DamageFX::getStatusWithOwnFX(DamageType t, const Object* source, ObjectStatusTypes status) const
{
	if (t != DAMAGE_STATUS)
	{
		return OBJECT_STATUS_NONE;
	}

	const DFX& own = m_dfx[DAMAGE_NUM_TYPES + status][source ? source->getVeterancyLevel() : LEVEL_REGULAR];
	const Bool hasOwn = own.m_hasAmountForMajorFX || own.m_hasMajorDamageFXList || own.m_hasMinorDamageFXList || own.m_hasDamageFXThrottleTime;
	return hasOwn ? status : OBJECT_STATUS_NONE;
}

//-------------------------------------------------------------------------------------------------
UnsignedInt DamageFX::getDamageFXThrottleTime(DamageType t, const Object* source, ObjectStatusTypes status) const
{
	return getDFX(t, source, status).m_damageFXThrottleTime;
}

//-------------------------------------------------------------------------------------------------
void DamageFX::doDamageFX(DamageType t, Real damageAmount, const Object* source, const Object* victim, ObjectStatusTypes status) const
{
	ConstFXListPtr fx = getDamageFXList(t, damageAmount, source, status);
	// since the victim is receiving the damage, it's the "primary" object.
	// the source is the "secondary" object -- unused by most fx, but could be
	// useful in some cases.
	FXList::doFXObj(fx, victim, source);
}

//-------------------------------------------------------------------------------------------------
ConstFXListPtr DamageFX::getDamageFXList(DamageType t, Real damageAmount, const Object* source, ObjectStatusTypes status) const
{
	/*
		if damage is zero, never do damage fx. this is by design, since "zero" damage can happen
		with some special weapons, like the battleship, which is a "faux" weapon that never does damage.
		if you really need to change this for some reason, consider carefully... (srj)
	*/
	if (damageAmount == 0.0f)
		return nullptr;

	const DFX dfx = getDFX(t, source, status);
	ConstFXListPtr fx =
		damageAmount >= dfx.m_amountForMajorFX ?
		dfx.m_majorDamageFXList :
		dfx.m_minorDamageFXList;

	return fx;
}

//-------------------------------------------------------------------------------------------------
const FieldParse* DamageFX::getFieldParse() const
{
	static const FieldParse myFieldParse[] =
	{
		{ "AmountForMajorFX",						parseAmount,			nullptr, 0 },
		{ "MajorFX",										parseMajorFXList,	nullptr, 0 },
		{ "MinorFX",										parseMinorFXList,	nullptr, 0 },
		{ "ThrottleTime",								parseTime,				nullptr, 0 },
		{ "VeterancyAmountForMajorFX",	parseAmount,			TheVeterancyNames, 0 },
		{ "VeterancyMajorFX",						parseMajorFXList,	TheVeterancyNames, 0 },
		{ "VeterancyMinorFX",						parseMinorFXList,	TheVeterancyNames, 0 },
		{ "VeterancyThrottleTime",			parseTime,				TheVeterancyNames, 0 },
		{ nullptr, nullptr, nullptr,0 }
	};
	return myFieldParse;
}

//-------------------------------------------------------------------------------------------Static
static void parseCommonStuff(
	INI* ini,
	ConstCharPtrArray names,
	VeterancyLevel& vetFirst,
	VeterancyLevel& vetLast,
	Int& damageFirst,
	Int& damageLast
)
{
	if (names)
	{
		vetFirst = (VeterancyLevel)INI::scanIndexList(ini->getNextToken(), names);
		vetLast = vetFirst;
	}
	else
	{
		vetFirst = LEVEL_FIRST;
		vetLast = LEVEL_LAST;
	}

	const char* damageName = ini->getNextToken();
	if (stricmp(damageName, "Default") == 0)
	{
		damageFirst = 0;
		damageLast = DAMAGE_NUM_TYPES - 1;
	}
	else if (strnicmp(damageName, "STATUS_", 7) == 0)
	{
		// The rider statuses already start with STATUS_, so look for the full name first.
		Int status = ObjectStatusMaskType::getSingleBitFromName(damageName);
		if (status < 0)
		{
			status = INI::scanIndexList(damageName + 7, ObjectStatusMaskType::getBitNames());
		}
		damageFirst = DAMAGE_NUM_TYPES + status;
		damageLast = damageFirst;
	}
	else
	{
		damageFirst = INI::scanIndexList(damageName, DamageTypeFlags::getBitNames());
		damageLast = damageFirst;
	}
}

//-------------------------------------------------------------------------------------------Static
/*static*/ void DamageFX::parseAmount( INI* ini, void* instance, void* /*store*/, const void* userData )
{
	DamageFX* self = (DamageFX*)instance;
	ConstCharPtrArray names = (ConstCharPtrArray)userData;

	VeterancyLevel vetFirst, vetLast;
	Int damageFirst, damageLast;
	parseCommonStuff(ini, names, vetFirst, vetLast, damageFirst, damageLast);

	Real amt = INI::scanReal(ini->getNextToken());

	for (Int dt = damageFirst; dt <= damageLast; ++dt)
	{
		for (Int v = vetFirst; v <= vetLast; ++v)
		{
			self->m_dfx[dt][v].m_amountForMajorFX = amt;
			self->m_dfx[dt][v].m_hasAmountForMajorFX = TRUE;
		}
	}
}

//-------------------------------------------------------------------------------------------Static
/*static*/ void DamageFX::parseMajorFXList( INI* ini, void* instance, void* /*store*/, const void* userData )
{
	DamageFX* self = (DamageFX*)instance;
	ConstCharPtrArray names = (ConstCharPtrArray)userData;

	VeterancyLevel vetFirst, vetLast;
	Int damageFirst, damageLast;
	parseCommonStuff(ini, names, vetFirst, vetLast, damageFirst, damageLast);

	ConstFXListPtr fx;
	INI::parseFXList(ini, nullptr, &fx, nullptr);

	for (Int dt = damageFirst; dt <= damageLast; ++dt)
	{
		for (Int v = vetFirst; v <= vetLast; ++v)
		{
			self->m_dfx[dt][v].m_majorDamageFXList = fx;
			self->m_dfx[dt][v].m_hasMajorDamageFXList = TRUE;
		}
	}
}

//-------------------------------------------------------------------------------------------Static
/*static*/ void DamageFX::parseMinorFXList( INI* ini, void* instance, void* /*store*/, const void* userData )
{
	DamageFX* self = (DamageFX*)instance;
	ConstCharPtrArray names = (ConstCharPtrArray)userData;

	VeterancyLevel vetFirst, vetLast;
	Int damageFirst, damageLast;
	parseCommonStuff(ini, names, vetFirst, vetLast, damageFirst, damageLast);

	ConstFXListPtr fx;
	INI::parseFXList(ini, nullptr, &fx, nullptr);

	for (Int dt = damageFirst; dt <= damageLast; ++dt)
	{
		for (Int v = vetFirst; v <= vetLast; ++v)
		{
			self->m_dfx[dt][v].m_minorDamageFXList = fx;
			self->m_dfx[dt][v].m_hasMinorDamageFXList = TRUE;
		}
	}
}

//-------------------------------------------------------------------------------------------Static
/*static*/ void DamageFX::parseTime( INI* ini, void* instance, void* /*store*/, const void* userData )
{
	DamageFX* self = (DamageFX*)instance;
	ConstCharPtrArray names = (ConstCharPtrArray)userData;

	VeterancyLevel vetFirst, vetLast;
	Int damageFirst, damageLast;
	parseCommonStuff(ini, names, vetFirst, vetLast, damageFirst, damageLast);

	UnsignedInt t;
	INI::parseDurationUnsignedInt(ini, nullptr, &t, nullptr);

	for (Int dt = damageFirst; dt <= damageLast; ++dt)
	{
		for (Int v = vetFirst; v <= vetLast; ++v)
		{
			self->m_dfx[dt][v].m_damageFXThrottleTime = t;
			self->m_dfx[dt][v].m_hasDamageFXThrottleTime = TRUE;
		}
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
DamageFXStore::DamageFXStore()
{
	m_dfxmap.clear();
}

//-------------------------------------------------------------------------------------------------
DamageFXStore::~DamageFXStore()
{
	m_dfxmap.clear();
}

//-------------------------------------------------------------------------------------------------
const DamageFX *DamageFXStore::findDamageFX(NameKeyType namekey) const
{
	DamageFXMap::const_iterator it = m_dfxmap.find(namekey);
	if (it == m_dfxmap.end())
	{
		return nullptr;
	}
	else
	{
		return &(*it).second;
	}
}

//-------------------------------------------------------------------------------------------------
const DamageFX *DamageFXStore::findDamageFX(const AsciiString& name) const
{
	return findDamageFX(TheNameKeyGenerator->nameToKey(name));
}

//-------------------------------------------------------------------------------------------------
const DamageFX *DamageFXStore::findDamageFX(const char* name) const
{
	return findDamageFX(TheNameKeyGenerator->nameToKey(name));
}

//-------------------------------------------------------------------------------------------------
void DamageFXStore::init()
{
}

//-------------------------------------------------------------------------------------------------
void DamageFXStore::reset()
{
}

//-------------------------------------------------------------------------------------------------
void DamageFXStore::update()
{
}

//-------------------------------------------------------------------------------------------------
/*static */ void DamageFXStore::parseDamageFXDefinition(INI* ini)
{

	const char *c = ini->getNextToken();
	NameKeyType key = TheNameKeyGenerator->nameToKey(c);
	DamageFX& dfx = TheDamageFXStore->m_dfxmap[key];
	dfx.clear();
	ini->initFromINI(&dfx, dfx.getFieldParse());
}

//-------------------------------------------------------------------------------------------------
/*static */ void DamageFXStore::parseDamageFXExtendDefinition(INI* ini)
{
	const char *c = ini->getNextToken();
	const char *parentName = ini->getNextToken();
	const DamageFX *parent = TheDamageFXStore->findDamageFX(parentName);
	if (parent == nullptr)
	{
		DEBUG_CRASH(("DamageFXExtend '%s': parent '%s' does not exist", c, parentName));
		throw INI_INVALID_DATA;
	}

	NameKeyType key = TheNameKeyGenerator->nameToKey(c);
	DamageFX& dfx = TheDamageFXStore->m_dfxmap[key];
	dfx = *parent;
	ini->initFromINI(&dfx, dfx.getFieldParse());
}
