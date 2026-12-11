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

// FILE: BeaconClientUpdate.cpp //////////////////////////////////////////////////////////////////
// Author: Matthew D. Campbell, August 2002
// Desc:   Beacon client update module
///////////////////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h" // This must go first in EVERY cpp file in the GameEngine

#include "GameClient/Display.h"
#include "GameClient/Drawable.h"
#include "GameClient/Image.h"
#include "GameClient/ParticleSys.h"
#include "GameClient/View.h"
#include "GameClient/Module/BeaconClientUpdate.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/Radar.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"

//-------------------------------------------------------------------------------------------------
BeaconClientUpdateModuleData::BeaconClientUpdateModuleData() :
#if defined(GENONLINE)
	// GenOnline @bugfix arcticdolphin 09/12/2026 The default is given in base frames.
	m_framesBetweenRadarPulses(ConvertBaseFramesToFrames(30)),
	// GenOnline @bugfix arcticdolphin 09/12/2026 The default is given in base frames.
	m_radarPulseDuration(ConvertBaseFramesToFrames(15)),
#else
	m_framesBetweenRadarPulses(30),
	m_radarPulseDuration(15),
#endif
	m_emitSmoke(TRUE),
	m_bubbleHeight(0.0f)
{
}

//-------------------------------------------------------------------------------------------------
BeaconClientUpdateModuleData::~BeaconClientUpdateModuleData()
{
}

//-------------------------------------------------------------------------------------------------
void BeaconClientUpdateModuleData::buildFieldParse(MultiIniFieldParse& p)
{
  ClientUpdateModuleData::buildFieldParse(p);

	static const FieldParse dataFieldParse[] =
	{
		{ "RadarPulseFrequency",	INI::parseDurationUnsignedInt, nullptr, offsetof(BeaconClientUpdateModuleData, m_framesBetweenRadarPulses) },
		{ "RadarPulseDuration",		INI::parseDurationUnsignedInt, nullptr, offsetof(BeaconClientUpdateModuleData, m_radarPulseDuration) },
		{ "EmitSmoke",						INI::parseBool, nullptr, offsetof(BeaconClientUpdateModuleData, m_emitSmoke) },
		{ "BubbleImage",					INI::parseAsciiString, nullptr, offsetof(BeaconClientUpdateModuleData, m_bubbleImage) },
		{ "BubbleHeight",					INI::parseReal, nullptr, offsetof(BeaconClientUpdateModuleData, m_bubbleHeight) },
		{ nullptr, nullptr, nullptr, 0 }
	};
  p.add(dataFieldParse);
}

BeaconClientUpdate *BeaconClientUpdate::s_firstBeacon = nullptr;

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
BeaconClientUpdate::BeaconClientUpdate( Thing *thing, const ModuleData* moduleData ) :
	ClientUpdateModule( thing, moduleData ),
	m_particleSystemID(INVALID_PARTICLE_SYSTEM_ID),
	m_lastRadarPulse(TheGameLogic->getFrame()),
	m_bubbleImage(nullptr),
	m_bubbleShown(FALSE),
	m_nextBeacon(s_firstBeacon)
{
	s_firstBeacon = this;

	const AsciiString &bubbleImage = getBeaconClientUpdateModuleData()->m_bubbleImage;
	if (bubbleImage.isNotEmpty() && TheMappedImageCollection)
	{
		m_bubbleImage = TheMappedImageCollection->findImageByName( bubbleImage );
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
BeaconClientUpdate::~BeaconClientUpdate()
{
	for (BeaconClientUpdate **link = &s_firstBeacon; *link; link = &(*link)->m_nextBeacon)
	{
		if (*link == this)
		{
			*link = m_nextBeacon;
			break;
		}
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
static ParticleSystem* createParticleSystem( Drawable *draw )
{
	ParticleSystem *system = nullptr;
	if (draw)
	{
		Object *obj = draw->getObject();
		if (obj)
		{
			AsciiString templateName;
			templateName.format("BeaconSmoke%6.6X", (0xffffff & obj->getIndicatorColor()));
			const ParticleSystemTemplate *particleTemplate = TheParticleSystemManager->findTemplate( templateName );
			DEBUG_ASSERTCRASH(TheParticleSystemManager->isDummy() || particleTemplate, ("Could not find particle system %s", templateName.str()));
			if (particleTemplate)
			{
				system = TheParticleSystemManager->createParticleSystem( particleTemplate );
				if (system)
					system->attachToDrawable( draw );
			}
			else// This is a failsafe... if someone has monkeyed with the particle system names, or the MP house colors
			{
				// THis this will whip up a new particle system to match the house color provided
				templateName.format("BeaconSmokeFFFFFF");
				const ParticleSystemTemplate *failsafeTemplate = TheParticleSystemManager->findTemplate( templateName );
				DEBUG_ASSERTCRASH(TheParticleSystemManager->isDummy() || failsafeTemplate, ("Doh, this is bad \n I Could not even find the white particle system to make a failsafe system out of."));
				system = TheParticleSystemManager->createParticleSystem( failsafeTemplate );
				if (system)
				{
					system->attachToDrawable( draw );
					system->tintAllColors( obj->getIndicatorColor() );
				}
			}
		}
	}
	return system;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
BeaconClientUpdate *BeaconClientUpdate::findModule( Drawable *draw )
{
	static NameKeyType nameKeyClientUpdate = NAMEKEY("BeaconClientUpdate");

	ClientUpdateModule **clientModules = draw ? draw->getClientUpdateModules() : nullptr;
	if (!clientModules)
	{
		return nullptr;
	}

	for (; *clientModules; ++clientModules)
	{
		if ((*clientModules)->getModuleNameKey() == nameKeyClientUpdate)
		{
			return static_cast<BeaconClientUpdate *>(*clientModules);
		}
	}

	return nullptr;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
const ThingTemplate *BeaconClientUpdate::findBeaconTemplate( const Player *player )
{
	const PlayerTemplate *playerTemplate = player ? player->getPlayerTemplate() : nullptr;
	if (!playerTemplate)
	{
		return nullptr;
	}

	return TheThingFactory->findTemplate( playerTemplate->getBeaconTemplate() );
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Bool BeaconClientUpdate::isBeacon( const Object *obj )
{
	if (!obj)
	{
		return FALSE;
	}

	const ThingTemplate *beaconTemplate = findBeaconTemplate( obj->getControllingPlayer() );
	return beaconTemplate && beaconTemplate->isEquivalentTo( obj->getTemplate() );
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void BeaconClientUpdate::drawBubbles( Bool show )
{
	for (BeaconClientUpdate *beacon = s_firstBeacon; beacon; beacon = beacon->m_nextBeacon)
	{
		beacon->drawBubble( show );
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void BeaconClientUpdate::drawBubble( Bool show )
{
	m_bubbleShown = FALSE;

	Drawable *draw = getDrawable();
	const Object *obj = draw ? draw->getObject() : nullptr;
	if (!show || !m_bubbleImage || !obj || !obj->isLocallyControlled() || draw->isDrawableEffectivelyHidden())
	{
		return;
	}

	Coord3D pos = *draw->getPosition();
	pos.z += getBeaconClientUpdateModuleData()->m_bubbleHeight;

	ICoord2D screen;
	if (!TheTacticalView->worldToScreen( &pos, &screen ))
	{
		return;
	}

	// the tail of the bubble sits on the projected point
	m_bubbleRegion.lo.x = screen.x - m_bubbleImage->getImageWidth() / 2;
	m_bubbleRegion.lo.y = screen.y - m_bubbleImage->getImageHeight();
	m_bubbleRegion.hi.x = m_bubbleRegion.lo.x + m_bubbleImage->getImageWidth();
	m_bubbleRegion.hi.y = screen.y;

	TheDisplay->drawImage( m_bubbleImage, m_bubbleRegion.lo.x, m_bubbleRegion.lo.y, m_bubbleRegion.hi.x, m_bubbleRegion.hi.y );
	m_bubbleShown = TRUE;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
Drawable *BeaconClientUpdate::findBubbleAt( const ICoord2D *pixel )
{
	for (BeaconClientUpdate *beacon = s_firstBeacon; beacon; beacon = beacon->m_nextBeacon)
	{
		const IRegion2D &region = beacon->m_bubbleRegion;
		if (beacon->m_bubbleShown &&
				pixel->x >= region.lo.x && pixel->x < region.hi.x &&
				pixel->y >= region.lo.y && pixel->y < region.hi.y)
		{
			return beacon->getDrawable();
		}
	}

	return nullptr;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void BeaconClientUpdate::hideBeacon()
{
	Drawable *draw = getDrawable();
	if (draw)
	{
		draw->setDrawableHidden( true );
		draw->setShadowsEnabled( false );
	}

	// clean up particle system
	if (m_particleSystemID != INVALID_PARTICLE_SYSTEM_ID)
	{
		ParticleSystem *system = TheParticleSystemManager->findParticleSystem( m_particleSystemID );

		if( system )
			system->stop();

	}

//	DEBUG_LOG(("in hideBeacon(): draw=%d, m_particleSystemID=%d", draw, m_particleSystemID));

}

//-------------------------------------------------------------------------------------------------
/** The client update callback. */
//-------------------------------------------------------------------------------------------------
void BeaconClientUpdate::clientUpdate()
{
	Drawable *draw = getDrawable();
	if (!draw)
		return;

	if (!draw->isDrawableEffectivelyHidden())
	{
		if (m_particleSystemID == INVALID_PARTICLE_SYSTEM_ID && getBeaconClientUpdateModuleData()->m_emitSmoke)
		{
			ParticleSystem *system = createParticleSystem( draw );
			if( system )
			{
				m_particleSystemID = system->getSystemID();
			}
		}

		BeaconClientUpdateModuleData *moduleData = (BeaconClientUpdateModuleData *)getModuleData();
		if (TheGameLogic->getFrame() > m_lastRadarPulse + moduleData->m_framesBetweenRadarPulses)
		{
			TheRadar->createEvent( draw->getPosition(), RADAR_EVENT_BEACON_PULSE, moduleData->m_radarPulseDuration * SECONDS_PER_LOGICFRAME_REAL );
			m_lastRadarPulse = TheGameLogic->getFrame();
		}
	}
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void BeaconClientUpdate::crc( Xfer *xfer )
{

	// extend base class
	ClientUpdateModule::crc( xfer );

}

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
// ------------------------------------------------------------------------------------------------
void BeaconClientUpdate::xfer( Xfer *xfer )
{

	// version
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// extend base class
	ClientUpdateModule::xfer( xfer );

	// particle system ID
	xfer->xferUser( &m_particleSystemID, sizeof( ParticleSystemID ) );

	// last radar pulse
	xfer->xferUnsignedInt( &m_lastRadarPulse );

}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void BeaconClientUpdate::loadPostProcess()
{

	// extend base class
	ClientUpdateModule::loadPostProcess();

}
