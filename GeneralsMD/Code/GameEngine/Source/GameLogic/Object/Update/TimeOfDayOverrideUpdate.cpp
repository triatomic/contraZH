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

// FILE: TimeOfDayOverrideUpdate.cpp //////////////////////////////////////////////////////////////
// Desc:   Switches the world time of day, either when the superweapon it is attached to fires or,
//         with ActivateOnCreate, for as long as the object carrying it lives.
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/GlobalData.h"
#include "Common/SpecialPower.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameClient.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/LifetimeUpdate.h"
#include "GameLogic/Module/TimeOfDayOverrideUpdate.h"

std::vector<const TimeOfDayOverrideUpdate*> TimeOfDayOverrideUpdate::s_lightHolders;
std::vector<const TimeOfDayOverrideUpdate*> TimeOfDayOverrideUpdate::s_created;

//-------------------------------------------------------------------------------------------------
TimeOfDayOverrideUpdate::TimeOfDayOverrideUpdate( Thing *thing, const ModuleData* moduleData ) : SpecialPowerUpdateModule( thing, moduleData )
{
	m_activeTimeOfDay = TIME_OF_DAY_INVALID;
	m_originalTimeOfDay = TIME_OF_DAY_INVALID;
	m_revertFrame = 0;
	m_lightStage = LIGHT_IDLE;
	m_lightWeight = 0.0f;
	m_lightTarget.red = m_lightTarget.green = m_lightTarget.blue = 1.0f;
	m_nightModels = FALSE;

	// An object that brings the night with it has to wake once to do the switch.
	if( getTimeOfDayOverrideUpdateModuleData()->m_activateOnCreate )
	{
		s_created.push_back( this );
		setWakeFrame( getObject(), UPDATE_SLEEP_NONE );
	}
	else
	{
		setWakeFrame( getObject(), UPDATE_SLEEP_FOREVER );
	}
}

//-------------------------------------------------------------------------------------------------
TimeOfDayOverrideUpdate::~TimeOfDayOverrideUpdate()
{
	// The drawables may already be gone, so only the count is put back here.
	if( m_nightModels )
	{
		--TheWritableGlobalData->m_nightModelHolders;
	}

	s_created.erase( std::remove( s_created.begin(), s_created.end(), this ), s_created.end() );

	stopLight();
}

//-------------------------------------------------------------------------------------------------
Bool TimeOfDayOverrideUpdate::initiateIntentToDoSpecialPower( const SpecialPowerTemplate *specialPowerTemplate, const Object *targetObj, const Coord3D *targetPos, const Waypoint *way, UnsignedInt commandOptions )
{
	const TimeOfDayOverrideUpdateModuleData* d = getTimeOfDayOverrideUpdateModuleData();

	if( d->m_activateOnCreate )
	{
		// We run off our own lifetime, so a power firing is none of our business.
		return FALSE;
	}

	if( d->m_specialPowerTemplate != nullptr && d->m_specialPowerTemplate != specialPowerTemplate )
	{
		return FALSE;
	}

	activateOverride();

	// Never consume the intent, the superweapon this module rides on still needs to see it.
	return FALSE;
}

//-------------------------------------------------------------------------------------------------
void TimeOfDayOverrideUpdate::activateOverride()
{
	const TimeOfDayOverrideUpdateModuleData* d = getTimeOfDayOverrideUpdateModuleData();

	if( d->m_fadeFrames > 0 )
	{
		activateLight();
		return;
	}

	TimeOfDay currentTOD = TheGlobalData->m_timeOfDay;
	TimeOfDay targetTOD = (TimeOfDay)d->m_targetTimeOfDay;

	if( m_activeTimeOfDay != TIME_OF_DAY_INVALID )
	{
		// We are already holding the world at the target, so firing again puts it back.
		revertOverride();
		setWakeFrame( getObject(), UPDATE_SLEEP_FOREVER );
		return;
	}

	if( currentTOD == targetTOD )
	{
		// Somebody else already took the world where we would have taken it, so we join them rather
		// than doing nothing. Otherwise the world would snap back the moment they let go, even
		// though we are still here wanting the night.
		TimeOfDayOverrideUpdate *holder = findOtherHolder( this, targetTOD, nullptr );

		if( holder == nullptr )
		{
			// Nobody is holding it, so the map itself sits at our target and there is nothing for us
			// to do. The power still fires, we just have no time of day change to make.
			return;
		}

		// Go back to wherever the first of us found the world, not to the night we are all holding.
		m_originalTimeOfDay = holder->m_originalTimeOfDay;
		m_activeTimeOfDay = targetTOD;
	}
	else
	{
		// Where we go back to when the override ends, which is simply wherever the map was.
		m_originalTimeOfDay = currentTOD;

		if( TheGameClient->switchTimeOfDay( targetTOD ) == FALSE )
		{
			return;
		}

		m_activeTimeOfDay = targetTOD;
	}

	if( d->m_activateOnCreate )
	{
		// We hold the night for as long as we live, so there is no timer to run.
		m_revertFrame = 0;
		setWakeFrame( getObject(), UPDATE_SLEEP_FOREVER );
	}
	else if( d->m_durationFrames > 0 )
	{
		m_revertFrame = TheGameLogic->getFrame() + d->m_durationFrames;
		setWakeFrame( getObject(), UPDATE_SLEEP( d->m_durationFrames ) );
	}
	else
	{
		// Permanent until the power is fired again.
		m_revertFrame = 0;
		setWakeFrame( getObject(), UPDATE_SLEEP_FOREVER );
	}
}

//-------------------------------------------------------------------------------------------------
static Real lightRatio( Real to, Real from )
{
	if( from < 0.01f )
	{
		return 1.0f;
	}

	return __min( __max( to / from, 0.0f ), 2.0f );
}

//-------------------------------------------------------------------------------------------------
/** With FadeTime the world never switches. The map light dims toward the target's light and holds
	* there, and the night models swap in at full dark. A real switch also swaps the sky, the water,
	* the sun's angle and the sounds, which no fade can hide. */
//-------------------------------------------------------------------------------------------------
void TimeOfDayOverrideUpdate::activateLight()
{
	const TimeOfDayOverrideUpdateModuleData* d = getTimeOfDayOverrideUpdateModuleData();
	const TimeOfDay targetTOD = (TimeOfDay)d->m_targetTimeOfDay;

	if( m_lightStage == LIGHT_FADE_IN || m_lightStage == LIGHT_HOLD )
	{
		// Firing again lets go.
		beginLightFadeOut();
		return;
	}

	if( m_lightStage == LIGHT_FADE_OUT )
	{
		m_lightStage = LIGHT_FADE_IN;
		setWakeFrame( getObject(), UPDATE_SLEEP_NONE );
		return;
	}

	if( m_lightStage != LIGHT_IDLE || TheGlobalData->m_timeOfDay == targetTOD )
	{
		return;
	}

	const GlobalData::TerrainLighting &from = TheGlobalData->m_terrainLighting[ TheGlobalData->m_timeOfDay ][ 0 ];
	const GlobalData::TerrainLighting &to = TheGlobalData->m_terrainLighting[ targetTOD ][ 0 ];
	m_lightTarget.red = lightRatio( to.ambient.red + to.diffuse.red, from.ambient.red + from.diffuse.red );
	m_lightTarget.green = lightRatio( to.ambient.green + to.diffuse.green, from.ambient.green + from.diffuse.green );
	m_lightTarget.blue = lightRatio( to.ambient.blue + to.diffuse.blue, from.ambient.blue + from.diffuse.blue );

	m_revertFrame = 0;

	if( d->m_activateOnCreate )
	{
		// Let go early enough for the light to be back when we die.
		static const NameKeyType key_LifetimeUpdate = NAMEKEY( "LifetimeUpdate" );
		const LifetimeUpdate *lifetime = (const LifetimeUpdate*)getObject()->findUpdateModule( key_LifetimeUpdate );

		if( lifetime != nullptr && lifetime->getDieFrame() != 0 )
		{
			const UnsignedInt dieFrame = lifetime->getDieFrame();
			m_revertFrame = __max( dieFrame > d->m_fadeFrames + 1 ? dieFrame - d->m_fadeFrames - 1 : 0u, TheGameLogic->getFrame() + 1 );
		}
	}

	m_lightStage = LIGHT_FADE_IN;
	m_lightWeight = 0.0f;
	s_lightHolders.push_back( this );
	GlobalLightingModifierManager::get().registerContributor( this );
	setWakeFrame( getObject(), UPDATE_SLEEP_NONE );
}

//-------------------------------------------------------------------------------------------------
void TimeOfDayOverrideUpdate::beginLightFadeOut()
{
	// The day models come back before the light starts to rise.
	setNightModels( FALSE );
	m_lightStage = LIGHT_FADE_OUT;
	m_revertFrame = 0;
	setWakeFrame( getObject(), UPDATE_SLEEP_NONE );
}

//-------------------------------------------------------------------------------------------------
void TimeOfDayOverrideUpdate::stopLight()
{
	GlobalLightingModifierManager::get().unregisterContributor( this );

	std::vector<const TimeOfDayOverrideUpdate*>::iterator it = std::find( s_lightHolders.begin(), s_lightHolders.end(), this );
	if( it != s_lightHolders.end() )
	{
		s_lightHolders.erase( it );
	}

	m_lightWeight = 0.0f;
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime TimeOfDayOverrideUpdate::updateLight()
{
	const TimeOfDayOverrideUpdateModuleData* d = getTimeOfDayOverrideUpdateModuleData();
	const UnsignedInt now = TheGameLogic->getFrame();
	const Real step = 1.0f / (Real)d->m_fadeFrames;

	if( m_lightStage == LIGHT_IDLE && d->m_activateOnCreate )
	{
		activateLight();

		if( m_lightStage == LIGHT_IDLE )
		{
			// The map already sits at our target, so there is nothing to bring.
			m_lightStage = LIGHT_DONE;
		}
	}

	if( ( m_lightStage == LIGHT_FADE_IN || m_lightStage == LIGHT_HOLD ) && m_revertFrame != 0 && now >= m_revertFrame )
	{
		beginLightFadeOut();
	}

	if( m_lightStage == LIGHT_FADE_IN )
	{
		m_lightWeight = __min( m_lightWeight + step, 1.0f );

		if( m_lightWeight < 1.0f )
		{
			return UPDATE_SLEEP_NONE;
		}

		m_lightStage = LIGHT_HOLD;
		setNightModels( TRUE );

		if( !d->m_activateOnCreate && d->m_durationFrames > 0 )
		{
			m_revertFrame = now + d->m_durationFrames;
		}
	}

	if( m_lightStage == LIGHT_HOLD )
	{
		return m_revertFrame > now ? UPDATE_SLEEP( m_revertFrame - now ) : UPDATE_SLEEP_FOREVER;
	}

	if( m_lightStage == LIGHT_FADE_OUT )
	{
		m_lightWeight = __max( m_lightWeight - step, 0.0f );

		if( m_lightWeight > 0.0f )
		{
			return UPDATE_SLEEP_NONE;
		}

		stopLight();

		// An object that brought the night with it brings it once.
		m_lightStage = d->m_activateOnCreate ? LIGHT_DONE : LIGHT_IDLE;
	}

	return UPDATE_SLEEP_FOREVER;
}

//-------------------------------------------------------------------------------------------------
void TimeOfDayOverrideUpdate::getLightingContribution( RGBColor& outMul, RGBColor& outAdd ) const
{
	outMul.red = outMul.green = outMul.blue = 1.0f;
	outAdd.red = outAdd.green = outAdd.blue = 0.0f;

	// Overlapping dimmings would stack darker than the night, so only the darkest one counts.
	for( std::vector<const TimeOfDayOverrideUpdate*>::const_iterator it = s_lightHolders.begin(); it != s_lightHolders.end(); ++it )
	{
		const TimeOfDayOverrideUpdate *other = *it;

		if( other != this && ( other->m_lightWeight > m_lightWeight || ( other->m_lightWeight == m_lightWeight && other < this ) ) )
		{
			return;
		}
	}

	outMul.red = 1.0f + ( m_lightTarget.red - 1.0f ) * m_lightWeight;
	outMul.green = 1.0f + ( m_lightTarget.green - 1.0f ) * m_lightWeight;
	outMul.blue = 1.0f + ( m_lightTarget.blue - 1.0f ) * m_lightWeight;
}

//-------------------------------------------------------------------------------------------------
Real TimeOfDayOverrideUpdate::getStrongestLightWeight()
{
	Real weight = 0.0f;
	for( std::vector<const TimeOfDayOverrideUpdate*>::const_iterator it = s_lightHolders.begin(); it != s_lightHolders.end(); ++it )
	{
		weight = __max( weight, (*it)->m_lightWeight );
	}
	return weight;
}

//-------------------------------------------------------------------------------------------------
TimeOfDay TimeOfDayOverrideUpdate::getRunningTarget()
{
	const std::vector<const TimeOfDayOverrideUpdate*> &running = s_lightHolders.empty() ? s_created : s_lightHolders;
	return running.empty() ? TIME_OF_DAY_INVALID : (TimeOfDay)running.front()->getTimeOfDayOverrideUpdateModuleData()->m_targetTimeOfDay;
}

//-------------------------------------------------------------------------------------------------
Bool TimeOfDayOverrideUpdate::isHoldingTimeOfDay()
{
	return findOtherHolder( nullptr, TheGlobalData->m_timeOfDay, nullptr ) != nullptr;
}

//-------------------------------------------------------------------------------------------------
void TimeOfDayOverrideUpdate::setNightModels( Bool on )
{
	if( m_nightModels == on || getTimeOfDayOverrideUpdateModuleData()->m_targetTimeOfDay != TIME_OF_DAY_NIGHT )
	{
		return;
	}

	m_nightModels = on;
	TheWritableGlobalData->m_nightModelHolders += on ? 1 : -1;

	// Only the first to take hold and the last to let go change what the models show.
	if( TheGlobalData->m_nightModelHolders == ( on ? 1 : 0 ) )
	{
		refreshNightModels();
	}
}

//-------------------------------------------------------------------------------------------------
void TimeOfDayOverrideUpdate::refreshNightModels()
{
	if( !TheGlobalData->m_forceModelsToFollowTimeOfDay )
	{
		return;
	}

	ModelConditionFlags night;
	ModelConditionFlags none;
	night.set( MODELCONDITION_NIGHT );
	const Bool useNight = TheGlobalData->useNightModels();

	for( Drawable *draw = TheGameClient->firstDrawable(); draw; draw = draw->getNextDrawable() )
	{
		if( draw->getObject() != nullptr && draw->getModelConditionFlags().test( MODELCONDITION_NIGHT ) != useNight )
		{
			draw->clearAndSetModelConditionFlags( useNight ? none : night, useNight ? night : none );
		}
	}
}

//-------------------------------------------------------------------------------------------------
/** Find another module that is holding the world at the given time of day right now, and count how
	* many there are. Only holders of that same time of day count: one holding the world somewhere
	* else neither tells us where to go back to nor has any say in when we let go. We walk the
	* objects rather than keeping a counter, so a save and load or a replay rebuilds the same answer
	* without any extra state to get out of step. */
//-------------------------------------------------------------------------------------------------
TimeOfDayOverrideUpdate *TimeOfDayOverrideUpdate::findOtherHolder( const TimeOfDayOverrideUpdate *exclude, TimeOfDay heldTimeOfDay, Int *count )
{
	static const NameKeyType key = NAMEKEY( "TimeOfDayOverrideUpdate" );

	TimeOfDayOverrideUpdate *found = nullptr;

	if( count != nullptr )
	{
		*count = 0;
	}

	for( Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject() )
	{
		for( BehaviorModule **b = obj->getBehaviorModules(); *b; ++b )
		{
			if( (*b)->getModuleNameKey() != key )
			{
				continue;
			}

			TimeOfDayOverrideUpdate *other = (TimeOfDayOverrideUpdate*)(*b);

			if( other == exclude || other->m_activeTimeOfDay != (Int)heldTimeOfDay )
			{
				continue;
			}

			if( found == nullptr )
			{
				found = other;
			}

			if( count == nullptr )
			{
				return found;
			}

			++(*count);
		}
	}

	return found;
}

//-------------------------------------------------------------------------------------------------
void TimeOfDayOverrideUpdate::revertOverride()
{
	const TimeOfDayOverrideUpdateModuleData* d = getTimeOfDayOverrideUpdateModuleData();

	// Somebody else still wants the world where we are holding it, so just let go of our own claim
	// and leave the last one out to put it back.
	Int otherHolders = 0;
	findOtherHolder( this, (TimeOfDay)m_activeTimeOfDay, &otherHolders );

	if( otherHolders > 0 )
	{
		m_activeTimeOfDay = TIME_OF_DAY_INVALID;
		m_revertFrame = 0;
		return;
	}

	TimeOfDay returnTOD = (TimeOfDay)m_originalTimeOfDay;

	if( returnTOD == (TimeOfDay)d->m_targetTimeOfDay )
	{
		// The map itself sits at the time of day we force, so going back to it would leave the
		// world where the override put it. The fallback gives us somewhere to return to.
		returnTOD = (TimeOfDay)d->m_fallbackTimeOfDay;
	}

	TheGameClient->switchTimeOfDay( returnTOD );
	m_activeTimeOfDay = TIME_OF_DAY_INVALID;
	m_revertFrame = 0;
}

//-------------------------------------------------------------------------------------------------
UpdateSleepTime TimeOfDayOverrideUpdate::update()
{
	const TimeOfDayOverrideUpdateModuleData* d = getTimeOfDayOverrideUpdateModuleData();

	if( d->m_fadeFrames > 0 )
	{
		return updateLight();
	}

	if( d->m_activateOnCreate )
	{
		// First tick after we came into the world. We hold the night for as long as we live, so
		// there is nothing to do afterwards and onDelete does the putting back.
		if( m_activeTimeOfDay == TIME_OF_DAY_INVALID )
		{
			activateOverride();

			// Sitting the world already at our target is a legitimate do nothing. Failing to get
			// there at all is not, and it would otherwise sleep forever in silence.
			if( m_activeTimeOfDay == TIME_OF_DAY_INVALID && TheGlobalData->m_timeOfDay != (TimeOfDay)d->m_targetTimeOfDay )
			{
				DEBUG_CRASH( ("TimeOfDayOverrideUpdate: could not switch to time of day %d, check the module's TimeOfDay setting", d->m_targetTimeOfDay) );
			}
		}

		return UPDATE_SLEEP_FOREVER;
	}

	if( m_revertFrame != 0 && TheGameLogic->getFrame() >= m_revertFrame )
	{
		revertOverride();
	}

	return UPDATE_SLEEP_FOREVER;
}

//-------------------------------------------------------------------------------------------------
void TimeOfDayOverrideUpdate::onDelete()
{
	// Whether we were holding the night for our own lifetime or running a timed switch, dying with
	// it still in place must not leave the world stuck there.
	setNightModels( FALSE );
	stopLight();

	if( m_activeTimeOfDay != TIME_OF_DAY_INVALID )
	{
		revertOverride();
	}
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void TimeOfDayOverrideUpdate::crc( Xfer *xfer )
{

	// extend base class
	SpecialPowerUpdateModule::crc( xfer );

}

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version
	* 2: FadeTime dimming */
// ------------------------------------------------------------------------------------------------
void TimeOfDayOverrideUpdate::xfer( Xfer *xfer )
{

	// version
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// extend base class
	SpecialPowerUpdateModule::xfer( xfer );

	if( version >= 1 )
	{
		// active time of day
		xfer->xferInt( &m_activeTimeOfDay );

		// original time of day
		xfer->xferInt( &m_originalTimeOfDay );

		// revert frame
		xfer->xferUnsignedInt( &m_revertFrame );
	}

	if( version >= 2 )
	{
		xfer->xferInt( &m_lightStage );
		xfer->xferReal( &m_lightWeight );
		xfer->xferRGBColor( &m_lightTarget );
		xfer->xferBool( &m_nightModels );
	}

}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void TimeOfDayOverrideUpdate::loadPostProcess()
{

	// extend base class
	SpecialPowerUpdateModule::loadPostProcess();

	// Loading a game reloads the map, which puts the world back on the map's own time of day.
	// Nothing saves the global time of day, so we have to put our override back ourselves. Any
	// other holders of the same time of day are restoring the same thing, so whoever gets here
	// while the world is still elsewhere does it and the rest find it already done.
	if( m_activeTimeOfDay != TIME_OF_DAY_INVALID && TheGlobalData->m_timeOfDay != (TimeOfDay)m_activeTimeOfDay )
	{
		TheGameClient->switchTimeOfDay( (TimeOfDay)m_activeTimeOfDay );
	}

	if( m_lightStage == LIGHT_FADE_IN || m_lightStage == LIGHT_HOLD || m_lightStage == LIGHT_FADE_OUT )
	{
		s_lightHolders.push_back( this );
		GlobalLightingModifierManager::get().registerContributor( this );
	}

	// The loaded flag never went through the count, so take the hold again.
	if( m_nightModels )
	{
		m_nightModels = FALSE;
		setNightModels( TRUE );
	}

}
