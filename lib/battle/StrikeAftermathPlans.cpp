/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "StrikeAftermath.h"

#include "BattleAttackInfo.h"
#include "BodyHealthLoss.h"
#include "NewHorizonsBeasts.h"
#include "CBattleInfoCallback.h"
#include "IBattleState.h"
#include "ItemStrikes.h"
#include "KillDamage.h"
#include "NewHorizonsAcademySpecialties.h"
#include "NewHorizonsAttackControllers.h"
#include "NewHorizonsChargeSpecialties.h"
#include "NewHorizonsCoordinatedMarks.h"
#include "NewHorizonsCreatureBurn.h"
#include "NewHorizonsFactionSpellDamage.h"
#include "NewHorizonsGraveDustStrike.h"
#include "NewHorizonsOffense.h"
#include "NewHorizonsReactiveDefense.h"
#include "NewHorizonsSpecialtyEvents.h"
#include "NewHorizonsSylvanTacticsRevision.h"
#include "NewHorizonsWarcast.h"
#include "Unit.h"
#include "../bonuses/BonusList.h"
#include "../spells/SpellBonusProvenance.h"

#include <set>

VCMI_LIB_NAMESPACE_BEGIN

namespace strikeAftermath
{
namespace
{
using newHorizonsOrdinaryStrike::EffectPlan;

/// Grave Dust on the target of a shot that leaves it standing.
EffectPlan graveDustPlan(const CBattleInfoCallback & battle, const BattleAttackInfo & attack, const PrimaryHit & hit)
{
	if(!attack.shooting || !hit.unmasked || hit.gone)
		return {};
	// Counterfire and Overwatch mask older riders as secondary, but keep their own primary hit.
	auto context = attack;
	context.secondaryAttack = false;
	if(!newHorizonsGraveDustStrike::eligible(battle, context))
		return {};
	return newHorizonsGraveDustStrike::plan(battle, context, battle::bodyHealthLoss(hit.unmaskedDamage, hit.temporaryBefore), false);
}

/// Opening: an enemy damaged by a warcast stack's attack or retaliation is Exposed.
EffectPlan warcastOpeningPlan(const CBattleInfoCallback & battle, const BattleAttackInfo & attack)
{
	EffectPlan result;
	if(battle.battleGetOwner(attack.attacker) == battle.battleGetOwner(attack.defender)
		|| !newHorizonsWarcast::riderActive(battle, attack.attacker, HeroOrderState::WARCAST_OPENING))
		return result;
	const auto side = battle.playerToSide(battle.battleGetOwner(attack.attacker));
	if(side != BattleSide::ATTACKER && side != BattleSide::DEFENDER)
		return result;
	result.target = attack.defender->unitId();
	const auto existing = attack.defender->getBonusesOfType(BonusType::NONE);
	for(const auto & bonus : *existing)
		if(newHorizonsWarcast::isExposedMarker(bonus.get(), side))
			result.remove.push_back(*bonus);
	result.add.push_back(newHorizonsWarcast::exposedMarker(side, spells::resistedMarkPercent(battle, *attack.defender,
		battle.sideToPlayer(side), "warcastOpening", newHorizonsWarcast::OPENING_SPELL_DAMAGE_PERCENT)));
	return result;
}
}

std::vector<EffectPlan> primaryPlans(const CBattleInfoCallback & battle, const BattleAttackInfo & attack, const PrimaryHit & hit)
{
	std::vector<EffectPlan> result;
	if(!attack.attacker || !attack.defender)
		return result;
	if(hit.landed)
		result = newHorizonsSpecialtyEvents::acceptedStrike(battle, attack);
	const int64_t bodyLoss = newHorizonsCreatureBurn::eligible(battle, attack)
		? battle::bodyHealthLoss(hit.damage, hit.temporaryBefore) : 0;
	result.push_back(newHorizonsOrdinaryStrike::plan(battle, attack, hit.damage, bodyLoss));
	if(hit.landed)
		result.push_back(newHorizonsChargeSpecialties::lanceFormation(battle, attack));
	if(auto dust = graveDustPlan(battle, attack, hit); !dust.add.empty())
		result.push_back(std::move(dust));
	if(auto spent = hit.landed ? itemStrikes::spentFirstMelee(attack) : std::nullopt)
	{
		EffectPlan own;
		own.target = attack.attacker->unitId();
		own.add.push_back(std::move(*spent));
		result.push_back(std::move(own));
	}
	if(hit.landed)
	{
		result.push_back(newHorizonsFactionSpellDamage::exposedWeakness(battle, attack));
		if(hit.damage > 0 && !attack.secondaryAttack)
			result.push_back(warcastOpeningPlan(battle, attack));
		result.push_back(newHorizonsSylvanTacticsRevision::quickRedeployment(battle, attack));
		result.push_back(newHorizonsAttackControllers::captureStrike(battle, attack, hit.damage).cripple);
		result.push_back(hazardousBeasts::infestation(attack, hit.damage));
	}
	if(hit.enemiesKilled > 0)
		result.push_back(killDamage::gain(*attack.attacker));
	return result;
}

EffectPlan reachingPlan(const battle::Unit & recipient, const EffectPlan & plan)
{
	EffectPlan result;
	result.target = plan.target;
	const bool available = recipient.alive() && !recipient.isGhost();
	for(const auto & bonus : plan.remove)
		if(available || newHorizonsSpecialtyEvents::isReceipt(&bonus) || newHorizonsCoordinatedMarks::isMark(&bonus)
			|| newHorizonsReactiveDefense::isIronHideSpent(&bonus))
			result.remove.push_back(bonus);
	for(const auto & bonus : plan.add)
		if(available || newHorizonsSpecialtyEvents::isReceipt(&bonus) || newHorizonsReactiveDefense::isIronHideSpent(&bonus))
			result.add.push_back(bonus);
	return result;
}

std::vector<EffectPlan> hardenedMarks(const CBattleInfoCallback & battle, const std::vector<Hit> & hits,
	const std::function<const battle::Unit *(uint32_t)> & unitById)
{
	std::vector<EffectPlan> result;
	for(const auto & hit : hits)
	{
		const auto * unit = unitById(hit.victim);
		if(hit.damage <= 0 || !unit || !unit->alive() || std::ranges::any_of(result, [&hit](const EffectPlan & plan)
			{
				return plan.target == hit.victim;
			}))
			continue;
		const auto side = unit->unitSide();
		const auto * hero = side == BattleSide::ATTACKER || side == BattleSide::DEFENDER ? battle.battleGetFightingHero(side) : nullptr;
		const auto marker = newHorizonsAcademy::hardenedMarker(hero, *unit);
		if(!marker)
			continue;
		EffectPlan plan;
		plan.target = hit.victim;
		for(const auto held = unit->getBonuses(CSelector(newHorizonsAcademy::isHardenedMarker)); const auto & bonus : *held)
			plan.remove.push_back(*bonus);
		plan.add.push_back(*marker);
		result.push_back(std::move(plan));
	}
	return result;
}

std::vector<uint32_t> noQuarterTargets(const CBattleInfoCallback & battle, const BattleAttackInfo & attack,
	const std::vector<Hit> & hits, const std::function<const battle::Unit *(uint32_t)> & unitById)
{
	std::vector<uint32_t> result;
	if(!battle.battleCanTriggerNoQuarter(attack))
		return result;
	std::set<uint32_t> checked;
	for(const auto & hit : hits)
	{
		if(!checked.insert(hit.victim).second)
			continue;
		const auto * target = unitById(hit.victim);
		if(target && target->alive() && battle.battleMatchOwner(attack.attacker, target)
			&& newHorizonsOffense::belowNoQuarterThreshold(target->getAvailableHealth(), battle::getMaximumHealth(*target)))
			result.push_back(hit.victim);
	}
	return result;
}

std::vector<Bonus> noQuarterEffects()
{
	return {newHorizonsOffense::noQuarterRetaliationBonus(), newHorizonsOffense::noQuarterMoralePenalty(true)};
}
}

VCMI_LIB_NAMESPACE_END
