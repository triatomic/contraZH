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

// RadiusDecal.cpp ///////////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#define DEFINE_SHADOW_NAMES

#include "Common/GlobalData.h"
#include "Common/OptionPreferences.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/RadiusDecal.h"
#include "GameClient/Shadow.h"
#include "GameLogic/GameLogic.h"


// ------------------------------------------------------------------------------------------------
RadiusDecalTemplate::RadiusDecalTemplate() :
	m_shadowType(SHADOW_ALPHA_DECAL),
	m_minOpacity(1.0f),
	m_maxOpacity(1.0f),
	m_opacityThrobTime(LOGICFRAMES_PER_SECOND),
	m_color(0),
	m_onlyVisibleToOwningPlayer(true),
	m_name(AsciiString::TheEmptyString)
{
}

// ------------------------------------------------------------------------------------------------
// Allied decals ignore the template color so the owner stays identifiable
static Color alliedDecalColor(const Player *owner, Int mode)
{
	const PlayerTemplate *pt = owner->getPlayerTemplate();
	if (mode == AlliedDecalMode_ArmyColor && pt)
	{
		return pt->getPreferredColor()->getAsInt() | 0xff000000;
	}
	return owner->getPlayerColor();
}

// ------------------------------------------------------------------------------------------------
void RadiusDecalTemplate::createRadiusDecal(const Coord3D& pos, Real radius, const Player* owningPlayer, RadiusDecal& result) const
{
	result.clear();

	if (owningPlayer == nullptr)
	{
		DEBUG_CRASH(("You MUST specify a non-null owningPlayer to createRadiusDecal. (srj)"));
		return;
	}

	if (m_name.isEmpty() || radius <= 0.0f)
		return;

	// it is now considered nonEmpty, regardless of the state of m_decal, etc
	result.m_empty = false;

	const Player *localPlayer = ThePlayerList->getLocalPlayer();
	const Bool own = owningPlayer->getPlayerIndex() == localPlayer->getPlayerIndex();
	const Int alliedMode = TheGlobalData->m_alliedDecalMode;
	const Bool allied = !own && alliedMode != AlliedDecalMode_Hidden &&
			localPlayer->getRelationship(owningPlayer->getDefaultTeam()) == ALLIES;

	// Headless games have no shadow manager.
	if (TheProjectedShadowManager == nullptr)
	{
		return;
	}

#if defined(GENONLINE)
	// GenOnline @bugfix arcticdolphin 28/11/2026 Observers reach the decal for every player.
	if (!m_onlyVisibleToOwningPlayer || own || allied || localPlayer->isPlayerObserver())
#else
	if (!m_onlyVisibleToOwningPlayer || own || allied)
#endif
	{
		Shadow::ShadowTypeInfo decalInfo;
		decalInfo.allowUpdates = FALSE;										// shadow texture will never update
		decalInfo.allowWorldAlign = TRUE;									// shadow image will wrap around world objects
		decalInfo.m_type = m_shadowType;
		strlcpy(decalInfo.m_ShadowName, m_name.str(), ARRAY_SIZE(decalInfo.m_ShadowName));		// name of your texture
		decalInfo.m_sizeX = radius*2;									// world space dimensions
		decalInfo.m_sizeY = radius*2;									// world space dimensions
#if RTS_ZEROHOUR
		decalInfo.m_waterRenderMode = SHADOW_WATER_UNTINTED;
		decalInfo.m_animation = m_animation;
#endif

		result.m_decal = TheProjectedShadowManager->addDecal(&decalInfo);
		if (result.m_decal)
		{
			result.m_decal->setAngle(0.0f);
			Color color = m_color == 0 ? owningPlayer->getPlayerColor() : m_color;
			if (allied)
			{
				color = alliedDecalColor(owningPlayer, alliedMode);
			}
			result.m_decal->setColor(color);
			result.m_decal->setPosition(pos.x, pos.y, pos.z);
			result.m_template = this;
		}
		else
		{
			DEBUG_CRASH(("Unable to add decal %s",decalInfo.m_ShadowName));
		}
	}
}

// ------------------------------------------------------------------------------------------------
void RadiusDecalTemplate::xferRadiusDecalTemplate( Xfer *xfer )
{
  // version
  // 2: Added m_animation
  XferVersion currentVersion = 2;
  XferVersion version = currentVersion;
  // A decal that does not move keeps the retail layout.
  if (xfer->getXferMode() != XFER_LOAD && m_animation.isDefault())
  {
    version = 1;
  }
  xfer->xferVersion( &version, currentVersion );

	xfer->xferAsciiString(&m_name);
	xfer->xferUser(&m_shadowType, sizeof(m_shadowType));
	xfer->xferReal(&m_minOpacity);
  xfer->xferReal(&m_maxOpacity);
	xfer->xferUnsignedInt(&m_opacityThrobTime);
	xfer->xferColor(&m_color);
	xfer->xferBool(&m_onlyVisibleToOwningPlayer);

	if (version >= 2)
	{
		xfer->xferInt(&m_animation.m_rotationTime);
		xfer->xferReal(&m_animation.m_stillCenter);
		xfer->xferReal(&m_animation.m_sizeMin);
		xfer->xferReal(&m_animation.m_sizeMax);
		xfer->xferInt(&m_animation.m_sizeThrobTime);
		xfer->xferInt(&m_animation.m_sweepTime);
		xfer->xferReal(&m_animation.m_sweepRadius);
	}
	else
	{
		m_animation = DecalAnimation();
	}
}

// ------------------------------------------------------------------------------------------------
/*static*/ void RadiusDecalTemplate::parseRadiusDecalTemplate(INI* ini, void *instance, void * store, const void* /*userData*/)
{
	static const FieldParse dataFieldParse[] =
	{
		{ "Texture",										INI::parseAsciiString,				nullptr,							offsetof( RadiusDecalTemplate, m_name ) },
		{ "Style",											INI::parseBitString32,				TheShadowNames,		offsetof( RadiusDecalTemplate, m_shadowType ) },
		{ "OpacityMin",									INI::parsePercentToReal,			nullptr,							offsetof( RadiusDecalTemplate, m_minOpacity ) },
		{ "OpacityMax",									INI::parsePercentToReal,			nullptr,							offsetof( RadiusDecalTemplate, m_maxOpacity) },
		{ "OpacityThrobTime",						INI::parseDurationUnsignedInt,nullptr,							offsetof( RadiusDecalTemplate, m_opacityThrobTime ) },
		{ "Color",											INI::parseColorInt,						nullptr,							offsetof( RadiusDecalTemplate, m_color ) },
		{ "OnlyVisibleToOwningPlayer",	INI::parseBool,								nullptr,							offsetof( RadiusDecalTemplate, m_onlyVisibleToOwningPlayer ) },
		{ "RotationTime",								INI::parseInt,								nullptr,							offsetof( RadiusDecalTemplate, m_animation.m_rotationTime ) },
		{ "RotationStillCenter",				INI::parsePercentToReal,			nullptr,							offsetof( RadiusDecalTemplate, m_animation.m_stillCenter ) },
		{ "SizeMin",										INI::parsePercentToReal,			nullptr,							offsetof( RadiusDecalTemplate, m_animation.m_sizeMin ) },
		{ "SizeMax",										INI::parsePercentToReal,			nullptr,							offsetof( RadiusDecalTemplate, m_animation.m_sizeMax ) },
		{ "SizeThrobTime",							INI::parseInt,								nullptr,							offsetof( RadiusDecalTemplate, m_animation.m_sizeThrobTime ) },
		{ "SweepTime",									INI::parseInt,								nullptr,							offsetof( RadiusDecalTemplate, m_animation.m_sweepTime ) },
		{ "SweepRadius",								INI::parsePercentToReal,			nullptr,							offsetof( RadiusDecalTemplate, m_animation.m_sweepRadius ) },
		{ nullptr, nullptr, nullptr, 0 }
	};

	ini->initFromINI(store, dataFieldParse);
}

// ------------------------------------------------------------------------------------------------
RadiusDecal::RadiusDecal() :
	m_template(nullptr),
	m_decal(nullptr),
	m_empty(true)
{
}

// ------------------------------------------------------------------------------------------------
RadiusDecal::RadiusDecal(const RadiusDecal& that) :
	m_template(nullptr),
	m_decal(nullptr),
	m_empty(true)
{
	DEBUG_CRASH(("not fully implemented"));
}

// ------------------------------------------------------------------------------------------------
RadiusDecal& RadiusDecal::operator=(const RadiusDecal& that)
{
	if (this != &that)
	{
		m_template = nullptr;
		if (m_decal)
			m_decal->release();
		m_decal = nullptr;
		m_empty = true;
		DEBUG_CRASH(("not fully implemented"));
	}
	return *this;
}

// ------------------------------------------------------------------------------------------------
void RadiusDecal::xferRadiusDecal( Xfer *xfer )
{
	/// @todo implement me
	if (xfer->getXferMode() == XFER_LOAD)
	{
		clear();
	}
}

// ------------------------------------------------------------------------------------------------
void RadiusDecal::clear()
{
	m_template = nullptr;
	if (m_decal)
	{
		m_decal->release();
	}
	m_decal = nullptr;
	m_empty = true;
}

// ------------------------------------------------------------------------------------------------
RadiusDecal::~RadiusDecal()
{
	clear();
}

// ------------------------------------------------------------------------------------------------
void RadiusDecal::update()
{
	if (m_decal && m_template)
	{
		Int opac;
		if (TheGameLogic->getDrawIconUI())
		{
			if (m_template->m_opacityThrobTime > 0) {
				UnsignedInt now = TheGameLogic->getFrame();
				// m_template->debugPrint();
				Real theta = (2 * PI) * (Real)(now % m_template->m_opacityThrobTime) / (Real)m_template->m_opacityThrobTime;
				Real percent = 0.5f * (Sin(theta) + 1.0f);
				opac = REAL_TO_INT((m_template->m_minOpacity + percent * (m_template->m_maxOpacity - m_template->m_minOpacity)) * 255.0f);
			}
			else {
				opac = REAL_TO_INT(m_template->m_maxOpacity * 255.0f);
			}
		}
		else
		{
			//Scripts turned this off, so don't show them!
			opac = 0;
		}
		m_decal->setOpacity(opac);
	}
}



void RadiusDecal::setOpacity( Real o )
{
	if (m_decal)
	{
		m_decal->setOpacity(REAL_TO_INT(255.0f * o));
	}
}

// ------------------------------------------------------------------------------------------------
void RadiusDecal::setPosition(const Coord3D& pos)
{
	if (m_decal)
	{
		m_decal->setPosition(pos.x, pos.y, pos.z);	//world space position of center of decal
	}
}
