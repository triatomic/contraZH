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

// FILE: BeaconClientUpdate.h ////////////////////////////////////////////////////////////////////
// Author: Matthew D. Campbell, August 2002
// Desc:   Beacon client update module
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "Common/ClientUpdateModule.h"

// FORWARD REFERENCES /////////////////////////////////////////////////////////////////////////////
class Thing;
class ParticleSystem;
class Drawable;
class Image;
class Object;
class Player;
class ThingTemplate;

//-------------------------------------------------------------------------------------------------
class BeaconClientUpdateModuleData : public ClientUpdateModuleData
{
public:
	UnsignedInt m_framesBetweenRadarPulses;
	UnsignedInt m_radarPulseDuration;
	Bool m_emitSmoke;								///< attach the house-colour smoke particle system
	AsciiString m_bubbleImage;			///< mapped image of the button drawn over the owner's beacon
	Real m_bubbleHeight;						///< world height of the button above the beacon

	BeaconClientUpdateModuleData();
	virtual ~BeaconClientUpdateModuleData() override;
	static void buildFieldParse(MultiIniFieldParse& p);
};

//-------------------------------------------------------------------------------------------------
/** The tree way client update module */
//-------------------------------------------------------------------------------------------------
class BeaconClientUpdate : public ClientUpdateModule
{

	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( BeaconClientUpdate, "BeaconClientUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( BeaconClientUpdate, BeaconClientUpdateModuleData );

public:

	BeaconClientUpdate( Thing *thing, const ModuleData* moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// the client update callback
	virtual void clientUpdate() override;
	void hideBeacon();

	static BeaconClientUpdate *findModule( Drawable *draw );						///< the beacon module of a drawable, if it has one
	static const ThingTemplate *findBeaconTemplate( const Player *player );	///< the beacon a player places, if any
	static Bool isBeacon( const Object *obj );													///< is this object its owner's beacon

	static void drawBubbles( Bool show );															///< draw the button over each of the local player's beacons
	static Drawable *findBubbleAt( const ICoord2D *pixel );						///< the beacon whose button covers this pixel, if any

protected:

	ParticleSystemID m_particleSystemID;
	UnsignedInt m_lastRadarPulse;

	void drawBubble( Bool show );

	const Image *m_bubbleImage;
	IRegion2D m_bubbleRegion;								///< screen rectangle of the button, valid while m_bubbleShown
	Bool m_bubbleShown;

	BeaconClientUpdate *m_nextBeacon;
	static BeaconClientUpdate *s_firstBeacon;	///< every live beacon module, for the button pass

};
