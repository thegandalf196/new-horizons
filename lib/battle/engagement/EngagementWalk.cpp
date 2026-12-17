/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "Engagement.h"

#include "../CBattleInfoCallback.h"
#include "../CUnitState.h"
#include "../IBattleState.h"
#include "../NewHorizonsCombatSkills.h"
#include "../NewHorizonsOffense.h"
#include "../../mapObjects/CGHeroInstance.h"

VCMI_LIB_NAMESPACE_BEGIN

namespace battle::engagement
{
namespace
{
int64_t engagementPick(const DamageRange & range, Roll roll, bool attackersBlow)
{
	if(roll == Roll::MID)
		return std::midpoint(range.min, range.max);
	return (roll == Roll::HIGH) == attackersBlow ? range.max : range.min;
}

DamageRange engagementSpan(int64_t a, int64_t b)
{
	return {std::min(a, b), std::max(a, b)};
}
/// The server's conditions for a blow, judged on the units as they are at that moment.
bool engagementGateHolds(const CBattleInfoCallback & battle, const Blow & blow, const CUnitState & actor,
	const CUnitState & victim, int64_t previousDamage, bool answersLost)
{
	if(!actor.alive() || !victim.alive() || (blow.ranged && !actor.shots.canUse()))
		return false;
	switch(blow.gate)
	{
		case BlowGate::ALSO_RETALIATION_LEFT:
			return actor.ableToRetaliate() && !answersLost;
		case BlowGate::COUNTERFIRE_UNSPENT:
			return previousDamage > 0 && actor.archeryCounterfireRound != battle.battleGetRound();
		default:
			return true;
	}
}

/// The once-a-battle outcomes each side may still spend during one walk.
struct EngagementFortune
{
	std::array<bool, 2> perfectFortune{true, true};
	std::array<bool, 2> negativeLuckIgnored{false, false};
};

std::optional<size_t> engagementSideIndex(BattleSide side)
{
	if(side == BattleSide::ATTACKER || side == BattleSide::DEFENDER)
		return static_cast<size_t>(side);
	return std::nullopt;
}

/// The chance flags the server rolls for a blow (rollAttackFlags), set to the outcome
/// `favoured` asks for: the best for the blow's side, the worst, or (empty) only what
/// is certain.
void engagementChances(const CBattleInfoCallback & battle, const Blow & blow, const CUnitState & actor,
	const CUnitState & victim, std::optional<bool> favoured, EngagementFortune & fortune, BattleAttackInfo & info)
{
	const auto controller = engagementSideIndex(battle.playerToSide(battle.battleGetActionController(&actor)));
	const bool certainLuck = controller && fortune.perfectFortune[*controller]
		&& battle.battleCanUsePerfectFortune(&actor, &victim, blow.ranged);
	if(certainLuck)
		fortune.perfectFortune[*controller] = false;
	// Only a chance walk needs the Luck value; the middle walk strikes what is certain.
	const int luck = favoured ? battle.battleGetAttackLuck(&actor, &victim, blow.ranged) : 0;
	const int deathBlowChance = actor.valOfBonuses(BonusType::DOUBLE_DAMAGE_CHANCE);
	const auto * hero = battle.battleGetFightingHero(actor.unitSide());
	const int doubleChance = hero ? hero->valOfBonuses(BonusType::BONUS_DAMAGE_CHANCE, BonusSubtypeID(actor.creatureId())) : 0;
	const bool best = favoured.value_or(false);
	info.luckyStrike = certainLuck || (best && luck > 0);
	info.deathBlow = deathBlowChance >= 100 || (best && deathBlowChance > 0);
	info.doubleDamage = doubleChance >= 100 || (best && doubleChance > 0);
	if(certainLuck || !favoured || *favoured || luck >= 0)
		return;
	// Nature's Providence or Second Chance ignores this side's next unlucky strike.
	const auto ownerSide = battle.playerToSide(battle.battleGetOwner(&actor));
	const auto owner = engagementSideIndex(ownerSide);
	const bool physical = newHorizonsCombatSkills::isPhysicalCreatureLuckAttack(&actor,
		newHorizonsCombatSkills::isPhysicalAttackDamage(&actor, blow.ranged));
	if(owner && !fortune.negativeLuckIgnored[*owner]
		&& battle.getBattle()->getSylvanLuckState(ownerSide).canIgnoreNegativeLuck(physical))
		fortune.negativeLuckIgnored[*owner] = true;
	else
		info.unluckyStrike = true;
}
}

Outcome walk(const CBattleInfoCallback & battle, const Engagement & engagement, const Unit & attacker,
	const Unit & defender, Roll roll, bool chances)
{
	Outcome outcome;
	const auto attackerState = attacker.acquireState();
	const auto defenderState = defender.acquireState();
	int64_t previousDamage = 0;
	EngagementFortune fortune;
	std::array<bool, 2> answersLost{false, false}; ///< No Quarter took the retaliations: the attacker's, the defender's
	for(const auto & blow : engagement.blows)
	{
		const bool attackersBlow = blow.actor == engagement.attacker;
		auto & actor = attackersBlow ? *attackerState : *defenderState;
		auto & victim = attackersBlow ? *defenderState : *attackerState;
		if(!engagementGateHolds(battle, blow, actor, victim, std::exchange(previousDamage, 0), answersLost[attackersBlow ? 0 : 1]))
			continue;
		if(blow.role == BlowRole::COUNTERFIRE)
			actor.archeryCounterfireRound = battle.battleGetRound();
		auto info = blowInfo(blow, actor, victim);
		const auto favoured = chances && roll != Roll::MID ? std::optional((roll == Roll::HIGH) == attackersBlow) : std::nullopt;
		engagementChances(battle, blow, actor, victim, favoured, fortune, info);
		BlowOutcome result{blow, battle.calculateDmgRange(info)};
		result.lucky = info.luckyStrike;
		result.unlucky = info.unluckyStrike;
		result.doubled = info.deathBlow || info.doubleDamage;
		const auto countBefore = victim.getCount();
		const auto healthBefore = victim.getAvailableHealth();
		auto struck = engagementPick(result.range.damage, roll, attackersBlow);
		victim.damage(struck);
		// What the victim lost: a clone vanishes whole, whatever the blow's amount.
		result.damage = healthBefore - victim.getAvailableHealth();
		result.kills = countBefore - victim.getCount();
		previousDamage = result.damage;
		// No Quarter takes the remaining retaliations of a stack it leaves badly hurt.
		if(victim.alive() && battle.battleCanTriggerNoQuarter(info)
			&& newHorizonsOffense::belowNoQuarterThreshold(victim.getAvailableHealth(), battle::getMaximumHealth(victim)))
			answersLost[attackersBlow ? 1 : 0] = true;
		// Counterfire is a reaction shot, not a retaliation: it spends a shot but no retaliation.
		actor.afterAttack(blow.ranged, blow.role != BlowRole::PRIMARY && blow.role != BlowRole::COUNTERFIRE,
			newHorizonsCombatSkills::isPhysicalAttackDamage(&actor, blow.ranged));
		(attackersBlow ? outcome.dealt : outcome.taken) += result.damage;
		(attackersBlow ? outcome.killed : outcome.lost) += result.kills;
		outcome.blows.push_back(std::move(result));
	}
	return outcome;
}

Forecast forecast(const CBattleInfoCallback & battle, const Engagement & engagement, const Unit & attacker,
	const Unit & defender)
{
	const auto low = walk(battle, engagement, attacker, defender, Roll::LOW);
	const auto high = walk(battle, engagement, attacker, defender, Roll::HIGH);
	Forecast result;
	result.dealt.damage = engagementSpan(low.dealt, high.dealt);
	result.dealt.kills = engagementSpan(low.killed, high.killed);
	result.taken.damage = engagementSpan(low.taken, high.taken);
	result.taken.kills = engagementSpan(low.lost, high.lost);
	// A top that the same walk without favourable chances does not reach needs one of them.
	const auto needs = [&engagement](const Outcome & walked, bool attackersBlows)
	{
		bool lucky = false;
		for(const auto & made : walked.blows)
			lucky = lucky || (made.lucky && (made.blow.actor == engagement.attacker) == attackersBlows);
		return lucky ? Chance::LUCK : Chance::DOUBLE_DAMAGE;
	};
	if(high.dealt > walk(battle, engagement, attacker, defender, Roll::HIGH, false).dealt)
		result.dealtTop = needs(high, true);
	if(low.taken > walk(battle, engagement, attacker, defender, Roll::LOW, false).taken)
		result.takenTop = needs(low, false);
	return result;
}

Forecast estimateMelee(const CBattleInfoCallback & battle, const BattleAttackInfo & firstBlow)
{
	const auto engagement = meleeEngagement(battle, *firstBlow.attacker, *firstBlow.defender,
		{firstBlow.attackerPos, firstBlow.chargeDistance, firstBlow.voluntaryFlightDistance});
	if(engagement.supported())
		return forecast(battle, engagement, *firstBlow.attacker, *firstBlow.defender);
	// The previous path, with the travel the description reads from the same leg, so that
	// the answer still knows how far the attacker came (Evasive Flight).
	auto hit = firstBlow;
	if(hit.voluntaryTravelDistance == 0)
		hit.voluntaryTravelDistance = hit.chargeDistance;
	Forecast result;
	result.dealt = battle.battleEstimateDamage(hit, &result.taken);
	result.dealt.kills.min = std::min<int64_t>(result.dealt.kills.min, firstBlow.defender->getCount());
	result.dealt.kills.max = std::min<int64_t>(result.dealt.kills.max, firstBlow.defender->getCount());
	return result;
}

Forecast estimateVolley(const CBattleInfoCallback & battle, const Unit & shooter, const Unit & target)
{
	const auto engagement = rangedEngagement(battle, shooter, target);
	if(engagement.supported())
		return forecast(battle, engagement, shooter, target);
	Forecast shown;
	auto & result = shown.dealt;
	result = battle.battleEstimateDamage(BattleAttackInfo(&shooter, &target, 0, true));
	const int shots = volleyShots(battle, shooter);
	const int64_t health = target.getAvailableHealth();
	result.damage = {std::min(health, result.damage.min * shots), std::min(health, result.damage.max * shots)};
	const auto killed = [&target](int64_t damage)
	{
		auto state = target.acquireState();
		state->damage(damage);
		return static_cast<int64_t>(target.getCount() - state->getCount());
	};
	result.kills = {killed(result.damage.min), killed(result.damage.max)};
	return shown;
}
}

VCMI_LIB_NAMESPACE_END
