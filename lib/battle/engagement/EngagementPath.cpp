/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "EngagementPath.h"
#include "EngagementCache.h"
#include "EngagementWalkParts.h"

#include "../AccessibilityInfo.h"
#include "../CBattleInfoCallback.h"
#include "../CObstacleInstance.h"
#include "../CUnitState.h"
#include "../IBattleState.h"
#include "../NewHorizonsBattlecraft.h"
#include "../NewHorizonsConfluxCombatSpecialties.h"
#include "../NewHorizonsOpportunityAttack.h"
#include "../NewHorizonsSecretTunnel.h"
#include "../NewHorizonsShroud.h"
#include "../ObstacleTriggerQueries.h"
#include "../ReachabilityInfo.h"
#include "../../mapObjects/CGTownInstance.h"

VCMI_LIB_NAMESPACE_BEGIN

namespace battle::engagement::path
{
namespace
{
/// moveStack's pauses on the mover's way, with what each brings: the Overwatch shots of the
/// stretch since the last pause, then the obstacles under the mover.
class PathPauses
{
	const CBattleInfoCallback & battle;
	const Unit & mover;
	Engagement & engagement;
	std::shared_ptr<CUnitState> placed;
	std::set<uint32_t> fired;
	std::set<si32> met;
	BattleHex last;

public:
	BattleHexArray passed;

	PathPauses(const CBattleInfoCallback & battle, const Unit & mover, Engagement & engagement)
		: battle(battle), mover(mover), engagement(engagement), placed(mover.acquireState()), last(mover.getPosition())
	{
		passed.insert(mover.getHexes());
	}

	/// The waiting shooters that react to the stretch from the last pause to `hex`, not yet fired.
	std::vector<uint32_t> reactors(BattleHex hex) const
	{
		auto result = battle.battleGetOverwatchReactors(&mover, last, hex);
		std::erase_if(result, [this](uint32_t id) { return fired.contains(id); });
		return result;
	}

	/// The move pauses at `hex`; `obstacles`: what lies there acts now. False: the move ends.
	bool pause(BattleHex hex, bool obstacles)
	{
		const int step = static_cast<int>(engagement.leg.path.size());
		engagement.leg.path.push_back(hex);
		for(const auto id : reactors(hex))
		{
			fired.insert(id);
			engagement.blows.push_back({.actor = id, .victim = mover.unitId(), .role = BlowRole::OVERWATCH, .ranged = true,
				.victimPos = hex, .damagePercent = newHorizonsBattlecraft::OVERWATCH_DAMAGE_PERCENT, .pathStep = step});
		}
		last = hex;
		return !obstacles || meet(hex);
	}

	/// What the obstacles under the mover at `hex` do to it. False: one ends the move.
	bool meet(BattleHex hex)
	{
		const int step = static_cast<int>(engagement.leg.path.size()) - 1;
		placed->setPosition(hex);
		bool goesOn = true;
		for(const auto & obstacle : battle.getAllAffectedObstaclesByStack(placed.get(), passed))
		{
			const auto * spell = dynamic_cast<const SpellCreatedObstacle *>(obstacle.get());
			if((spell && obstacleTriggers::exempt(battle, *placed, *spell, false)) || !met.insert(obstacle->uniqueID).second)
				continue;
			const bool stops = obstacleTriggers::stops(*obstacle, mover);
			if(stops || (spell && obstacleTriggers::reveals(battle, *placed, *spell)))
				engagement.leg.hazards.push_back({obstacle->uniqueID, step, stops});
			goesOn = goesOn && !stops;
		}
		passed.insert(placed->getHexes());
		return goesOn;
	}
};

bool pathMeetsAnything(const CBattleInfoCallback & battle, const Unit & mover)
{
	const auto bf = cache::battle(battle);
	if(bf.anyPathObstacles)
		return true;
	if(!bf.anyOverwatch)
		return false;
	const auto units = battle.battleAliveUnits();
	return std::ranges::any_of(units, [&](const Unit * unit) { return battle.battleOverwatchReady(unit) && battle.battleMatchOwner(unit, &mover); });
}

/// The reason the walk on `way` is one this does not follow: through other units or the gate.
std::string pathUnfollowed(const CBattleInfoCallback & battle, const Unit & mover, const ReachabilityInfo & reach,
	const std::vector<BattleHex> & way)
{
	if(reach.params.passThrough || newHorizonsShroud::rank(battle.battleGetOwnerHero(&mover)) > 0)
		return "a path through other units";
	const auto gate = battle.battleGetGateState();
	const bool gateMayChange = battle.battleGetFortifications().wallsHealth > 0 && mover.unitSide() == BattleSide::DEFENDER
		&& gate != EGateState::DESTROYED && gate != EGateState::BLOCKED;
	for(const auto & hex : way)
		for(const auto & occupied : mover.getHexes(hex))
		{
			if(!occupied.isValid())
				continue;
			if(reach.params.friendlyTransit.test(static_cast<size_t>(occupied.toInt())))
				return "a path through other units";
			if(gateMayChange && (occupied == BattleHex::GATE_BRIDGE || occupied == BattleHex::GATE_OUTER
				|| occupied == BattleHex::GATE_INNER))
				return "a path through the gate";
		}
	const auto start = mover.getPosition();
	if(way.size() == 1 && (way.front() == mover.occupiedHex(start) || start == mover.occupiedHex(way.front())))
		return "a one-hex step of a two-hex unit";
	return {};
}

/// Where a walker's move pauses: at each hex with an obstacle it has not passed, at each hex where
/// a waiting shooter first reacts, and at the end.
std::string pathWalk(const CBattleInfoCallback & battle, const Unit & mover, Engagement & engagement)
{
	const auto start = mover.getPosition();
	const auto from = engagement.leg.from;
	const auto reach = battle.getReachability(&mover);
	std::vector<BattleHex> way;
	for(auto hex = from; hex != start; hex = reach.predecessors[hex.toInt()])
	{
		if(!hex.isValid() || way.size() > GameConstants::BFIELD_SIZE)
			return {};
		way.push_back(hex);
	}
	std::ranges::reverse(way);
	if(auto unfollowed = pathUnfollowed(battle, mover, reach, way); !unfollowed.empty())
		return unfollowed;
	PathPauses pauses(battle, mover, engagement);
	for(const auto & hex : way)
	{
		const auto footprint = mover.getHexes(hex);
		const bool obstacle = std::ranges::any_of(footprint, [&](const BattleHex & occupied)
		{
			return occupied.isValid() && !battle.battleGetAllObstaclesOnPos(occupied, false).empty();
		});
		const bool passedAlready = std::ranges::all_of(footprint, [&](const BattleHex & occupied)
		{
			return !occupied.isValid() || pauses.passed.contains(occupied);
		});
		const bool stopsHere = obstacle && !passedAlready;
		if(!stopsHere)
			pauses.passed.insert(hex);
		if(hex == from)
			break;
		if((stopsHere || !pauses.reactors(hex).empty()) && !pauses.pause(hex, true))
			return {};
	}
	// The end: its stretch's shots, then what lies under the mover there, as on landing.
	pauses.pause(from, false);
	pauses.meet(from);
	return {};
}
}

std::string describe(const CBattleInfoCallback & battle, const Unit & mover, Engagement & engagement)
{
	const auto start = mover.getPosition();
	const auto from = engagement.leg.from;
	const auto uf = walking::engagementFacts(battle, mover);
	if(!from.isValid() || !start.isValid() || from == start)
		return uf.stationaryTrigger ? "a standing-hex obstacle trigger" : std::string();
	if(newHorizonsSecretTunnel::sortieDistance(battle, mover, from))
		return "a Secret Tunnel sortie";
	// The way back: its budget after a Dread Cavalry move, and what it meets, are not followed.
	const bool returns = engagement.leg.returns && uf.returnsAfterStrike;
	if(returns && uf.pendingDreadCavalry)
		return "strike and return after a Dread Cavalry move";
	if(!newHorizonsOpportunityAttack::creatureExempt(mover))
	{
		if(mover.hasBonusOfType(BonusType::FLYING))
		{
			const int flightDist = BattleHex::getDistance(start, from);
			bool crossesOccupied = false;
			for(const auto * other : battle.battleAliveUnits())
			{
				if(!other || other->unitId() == mover.unitId())
					continue;
				for(const auto hex : other->getHexes())
					if(hex.isAvailable() && hex != start && hex != from
						&& BattleHex::getDistance(start, hex) + BattleHex::getDistance(hex, from) == flightDist)
					{
						crossesOccupied = true;
						break;
					}
				if(crossesOccupied)
					break;
			}
			if(!newHorizonsOpportunityAttack::provokersOnLeave(battle, mover, start, from, {}, crossesOccupied).empty())
				return "an attack of opportunity on the way";
		}
		else
		{
			const auto reach = battle.getReachability(&mover);
			if(reach.isReachable(from) && reach.predecessors[from.toInt()] != BattleHex::INVALID)
			{
				std::vector<BattleHex> steps;
				for(BattleHex cur = from; cur.isAvailable() && cur != start; cur = reach.predecessors[cur.toInt()])
				{
					steps.push_back(cur);
					if(steps.size() > 64)
						break;
				}
				std::reverse(steps.begin(), steps.end());
				BattleHexArray tiles;
				for(const auto h : steps)
					tiles.insert(h);
				const bool crossesOccupied = newHorizonsOpportunityAttack::pathCrossesOccupiedHex(battle, mover, tiles);
				BattleHex prev = start;
				for(const auto h : steps)
				{
					if(!newHorizonsOpportunityAttack::provokersOnLeave(battle, mover, prev, h, {}, crossesOccupied).empty())
						return "an attack of opportunity on the way";
					prev = h;
				}
			}
		}
	}
	if(!pathMeetsAnything(battle, mover))
		return {};
	if(returns)
		return "strike and return past an Overwatch shot or an obstacle";
	std::string unfollowed;
	if(mover.hasBonusOfType(BonusType::FLYING))
	{
		// One flight: the reactions to it, then what lies where it lands.
		PathPauses pauses(battle, mover, engagement);
		pauses.pause(from, false);
		pauses.meet(from);
	}
	else
		unfollowed = pathWalk(battle, mover, engagement);
	for(const auto & blow : engagement.blows)
		if(const auto * shooter = blow.role == BlowRole::OVERWATCH ? battle.battleGetUnitByID(blow.actor) : nullptr;
			shooter && (shooter->hasBonusOfType(BonusType::SPELL_LIKE_ATTACK) || newHorizonsConfluxCombat::stormHeraldJumps(battle, *shooter) > 0))
			return "an Overwatch shot that strikes further units";
	return unfollowed;
}

MovementPlan describeMove(const CBattleInfoCallback & battle, const Unit & mover, BattleHex destination,
	MoveKind kind, bool voluntary, int movementRange,
	const ReachabilityInfo * reachability, const AccessibilityInfo * accessibility)
{
	MovementPlan plan;
	plan.kind = kind;
	plan.start = mover.getPosition();
	plan.destination = destination;
	plan.flying = mover.hasBonusOfType(BonusType::FLYING);
	if(!plan.start.isValid() || !destination.isValid() || plan.start == destination)
		return plan;

	std::optional<ReachabilityInfo> ownedReach;
	if(!reachability)
	{
		ownedReach = battle.getReachability(&mover);
		reachability = &*ownedReach;
	}
	if(!reachability->isReachable(destination) || reachability->predecessors[destination.toInt()] == BattleHex::INVALID)
		return plan;
	plan.distance = static_cast<int>(reachability->distances[destination.toInt()]);
	if(movementRange >= 0 && plan.distance > movementRange)
		return plan;

	if(plan.flying)
	{
		PathSegment segment;
		segment.tiles.insert(destination);
		segment.checkObstacles = true;
		if(voluntary)
			segment.overwatchReactors = battle.battleGetOverwatchReactors(&mover, plan.start, destination);
		plan.segments.push_back(std::move(segment));

		Engagement preview{mover.unitId(), 0, {destination, plan.distance, voluntary ? plan.distance : 0,
			BattleHex::INVALID, {}, {}, false, kind}, {}, {}};
		if(voluntary || cache::battle(battle).anyPathObstacles)
		{
			PathPauses pauses(battle, mover, preview);
			if(voluntary)
				pauses.pause(destination, false);
			else
				preview.leg.path.push_back(destination);
			pauses.meet(destination);
		}
		plan.path = std::move(preview.leg.path);
		plan.hazards = std::move(preview.leg.hazards);
		plan.overwatch = std::move(preview.blows);
		return plan;
	}

	std::optional<AccessibilityInfo> ownedAccess;
	if(!accessibility)
	{
		ownedAccess = battle.getAccessibility(&mover);
		accessibility = &*ownedAccess;
	}

	BattleHexArray unitPath;
	for(BattleHex pathHex = destination; pathHex != plan.start; pathHex = reachability->predecessors[pathHex.toInt()])
	{
		if(!pathHex.isValid() || unitPath.size() > GameConstants::BFIELD_SIZE)
			return plan;
		unitPath.insert(pathHex);
	}

	const bool ghostWalk = newHorizonsShroud::rank(battle.battleGetOwnerHero(&mover)) > 0;
	const bool passThrough = reachability->params.passThrough;
	BattleHexArray passed;
	passed.insert(plan.start);
	if(mover.doubleWide())
		passed.insert(mover.occupiedHex(plan.start));

	auto dbState = battle.battleGetGateState();
	const bool canUseGate = battle.battleGetFortifications().wallsHealth > 0 && mover.unitSide() == BattleSide::DEFENDER
		&& dbState != EGateState::DESTROYED && dbState != EGateState::BLOCKED;
	const bool hasWideMoat = vstd::contains_if(battle.battleGetAllObstaclesOnPos(BattleHex(BattleHex::GATE_BRIDGE), false),
		[](const std::shared_ptr<const CObstacleInstance> & obst)
		{
			return obst->obstacleType == CObstacleInstance::MOAT;
		});

	const int effectiveRange = movementRange >= 0 ? movementRange : static_cast<int>(unitPath.size());
	const int tilesToMove = std::max<int>(static_cast<int>(unitPath.size()) - effectiveRange, 0);
	int movementsLeft = static_cast<int>(unitPath.size()) - 1;
	unitPath.insert(plan.start);

	BattleHex openGateAtHex;
	BattleHex gateMayCloseAtHex;
	if(canUseGate)
	{
		for(int i = static_cast<int>(unitPath.size()) - 1; i >= 0; --i)
		{
			auto needOpenGates = [hasWideMoat, i, &unitPath](const BattleHex & hex) -> bool
			{
				if(hasWideMoat && hex == BattleHex::GATE_BRIDGE)
					return true;
				if(hex == BattleHex::GATE_BRIDGE && i - 1 >= 0 && unitPath[i - 1] == BattleHex::GATE_OUTER)
					return true;
				if(hex == BattleHex::GATE_OUTER || hex == BattleHex::GATE_INNER)
					return true;
				return false;
			};

			const auto hex = unitPath[i];
			if(!openGateAtHex.isValid() && dbState != EGateState::OPENED)
			{
				if(needOpenGates(hex) || needOpenGates(mover.occupiedHex(hex)))
					openGateAtHex = unitPath[i + 1];
				if(openGateAtHex.isValid())
					dbState = EGateState::OPENED;
			}
			if(!gateMayCloseAtHex.isValid() && dbState != EGateState::CLOSED)
			{
				if(hex == BattleHex::GATE_INNER && i - 1 >= 0 && unitPath[i - 1] != BattleHex::GATE_OUTER)
					gateMayCloseAtHex = unitPath[i - 1];
				if(hasWideMoat)
				{
					if(hex == BattleHex::GATE_BRIDGE && i - 1 >= 0 && unitPath[i - 1] != BattleHex::GATE_OUTER)
						gateMayCloseAtHex = unitPath[i - 1];
					else if(hex == BattleHex::GATE_OUTER && i - 1 >= 0
						&& unitPath[i - 1] != BattleHex::GATE_INNER && unitPath[i - 1] != BattleHex::GATE_BRIDGE)
						gateMayCloseAtHex = unitPath[i - 1];
				}
				else if(hex == BattleHex::GATE_OUTER && i - 1 >= 0 && unitPath[i - 1] != BattleHex::GATE_INNER)
					gateMayCloseAtHex = unitPath[i - 1];
			}
		}
	}

	bool deferredGateClose = false;
	BattleHex lastCommittedPosition = plan.start;
	std::set<uint32_t> firedOverwatch;

	while(plan.segments.size() <= GameConstants::BFIELD_SIZE * 2)
	{
		if(movementsLeft < tilesToMove)
			break;

		PathSegment segment;
		bool gateStateChanging = false;
		bool openGateBeforeTransit = false;
		bool deferredTransitHazard = false;
		int resumeMovementLeft = -1;

		auto trimToLastLegalTransitEndpoint = [&]() -> int
		{
			int lastLegalTile = -1;
			for(int index = static_cast<int>(segment.tiles.size()) - 1; index >= 0; --index)
			{
				if(accessibility->accessible(segment.tiles[static_cast<size_t>(index)], &mover))
				{
					lastLegalTile = index;
					break;
				}
			}
			BattleHex lastLegalHex = lastCommittedPosition;
			if(lastLegalTile >= 0)
			{
				lastLegalHex = segment.tiles[static_cast<size_t>(lastLegalTile)];
				std::vector<BattleHex> legalPrefix;
				legalPrefix.reserve(static_cast<size_t>(lastLegalTile + 1));
				for(int index = 0; index <= lastLegalTile; ++index)
					legalPrefix.push_back(segment.tiles[static_cast<size_t>(index)]);
				segment.tiles.clear();
				for(const auto & tile : legalPrefix)
					segment.tiles.insert(tile);
			}
			else
				segment.tiles.clear();

			for(int index = 0; index < static_cast<int>(unitPath.size()); ++index)
				if(unitPath[static_cast<size_t>(index)] == lastLegalHex)
					return index - 1;
			return -1;
		};

		if(openGateAtHex.isValid() && openGateAtHex == plan.start)
		{
			gateStateChanging = true;
		}
		else
		{
			for(bool obstacleHit = false; (!obstacleHit) && (!gateStateChanging) && (movementsLeft >= tilesToMove); --movementsLeft)
			{
				const BattleHex hex = unitPath[movementsLeft];
				segment.tiles.insert(hex);
				const auto footprint = mover.getHexes(hex);
				const bool crossingPassingLinesStack = std::ranges::any_of(footprint, [&](const BattleHex & occupiedHex)
				{
					return occupiedHex.isValid()
						&& reachability->params.friendlyTransit.test(static_cast<size_t>(occupiedHex.toInt()));
				});
				const bool crossingPassThroughStack = passThrough && !crossingPassingLinesStack
					&& std::ranges::any_of(footprint, [&](const BattleHex & occupiedHex)
					{
						if(!occupiedHex.isValid())
							return false;
						const auto * occupant = battle.battleGetUnitByPos(occupiedHex);
						return occupant && occupant->unitId() != mover.unitId();
					});
				const bool crossingOccupiedStack = crossingPassThroughStack
					|| (ghostWalk && !crossingPassingLinesStack
						&& std::ranges::any_of(footprint, [&](const BattleHex & occupiedHex)
						{
							return occupiedHex.isValid()
								&& (*accessibility)[occupiedHex.toInt()] == EAccessibility::ALIVE_STACK;
						}));

				const bool openingGateHere = openGateAtHex.isValid() && openGateAtHex == hex;
				const bool closingGateHere = gateMayCloseAtHex.isValid() && gateMayCloseAtHex == hex;
				if(openingGateHere && crossingPassingLinesStack)
				{
					resumeMovementLeft = trimToLastLegalTransitEndpoint();
					gateStateChanging = true;
					openGateBeforeTransit = true;
					continue;
				}
				if((openingGateHere && !crossingPassingLinesStack)
					|| (closingGateHere && !crossingPassingLinesStack))
				{
					gateStateChanging = true;
				}

				bool obstacleOnFootprint = !battle.battleGetAllObstaclesOnPos(hex, false).empty();
				if(mover.doubleWide())
				{
					const BattleHex otherHex = mover.occupiedHex(hex);
					if(otherHex.isValid() && !battle.battleGetAllObstaclesOnPos(otherHex, false).empty())
						obstacleOnFootprint = true;
				}
				const bool alreadyProcessedObstacle = std::ranges::all_of(footprint, [&](const BattleHex & occupiedHex)
				{
					return !occupiedHex.isValid() || passed.contains(occupiedHex);
				});

				if(passThrough && obstacleOnFootprint && !alreadyProcessedObstacle)
				{
					resumeMovementLeft = trimToLastLegalTransitEndpoint();
					segment.transitHazards.insert(hex);
					deferredTransitHazard = true;
					obstacleHit = true;
				}
				else if(!crossingOccupiedStack && obstacleOnFootprint && !alreadyProcessedObstacle)
				{
					if(crossingPassingLinesStack)
					{
						resumeMovementLeft = trimToLastLegalTransitEndpoint();
						segment.transitHazards.insert(hex);
						deferredTransitHazard = true;
						obstacleHit = true;
					}
					else
						obstacleHit = true;
				}

				if(closingGateHere && crossingPassingLinesStack && !deferredTransitHazard)
				{
					deferredGateClose = true;
					gateMayCloseAtHex = BattleHex();
				}

				if(!obstacleHit)
				{
					passed.insert(hex);
					segment.passedTiles.insert(hex);
				}

				if(voluntary && !crossingOccupiedStack && !crossingPassingLinesStack
					&& accessibility->accessible(hex, &mover))
				{
					auto reactors = battle.battleGetOverwatchReactors(&mover, lastCommittedPosition, hex);
					std::erase_if(reactors, [&firedOverwatch](uint32_t id) { return firedOverwatch.contains(id); });
					if(!reactors.empty())
					{
						segment.overwatchReactors = std::move(reactors);
						obstacleHit = true;
					}
				}
			}
		}
		if(resumeMovementLeft >= 0)
			movementsLeft = resumeMovementLeft;

		BattleHex segmentEnd = lastCommittedPosition;
		for(const auto & hex : segment.tiles)
			if(hex != segmentEnd)
				segmentEnd = hex;

		if(voluntary && segmentEnd != lastCommittedPosition)
		{
			auto reactors = battle.battleGetOverwatchReactors(&mover, lastCommittedPosition, segmentEnd);
			std::erase_if(reactors, [&firedOverwatch](uint32_t id) { return firedOverwatch.contains(id); });
			for(const auto id : reactors)
				firedOverwatch.insert(id);
			if(!reactors.empty())
				segment.overwatchReactors = std::move(reactors);
		}
		lastCommittedPosition = segmentEnd;

		if(lastCommittedPosition != destination)
		{
			if(plan.start != lastCommittedPosition)
			{
				segment.checkObstacles = true;
				passed.insert(lastCommittedPosition);
				if(mover.doubleWide())
					passed.insert(mover.occupiedHex(lastCommittedPosition));
			}
			if(gateStateChanging && !openGateBeforeTransit)
			{
				if(lastCommittedPosition == openGateAtHex)
				{
					openGateAtHex = BattleHex();
					segment.gateAction = GateAction::OPEN;
				}
				else if(lastCommittedPosition == gateMayCloseAtHex)
				{
					gateMayCloseAtHex = BattleHex();
					segment.gateAction = GateAction::CLOSE;
				}
			}
			if(deferredTransitHazard)
			{
				for(const auto & position : segment.transitHazards)
					passed.insert(mover.getHexes(position));
				plan.segments.push_back(std::move(segment));
				continue;
			}
			if(openGateBeforeTransit)
			{
				openGateAtHex = BattleHex();
				segment.gateAction = GateAction::OPEN;
				segment.gateBeforeTransit = true;
				plan.segments.push_back(std::move(segment));
				continue;
			}
			if(deferredGateClose)
			{
				segment.deferredGateClose = true;
				deferredGateClose = false;
			}
			plan.segments.push_back(std::move(segment));
		}
		else
		{
			if(deferredGateClose)
			{
				segment.deferredGateClose = true;
				deferredGateClose = false;
			}
			plan.segments.push_back(std::move(segment));
			break;
		}
	}

	if(kind != MoveKind::FORCED && pathMeetsAnything(battle, mover))
	{
		Engagement preview{mover.unitId(), 0, {destination, plan.distance, 0, BattleHex::INVALID, {}, {}, false, kind}, {}, {}};
		plan.unfollowed = pathWalk(battle, mover, preview);
		plan.path = std::move(preview.leg.path);
		plan.hazards = std::move(preview.leg.hazards);
		plan.overwatch = std::move(preview.blows);
	}
	return plan;
}

MovementPlan describeForcedMove(const CBattleInfoCallback & battle, const Unit & mover, const std::vector<BattleHex> & hexes)
{
	MovementPlan plan;
	plan.kind = MoveKind::FORCED;
	plan.start = mover.getPosition();
	std::vector<BattleHex> valid;
	valid.reserve(hexes.size());
	for(const auto hex : hexes)
		if(hex.isValid())
			valid.push_back(hex);
	if(!plan.start.isValid() || valid.empty())
		return plan;
	plan.destination = valid.back();
	plan.distance = static_cast<int>(valid.size());
	plan.flying = false;

	BattleHexArray passed;
	passed.insert(plan.start);
	if(mover.doubleWide())
		passed.insert(mover.occupiedHex(plan.start));

	Engagement preview{mover.unitId(), 0, {plan.destination, plan.distance, 0, BattleHex::INVALID, {}, {}, false, MoveKind::FORCED}, {}, {}};
	PathPauses pauses(battle, mover, preview);
	PathSegment segment;
	bool stopped = false;

	for(size_t i = 0; i < valid.size(); ++i)
	{
		const auto hex = valid[i];
		segment.tiles.insert(hex);
		const auto footprint = mover.getHexes(hex);
		const bool obstacle = std::ranges::any_of(footprint, [&](const BattleHex & occupied)
		{
			return occupied.isValid() && !battle.battleGetAllObstaclesOnPos(occupied, false).empty();
		});
		const bool passedAlready = std::ranges::all_of(footprint, [&](const BattleHex & occupied)
		{
			return !occupied.isValid() || passed.contains(occupied);
		});
		const bool isLast = i + 1 == valid.size();
		if((obstacle && !passedAlready) || isLast)
		{
			segment.checkObstacles = true;
			plan.segments.push_back(std::move(segment));
			segment = {};
			passed.insert(footprint);
			if(!stopped)
			{
				preview.leg.path.push_back(hex);
				if(!pauses.meet(hex))
					stopped = true;
			}
		}
		else
		{
			passed.insert(hex);
			segment.passedTiles.insert(hex);
			pauses.passed.insert(hex);
		}
	}
	plan.path = std::move(preview.leg.path);
	plan.hazards = std::move(preview.leg.hazards);
	return plan;
}
}

VCMI_LIB_NAMESPACE_END
