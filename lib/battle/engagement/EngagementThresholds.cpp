/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "EngagementThresholds.h"
#include "../CBattleInfoCallback.h"
#include "../IBattleState.h"
#include "../NewHorizonsOffense.h"
#include "../../mapObjects/CGHeroInstance.h"

#include <map>

VCMI_LIB_NAMESPACE_BEGIN

namespace battle::engagement::thresholds
{
namespace
{
struct ThresholdsFound
{
	Roll roll = Roll::LOW;
	uint32_t landing = 0;
	DamageRange range;
	int rolls = 0; ///< the after-hit rolls the walks up to the end of the blow met
	std::vector<int64_t> values; ///< the least the blow strikes for each further kill
	bool crowded = false; ///< more than MAX_THRESHOLDS, or MAX_THRESHOLD_WALKS spent: none are given
};

/// The thresholds of one forecast, kept for the walks that share them: those of another landing
/// that agrees on every roll met up to the end of the first blow.
class ThresholdSearch
{
	const CBattleInfoCallback & battle;
	const Engagement & engagement;
	const Unit & attacker;
	const Unit & defender;
	std::vector<ThresholdsFound> found;

public:
	int walks = 0; ///< the walks the searches made
	ThresholdSearch(const CBattleInfoCallback & battle, const Engagement & engagement, const Unit & attacker, const Unit & defender)
		: battle(battle), engagement(engagement), attacker(attacker), defender(defender)
	{
	}
	/// The thresholds in the walk `roll` and `landing` make, whose first blow strikes within `range`.
	const ThresholdsFound & find(Roll roll, uint32_t landing, const DamageRange & range);
};

/// Every creature the first blow and what it sends back killed, or raised, on any unit (when
/// coupled), plus health-fraction rules tripped by the first blow.
int64_t firstBlowTally(const Outcome & probe, bool coupled)
{
	int64_t tally = probe.healthFlips;
	if(!coupled)
		return tally;
	tally += std::abs(probe.killed) + std::abs(probe.lost);
	for(const auto & hit : probe.shared)
		tally += std::abs(hit.kills);
	return tally;
}

const ThresholdsFound & ThresholdSearch::find(Roll roll, uint32_t landing, const DamageRange & range)
{
	for(const auto & known : found)
	{
		const auto met = known.rolls >= 32 ? ~0u : (1u << known.rolls) - 1u;
		if(known.roll == roll && known.range.min == range.min && known.range.max == range.max
			&& ((known.landing ^ landing) & met) == 0)
			return known;
	}
	ThresholdsFound result{roll, landing, range};
	// Walked only up to the end of the first blow: the after-hit rolls it meets are the only
	// ones that can tell another landing's search from this one.
	std::map<int64_t, int64_t> tallied;
	const auto tally = [&](int64_t struck)
	{
		if(const auto known = tallied.find(struck); known != tallied.end())
			return known->second;
		++walks;
		const auto probe = walk(battle, engagement, attacker, defender, roll, true, landing, nullptr, struck, true);
		result.rolls = std::max(result.rolls, probe.rolls);
		return tallied[struck] = firstBlowTally(probe, engagement.coupled);
	};
	const auto fewest = tally(range.min);
	const auto most = tally(range.max);
	result.crowded = most - fewest > MAX_THRESHOLDS;
	// Another walk's thresholds over the same range, when the tally here is level between them
	// and rises at each: as it never falls, they are this walk's too.
	const auto other = std::ranges::find_if(found, [&range](const ThresholdsFound & known)
	{
		return !known.crowded && known.range.min == range.min && known.range.max == range.max;
	});
	if(!result.crowded && other != found.end())
	{
		auto level = fewest;
		bool holds = true;
		for(const auto value : other->values)
		{
			holds = holds && tally(value - 1) == level && tally(value) > level;
			if(!holds)
				break;
			level = tally(value);
		}
		if(holds && level == most)
		{
			result.values = other->values;
			found.push_back(std::move(result));
			return found.back();
		}
	}
	auto low = range.min;
	for(auto counted = fewest + 1; !result.crowded && counted <= most; ++counted)
	{
		// The least struck value in (low, range.max] that the tally reaches `counted` at.
		auto high = range.max;
		auto highTally = most;
		while(high - low > 1 && walks <= MAX_THRESHOLD_WALKS)
		{
			const auto middle = std::midpoint(low, high);
			const auto there = tally(middle);
			if(there >= counted)
				std::tie(high, highTally) = std::pair(middle, there);
			else
				low = middle;
		}
		result.values.push_back(high);
		low = high;
		counted = highTally;
	}
	result.crowded = result.crowded || walks > MAX_THRESHOLD_WALKS;
	found.push_back(std::move(result));
	return found.back();
}
}

bool hasHealthRule(const CBattleInfoCallback & battle, const Engagement & engagement, const Unit & attacker,
	const Unit & defender)
{
	if(engagement.blows.size() <= 1)
		return false;
	const auto aSide = battle.playerToSide(battle.battleGetOwner(&attacker));
	const auto dSide = battle.playerToSide(battle.battleGetOwner(&defender));
	const auto * aHero = aSide == BattleSide::ATTACKER || aSide == BattleSide::DEFENDER ? battle.battleGetFightingHero(aSide) : nullptr;
	if(aHero && aHero->hasActivePerk(newHorizonsOffense::SKILL, newHorizonsOffense::NO_QUARTER))
		return true;
	if(aHero && aHero->hasActivePerk(newHorizonsHeroes::BuiltinCombatPerk::Executioner))
		return true;
	if((aSide == BattleSide::ATTACKER || aSide == BattleSide::DEFENDER)
		&& battle.getBattle()->getBloodrageLowHealthIncrement(aSide) > 0)
		return true;
	if((dSide == BattleSide::ATTACKER || dSide == BattleSide::DEFENDER)
		&& battle.getBattle()->getBloodragePainIncrement(dSide) > 0)
		return true;
	if(const auto * dHero = dSide == BattleSide::ATTACKER || dSide == BattleSide::DEFENDER ? battle.battleGetFightingHero(dSide) : nullptr;
		dHero && dHero->hasActivePerk("new-horizons:command", "new-horizons:command.veteranCohesion"))
		return true;
	return false;
}

std::optional<DamageRange> firstBlowRange(const Engagement & engagement, const Outcome & walked)
{
	const auto first = std::ranges::find_if(walked.blows, [&engagement](const BlowOutcome & made)
	{
		return made.blow.actor == engagement.attacker && made.blow.role == BlowRole::PRIMARY;
	});
	return first == walked.blows.end() ? std::nullopt : std::optional(first->range.damage);
}

bool walkAt(const CBattleInfoCallback & battle, const Engagement & engagement, const Unit & attacker, const Unit & defender,
	const std::vector<Ended> & ended, const std::function<void(const Outcome &)> & widen)
{
	ThresholdSearch search(battle, engagement, attacker, defender);
	std::vector<std::tuple<Roll, uint32_t, int64_t>> steps;
	for(const auto & end : ended)
	{
		if(!end.first)
			continue;
		const auto & found = search.find(end.roll, end.landing, *end.first);
		if(found.crowded)
			return false;
		for(const auto value : found.values)
		{
			steps.emplace_back(end.roll, end.landing, value - 1);
			steps.emplace_back(end.roll, end.landing, value);
		}
	}
	if(search.walks + steps.size() > static_cast<size_t>(MAX_THRESHOLD_WALKS))
		return false;
	for(const auto & [roll, landing, struck] : steps)
		widen(walk(battle, engagement, attacker, defender, roll, true, landing, nullptr, struck));
	return true;
}
}

VCMI_LIB_NAMESPACE_END
