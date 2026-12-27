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

#include "PreRTS.h"

#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/SpikeTrapUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/ObjectIter.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/Weapon.h"

SpikeTrapUpdateModuleData::SpikeTrapUpdateModuleData() :
	m_extensionWeapon(nullptr),
	m_affectedPlayers(1u << ENEMIES),
	m_radius(18.0f),
	m_proximityRadius(-1.0f),
	m_liftHeight(4.0f),
	m_scanFrames(2),
	m_riseFrames(2),
	m_holdFrames(60),
	m_cooldownFrames(90)
{
	m_ignoreHoldKindOf.set(KINDOF_HUGE_VEHICLE);
}

void SpikeTrapUpdateModuleData::buildFieldParse(MultiIniFieldParse& p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse fields[] =
	{
		{ "ExtensionWeapon", INI::parseWeaponTemplate, nullptr, offsetof(SpikeTrapUpdateModuleData, m_extensionWeapon) },
		{ "IgnoreTargetTypes", KindOfMaskType::parseFromINI, nullptr, offsetof(SpikeTrapUpdateModuleData, m_ignoreKindOf) },
		{ "IgnoreHoldTypes", KindOfMaskType::parseFromINI, nullptr, offsetof(SpikeTrapUpdateModuleData, m_ignoreHoldKindOf) },
		{ "AffectedPlayers", INI::parseBitString32, TheRelationshipNames, offsetof(SpikeTrapUpdateModuleData, m_affectedPlayers) },
		{ "Radius", INI::parseReal, nullptr, offsetof(SpikeTrapUpdateModuleData, m_radius) },
		{ "ProximityRadius", INI::parseReal, nullptr, offsetof(SpikeTrapUpdateModuleData, m_proximityRadius) },
		{ "LiftHeight", INI::parseReal, nullptr, offsetof(SpikeTrapUpdateModuleData, m_liftHeight) },
		{ "ScanInterval", INI::parseDurationUnsignedInt, nullptr, offsetof(SpikeTrapUpdateModuleData, m_scanFrames) },
		{ "RiseTime", INI::parseDurationUnsignedInt, nullptr, offsetof(SpikeTrapUpdateModuleData, m_riseFrames) },
		{ "HoldTime", INI::parseDurationUnsignedInt, nullptr, offsetof(SpikeTrapUpdateModuleData, m_holdFrames) },
		{ "Cooldown", INI::parseDurationUnsignedInt, nullptr, offsetof(SpikeTrapUpdateModuleData, m_cooldownFrames) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(fields);
}

SpikeTrapUpdate::SpikeTrapUpdate(Thing *thing, const ModuleData *moduleData) :
	UpdateModule(thing, moduleData),
	m_phase(ARMED),
	m_endFrame(0),
	m_proximityMode(TRUE),
	m_attackRequested(FALSE)
{
}

SpikeTrapUpdate::~SpikeTrapUpdate() {}

WeaponSlotType SpikeTrapUpdate::selectWeaponSlot(WeaponSlotType slot)
{
	Object *trap = getObject();
	if (slot == TERTIARY_WEAPON)
	{
		const UnsignedInt now = TheGameLogic->getFrame();
		if ((m_phase == ARMED || (m_phase == REARMING && now >= m_endFrame)) &&
			!trap->isEffectivelyDead() && !trap->testStatus(OBJECT_STATUS_SOLD) &&
			!trap->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
		{
			m_attackRequested = TRUE;
			setWakeFrame(trap, UPDATE_SLEEP_NONE);
		}
		return m_proximityMode ? SECONDARY_WEAPON : PRIMARY_WEAPON;
	}
	m_proximityMode = slot == SECONDARY_WEAPON;
	if (m_phase == ARMED)
	{
		setWakeFrame(trap, UPDATE_SLEEP_NONE);
	}
	return slot;
}

Bool SpikeTrapUpdate::isEligible(const Object *target, Real radius) const
{
	const Object *trap = getObject();
	const SpikeTrapUpdateModuleData *data = getSpikeTrapUpdateModuleData();
	return target != nullptr && target != trap && !target->isEffectivelyDead() && !target->isDestroyed() &&
		target->getLayer() == trap->getLayer() && (!target->isAboveTerrain() || target->isHoveringNearSurface()) &&
		target->isKindOf(KINDOF_VEHICLE) && !target->isKindOf(KINDOF_IMMOBILE) &&
		!target->isAnyKindOf(data->m_ignoreKindOf) && target->getAI() != nullptr && target->getPhysics() != nullptr &&
		(data->m_affectedPlayers & (1u << trap->getRelationship(target))) != 0 &&
		ThePartitionManager->getDistanceSquared(trap, target, FROM_CENTER_2D) <= sqr(radius);
}

Bool SpikeTrapUpdate::holds(const Object *target) const
{
	return m_phase == EXTENDED && TheGameLogic->getFrame() < m_endFrame &&
		!getObject()->testStatus(OBJECT_STATUS_SOLD) && isEligible(target, getSpikeTrapUpdateModuleData()->m_radius) &&
		!target->isAnyKindOf(getSpikeTrapUpdateModuleData()->m_ignoreHoldKindOf);
}

Bool SpikeTrapUpdate::scan(Bool catchVehicles, Bool firstContact)
{
	Object *trap = getObject();
	const SpikeTrapUpdateModuleData *data = getSpikeTrapUpdateModuleData();
	const Real radius = catchVehicles || data->m_proximityRadius < 0.0f ? data->m_radius : data->m_proximityRadius;
	if (radius <= 0.0f)
	{
		return FALSE;
	}
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(trap->getPosition(), radius, FROM_CENTER_2D);
	MemoryPoolObjectHolder hold(iter);
	Bool found = FALSE;
	for (Object *target = iter->first(); target != nullptr; target = iter->next())
	{
		if (!isEligible(target, radius) || (catchVehicles && target->isAnyKindOf(data->m_ignoreHoldKindOf)))
		{
			continue;
		}
		PhysicsBehavior *physics = target->getPhysics();
		if (!firstContact && !physics->isMotive() && physics->getSpikeTrap() == nullptr)
		{
			continue;
		}
		found = TRUE;
		if (!catchVehicles)
		{
			break;
		}
		physics->addSpikeTrap(trap->getID());
	}
	return found;
}

UpdateSleepTime SpikeTrapUpdate::update()
{
	Object *trap = getObject();
	const SpikeTrapUpdateModuleData *data = getSpikeTrapUpdateModuleData();
	const UnsignedInt now = TheGameLogic->getFrame();
	if (trap->isEffectivelyDead() || trap->testStatus(OBJECT_STATUS_SOLD))
	{
		return UPDATE_SLEEP_FOREVER;
	}
	if (trap->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || data->m_radius <= 0.0f)
	{
		return UPDATE_SLEEP(max(1u, data->m_scanFrames));
	}
	if (m_phase == REARMING && now >= m_endFrame)
	{
		m_phase = ARMED;
	}
	if (m_phase == ARMED)
	{
		const WeaponSlotType modeSlot = m_proximityMode ? SECONDARY_WEAPON : PRIMARY_WEAPON;
		WeaponSlotType currentSlot = PRIMARY_WEAPON;
		if (trap->getCurrentWeapon(&currentSlot) != nullptr && currentSlot != modeSlot &&
			trap->getWeaponInWeaponSlot(modeSlot) != nullptr)
		{
			trap->setWeaponLock(modeSlot, LOCKED_TEMPORARILY);
		}
		if (!m_attackRequested)
		{
			if (!m_proximityMode)
			{
				return UPDATE_SLEEP_FOREVER;
			}
			if (!scan(FALSE, FALSE))
			{
				return UPDATE_SLEEP(max(1u, data->m_scanFrames));
			}
		}
		m_attackRequested = FALSE;
		trap->setModelConditionState(MODELCONDITION_DEPLOYED);
		trap->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_IS_FIRING_WEAPON));
		m_phase = RISING;
		m_endFrame = now + data->m_riseFrames;
	}
	if (now < m_endFrame && m_phase != EXTENDED)
	{
		return UPDATE_SLEEP(m_endFrame - now);
	}
	if (m_phase == RISING)
	{
		m_phase = EXTENDED;
		m_endFrame = now + max(1u, data->m_holdFrames);
		if (data->m_extensionWeapon != nullptr)
		{
			TheWeaponStore->createAndFireTempWeapon(data->m_extensionWeapon, trap, trap->getPosition());
		}
		scan(TRUE, TRUE);
		return UPDATE_SLEEP_NONE;
	}
	if (now < m_endFrame)
	{
		scan(TRUE, FALSE);
		return UPDATE_SLEEP_NONE;
	}
	trap->clearModelConditionState(MODELCONDITION_DEPLOYED);
	trap->clearStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_IS_FIRING_WEAPON));
	m_phase = REARMING;
	m_endFrame = now + max(1u, data->m_cooldownFrames);
	return UPDATE_SLEEP(m_endFrame - now);
}

void SpikeTrapUpdate::crc(Xfer *xfer)
{
	UpdateModule::crc(xfer);
	xfer->xferUser(&m_phase, sizeof(m_phase));
	xfer->xferUnsignedInt(&m_endFrame);
	xfer->xferBool(&m_proximityMode);
	xfer->xferBool(&m_attackRequested);
}

void SpikeTrapUpdate::xfer(Xfer *xfer)
{
	XferVersion version = 2;
	xfer->xferVersion(&version, 2);
	UpdateModule::xfer(xfer);
	xfer->xferUser(&m_phase, sizeof(m_phase));
	xfer->xferUnsignedInt(&m_endFrame);
	if (version >= 2)
	{
		xfer->xferBool(&m_proximityMode);
		xfer->xferBool(&m_attackRequested);
	}
}

void SpikeTrapUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
	if (m_phase == RISING || m_phase == EXTENDED)
	{
		getObject()->setModelConditionState(MODELCONDITION_DEPLOYED);
		getObject()->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_IS_FIRING_WEAPON));
	}
}
