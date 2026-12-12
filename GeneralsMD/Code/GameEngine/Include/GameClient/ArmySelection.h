#pragma once

#include "GameLogic/Object.h"
#include "GameLogic/Weapon.h"

inline Bool matchesArmySelection(const Object *object, KindOfMaskType required, KindOfMaskType excluded)
{
    if (!object)
    {
        return FALSE;
    }
    if (excluded.test(KINDOF_IGNORES_SELECT_ALL) &&
        !object->isKindOf(KINDOF_STRUCTURE) && !object->isKindOf(KINDOF_DOZER) &&
        !object->isKindOf(KINDOF_HARVESTER) && !object->isKindOf(KINDOF_MONEY_HACKER))
    {
        for (Int slot = 0; slot < WEAPONSLOT_COUNT; ++slot)
        {
            const Weapon *weapon = object->getWeaponInWeaponSlot((WeaponSlotType)slot);
            if (weapon && (weapon->getDamageType() == DAMAGE_HAZARD_CLEANUP || weapon->getDamageType() == DAMAGE_HEALING))
            {
                excluded.set(KINDOF_IGNORES_SELECT_ALL, FALSE);
                break;
            }
        }
    }
    return object->isKindOfMulti(required, excluded);
}
