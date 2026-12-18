#pragma once

#include <vector>
#include <cfloat>
#include "Common/DrawModule.h"
#include "GameClient/Drawable.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/UpdateModule.h"

namespace RallyFootprint
{
const Real routePadding = 8.0f; // Four units to the selection line and another four to the route.
struct Footprint
{
	Coord3D center;
	Real c, s, rx, ry;

	explicit Footprint(Object *obj, Real padding = 3.0f) : center(*obj->getPosition()),
		c((Real)Cos(obj->getOrientation())), s((Real)Sin(obj->getOrientation()))
	{
		const GeometryInfo &g = obj->getGeometryInfo();
		rx = g.getMajorRadius() + padding;
		ry = (g.getGeomType() == GEOMETRY_BOX ? g.getMinorRadius() : g.getMajorRadius()) + padding;
	}
	Coord3D local(const Coord3D &p) const
	{
		Coord3D result = {(p.x - center.x) * c + (p.y - center.y) * s,
			-(p.x - center.x) * s + (p.y - center.y) * c, 0};
		return result;
	}
	Coord3D world(Real x, Real y) const
	{
		Coord3D result = {center.x + x * c - y * s, center.y + x * s + y * c, center.z};
		return result;
	}
	Bool contains(const Coord3D &p) const
	{
		const Coord3D q = local(p);
		return fabsf(q.x) < rx - 0.05f && fabsf(q.y) < ry - 0.05f;
	}
	Coord3D corridorExit(const Coord3D &inside, const Coord3D &outside) const
	{
		const Coord3D a = local(inside), b = local(outside);
		const Real from[] = {a.x, a.y}, delta[] = {b.x - a.x, b.y - a.y};
		const Real extent[] = {rx, ry};
		Real first = -FLT_MAX, last = FLT_MAX;
		Bool intersects = TRUE;
		for (Int axis = 0; axis < 2; ++axis)
		{
			if (fabsf(delta[axis]) < 0.00001f)
			{
				intersects = intersects && fabsf(from[axis]) <= extent[axis];
			}
			else
			{
				const Real t1 = (-extent[axis] - from[axis]) / delta[axis];
				const Real t2 = (extent[axis] - from[axis]) / delta[axis];
				first = __max(first, __min(t1, t2));
				last = __min(last, __max(t1, t2));
			}
		}
		if (intersects && last >= first && last != FLT_MAX)
		{
			return world(__max(-rx, __min(rx, a.x + delta[0] * last)),
				__max(-ry, __min(ry, a.y + delta[1] * last)));
		}
		// Exit bones outside the footprint still attach to its nearest edge.
		Real x = __max(-rx, __min(rx, a.x)), y = __max(-ry, __min(ry, a.y));
		if (rx - fabsf(x) <= ry - fabsf(y))
		{
			x = x < 0.0f ? -rx : rx;
		}
		else
		{
			y = y < 0.0f ? -ry : ry;
		}
		return world(x, y);
	}
	Bool crosses(const Coord3D &a, const Coord3D &b) const
	{
		const Coord3D p = local(a), q = local(b);
		const Real from[] = {p.x, p.y}, delta[] = {q.x - p.x, q.y - p.y};
		const Real extent[] = {rx - 0.05f, ry - 0.05f};
		Real first = 0.0f, last = 1.0f;
		for (Int axis = 0; axis < 2; ++axis)
		{
			if (fabsf(delta[axis]) < 0.00001f)
			{
				if (fabsf(from[axis]) >= extent[axis])
				{
					return FALSE;
				}
			}
			else
			{
				const Real t1 = (-extent[axis] - from[axis]) / delta[axis];
				const Real t2 = (extent[axis] - from[axis]) / delta[axis];
				first = __max(first, __min(t1, t2));
				last = __min(last, __max(t1, t2));
				if (first >= last)
				{
					return FALSE;
				}
			}
		}
		return last > first;
	}
};

inline Real distance(const Coord3D &a, const Coord3D &b)
{
 const Real dx = a.x - b.x, dy = a.y - b.y;
 return sqrtf(dx * dx + dy * dy);
}

inline Footprint footprint(Object *source, Real padding)
{
	Footprint result(source, padding);
	Drawable *draw = source->getDrawable();
	for (DrawModule **m = draw ? draw->getDrawModules() : nullptr; m && *m; ++m)
	{
		ObjectDrawInterface *part = (*m)->getObjectDrawInterface();
		Coord2D size, axis;
		if (part && part->getRallyFootprint(result.center, axis, size))
		{
			result.c = axis.x;
			result.s = axis.y;
			result.rx = size.x + padding;
			result.ry = size.y + padding;
			break;
		}
	}
	return result;
}

inline Coord3D displayedFlag(Object *source, const Coord3D &flag)
{
	if (source && source->isKindOf(KINDOF_STRUCTURE))
	{
		const Footprint border = footprint(source, routePadding);
		if (border.contains(flag))
		{
			Coord3D end = border.corridorExit(flag, flag);
			end.z = TheTerrainLogic->getLayerHeight(end.x, end.y, TheTerrainLogic->getLayerForDestination(&end));
			return end;
		}
	}
	return flag;
}

inline void build(Object *source, const Coord3D &destination, std::vector<Coord3D> &path)
{
	path.clear();
	ExitInterface *exit = source ? source->getObjectExitInterface() : nullptr;
	Coord3D start, natural;
	if (!exit || !exit->getNaturalRallyPoint(natural, FALSE))
	{
		return;
	}
	if (!exit->getExitPosition(start))
	{
		start = *source->getPosition();
	}
	const Bool structure = source->isKindOf(KINDOF_STRUCTURE);
	if (distance(start, natural) < 0.05f && (!structure || source->isKindOf(KINDOF_FS_AIRFIELD)))
	{
		path.push_back(start);
		path.push_back(destination);
		return;
	}
	if (distance(start, natural) < 0.05f)
	{
		natural = destination;
		if (distance(start, natural) < 0.05f)
		{
			natural.x += cosf(source->getOrientation());
			natural.y += sinf(source->getOrientation());
		}
	}
	const Footprint base = footprint(source, structure ? routePadding : 0.0f);
	const Coord3D door = base.corridorExit(start, natural);
	const Coord3D contact = footprint(source, 0.0f).corridorExit(start, natural);
	path.push_back(contact);
	if (structure && distance(contact, door) > 0.05f)
	{
		path.push_back(door);
	}
	Coord3D end = destination;
	if (structure && base.contains(end))
	{
		end = base.corridorExit(end, end);
	}
	if (!base.crosses(door, end) || base.contains(end))
	{
		if (distance(path.back(), end) > 0.05f)
		{
			path.push_back(end);
		}
		return;
	}

	// Use only corners that the building actually hides from its doorway.
	Coord3D nodes[6] = {door, base.world(-base.rx, -base.ry), base.world(base.rx, -base.ry),
		base.world(base.rx, base.ry), base.world(-base.rx, base.ry), end};
	Real costs[6] = {0.0f, FLT_MAX, FLT_MAX, FLT_MAX, FLT_MAX, FLT_MAX};
	Int parents[6] = {-1, -1, -1, -1, -1, -1};
	Bool visited[6] = {FALSE, FALSE, FALSE, FALSE, FALSE, FALSE};
	for (Int pass = 0; pass < 6; ++pass)
	{
		Int nearest = -1;
		for (Int i = 0; i < 6; ++i)
		{
			if (!visited[i] && costs[i] < FLT_MAX && (nearest < 0 || costs[i] < costs[nearest]))
			{
				nearest = i;
			}
		}
		if (nearest < 0 || nearest == 5)
		{
			break;
		}
		visited[nearest] = TRUE;
		for (Int i = 1; i < 6; ++i)
		{
			const Real cost = costs[nearest] + distance(nodes[nearest], nodes[i]);
			if (!visited[i] && cost < costs[i] && !base.crosses(nodes[nearest], nodes[i]))
			{
				costs[i] = cost;
				parents[i] = nearest;
			}
		}
	}
	std::vector<Coord3D> suffix;
	for (Int i = 5; i > 0; i = parents[i])
	{
		if (parents[i] < 0 || distance(nodes[i], nodes[parents[i]]) > 0.05f)
		{
			suffix.insert(suffix.begin(), nodes[i]);
		}
	}
	for (size_t i = 0; i < suffix.size(); ++i)
	{
		if (!structure || i + 1 == suffix.size())
		{
			path.push_back(suffix[i]);
			continue;
		}
		const Coord3D before = path.back(), corner = suffix[i], after = suffix[i + 1];
		const Real inLength = distance(before, corner), outLength = distance(corner, after);
		const Real trim = __min(routePadding,
			0.5f * __min(inLength, outLength));
		if (trim <= 0.05f)
		{
			path.push_back(corner);
			continue;
		}
		for (Int sample = 0; sample <= 6; ++sample)
		{
			const Real t = sample / 6.0f;
			const Real entry = (1.0f - t) * (1.0f - t) * trim / inLength, leave = t * t * trim / outLength;
			Coord3D point = {corner.x + (before.x - corner.x) * entry + (after.x - corner.x) * leave,
				corner.y + (before.y - corner.y) * entry + (after.y - corner.y) * leave, corner.z};
			path.push_back(point);
		}
	}
}

}
