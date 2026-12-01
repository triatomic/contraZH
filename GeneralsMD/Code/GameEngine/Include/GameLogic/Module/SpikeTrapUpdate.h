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

#pragma once

#include "Common/KindOf.h"
#include "GameLogic/Module/UpdateModule.h"

class SpikeTrapUpdateModuleData : public UpdateModuleData
{
public:
	SpikeTrapUpdateModuleData();
	static void buildFieldParse(MultiIniFieldParse& p);

	WeaponTemplate *m_extensionWeapon;
	KindOfMaskType m_ignoreKindOf;
	KindOfMaskType m_ignoreHoldKindOf;
	UnsignedInt m_affectedPlayers;
	Real m_radius;
	Real m_proximityRadius;
	Real m_liftHeight;
	UnsignedInt m_scanFrames;
	UnsignedInt m_riseFrames;
	UnsignedInt m_holdFrames;
	UnsignedInt m_cooldownFrames;
};

class SpikeTrapUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(SpikeTrapUpdate, "SpikeTrapUpdate")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(SpikeTrapUpdate, SpikeTrapUpdateModuleData);

public:
	SpikeTrapUpdate(Thing *thing, const ModuleData *moduleData);
	virtual UpdateSleepTime update() override;
	virtual SleepyUpdatePhase getUpdatePhase() const override { return PHASE_INITIAL; }

	WeaponSlotType selectWeaponSlot(WeaponSlotType slot);
	Bool holds(const Object *target) const;
	Real getLiftHeight() const { return getSpikeTrapUpdateModuleData()->m_liftHeight; }

private:
	enum Phase { ARMED, RISING, EXTENDED, REARMING };

	Bool isEligible(const Object *target, Real radius) const;
	Bool scan(Bool catchVehicles, Bool firstContact);

	Phase m_phase;
	UnsignedInt m_endFrame;
	Bool m_proximityMode;
	Bool m_attackRequested;
};
