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

// FILE: TempWeaponBonusHelper.h ////////////////////////////////////////////////////////////////////////
// Author: Graham Smallwood, June 2003
// Desc:   Object helper - Clears Temporary weapon bonus effects
///////////////////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"
#include "Common/Xfer.h"

#include "GameLogic/Module/TempWeaponBonusHelper.h"

#include "GameClient/Drawable.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/Weapon.h"

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
TempWeaponBonusHelper::TempWeaponBonusHelper( Thing *thing, const ModuleData *modData ) : ObjectHelper( thing, modData )
{
	m_currentBonus = WEAPONBONUSCONDITION_INVALID;
	m_currentTint = TINT_STATUS_INVALID;
	m_frameToRemove = 0;
	m_tempLocomotorLevel = 0;
	m_tempLocomotorSpeed = 1.0f;
	m_tempLocomotorEndFrame = 0;

	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
TempWeaponBonusHelper::~TempWeaponBonusHelper()
{

}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
UpdateSleepTime TempWeaponBonusHelper::update()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_frameToRemove <= now)
	{
		clearTempWeaponBonus();
	}
	if (m_tempLocomotorLevel && m_tempLocomotorEndFrame <= now)
	{
		setTempLocomotor(0, 1.0f);
		m_tempLocomotorEndFrame = 0;
	}
	return getNextBonusUpdate(now);
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
UpdateSleepTime TempWeaponBonusHelper::getNextBonusUpdate(UnsignedInt now) const
{
	UnsignedInt delay = UPDATE_SLEEP_FOREVER;
	if (m_currentBonus != WEAPONBONUSCONDITION_INVALID)
	{
		delay = m_frameToRemove > now ? m_frameToRemove - now : UPDATE_SLEEP_NONE;
	}
	if (m_tempLocomotorLevel)
	{
		const UnsignedInt locomotorDelay = m_tempLocomotorEndFrame > now ? m_tempLocomotorEndFrame - now : UPDATE_SLEEP_NONE;
		if (locomotorDelay < delay)
		{
			delay = locomotorDelay;
		}
	}
	return UPDATE_SLEEP(delay);
}

void TempWeaponBonusHelper::applyTempLocomotor(Int level, Real speed, UnsignedInt duration)
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if (level < 1 || level > 3 || !(speed > 0.0f) || !duration ||
		(level < m_tempLocomotorLevel && m_tempLocomotorEndFrame > now))
	{
		return;
	}

	setTempLocomotor(level, speed);
	m_tempLocomotorEndFrame = now + duration;
	setWakeFrame(getObject(), getNextBonusUpdate(now));
}

void TempWeaponBonusHelper::setTempLocomotor(Int level, Real speed)
{
	static const ModelConditionFlagType conditions[] =
	{
		MODELCONDITION_INVALID,
		MODELCONDITION_TEMP_LOCOMOTOR_ONE,
		MODELCONDITION_TEMP_LOCOMOTOR_TWO,
		MODELCONDITION_TEMP_LOCOMOTOR_THREE
	};

	if (m_tempLocomotorLevel != level)
	{
		getObject()->clearAndSetModelConditionState(conditions[m_tempLocomotorLevel], conditions[level]);
		m_tempLocomotorLevel = level;
	}
	if (m_tempLocomotorSpeed != speed)
	{
		m_tempLocomotorSpeed = speed;
		updateLocomotorSpeed();
	}
}

void TempWeaponBonusHelper::updateLocomotorSpeed()
{
	AIUpdateInterface* ai = getObject()->getAIUpdateInterface();
	if (ai && ai->getCurLocomotor())
	{
		ai->getCurLocomotor()->setTempLocomotorSpeed(m_tempLocomotorSpeed);
		if (ai->getGroup())
		{
			ai->getGroup()->recomputeGroupSpeed();
		}
	}
}

void TempWeaponBonusHelper::clearTempWeaponBonus()
{
	if( m_currentBonus != WEAPONBONUSCONDITION_INVALID )
	{
		getObject()->clearWeaponBonusCondition(m_currentBonus);
		m_currentBonus = WEAPONBONUSCONDITION_INVALID;
		m_frameToRemove = 0;

		if (getObject()->getDrawable())
		{
			if (m_currentTint > TINT_STATUS_INVALID && m_currentTint < TINT_STATUS_COUNT) {
				getObject()->getDrawable()->clearTintStatus(m_currentTint);
				m_currentTint = TINT_STATUS_INVALID;
			}

			// getObject()->getDrawable()->clearTintStatus(TINT_STATUS_FRENZY);
			//      if (getObject()->isKindOf(KINDOF_INFANTRY))
			//        getObject()->getDrawable()->setSecondMaterialPassOpacity( 0.0f );
		}
	}
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void TempWeaponBonusHelper::doTempWeaponBonus( WeaponBonusConditionType status, UnsignedInt duration, TintStatus tintStatus)
{
	// Clear any different status we may have.  Re-getting the same status will just reset the timer
	if( m_currentBonus != status )
		clearTempWeaponBonus();

	getObject()->setWeaponBonusCondition(status);
	m_currentBonus = status;
	m_frameToRemove = TheGameLogic->getFrame() + duration;

	if (getObject()->getDrawable())
	{
		if (tintStatus > TINT_STATUS_INVALID && tintStatus < TINT_STATUS_COUNT) {
			getObject()->getDrawable()->setTintStatus(tintStatus);
			m_currentTint = tintStatus;
		}

		// getObject()->getDrawable()->setTintStatus(TINT_STATUS_FRENZY);

		//    if (getObject()->isKindOf(KINDOF_INFANTRY))
		//      getObject()->getDrawable()->setSecondMaterialPassOpacity( 1.0f );
	}

	setWakeFrame(getObject(), getNextBonusUpdate(TheGameLogic->getFrame()));
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void TempWeaponBonusHelper::crc( Xfer *xfer )
{

	// object helper crc
	ObjectHelper::crc( xfer );
	if (m_tempLocomotorLevel)
	{
		xfer->xferInt(&m_tempLocomotorLevel);
		xfer->xferReal(&m_tempLocomotorSpeed);
		xfer->xferUnsignedInt(&m_tempLocomotorEndFrame);
	}

}

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info;
	* 1: Initial version
	* 2: Active temporary locomotor */
// ------------------------------------------------------------------------------------------------
void TempWeaponBonusHelper::xfer( Xfer *xfer )
{

	// version
	const XferVersion currentVersion = 2;
	XferVersion version = m_tempLocomotorLevel ? currentVersion : 1;
	xfer->xferVersion( &version, currentVersion );

	// object helper base class
	ObjectHelper::xfer( xfer );

	xfer->xferUser( &m_currentBonus, sizeof(WeaponBonusConditionType) );// an enum
	xfer->xferUser( &m_currentTint, sizeof(TintStatus) );// an enum
	xfer->xferUnsignedInt( &m_frameToRemove );
	if (version >= 2)
	{
		xfer->xferInt(&m_tempLocomotorLevel);
		xfer->xferReal(&m_tempLocomotorSpeed);
		xfer->xferUnsignedInt(&m_tempLocomotorEndFrame);
	}

}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void TempWeaponBonusHelper::loadPostProcess()
{

	// object helper base class
	ObjectHelper::loadPostProcess();
	if (m_tempLocomotorLevel)
	{
		updateLocomotorSpeed();
	}

}

