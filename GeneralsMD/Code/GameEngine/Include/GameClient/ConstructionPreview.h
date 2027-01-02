#pragma once

#include "Common/ThingTemplate.h"
#include "GameClient/Keyboard.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/DozerAIUpdate.h"
#include <map>

inline Real constructionSecondsRemaining(const Object *building)
{
	static UnsignedInt frame = ~0u;
	static const GameLogic *game = nullptr;
	static std::map<ObjectID, Real> rates;
	if (game != TheGameLogic || frame != TheGameLogic->getFrame())
	{
		if (game != TheGameLogic || frame > TheGameLogic->getFrame())
		{
			rates.clear();
		}
		game = TheGameLogic;
		frame = TheGameLogic->getFrame();
		for (std::map<ObjectID, Real>::iterator it = rates.begin(); it != rates.end();)
		{
			const Object *target = TheGameLogic->findObjectByID(it->first);
			if (!target || !target->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
			{
				rates.erase(it++);
			}
			else
			{
				++it;
			}
		}
		std::map<ObjectID, Real> activeRates;
		for (Object *worker = TheGameLogic->getFirstObject(); worker; worker = worker->getNextObject())
		{
			AIUpdateInterface *ai = worker->getAIUpdateInterface();
			DozerAIInterface *dozer = ai ? ai->getDozerAIInterface() : nullptr;
			if (!dozer || worker->isEffectivelyDead() || worker->isDisabled() || worker->getContainedBy() ||
				dozer->getCurrentTask() != DOZER_TASK_BUILD || dozer->getBuildSubTask() != DOZER_DO_BUILD_AT_DOCK)
			{
				continue;
			}
			Object *target = TheGameLogic->findObjectByID(dozer->getTaskTarget(DOZER_TASK_BUILD));
			if (target && target->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
			{
				const Int frames = target->getTemplate()->calcTimeToBuild(worker->getControllingPlayer());
				activeRates[target->getID()] += 100.0f / __max(1, frames);
			}
		}
		for (std::map<ObjectID, Real>::const_iterator it = activeRates.begin(); it != activeRates.end(); ++it)
		{
			rates[it->first] = it->second;
		}
	}
	if (!building->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || building->getConstructionPercent() >= 100.0f)
	{
		return 0.0f;
	}
	Real rate = rates[building->getID()];
	if (rate <= 0.0f)
	{
		const Object *builder = TheGameLogic->findObjectByID(building->getBuilderID());
		const Int frames = building->getTemplate()->calcTimeToBuild(builder ?
			builder->getControllingPlayer() : building->getControllingPlayer());
		rate = 100.0f / __max(1, frames);
	}
	return __max(0.1f, (100.0f - building->getConstructionPercent()) / rate / LOGICFRAMES_PER_SECOND);
}
