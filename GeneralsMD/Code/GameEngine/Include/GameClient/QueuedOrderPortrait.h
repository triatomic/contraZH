#pragma once
#include "Common/ThingFactory.h"
#include "Common/SpecialPower.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Display.h"
#include "GameLogic/CommandSequence.h"

namespace
{
const Image *queuedOrderPortrait(Object *unit, const CommandSequence::OrderPortrait &order)
{
    typedef CommandSequence Q;
    if (order.type == Q::COMMAND_DOZER_CONSTRUCT || order.type == Q::COMMAND_DOZER_CONSTRUCT_LINE)
    {
        const ThingTemplate *building = TheThingFactory->findByTemplateID(order.buildTemplate);
        return building ? building->getButtonImage() : nullptr;
    }
    if (order.type == Q::COMMAND_DO_MOVETO || order.type == Q::COMMAND_DO_REVERSE_MOVETO)
    {
        return nullptr;
    }
    const CommandSet *set = TheControlBar->findCommandSet(unit->getCommandSetString());
    for (Int i = 0; set && i < MAX_COMMANDS_PER_SET; ++i)
    {
        const CommandButton *button = set->getCommandButton(i);
        if (!button || !button->getButtonImage())
        {
            continue;
        }
        GUICommandType cmd = button->getCommandType();
        switch (order.type)
        {
            case Q::COMMAND_DO_WEAPON:
            case Q::COMMAND_DO_WEAPON_AT_LOCATION:
                if (cmd == GUI_COMMAND_FIRE_WEAPON && button->getWeaponSlot() == order.weapon && button->getMaxShotsToFire() == order.shots)
                {
                    return button->getButtonImage();
                }
                break;
            case Q::COMMAND_DO_ATTACK_MOVETO:
            case Q::COMMAND_DO_ATTACK_OBJECT:
            case Q::COMMAND_DO_FORCE_ATTACK_OBJECT:
                if (cmd == GUI_COMMAND_ATTACK_MOVE)
                {
                    return button->getButtonImage();
                }
                break;
            case Q::COMMAND_DO_GUARD_POSITION:
            case Q::COMMAND_DO_GUARD_OBJECT:
                if ((cmd == GUI_COMMAND_GUARD && order.guard == GUARDMODE_NORMAL) ||
                    (cmd == GUI_COMMAND_GUARD_WITHOUT_PURSUIT && order.guard == GUARDMODE_GUARD_WITHOUT_PURSUIT) ||
                    (cmd == GUI_COMMAND_GUARD_FLYING_UNITS_ONLY && order.guard == GUARDMODE_GUARD_FLYING_UNITS_ONLY))
                {
                    return button->getButtonImage();
                }
                break;
            case Q::COMMAND_DO_SPECIAL_POWER:
            case Q::COMMAND_DO_SPECIAL_POWER_AT_POSITION:
            case Q::COMMAND_DO_MOVING_SPECIAL_POWER_AT_POSITION:
            case Q::COMMAND_DO_SPECIAL_POWER_AT_OBJECT:
                if (button->getSpecialPowerTemplate() && button->getSpecialPowerTemplate()->getID() == order.power &&
                    button->getOptions() == order.options)
                {
                    return button->getButtonImage();
                }
                break;
            case Q::COMMAND_TOGGLE_DEPLOY:
            case Q::COMMAND_DO_EVACUATE:
            case Q::COMMAND_DO_COMBATDROP:
            case Q::COMMAND_INTERNET_HACK:
                if ((order.type == Q::COMMAND_TOGGLE_DEPLOY && cmd == GUI_COMMAND_TOGGLE_DEPLOY) ||
                    (order.type == Q::COMMAND_DO_EVACUATE && cmd == GUI_COMMAND_EVACUATE) ||
                    (order.type == Q::COMMAND_DO_COMBATDROP && cmd == GUI_COMMAND_COMBATDROP) ||
                    (order.type == Q::COMMAND_INTERNET_HACK && cmd == GUI_COMMAND_HACK_INTERNET))
                {
                    return button->getButtonImage();
                }
                break;
            default:
                break;
        }
    }
    return unit->getTemplate()->getButtonImage();
}

void drawQueuedPortrait(const Image *icon, Int x, Int y, Int radius, Color rim)
{
    TheDisplay->drawImageCircle(nullptr, x, y, radius, rim);
    TheDisplay->drawImageCircle(icon, x, y, radius - 2, icon ? 0xFFFFFFFF : 0xE0202822);
    if (!icon)
    {
        const Int r = radius / 2;
        TheDisplay->drawLine(x-r, y+r, x+r, y-r, 2, 0xFFFFFFFF);
        TheDisplay->drawLine(x+r, y-r, x, y-r, 2, 0xFFFFFFFF);
        TheDisplay->drawLine(x+r, y-r, x+r, y, 2, 0xFFFFFFFF);
    }
}
}
