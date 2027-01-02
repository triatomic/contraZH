#pragma once

#include "GameClient/ControlBar.h"
#include "GameClient/Drawable.h"
#include "GameClient/InGameUI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/SpecialPower.h"
#include <set>

namespace LocalCapture
{
inline Bool isCapture(const CommandButton *command)
{
	if (!command || !command->getSpecialPowerTemplate())
	{
		return FALSE;
	}
	const SpecialPowerType type = command->getSpecialPowerTemplate()->getSpecialPowerType();
	return type == SPECIAL_INFANTRY_CAPTURE_BUILDING || type == SPECIAL_BLACKLOTUS_CAPTURE_BUILDING;
}

inline Bool valid(const CommandButton *command, Object *source, Object *target)
{
	return isCapture(command) && target && ThePlayerList && ThePlayerList->getLocalPlayer() && TheInGameUI &&
		target->isKindOf(KINDOF_STRUCTURE) && !target->isEffectivelyDead() && target->getDrawable() &&
		target->getShroudedStatus(ThePlayerList->getLocalPlayer()->getPlayerIndex()) == OBJECTSHROUD_CLEAR &&
		command->isValidObjectTarget(source ? source->getControllingPlayer() : ThePlayerList->getLocalPlayer(), target) &&
		TheInGameUI->canSelectedObjectsDoSpecialPower(command, target, target->getPosition(),
			InGameUI::SELECTION_ANY, command->getOptions(), source);
}

inline Object *nearest(const CommandButton *command, Object *source, const Coord3D &point,
	const std::set<ObjectID> *reserved = nullptr)
{
	if (!isCapture(command) || !TheGameLogic)
	{
		return nullptr;
	}
	Object *best = nullptr;
	Real distance = 0;
	for (Object *target = TheGameLogic->getFirstObject(); target; target = target->getNextObject())
	{
		if ((reserved && reserved->find(target->getID()) != reserved->end()) || !valid(command, source, target))
		{
			continue;
		}
		const Real dx = target->getPosition()->x - point.x;
		const Real dy = target->getPosition()->y - point.y;
		const Real candidate = dx * dx + dy * dy;
		if (!best || candidate < distance || (candidate == distance && target->getID() < best->getID()))
		{
			best = target;
			distance = candidate;
		}
	}
	return best;
}
}
