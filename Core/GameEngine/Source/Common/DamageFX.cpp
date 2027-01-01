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
DamageFX::DamageFX() : m_isExtension(false)
{
}

//-------------------------------------------------------------------------------------------------
void DamageFX::initFromINI(INI* ini, const DamageFX* parent)
{
	if (parent)
	{
		*this = *parent;
	}
	else
	{
		clear();
	}
	m_isExtension = parent != nullptr;
	ini->initFromINI(this, getFieldParse());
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
DamageFXEntry DamageFX::getDFX(DamageType t, const Object* source, ObjectStatusTypes status) const
{
	const VeterancyLevel level = source ? source->getVeterancyLevel() : LEVEL_REGULAR;
	DamageFXEntry dfx = m_dfx[t][level];

	if (t == DAMAGE_STATUS)
	{
		dfx.applySetFields(m_dfx[DAMAGE_NUM_TYPES + status][level]);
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

	const DamageFXEntry& own = m_dfx[DAMAGE_NUM_TYPES + status][source ? source->getVeterancyLevel() : LEVEL_REGULAR];
	return own.m_setFields != 0 ? status : OBJECT_STATUS_NONE;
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

	const DamageFXEntry dfx = getDFX(t, source, status);
	ConstFXListPtr fx =
		damageAmount >= dfx.m_amountForMajorFX ?
		dfx.m_majorDamageFXList :
		dfx.m_minorDamageFXList;

	return fx;
}

//-------------------------------------------------------------------------------------------------
struct DamageFXField
{
	Int field;
	ConstCharPtrArray names;
};

const FieldParse* DamageFX::getFieldParse() const
{
	static const DamageFXField amount = { DamageFXEntry::AMOUNT_FOR_MAJOR_FX, nullptr };
	static const DamageFXField major = { DamageFXEntry::MAJOR_FX, nullptr };
	static const DamageFXField minor = { DamageFXEntry::MINOR_FX, nullptr };
	static const DamageFXField throttle = { DamageFXEntry::THROTTLE_TIME, nullptr };
	static const DamageFXField vetAmount = { DamageFXEntry::AMOUNT_FOR_MAJOR_FX, TheVeterancyNames };
	static const DamageFXField vetMajor = { DamageFXEntry::MAJOR_FX, TheVeterancyNames };
	static const DamageFXField vetMinor = { DamageFXEntry::MINOR_FX, TheVeterancyNames };
	static const DamageFXField vetThrottle = { DamageFXEntry::THROTTLE_TIME, TheVeterancyNames };
	static const FieldParse myFieldParse[] =
	{
		{ "AmountForMajorFX",						parseField,				&amount, 0 },
		{ "MajorFX",										parseField,				&major, 0 },
		{ "MinorFX",										parseField,				&minor, 0 },
		{ "ThrottleTime",								parseField,				&throttle, 0 },
		{ "VeterancyAmountForMajorFX",	parseField,				&vetAmount, 0 },
		{ "VeterancyMajorFX",						parseField,				&vetMajor, 0 },
		{ "VeterancyMinorFX",						parseField,				&vetMinor, 0 },
		{ "VeterancyThrottleTime",			parseField,				&vetThrottle, 0 },
		{ nullptr, nullptr, nullptr,0 }
	};
	return myFieldParse;
}

//-------------------------------------------------------------------------------------------Static
/*static*/ void DamageFX::parseField(INI* ini, void* instance, void* /*store*/, const void* userData)
{
	DamageFX* self = (DamageFX*)instance;
	const DamageFXField& spec = *(const DamageFXField*)userData;
	ConstCharPtrArray names = spec.names;
	const Int field = spec.field;
	VeterancyLevel vetFirst, vetLast;
	Int damageFirst, damageLast;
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
	const bool isDefault = stricmp(damageName, "Default") == 0;
	if (isDefault)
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

	DamageFXEntry fields;
	switch (field)
	{
		case DamageFXEntry::AMOUNT_FOR_MAJOR_FX:
			fields.setAmountForMajorFX(INI::scanReal(ini->getNextToken()));
			break;
		case DamageFXEntry::MAJOR_FX:
		case DamageFXEntry::MINOR_FX:
		{
			ConstFXListPtr fx;
			INI::parseFXList(ini, nullptr, &fx, nullptr);
			if (field == DamageFXEntry::MAJOR_FX)
			{
				fields.setMajorFX(fx);
			}
			else
			{
				fields.setMinorFX(fx);
			}
			break;
		}
		case DamageFXEntry::THROTTLE_TIME:
		{
			UnsignedInt t;
			INI::parseDurationUnsignedInt(ini, nullptr, &t, nullptr);
			fields.setThrottleTime(t);
			break;
		}
	}

	for (Int dt = damageFirst; dt <= damageLast; ++dt)
	{
		for (Int v = vetFirst; v <= vetLast; ++v)
		{
			if (isDefault)
			{
				self->m_dfx[dt][v].applyDefault(fields, self->m_isExtension);
			}
			else
			{
				self->m_dfx[dt][v].applySetFields(fields);
			}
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
	dfx.initFromINI(ini, nullptr);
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
	dfx.initFromINI(ini, parent);
}
