#pragma once

#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"

namespace AreaBonus
{
inline const Object *location(const Object *unit)
{
	while (unit->getContainedBy())
		unit = unit->getContainedBy();
	return unit;
}

inline bool inTunnel(const Object *unit, const Object *root)
{
	return unit != root && root->getContain() && root->getContain()->isTunnelContain();
}

// Shared tunnel storage is one interior, with no single position on the map.
inline bool shareSpace(const Object *a, const Object *b)
{
	const Object *rootA = location(a), *rootB = location(b);
	if (inTunnel(a, rootA) || inTunnel(b, rootB))
		return inTunnel(a, rootA) && inTunnel(b, rootB) &&
			rootA->getContain()->getContainedItemsList() == rootB->getContain()->getContainedItemsList();
	return true;
}

template <typename Visitor>
void visitContents(Object *unit, Visitor &visit, bool sharedStorage = false)
{
	ContainModuleInterface *container = unit->getContain();
	if (!container || (container->isTunnelContain() && !sharedStorage))
		return;
	const ContainedItemsList *riders = container->getContainedItemsList();
	if (!riders)
		return;
	for (Object *rider : *riders)
	{
		if (!rider || (!sharedStorage && rider->getContainedBy() != unit) || rider->isEffectivelyDead())
			continue;
		visit(rider);
		visitContents(rider, visit);
	}
}

// Visit each physical unit once, even when an exposed rider is also in the spatial index.
template <typename Visitor>
void forEachInRange(Object *source, Real radius, DistanceCalculationType distance, Visitor visit)
{
	Object *root = source;
	while (root->getContainedBy())
		root = root->getContainedBy();
	if (inTunnel(source, root))
	{
		visitContents(root, visit, true);
		return;
	}
	ObjectIterator *nearby = ThePartitionManager->iterateObjectsInRange(root, radius, distance, nullptr);
	MemoryPoolObjectHolder hold(nearby);
	visit(root);
	visitContents(root, visit);
	for (Object *obj = nearby->first(); obj; obj = nearby->next())
	{
		if (obj == root || obj->getContainedBy() || obj->isEffectivelyDead())
			continue;
		visit(obj);
		visitContents(obj, visit);
	}
}
} // namespace AreaBonus
