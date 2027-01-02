#pragma once

#include "Common/GlobalData.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Drawable.h"
#include "GameClient/InGameUI.h"
#include "GameClient/Keyboard.h"
#include "GameLogic/Object.h"

namespace QueuedTargeting
{
inline Bool canQueue(const CommandButton *command, const Coord3D *position)
{
	if (!command || !position || !TheKeyboard ||
		!TheKeyboard->isShift() || !TheInGameUI || !command->getSpecialPowerTemplate() ||
		(command->getCommandType() != GUI_COMMAND_SPECIAL_POWER) ||
		(command->getOptions() & (NEED_N_TARGET_POS | SINGLE_USE_COMMAND)) ||
		!(command->getOptions() & (COMMAND_OPTION_NEED_OBJECT_TARGET | NEED_TARGET_POS)))
	{
		return FALSE;
	}
	const DrawableList *selected = TheInGameUI->getAllSelectedLocalDrawables();
	for (DrawableList::const_iterator it = selected->begin(); it != selected->end(); ++it)
	{
		Object *source = (*it)->getObject();
		if (source && !source->isEffectivelyDead() && source->getAIUpdateInterface() &&
			(!TheControlBar || TheControlBar->isSmartSelectionFocused(source)) &&
			source->getSpecialPowerModule(command->getSpecialPowerTemplate()))
		{
			return TRUE;
		}
	}
	return FALSE;
}
}
