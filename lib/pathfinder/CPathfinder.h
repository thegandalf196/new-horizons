/*
 * CPathfinder.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "CGPathNode.h"
#include "NewHorizonsTravelSafety.h"

class IGameInfoCallback;
class PathfinderConfig;
class CGWhirlpool;
class TurnInfo;
class CGTeleport;
class CGHeroInstance;
struct PathfinderOptions;

using FowTilesType = std::set<int3>;

// Optimized storage - tile can have 0-8 neighbour tiles
// static_vector uses fixed, preallocated storage (capacity) and dynamic size
// this avoid dynamic allocations on huge number of neighbour list queries
using NeighbourTilesVector = boost::container::static_vector<int3, 8>;

// Optimized storage to minimize dynamic allocations - most of teleporters have only one exit, but some may have more (premade maps, castle gates)
using TeleporterTilesVector = boost::container::small_vector<int3, 4>;

class DLL_LINKAGE CPathfinder
{
public:
	friend class CPathfinderHelper;

	CPathfinder(
		const IGameInfoCallback & gameInfo,
		std::shared_ptr<PathfinderConfig> config);

	/// Fills the configured node storage, optionally stopping when a target tile is settled.
	void calculatePaths(std::optional<int3> stopAt = std::nullopt);

	/// The same search in steps, for a caller that needs only what lies near the start: `begin` once, then
	/// `step` while more is wanted. Stopped at any point, every node that costs less than `frontier` holds its
	/// final result. The game must not change between the steps.
	void begin();
	/// Settles the nearest open node and opens its neighbours. False when nothing was open.
	bool step();
	/// Cost of the nearest open node; the largest float when nothing is open and the search is complete.
	float frontier() const;

private:
	const IGameInfoCallback & gameInfo;

	using ELayer = EPathfindingLayer;

	std::shared_ptr<PathfinderConfig> config;

	boost::heap::fibonacci_heap<CGPathNode *, boost::heap::compare<NodeComparer<CGPathNode>> > pq;

	PathNodeInfo source; //current (source) path node -> we took it from the queue
	CDestinationNodeInfo destination; //destination node -> it's a neighbour of source that we consider

	bool isLayerTransitionPossible() const;
	EPathNodeAction getTeleportDestAction() const;

	bool isDestinationGuardian() const;

	void initializeGraph();
	/// Makes the nearest open node the source; what it holds is final.
	void settleNearest();
	/// Opens everything the hero gets to from the source.
	void expandSource();
	std::vector<CGPathNode *> neighbourNodes; ///< Of the source, one layer at a time; kept for its memory.
	void expandNeighbours(CPathfinderHelper * helper, uint8_t turn, int movement, float cost);

	inline
	void push(CGPathNode * node);

	inline
	CGPathNode * topAndPop();
};

/// Rule facts and hole tiles read once per helper. Every pathfinder run makes its
/// own helpers, so a hole dug or a game loaded afterwards is seen by the next run.
/// Never saved. An unset flag means the rules did not validate: each use re-reads
/// them and throws exactly as before.
struct DLL_LINKAGE PathfinderRuleSnapshot
{
	bool holesBlockDisembark = false;
	std::vector<int3> holes; ///< Sorted Obj::HOLE anchors, collected only when holes block.
	std::optional<bool> protectedMobility;
	std::optional<bool> tracksFlight;
	PathfinderRuleSnapshot() = default; ///< Land-only routing has no hero travel state to capture.
	PathfinderRuleSnapshot(const IGameInfoCallback & gameInfo, const CGHeroInstance & hero);
};

class DLL_LINKAGE CPathfinderHelper : boost::noncopyable
{
	/// returns base movement cost for movement between specific tiles. Does not accounts for diagonal movement or last tile exception
	ui32 getTileMovementCost(const TerrainTile & dest, const TerrainTile & from, const TurnInfo * ti) const;

	const IGameInfoCallback & gameInfo;
	const PathfinderRuleSnapshot ruleSnapshot;
	const CGPathNode * expandedNode = nullptr;
	mutable std::optional<NeighbourTilesVector> expandedNeighbours;
	enum class Guarded : uint8_t { UNKNOWN, NO, YES };
	mutable std::vector<Guarded> guardedTiles;
	void findNeighbourTiles(NeighbourTilesVector & result, const PathNodeInfo & source) const;
	std::optional<newHorizonsTravel::Plan> planWaterLanding(const int3 & source, int movement) const;
	std::optional<newHorizonsTravel::Plan> planAirLanding(const int3 & source, int movement, bool ordinary) const;
public:
	enum EPatrolState
	{
		PATROL_NONE = 0,
		PATROL_LOCKED = 1,
		PATROL_RADIUS
	} patrolState;
	FowTilesType patrolTiles;

	int turn;
	PlayerColor owner;
	const CGHeroInstance * hero;
	std::vector<std::unique_ptr<TurnInfo>> turnsInfo;
	const PathfinderOptions & options;
	bool canCastFly;
	bool canCastWaterWalk;
	bool whirlpoolProtection;

	CPathfinderHelper(const IGameInfoCallback & gameInfo, const CGHeroInstance * Hero, const PathfinderOptions & Options);
	/// Land-only profile for rule sets that supply their own movement and object access rules.
	CPathfinderHelper(const IGameInfoCallback & gameInfo, PlayerColor owner, const PathfinderOptions & options);
	virtual ~CPathfinderHelper();
	void initializePatrol();
	bool isHeroPatrolLocked() const;
	bool canMoveFromNode(const PathNodeInfo & source) const;
	bool isPatrolMovementAllowed(const int3 & dst) const;
	void updateTurnInfo(const int turn = 0);
	bool isLayerAvailable(const EPathfindingLayer & layer) const;
	const TurnInfo * getTurnInfo() const;
	int getMaxMovePoints(const EPathfindingLayer & layer, bool projectedLighthouse = false) const;

	TeleporterTilesVector getCastleGates(const PathNodeInfo & source) const;
	bool isAllowedTeleportEntrance(const CGTeleport * obj) const;
	TeleporterTilesVector getAllowedTeleportChannelExits(const TeleportChannelID & channelID) const;
	bool addTeleportTwoWay(const CGTeleport * obj) const;
	bool addTeleportOneWay(const CGTeleport * obj) const;
	bool addTeleportOneWayRandom(const CGTeleport * obj) const;
	bool addTeleportWhirlpool(const CGWhirlpool * obj) const;
	bool canMoveBetween(const int3 & a, const int3 & b) const; //checks only for visitable objects that may make moving between tiles impossible, not other conditions (like tiles itself accessibility)

	void calculateNeighbourTiles(NeighbourTilesVector & result, const PathNodeInfo & source) const;
	/// Every layer asks for the neighbours of the node being expanded. Between these two calls they are worked out once.
	void beginExpansion(const CGPathNode * node);
	void endExpansion();
	/// Whether a monster this hero does not ignore guards the tile. The map stays as it is during a search,
	/// so each tile is looked at once.
	bool isTileGuarded(const int3 & tile) const;
	TeleporterTilesVector getTeleportExits(const PathNodeInfo & source) const;

	void getNeighbours(
		const TerrainTile & srcTile,
		const int3 & srcCoord,
		NeighbourTilesVector & vec,
		const bool limitCoastSailing) const;

	/// A shore interaction represented by SAIL, without entering the water tile.
	bool isCoastalBlockingVisit(const TerrainTile & source, const TerrainTile & destination) const;

	int getMovementCost(
		const int3 & src,
		const int3 & dst,
		const EPathfindingLayer & dstLayer,
		const int remainingMovePoints = -1,
		const bool checkLast = true,
		const TerrainTile * srcTile = nullptr,
		const TerrainTile * dstTile = nullptr,
		const EPathfindingLayer & srcLayer = EPathfindingLayer::AUTO) const;

	int getMovementCost(
		const PathNodeInfo & src,
		const PathNodeInfo & dst,
		const int remainingMovePoints = -1,
		const bool checkLast = true) const;

	int movementPointsAfterEmbark(int movement, int basicCost, bool disembark, bool projectedLighthouse = false) const;
	bool passOneTurnLimitCheck(const PathNodeInfo & source) const;

	int getGuardiansCount(int3 tile) const;
	/// Same answer as getTileDigStatus(tile) == TILE_OCCUPIED, without scanning the map.
	bool isTileBlockedByHole(const int3 & tile) const;
	/// newHorizonsProtectedMobility::enabled / tracksFlight for this hero's rules.
	bool protectedMobilityEnabled() const;
	bool tracksProtectedFlight() const;

	/// Read-only reserve check: ordinary visible, unguarded land reachable today.
	/// Uses this helper's captured day/cost context; never casts or advances a day.
	bool hasSameDayLandEscape(const int3 & source, int remainingMovement) const;
	bool hasSameDayFlightLanding(const int3 & source, int remainingMovement) const;
	bool canFinishTravelToday(const int3 & destination, int remainingMovement, EPathfindingLayer layer) const;
	std::optional<newHorizonsTravel::Plan> planSameDayLanding(
		const int3 & source, int remainingMovement, EPathfindingLayer layer) const;
};

/// Historical worlds without the captured policy, and embarked heroes, are exempt.
DLL_LINKAGE bool isWaterWalkDayEndLegal(const IGameInfoCallback & gameInfo, const CGHeroInstance & hero);
DLL_LINKAGE bool areOwnedWaterWalkHeroesDayEndLegal(const IGameInfoCallback & gameInfo, PlayerColor owner);
DLL_LINKAGE bool areOwnedTravelHeroesDayEndLegal(const IGameInfoCallback & gameInfo, PlayerColor owner);
