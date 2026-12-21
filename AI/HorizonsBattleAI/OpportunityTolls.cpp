/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "OpportunityTolls.h"
#include "HeroActions.h"

#include "../../lib/battle/BattleAttackInfo.h"
#include "../../lib/battle/BattleHexArray.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/battle/NewHorizonsOpportunityAttack.h"
#include "../../lib/battle/ReachabilityInfo.h"
#include "../../lib/battle/Unit.h"
#include <algorithm>
#include <numeric>

namespace horizonsCombat
{
OpportunityTolls::OpportunityTolls(const CPlayerBattleCallback & battle, const battle::Unit & mover, const ReachabilityInfo & reach)
	: battle(battle)
	, mover(mover)
	, reach(reach)
{
	free = !mover.getPosition().isAvailable() || newHorizonsOpportunityAttack::moverExempt(battle, mover, false);
	if(free)
		return;
	freeAcrossUnits = (reach.params.passThrough || reach.params.ghostWalk || reach.params.friendlyTransit.any())
		&& newHorizonsOpportunityAttack::moverExempt(battle, mover, true);
	for(const auto * unit : battle.battleAliveUnits())
		if(unit && unit->unitId() != mover.unitId() && unit->getPosition().isAvailable())
			for(const auto hex : unit->getSurroundingHexes())
				if(hex.isValid())
					contact.set(hex.toInt());
}

const OpportunityToll & OpportunityTolls::to(BattleHex destination)
{
	if(free || !destination.isAvailable() || destination == mover.getPosition())
		return nothing;
	return way(destination).toll;
}

const OpportunityTolls::Way & OpportunityTolls::way(BattleHex destination)
{
	auto & asked = ways[destination.toInt()];
	if(asked.known)
		return asked;
	const auto start = mover.getPosition();
	if(reach.params.flying)
	{
		// One flight: struck where it takes off, whatever lies under it.
		asked.known = true;
		for(const auto & strike : strikesOnLeaving(start, destination))
			asked.lost += strike.second;
		asked.toll = price(asked.lost);
		return asked;
	}
	// Back along the walk to a hex already priced, then forward again adding each step's strikes.
	std::vector<BattleHex> steps;
	BattleHex hex = destination;
	while(hex != start && !ways[hex.toInt()].known)
	{
		steps.push_back(hex);
		hex = reach.predecessors[hex.toInt()];
		if(!hex.isValid() || steps.size() > GameConstants::BFIELD_SIZE)
		{
			asked.known = true; // No walk leads there: nothing to price.
			return asked;
		}
	}
	if(freeAcrossUnits && crossesAnotherUnit(destination))
	{
		asked.known = true;
		return asked;
	}
	const bool passesUnits = reach.params.passThrough || reach.params.ghostWalk || reach.params.friendlyTransit.any();
	for(auto next = steps.rbegin(); next != steps.rend(); ++next)
	{
		auto & reached = ways[next->toInt()];
		if(hex != start)
		{
			reached.lost = ways[hex.toInt()].lost;
			reached.struck = ways[hex.toInt()].struck;
		}
		// A step out of a hex shared with another unit draws nothing, as on the server.
		const auto * under = passesUnits ? battle.battleGetUnitByPos(hex, true) : nullptr;
		if(!under || under->unitId() == mover.unitId())
			for(const auto & [enemy, damage] : strikesOnLeaving(hex, *next))
				if(std::find(reached.struck.begin(), reached.struck.end(), enemy) == reached.struck.end())
				{
					reached.struck.push_back(enemy);
					reached.lost += damage;
				}
		reached.toll = price(reached.lost);
		reached.known = true;
		hex = *next;
	}
	return asked;
}

bool OpportunityTolls::crossesAnotherUnit(BattleHex destination) const
{
	BattleHexArray tiles;
	const auto start = mover.getPosition();
	for(BattleHex hex = destination; hex.isValid() && hex != start && tiles.size() < GameConstants::BFIELD_SIZE;
		hex = reach.predecessors[hex.toInt()])
		tiles.insert(hex);
	return newHorizonsOpportunityAttack::pathCrossesOccupiedHex(battle, mover, tiles);
}

const std::vector<OpportunityTolls::Strike> & OpportunityTolls::strikesOnLeaving(BattleHex from, BattleHex next)
{
	auto & found = strikes[from.toInt()];
	if(strikesKnown.test(from.toInt()))
		return found;
	strikesKnown.set(from.toInt());
	const auto & footprint = mover.getHexes(from);
	if(std::none_of(footprint.begin(), footprint.end(), [&](BattleHex hex) { return hex.isValid() && contact.test(hex.toInt()); }))
		return found;
	// Who strikes a step out of this hex does not depend on where the step leads.
	for(const auto * enemy : newHorizonsOpportunityAttack::provokersOnLeave(battle, mover, from, next, {}, false))
		if(enemy)
			found.emplace_back(enemy->unitId(), blow(*enemy));
	return found;
}

int64_t OpportunityTolls::blow(const battle::Unit & enemy)
{
	for(const auto & [unit, damage] : blows)
		if(unit == enemy.unitId())
			return damage;
	// The strike the server makes: one blow at full strength that draws no retaliation.
	BattleAttackInfo strike(&enemy, &mover, 0, false);
	strike.preemptiveDamagePercent = 100;
	const auto expected = battle.battleEstimateDamage(strike).damage;
	blows.emplace_back(enemy.unitId(), std::midpoint(expected.min, expected.max));
	return blows.back().second;
}

OpportunityToll OpportunityTolls::price(int64_t lost) const
{
	const auto health = mover.getAvailableHealth();
	if(lost <= 0 || health <= 0)
		return {};
	const auto taken = std::min(lost, health);
	return {healthValue(mover, static_cast<double>(taken)), 1.0 - static_cast<double>(taken) / static_cast<double>(health)};
}
}
