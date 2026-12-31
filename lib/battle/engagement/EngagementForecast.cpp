/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "Engagement.h"
#include "EngagementAfterHit.h"
#include "EngagementThresholds.h"

#include "../CBattleInfoCallback.h"
#include "../AttackForecastScope.h"
#include "../NewHorizonsAerialSupremacy.h"
#include "../NewHorizonsArchery.h"
#include "../NewHorizonsCoordinatedMarks.h"
#include "../CUnitState.h"

VCMI_LIB_NAMESPACE_BEGIN

namespace battle::engagement
{
namespace
{
/// One end of a forecast range, and the after-hit chances the walk that reached it needed.
struct EngagementEnd
{
	int64_t value;
	std::vector<std::string> needs;

	void reach(int64_t candidate, bool lower, const std::vector<std::string> & landed)
	{
		if(lower ? candidate < value : candidate > value)
		{
			value = candidate;
			needs = landed;
		}
	}
};

/// One side of a forecast: the ends of its damage and kills over every walk.
struct EngagementEnvelope
{
	EngagementEnd damageLow, damageHigh, killsLow, killsHigh;

	EngagementEnvelope(int64_t damageA, int64_t damageB, int64_t killsA, int64_t killsB)
		: damageLow{std::min(damageA, damageB), {}}, damageHigh{std::max(damageA, damageB), {}},
		killsLow{std::min(killsA, killsB), {}}, killsHigh{std::max(killsA, killsB), {}}
	{
	}
	void widen(int64_t damage, int64_t kills, const std::vector<std::string> & landed)
	{
		damageLow.reach(damage, true, landed);
		damageHigh.reach(damage, false, landed);
		killsLow.reach(kills, true, landed);
		killsHigh.reach(kills, false, landed);
	}
	DamageEstimation estimation() const
	{
		DamageEstimation result;
		result.damage = {damageLow.value, damageHigh.value};
		result.kills = {killsLow.value, killsHigh.value};
		return result;
	}
	/// The chance the range needs, "chance effects" for several, empty for none.
	std::string effect() const
	{
		std::set<std::string> names;
		for(const auto * end : {&damageLow, &damageHigh, &killsLow, &killsHigh})
			names.insert(end->needs.begin(), end->needs.end());
		return names.empty() ? std::string() : names.size() == 1 ? *names.begin() : std::string("chance effects");
	}
};

/// What the shares did to each further unit, over every walk: a unit one walk leaves alone takes nothing in it.
struct EngagementSharedEnvelope
{
	std::vector<SharedRange> ranges;
	int walks = 0;

	void widen(const Outcome & walked)
	{
		const auto same = [](const SharedRange & range, const SharedHit & hit)
		{
			return range.victim == hit.victim && range.attackers == hit.attackers;
		};
		for(auto & range : ranges)
			if(std::ranges::none_of(walked.shared, [&](const SharedHit & hit) { return same(range, hit); }))
				range.range.damage.min = range.range.kills.min = 0;
		for(const auto & hit : walked.shared)
		{
			auto found = std::ranges::find_if(ranges, [&](const SharedRange & range) { return same(range, hit); });
			if(found == ranges.end())
			{
				SharedRange added{hit.victim, hit.attackers, {}};
				added.range.damage = {walks ? 0 : hit.damage, hit.damage};
				added.range.kills = {walks ? 0 : hit.kills, hit.kills};
				ranges.push_back(added);
				continue;
			}
			auto & range = found->range;
			range.damage = {std::min(range.damage.min, hit.damage), std::max(range.damage.max, hit.damage)};
			range.kills = {std::min(range.kills.min, hit.kills), std::max(range.kills.max, hit.kills)};
		}
		++walks;
	}
};

/// The chance each top needs: one that the same walk without favourable chances does not reach
/// needs one of the side's own chances; one reached only by the other side's bad Luck names none.
void engagementTops(const CBattleInfoCallback & battle, const Engagement & engagement, const Unit & attacker,
	const Unit & defender, const Outcome & low, const Outcome & high, Forecast & result)
{
	const auto needs = [&engagement](const Outcome & walked, bool attackersBlows)
	{
		bool lucky = false;
		bool doubled = false;
		for(const auto & made : walked.blows)
			if((made.blow.actor == engagement.attacker) == attackersBlows)
			{
				lucky = lucky || made.lucky;
				doubled = doubled || made.doubled;
			}
		return lucky ? Chance::LUCK : doubled ? Chance::DOUBLE_DAMAGE : Chance::NONE;
	};
	if(high.dealt > walk(battle, engagement, attacker, defender, Roll::HIGH, false).dealt)
		result.dealtTop = needs(high, true);
	if(low.taken > walk(battle, engagement, attacker, defender, Roll::LOW, false).taken)
		result.takenTop = needs(low, false);
}
}

Forecast forecast(const CBattleInfoCallback & battle, const Engagement & engagement, const Unit & attacker,
	const Unit & defender)
{
	const AttackForecastScope forecastScope;
	const auto low = walk(battle, engagement, attacker, defender, Roll::LOW, true, 0u);
	const auto high = walk(battle, engagement, attacker, defender, Roll::HIGH, true, 0u);
	Forecast result;
	EngagementEnvelope dealt{low.dealt, high.dealt, low.killed, high.killed};
	EngagementEnvelope taken{high.taken, low.taken, high.lost, low.lost};
	EngagementSharedEnvelope shared;
	int most = 0;
	bool rose = false;
	std::string unshown;
	// Each walk at an end, and the range its first blow struck within: where that blow kills one
	// more, what follows it can turn, so the walk is also made at each such threshold and below it.
	std::vector<thresholds::Ended> ended;
	const auto widen = [&](const Outcome & walked)
	{
		dealt.widen(walked.dealt, walked.killed, walked.landed);
		taken.widen(walked.taken, walked.lost, walked.landed);
		shared.widen(walked);
		rose = rose || walked.rose;
		most = std::max(most, walked.rolls);
		if(unshown.empty())
			unshown = walked.unshown;
	};
	const auto reached = [&](Roll roll, uint32_t landing, const Outcome & walked)
	{
		widen(walked);
		ended.push_back({roll, landing, thresholds::firstBlowRange(engagement, walked)});
	};
	reached(Roll::LOW, 0u, low);
	reached(Roll::HIGH, 0u, high);
	// What a side's blows send back to it (Fire Shield, Arcane Reprisal) or heal it (Life Drain) adds a
	// part the other side's rolls drive to its own: both sides' blows are also walked at one end.
	std::vector<Roll> ends{Roll::LOW, Roll::HIGH};
	if(engagement.coupled)
		for(const auto corner : {Roll::BOTH_LOW, Roll::BOTH_HIGH})
		{
			ends.push_back(corner);
			reached(corner, 0u, walk(battle, engagement, attacker, defender, corner, true, 0u));
		}
	// Every way the after-hit chances can land. A landed effect can cancel a blow or keep
	// one alive, so each combination is walked, and one that meets more rolls adds them.
	int count = std::min(afterHit::MAX_ROLLS, most);
	for(uint32_t landing = 1; landing < (1u << count); ++landing)
		for(const auto roll : ends)
		{
			reached(roll, landing, walk(battle, engagement, attacker, defender, roll, true, landing));
			count = std::min(afterHit::MAX_ROLLS, most);
		}
	const int landedCount = count;
	if((engagement.coupled || thresholds::hasHealthRule(battle, engagement, attacker, defender))
		&& unshown.empty() && most <= afterHit::MAX_ROLLS && !rose
		&& !thresholds::walkAt(battle, engagement, attacker, defender, ended, widen))
		result.unspanned = TOO_MANY_OUTCOMES;
	if(!unshown.empty())
		result.unspanned = unshown;
	if(most > afterHit::MAX_ROLLS || most > landedCount)
		result.unspanned = afterHit::TOO_MANY;
	if(rose)
		result.unspanned = RISES_AGAIN;
	result.dealt = dealt.estimation();
	result.taken = taken.estimation();
	result.dealtEffect = dealt.effect();
	result.takenEffect = taken.effect();
	result.spanned = result.unspanned.empty();
	result.shared = std::move(shared.ranges);
	engagementTops(battle, engagement, attacker, defender, low, high, result);
	return result;
}

namespace
{
/// Kills from `damage` on a fresh copy of `target`, capped at what it has.
DamageEstimation fallbackScaledDealt(const Unit & target, const DamageEstimation & oneBlow, int blows)
{
	const int64_t health = target.getAvailableHealth();
	DamageEstimation result = oneBlow;
	result.damage = {std::min(health, oneBlow.damage.min * blows), std::min(health, oneBlow.damage.max * blows)};
	const auto killed = [&target](int64_t damage)
	{
		auto state = target.acquireState();
		state->damage(damage);
		return static_cast<int64_t>(target.getCount() - state->getCount());
	};
	result.kills = {killed(result.damage.min), killed(result.damage.max)};
	return result;
}
}

Forecast estimateMelee(const CBattleInfoCallback & battle, const BattleAttackInfo & firstBlow, BattleHex aim)
{
	auto engagement = meleeEngagement(battle, *firstBlow.attacker, *firstBlow.defender,
		{firstBlow.attackerPos, firstBlow.chargeDistance, firstBlow.voluntaryFlightDistance, aim});
	enchant(engagement, firstBlow.enchantedDamagePercent);
	std::string refusal = engagement.unsupported;
	if(engagement.supported())
	{
		auto shown = forecast(battle, engagement, *firstBlow.attacker, *firstBlow.defender);
		if(shown.spanned)
			return shown;
		refusal = shown.unspanned;
	}
	// The previous path, with the travel the description reads from the same leg, so that
	// the answer still knows how far the attacker came (Evasive Flight).
	auto hit = firstBlow;
	if(hit.voluntaryTravelDistance == 0)
		hit.voluntaryTravelDistance = hit.chargeDistance;
	Forecast result;
	const auto oneBlow = battle.battleEstimateDamage(hit, &result.taken);
	const int blows = std::max(1, blowCount(battle, *firstBlow.attacker, blowSide(battle, *firstBlow.attacker), false));
	result.dealt = fallbackScaledDealt(*firstBlow.defender, oneBlow, blows);
	result.shared = estimateShares(battle, firstBlow, aim.isValid() ? aim : firstBlow.defender->getPosition());
	result.refusal = std::move(refusal);
	result.notForecast = !engagement.supported() && engagement.actsBeforeFirstBlow;
	return result;
}

namespace
{
/// The envelope of a described volley; otherwise `shot`'s estimate repeated for every shot,
/// with any ranged or Aerial Supremacy answer priced into `taken`.
Forecast engagementVolleyForecast(const CBattleInfoCallback & battle, Engagement engagement, const Unit & shooter,
	const Unit & target, const BattleAttackInfo & shot)
{
	enchant(engagement, shot.enchantedDamagePercent);
	std::string refusal = engagement.unsupported;
	if(engagement.supported())
	{
		auto shown = forecast(battle, engagement, shooter, target);
		if(shown.spanned)
			return shown;
		refusal = shown.unspanned;
	}
	Forecast shown;
	const auto oneShot = battle.battleEstimateDamage(shot);
	shown.dealt = fallbackScaledDealt(target, oneShot, volleyShots(battle, shooter));
	const bool feathered = newHorizonsCoordinatedMarks::deniesRetaliation(battle, shot);
	if(!feathered && target.ableToRetaliate() && oneShot.damage.min < target.getAvailableHealth())
	{
		if(const auto aerial = newHorizonsAerialSupremacy::prepare(battle, &target, &shooter))
		{
			BattleAttackInfo answer(&target, &shooter, 0, false);
			answer.retaliation = true;
			answer.attackerPos = aerial->landing;
			if(shot.attackerPos.isValid())
				answer.defenderPos = shot.attackerPos;
			shown.taken = battle.battleEstimateDamage(answer);
		}
		else if(target.hasBonusOfType(BonusType::RANGED_RETALIATION)
			&& !shooter.hasBonusOfType(BonusType::BLOCKS_RANGED_RETALIATION)
			&& battle.battleCanShootUnit(&target, &shooter, shot.attackerPos.isValid() ? shot.attackerPos : shooter.getPosition()))
		{
			BattleAttackInfo answer(&target, &shooter, 0, true);
			answer.retaliation = true;
			if(shot.attackerPos.isValid())
				answer.defenderPos = shot.attackerPos;
			shown.taken = battle.battleEstimateDamage(answer);
		}
		shown.taken.kills = {std::min<int64_t>(shown.taken.kills.min, shooter.getCount()),
			std::min<int64_t>(shown.taken.kills.max, shooter.getCount())};
	}
	shown.shared = estimateShares(battle, shot, target.getPosition());
	shown.refusal = std::move(refusal);
	shown.notForecast = !engagement.supported() && engagement.actsBeforeFirstBlow;
	return shown;
}
}

std::vector<SharedRange> estimateShares(const CBattleInfoCallback & battle, const BattleAttackInfo & hit, BattleHex aim)
{
	std::vector<SharedRange> result;
	const auto * stack = battle.battleGetStackByID(hit.attacker->unitId(), false);
	if(!stack)
		return result;
	for(const auto * other : battle.getAttackedCreatures(stack, aim, hit.shooting, hit.attackerPos).first)
	{
		if(other->unitId() == hit.defender->unitId() || other->unitId() == hit.attacker->unitId())
			continue;
		auto info = hit;
		info.defender = other;
		info.defenderPos = other->getPosition();
		info.secondaryAttack = true;
		auto range = battle.battleEstimateDamage(info);
		range.kills = {std::min<int64_t>(range.kills.min, other->getCount()), std::min<int64_t>(range.kills.max, other->getCount())};
		result.push_back({other->unitId(), true, range});
	}
	return result;
}

Forecast estimateVolley(const CBattleInfoCallback & battle, const Unit & shooter, const Unit & target, int enchantedPercent)
{
	BattleAttackInfo shot(&shooter, &target, 0, true);
	shot.enchantedDamagePercent = enchantedPercent;
	return engagementVolleyForecast(battle, rangedEngagement(battle, shooter, target), shooter, target, shot);
}

Forecast estimateSkirmish(const CBattleInfoCallback & battle, const Unit & shooter, const Unit & target, const Leg & leg,
	int enchantedPercent)
{
	BattleAttackInfo shot(&shooter, &target, leg.distance, true);
	shot.attackerPos = leg.from;
	shot.enchantedDamagePercent = enchantedPercent;
	shot.archeryRangedDamageMultiplierPercent = newHorizonsArchery::SKIRMISHER_DAMAGE_PERCENT;
	return engagementVolleyForecast(battle, skirmishEngagement(battle, shooter, target, leg), shooter, target, shot);
}
}

VCMI_LIB_NAMESPACE_END
