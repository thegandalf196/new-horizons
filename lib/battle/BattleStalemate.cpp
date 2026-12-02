/*
 * BattleStalemate.cpp, part of VCMI / New Horizons
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#include "StdInc.h"
#include "BattleStalemate.h"

#include "CBattleInfoCallback.h"
#include "Unit.h"
#include "../bonuses/BonusEnum.h"

namespace battleStalemate
{
void State::validate() const
{
	if(stalledRounds < 0 || stalledRounds > ROUND_LIMIT || lowestHealth[0] < 0 || lowestHealth[1] < 0
		|| !std::is_sorted(livingUnits.begin(), livingUnits.end())
		|| std::adjacent_find(livingUnits.begin(), livingUnits.end()) != livingUnits.end()
		|| (!started && (stalledRounds != 0 || lowestHealth != std::array<int64_t, 2>{0, 0} || !livingUnits.empty())))
		throw std::runtime_error("Invalid battle stalemate state");
}

Observation observe(const CBattleInfoCallback & battle)
{
	Observation result;
	for(const auto * unit : battle.battleGetUnitsIf([](const battle::Unit * u) { return u->alive() && !u->isGhost(); }))
	{
		result.livingUnits.push_back(unit->unitId());
		const auto side = unit->unitSide();
		if((side != BattleSide::ATTACKER && side != BattleSide::DEFENDER) || unit->isTurret()
			|| unit->hasBonusOfType(BonusType::SIEGE_WEAPON) || unit->unitSlot() == SlotID::WAR_MACHINES_SLOT)
			continue;
		result.creatureHealth[static_cast<size_t>(side)] += std::max<int64_t>(0, unit->getAvailableHealth());
	}
	std::sort(result.livingUnits.begin(), result.livingUnits.end());
	result.livingUnits.erase(std::unique(result.livingUnits.begin(), result.livingUnits.end()), result.livingUnits.end());
	return result;
}

State begin(const Observation & now)
{
	State result;
	result.started = true;
	result.lowestHealth = now.creatureHealth;
	result.livingUnits = now.livingUnits;
	return result;
}

namespace
{
/// A side makes progress when its creature health falls at least 1% (and at least 1 point)
/// below its lowest so far. Smaller dips do not move the low, so a slow decline still adds up.
bool fellToNewLow(int64_t health, int64_t lowest)
{
	return health <= lowest - std::max<int64_t>(1, lowest / 100);
}
}

State afterRound(const State & window, const Observation & now)
{
	if(!window.started)
		return begin(now);
	// A unit alive at the previous boundary that is gone now was destroyed.
	const bool destroyed = !std::includes(now.livingUnits.begin(), now.livingUnits.end(),
		window.livingUnits.begin(), window.livingUnits.end());
	const bool newLow = fellToNewLow(now.creatureHealth[0], window.lowestHealth[0])
		|| fellToNewLow(now.creatureHealth[1], window.lowestHealth[1]);
	if(destroyed || newLow)
	{
		// The next window keeps each side's lowest health so far. Resetting it to the current
		// health would let random damage and healing rolls restart the count indefinitely.
		State result = begin(now);
		for(size_t side = 0; side < result.lowestHealth.size(); ++side)
			result.lowestHealth[side] = std::min(window.lowestHealth[side], now.creatureHealth[side]);
		return result;
	}
	State result = window;
	result.stalledRounds = std::min(ROUND_LIMIT, window.stalledRounds + 1);
	result.livingUnits = now.livingUnits; // New summons join the window without resetting it.
	return result;
}

bool warns(const State & state)
{
	return state.started && state.stalledRounds >= WARNING_FROM && state.stalledRounds < ROUND_LIMIT;
}

bool expired(const State & state)
{
	return state.started && state.stalledRounds >= ROUND_LIMIT;
}

int32_t roundsLeft(const State & state)
{
	return std::max(0, ROUND_LIMIT - state.stalledRounds);
}
}
