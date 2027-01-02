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

// FILE: PoisonedBehavior.h /////////////////////////////////////////////////////////////////////////
// Author: Graham Smallwood, July 2002
// Desc:   Behavior that reacts to poison Damage by continuously damaging us further in an Update
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Module/DamageModule.h"
#include "GameLogic/Module/UpdateModule.h"

class Player;
class UpgradeTemplate;

// Ordered by strength: a running tier is only replaced by an equal or higher one
enum PoisonTier
{
	POISON_TIER_PLAIN = 0,
	POISON_TIER_BETA = 1,
	POISON_TIER_GAMMA = 2,

	POISON_TIER_COUNT
};

//-------------------------------------------------------------------------------------------------
struct PoisonTierData
{
	UnsignedInt m_damageIntervalData;	// How often I retake poison damage dealt me
	UnsignedInt m_durationData;					// And how long after the last poison dose I am poisoned
	Real m_damageBonus;
	AsciiString m_triggeredBy;
	mutable const UpgradeTemplate *m_upgrade;
};

//-------------------------------------------------------------------------------------------------
class PoisonedBehaviorModuleData : public UpdateModuleData
{
public:
	PoisonTierData m_tier[POISON_TIER_COUNT];
	Bool m_plainDurationSet;
	mutable Bool m_upgradesResolved;
	mutable Bool m_hasAnyTierUpgrade;

	PoisonedBehaviorModuleData();

	static void buildFieldParse(MultiIniFieldParse& p);

	// A tier interval or duration of 0 falls back to the plain value
	UnsignedInt getDamageInterval( PoisonTier tier, const Object* victim ) const;
	UnsignedInt getDuration( PoisonTier tier, const Object* victim ) const;
	Real getDamageBonus( PoisonTier tier ) const;
	// Upgrade.ini is not parsed yet when this module data is, so resolve on first use
	void resolveUpgrades() const;

private:

};

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
class PoisonedBehavior : public UpdateModule,
												 public DamageModuleInterface
{

	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( PoisonedBehavior, "PoisonedBehavior" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( PoisonedBehavior, PoisonedBehaviorModuleData )

public:
    UnsignedInt getPoisonExpiryFrame() const { return m_poisonOverallStopFrame; }


	PoisonedBehavior( Thing *thing, const ModuleData* moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static Int getInterfaceMask() { return UpdateModule::getInterfaceMask() | (MODULEINTERFACE_DAMAGE); }

	// BehaviorModule
	virtual DamageModuleInterface* getDamage() override { return this; }

	// DamageModuleInterface
	virtual void onDamage( DamageInfo *damageInfo ) override;
	virtual void onHealing( DamageInfo *damageInfo ) override;
	virtual void onBodyDamageStateChange(const DamageInfo* damageInfo, BodyDamageType oldState, BodyDamageType newState) override { }

	// UpdateInterface
	virtual UpdateSleepTime update() override;
	// Disabled conditions to process (we should still poison disabled things)
	virtual DisabledMaskType getDisabledTypesToProcess() const override { return DISABLEDMASK_ALL; }

	// Shared with GasBehavior, so both read attacker upgrades the same way
	static void findAttacker( const DamageInfo *damageInfo, const Object *&attacker, const Player *&player );
	static Bool attackerHasUpgrade( const UpgradeTemplate *upgrade, const Player *player, const Object *attacker );

protected:

	void startPoisonedEffects( const DamageInfo *damageInfo );
	void stopPoisonedEffects();
	UpdateSleepTime calcSleepTime();
	PoisonTier resolveTier( const DamageInfo *damageInfo ) const;

private:
	UnsignedInt		m_poisonDamageFrame;
	UnsignedInt		m_poisonOverallStopFrame;
	Real					m_poisonDamageAmount;
	ObjectID			m_poisonSource;
	DeathType			m_deathType;
	PoisonTier		m_activeTier;
	Bool					m_applyingTickDamage;	// guards against our own poison ticks retriggering us

};
