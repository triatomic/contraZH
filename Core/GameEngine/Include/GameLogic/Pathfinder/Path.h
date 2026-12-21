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

#include "Common/GameMemory.h"
#include "Common/Snapshot.h"
#include "GameLogic/LocomotorSet.h"

#include <vector>

class Object;
class PathNode;

#if RTS_ZEROHOUR
struct TeamRouteThreat
{
	ObjectID id;
	Coord3D position;
	Real radius;
	Real firingRadius;
};
typedef std::vector<TeamRouteThreat> TeamRouteThreats;
#endif

struct ClosestPointOnPathInfo
{
	Real								distAlongPath;
	Coord3D							posOnPath;
	PathfindLayerEnum		layer;
};

/**
 * This class encapsulates a "path" returned by the Pathfinder.
 */
class Path : public MemoryPoolObject, public Snapshot
{
public:
	Path();

	PathNode *getFirstNode() { return m_path; }
	PathNode *getLastNode() { return m_pathTail; }
#if RTS_ZEROHOUR
	const TeamRouteThreats &getTeamRouteThreats() const { return m_teamRouteThreats; }
	void setTeamRouteThreats(const TeamRouteThreats &threats) { m_teamRouteThreats = threats; }
#endif

	void updateLastNode( const Coord3D *pos );

	void prependNode( const Coord3D *pos, PathfindLayerEnum layer );				///< Create a new node at the head of the path
	void appendNode( const Coord3D *pos, PathfindLayerEnum layer );				///< Create a new node at the end of the path
	void setBlockedByAlly(Bool blocked) {m_blockedByAlly = blocked;}
	Bool getBlockedByAlly() {return m_blockedByAlly;}
	void optimize( const Object *obj, LocomotorSurfaceTypeMask acceptableSurfaces, Bool blocked, Int requiredWaterLevel);			///< Optimize the path to discard redundant nodes

	void optimizeGroundPath( Bool crusher, Int diameter );			///< Optimize the ground path to discard redundant nodes

	/// Given a location, return nearest location on path, and along-path dist to end as function result
	void computePointOnPath( const Object *obj, const LocomotorSet& locomotorSet, const Coord3D& pos, ClosestPointOnPathInfo& out);

	/// Given a location, return nearest location on path, and along-path dist to end as function result
	void peekCachedPointOnPath( Coord3D& pos ) const {pos = m_cpopOut.posOnPath;}

	/// Given a flight path, compute the distance to goal (0 if we are past it) & return the goal pos.
	Real computeFlightDistToGoal( const Coord3D *pos, Coord3D& goalPos );

	/// Given a location, return closest location on path, and along-path dist to end as function result
	void markOptimized() {m_isOptimized = true;}

	inline Bool needCheckBridges( void ) const { return m_moveUnderBridges != 0U; };

	static inline UnsignedShort layerIndexToBitFlag(UnsignedShort layer_index) {
		return static_cast<UnsignedShort>(1u << layer_index);
	};

	inline void setPathBelowBridge(PathfindLayerEnum layer) { BitSet(m_moveUnderBridges, layerIndexToBitFlag(static_cast<UnsignedShort>(layer))); };
	inline Bool isPathBelowBridge(UnsignedShort layer_index) { return BitIsSet(m_moveUnderBridges, layerIndexToBitFlag(layer_index)); };

protected:
	// snapshot interface
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

protected:
	enum {MAX_CPOP=20};			///< Max times we will return the cached cpop.
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( Path, "PathPool" );							///< @todo Set real numbers for mem alloc

	PathNode*		m_path;															///< The list of PathNode objects that define the path
	PathNode*		m_pathTail;
	Bool				m_isOptimized;											///< True if the path has been optimized
	Bool				m_blockedByAlly;										///< An ally needs to move off of this path.
	// caching info for computePointOnPath.
	Bool										m_cpopValid;
	Int											m_cpopCountdown;				///< We only return the same cpop MAX_CPOP times.  It is occasionally possible to get stuck.
	Coord3D									m_cpopIn;
	ClosestPointOnPathInfo	m_cpopOut;
	const PathNode*					m_cpopRecentStart;

	// Stores opened/destroyed bridges that this path moves below.
#if RTS_ZEROHOUR
	TeamRouteThreats m_teamRouteThreats;
#endif
	UnsignedShort m_moveUnderBridges; // 16bit -> use as bitset for PATHFIND LAYER ENUMS (2-14 for bridges)
#if defined(GENONLINE)
	struct GenOnlineLineCheck
	{
		Bool valid;
		Bool passable;
		UnsignedInt frame;
		ICoord2D fromCell;
		ICoord2D toCell;
		PathfindLayerEnum layer;
		LocomotorSurfaceTypeMask surfaces;
		Int requiredWaterLevel;
	};
	enum { GENONLINE_LINE_CHECK_SLOTS = 3 };
	GenOnlineLineCheck m_genOnlineLineChecks[GENONLINE_LINE_CHECK_SLOTS];
	Bool genOnlineIsLinePassable(Int slot, const Object *obj, LocomotorSurfaceTypeMask surfaces, PathfindLayerEnum layer,
		const Coord3D &from, const Coord3D &to, Int requiredWaterLevel);
#endif
};
