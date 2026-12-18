/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "EngagementPath.h"

#include "../CBattleInfoCallback.h"
#include "../CObstacleInstance.h"
#include "../CUnitState.h"
#include "../IBattleState.h"
#include "../NewHorizonsBattlecraft.h"
#include "../NewHorizonsConfluxCombatSpecialties.h"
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
	const auto obstacles = battle.battleGetAllObstacles();
	if(std::ranges::any_of(obstacles, [](const auto & obstacle) { return obstacle->triggersEffects() || obstacle->stopsMovement(); }))
		return true;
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
bool stationaryTrigger(const CBattleInfoCallback & battle, const Unit & mover)
{
	for(const auto & obstacle : battle.getAllAffectedObstaclesByStack(&mover, {}))
	{
		if(!obstacle || !obstacle->triggersEffects() || !obstacle->getTrigger().hasValue())
			continue;
		if(const auto * spell = dynamic_cast<const SpellCreatedObstacle *>(obstacle.get());
			spell && spell->ID == SpellID::QUICKSAND)
			continue;
		return true;
	}
	return false;
}
}

std::string describe(const CBattleInfoCallback & battle, const Unit & mover, Engagement & engagement)
{
	const auto start = mover.getPosition();
	const auto from = engagement.leg.from;
	if(!from.isValid() || !start.isValid() || from == start)
		return stationaryTrigger(battle, mover) ? "a standing-hex obstacle trigger" : std::string();
	if(newHorizonsSecretTunnel::sortieDistance(battle, mover, from))
		return "a Secret Tunnel sortie";
	// The way back: its budget after a Dread Cavalry move, and what it meets, are not followed.
	const bool returns = engagement.leg.returns && mover.hasBonusOfType(BonusType::RETURN_AFTER_STRIKE);
	if(returns && battle.battleHasPendingDreadCavalry(&mover))
		return "strike and return after a Dread Cavalry move";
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
}

VCMI_LIB_NAMESPACE_END
