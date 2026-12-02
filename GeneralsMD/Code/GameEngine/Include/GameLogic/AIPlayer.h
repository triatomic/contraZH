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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// AIPlayer.h
// Computerized opponent
// Author: Michael S. Booth, January 2002

#pragma once

#include "Common/GameMemory.h"
#include "Common/Snapshot.h"
#include <map>
#include <vector>

enum { INVALID_SKILLSET_SELECTION = -1 };

class BuildListInfo;

/**
 * When a team is selected for training, a list of these
 * "work orders" are created, one for each member of the team.
 * This pairs team members with production buildings to keep
 * track of who is building what, and allows us to track if
 * a building was destroyed while in the process of training a unit.
 */
class WorkOrder : public MemoryPoolObject,
									public Snapshot
{

	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( WorkOrder, "WorkOrder" )

public:

	WorkOrder():m_thing(nullptr), m_factoryID(INVALID_ID), m_isResourceGatherer(false), m_numCompleted(0), m_numRequired(1), m_next(nullptr) {};

	Bool isWaitingToBuild();		///< return true if nothing is yet building this unit
	void validateFactory( Player *thisPlayer );			///< verify factoryID still refers to an active object

public:

	struct FactoryAssignment
	{
		ObjectID factoryID;
		Int productionID;
	};

	std::vector<FactoryAssignment> m_parallelAssignments;
	Bool completeParallelAssignment(ObjectID factoryID, Int productionID);
	void validateParallelAssignments(Player *player);
	void cancelParallelAssignments(Player *player);

	const ThingTemplate *m_thing;			///< thing to build
	ObjectID m_factoryID;							///< ID of object that is building this, or zero if no-one is
	WorkOrder *m_next;
	Int			m_numCompleted;					  ///< Number built.
	Int			m_numRequired;					  ///< Number needed.
	Bool		m_required;								///< True if part of minimum requirement.
	Bool		m_isResourceGatherer;			///< True if resource gatherer.

protected:

	// snapshot methods
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

};

inline Bool WorkOrder::isWaitingToBuild()
{
	if (m_factoryID!=INVALID_ID)
		return false;
	if (m_numCompleted >= m_numRequired)
		return false;
	return true;
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
class TeamInQueue : public MemoryPoolObject,
										public Snapshot
{

	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( TeamInQueue, "TeamInQueue"  )

private:

	MAKE_DLINK(TeamInQueue, TeamBuildQueue)				///< the instances of our prototype
	MAKE_DLINK(TeamInQueue, TeamReadyQueue)				///< the instances of our prototype

protected:

	// snapshot methods
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

public:

	TeamInQueue() :
		m_workOrders(nullptr),
		m_team(nullptr),
		m_nextTeamInQueue(nullptr),
		m_sentToStartLocation(false),
		m_reinforcement(false),
		m_stopQueueing(false),
		m_reinforcementID(INVALID_ID),
		m_frameStarted(0),
		m_priorityBuild(FALSE)
	{
	}

	Bool isAllBuilt();				///< Returns true if the team is finished building.
	Bool isBuildTimeExpired();///< Returns true if the team has run out of build time.
	Bool isMinimumBuilt();		///< Returns true if the team has started building at least the minimum number of units.
	Bool includesADozer();		///< Returns true if the team includes a dozer unit.
	Bool areBuildsComplete();	///< Returns true if all units in factories have finished building.
	void disband();						///< Disbands the team (moves units into the default team).
	void stopQueueing() {m_stopQueueing=true;} ///< Stops building new units, just finishes current.

public:

	WorkOrder *m_workOrders;				///< list of work orders
	Bool m_priorityBuild;						///< True if the team is specifically requested.
	Team *m_team;										///< the team that units built by the m_workOrders go into
	TeamInQueue *m_nextTeamInQueue; ///< next
	Int	m_frameStarted;							///< Frame we started building.
	Bool m_sentToStartLocation;			///< Has it been sent to it's start location?
	Bool m_stopQueueing;						///< True if we are to quit queueing units (usually because we ran out of build time.)
	Bool m_reinforcement;						///< True if it is a unit to reinforce an existing team.
	ObjectID m_reinforcementID;			///< True if it is a unit to reinforce an existing team.

};


/**
 * The computer-controlled opponent.
 */
class AIPlayer : public MemoryPoolObject,
								 public Snapshot
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( AIPlayer, "AIPlayer"  )

public:

	AIPlayer( Player *p );							///< constructor

	virtual Bool computeSuperweaponTarget(const SpecialPowerTemplate *power, Coord3D *pos, Int playerNdx, Real weaponRadius); ///< Calculates best pos for weapon given radius.

public: // AIPlayer interface, may be overridden by AISkirmishPlayer.  jba.

	virtual void update();											///< simulates the behavior of a player

	virtual void newMap();											///< New map loaded call.

	/// Invoked when a unit I am training comes into existence
	virtual void onUnitProduced( Object *factory, Object *unit, Int productionID );

	/// Invoked when a structure I am building comes into existence
	virtual void onStructureProduced( Object *factory, Object *structure );

	virtual void buildSpecificAITeam(TeamPrototype *teamProto, Bool priorityBuild); ///< Builds this team immediately.

	virtual void buildAIBaseDefense(Bool flank, Bool buildOnce = false, Bool ignoreNearbyEnemies = false); ///< Builds base defense on front or flank of base.

	virtual void buildAIBaseDefenseStructure(const AsciiString &thingName, Bool flank, Bool buildOnce = false, Bool ignoreNearbyEnemies = false); ///< Builds base defense on front or flank of base.

	virtual void buildSpecificAIBuilding(const AsciiString &thingName, Bool buildOnce = false, Bool ignoreNearbyEnemies = false); ///< Builds this building as soon as possible.

	virtual void buildAIShipyard(const AsciiString& thingName, Bool buildOnce = false, Bool ignoreNearbyEnemies = false); ///< Build structure at shipyard location

	virtual void recruitSpecificAITeam(TeamPrototype *teamProto, Real recruitRadius); ///< Builds this team immediately.

	virtual Bool isSkirmishAI() {return false;}
	virtual Player *getAiEnemy() {return nullptr;}	///< Solo AI attacks based on scripting.  Only skirmish auto-acquires an enemy at this point.  jba.
	virtual Bool checkBridges(Object *unit, Waypoint *way) {return false;}
	virtual void repairStructure(ObjectID structure);

	virtual void selectSkillset(Int skillset);

public:
	Bool getBaseCenter(Coord3D *pos) const {*pos = m_baseCenter; return m_baseCenterSet;}
	/// Difficulty level for this player.
	GameDifficulty getAIDifficulty() const;
	void setAIDifficulty(GameDifficulty difficulty) {m_difficulty = difficulty;}
	void buildBySupplies(Int minimumCash, const AsciiString &thingName, Bool requiresSupplies, Bool buildOnce = false, Bool ignoreNearbyEnemies = false); ///< Builds a building by supplies.
	void buildSpecificBuildingNearestTeam( const AsciiString &thingName, const Team *team, Bool buildOnce = false, Bool ignoreNearbyEnemies = false );
	Object *findActiveSupplyNear(Object *center) const;
	Object *findActiveSupplyNear(const Coord3D *position) const;
	void developSecureSite(const ThingTemplate *building, Int reserve, Int limit, const ThingTemplate *supplyType);
	Real getSkirmishPlacementAngle(const ThingTemplate *building, const Coord3D &position, Real fallback) const;
	void maintainSupplyTruckDefense(const AsciiString &thingName, Object *truck, Object *source);
	void buildUpgrade(const AsciiString &upgrade ); ///< Builds an upgrade.
	/// A team is about to be destroyed.
	void aiPreTeamDestroy( const Team *team );
	/// Is the nearest supply source safe?
 	Bool isSupplySourceSafe( Int minSupplies );
	/// Is a supply source attacked?
	Bool isSupplySourceAttacked();

	Bool isLocationSafe( const Coord3D *pos, const ThingTemplate *tthing, Bool forConstruction);

	/// Have the team guard a supply center.
	void guardSupplyCenter( Team *team, Int minSupplies );

	void setTeamDelaySeconds(Int delay) {m_teamSeconds = delay;}
	void setParallelTeamProduction(Bool enabled);
	void setBaseDefense(const AsciiString &area, Real buffer, Int cost);
	void setBaseEvacuationPower(const AsciiString &area, const AsciiString &power, Real radius, Real seconds);
	void onHostilePowerLaunched(const AsciiString &power, const Coord3D &target);
	Bool isBaseThreatened() const { return m_baseThreatened; }
	const Coord3D &getBaseDefenseTarget() const { return m_baseDefenseTarget; }
	Bool isBaseEvacuating() const { return !m_baseStrikes.empty(); }

	/// Calculates the closest construction zone location based on a template.
	Bool calcClosestConstructionZoneLocation( const ThingTemplate *constructTemplate, Coord3D *location );

	// CLP_AI script support, defined in ScriptActionsCLPAI.cpp. Angles are in radians.
	Bool clpTrainUnit(const ThingTemplate *thing);
	void clpBuildNearPosition(const ThingTemplate *tmpl, const Coord3D *location, Real angle, Bool buildOnce = false, Bool ignoreNearbyEnemies = false);
	void clpBuildNearestTeam(const ThingTemplate *tmpl, Team *team, Real angle, Bool buildOnce = false, Bool ignoreNearbyEnemies = false);
	void clpBuildBySupplies(Int minimumCash, const ThingTemplate *tmpl, Real angle, Bool requiresSupplies, Bool buildOnce = false, Bool ignoreNearbyEnemies = false);
	Bool clpComputeSuperweaponTargetType(const SpecialPowerTemplate *power, Coord3D *retPos, Int playerNdx, Real weaponRadius, const AsciiString &objectType);
	Object *clpFindSupplyCenter(Int minimumCash);

protected:

	// snapshot methods
	virtual void crc( Xfer *xfer ) override;
	virtual void xfer( Xfer *xfer ) override;
	virtual void loadPostProcess() override;

	virtual void doBaseBuilding();
	virtual void checkReadyTeams();
	virtual void checkQueuedTeams();
	virtual void doTeamBuilding();
	virtual void doUpgradesAndSkills();
	Bool hasBaseBuilder() const;
	virtual Object *findDozer(const Coord3D *pos, const ThingTemplate *plan = nullptr, Bool recruitTruckWorkers = true);
	virtual void queueDozer();
	virtual Bool selectTeamToBuild();			///< determine the next team to build
	virtual Bool selectTeamToReinforce( Int minPriority );			///< determine the next team to reinforce
	virtual Bool startTraining( WorkOrder *order, Bool busyOK, AsciiString teamName);	///< find a production building that can handle the order, and start building
	virtual Bool isAGoodIdeaToBuildTeam( TeamPrototype *proto );		///< return true if team should be built
	void buildSpecificBuildingNearPosition(const ThingTemplate *tTemplate, const Coord3D *location, ObjectID supplySource, Bool buildOnce = false, Bool ignoreNearbyEnemies = false);
	Bool canBuildAtSupplySite(ObjectID sourceID) const;
	Bool hasSupplyCenterAtSite(ObjectID sourceID, const Coord3D *sourcePosition, Real legacyRadius, Bool includePending);
	virtual void processBaseBuilding();		///< do base-building behaviors
	virtual void processTeamBuilding();		///< do team-building behaviors
 	static Int getPlayerSuperweaponValue( Coord3D *center, Int playerNdx, Real radius, Bool includeMilitaryUnits = TRUE, const Player *viewer = nullptr );
// End of aiplayer interface.

protected:

	MAKE_DLINK_HEAD(TeamInQueue, TeamBuildQueue);		///< List of teams being build
	MAKE_DLINK_HEAD(TeamInQueue, TeamReadyQueue);		///< List of teams built, waiting to reach rally point.

protected:
	Bool isPossibleToBuildTeam( TeamPrototype *proto, Bool requireIdleFactory, Bool &needMoney );		///< return true if team can be considered for building
	Object *buildStructureNow(const ThingTemplate *bldgPlan, BuildListInfo *info );		///< Build a base buiding.
	Object *buildStructureWithDozer(const ThingTemplate *bldgPlan, BuildListInfo *info, Object *dozer = nullptr);		///< Build a base buiding.
	void clearTeamsInQueue();			///< Delete all teams in the build queue.
	void computeCenterAndRadiusOfBase(Coord3D *center, Real *radius);
	Object *findFactory(const ThingTemplate *thing, Bool busyOK); ///< Find a factory to build a unit.  If force is true, may return a busy factory.
	void queueParallelTeamUnits(WorkOrder *order, const std::vector<Object *> &factories);
	void queueUnits();						///< Check the team build list, & queue up units at any idle factories.
	void checkForSupplyCenter( BuildListInfo *info, Object *bldg);
 	void queueSupplyTruck();
	void updateBridgeRepair();
	Bool dozerInQueue();
	Object *findSupplyCenter(Int minSupplies, Bool skipPlanned = FALSE);
	static void getPlayerStructureBounds(Region2D *bounds, Int playerNdx, Bool conservative = FALSE );

protected:

	Player *m_player;									///< the Player we represent

	Bool		m_readyToBuildTeam;				///< True if the team select timer has expired.
	Bool		m_readyToBuildStructure;	///< True if the buildDelay timer has expired.
	Int			m_teamTimer;							///< Counts out the time between teams, as specified by ini.
	Int			m_structureTimer;					///< Counts out the time between structures, as specified by ini.
	Int			m_teamSeconds;						///< How many seconds to delay between teams.

	Int			m_buildDelay;							///< Delay for building in case we are resource or prereq. limited.
	Int			m_teamDelay;							///< Delay for teams in case we are resource or factory prereq. limited.

	Int			m_frameLastBuildingBuilt;	///< When we built the last building.

	GameDifficulty m_difficulty;

	Int			m_skillsetSelector;

	Coord3D m_baseCenter; // Center of the initial build list of structures.
	Bool		m_baseCenterSet; // True if baseCenter is valid.
	Real m_baseRadius; // Radius of the initial build list of structures.

	// Bridge repair info.
	enum {MAX_STRUCTURES_TO_REPAIR = 2};
	ObjectID m_structuresToRepair[MAX_STRUCTURES_TO_REPAIR];
	ObjectID m_repairDozer;
	Coord3D  m_repairDozerOrigin;
	Int			 m_structuresInQueue;
	Bool		 m_dozerQueuedForRepair;
	Bool		 m_dozerIsRepairing;			///< the repair dozer is trying to repair the bridge.
	Int			 m_bridgeTimer;

	UnsignedInt	m_supplySourceAttackCheckFrame;
	ObjectID m_attackedSupplyCenter;

	ObjectID m_curWarehouseID;
	Bool m_parallelTeamProduction;
	struct BaseEvacuationPower
	{
		AsciiString name;
		Real radius;
		UnsignedInt frames;
	};
	struct BaseStrike
	{
		Coord3D target;
		Real radius;
		UnsignedInt endFrame;
	};
	struct EvacuatingUnit
	{
		ObjectID id;
		Coord3D home;
		Coord3D destination;
	};
	std::map<ObjectID, UnsignedInt> m_secureSupplySince;
	UnsignedInt m_nextSecureDevelopment;
	Bool m_secureDevelopmentEnabled;
	AsciiString m_baseDefenseArea;
	AsciiString m_baseEvacuationArea;
	Real m_baseDefenseBuffer;
	Int m_baseDefenseCost;
	Bool m_baseThreatened;
	Coord3D m_baseDefenseTarget;
	UnsignedInt m_baseClearFrame;
	UnsignedInt m_nextBaseEmergencyCheck;
	std::vector<BaseEvacuationPower> m_baseEvacuationPowers;
	std::vector<BaseStrike> m_baseStrikes;
	std::vector<EvacuatingUnit> m_evacuatingUnits;
	void updateBaseEmergency();
	Bool isInBaseStrike(const Coord3D &position) const;
	Bool findEvacuationDestination(Object *object, const PolygonTrigger *area, Coord3D &destination) const;
};
