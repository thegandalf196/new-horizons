/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "StrikeAftermath.h"

#include "CBattleInfoCallback.h"
#include "CUnitState.h"
#include "CreatureAbility.h"
#include "HeroCommand.h"
#include "NewHorizonsDiscipline.h"
#include "NewHorizonsRampartSpecialties.h"
#include "IBattleState.h"
#include "NewHorizonsArchery.h"
#include "NewHorizonsBulwark.h"
#include "PhysicalPoison.h"
#include "NewHorizonsElementalTides.h"
#include "NewHorizonsCombatSkills.h"
#include "NewHorizonsForestAmbush.h"
#include "NewHorizonsOpportunist.h"
#include "NewHorizonsShroud.h"
#include "BattleAttackInfo.h"
#include "NewHorizonsSylvanAmbush.h"
#include "NewHorizonsSylvanTacticsV2.h"
#include "../bonuses/Bonus.h"
#include "../bonuses/BonusList.h"

#include <algorithm>
#include <limits>

VCMI_LIB_NAMESPACE_BEGIN

namespace strikeAftermath
{
AttackerFields attackerFields(const CBattleInfoCallback & battle, const battle::Unit & attacker,
	battle::CUnitState & state, const Strike & strike, const std::vector<Hit> & hits)
{
	const auto activation = battle.getBattle()->getActivationSerial();
	const int round = battle.battleGetRound();
	const auto * hero = battle.battleGetOwnerHero(&attacker);
	if(strike.lucky && !strike.counter && !strike.retaliation && !strike.counterfire && !strike.overwatch && !strike.brace
		&& !strike.bulwarkPreemptive && strike.activeUnit == attacker.unitId()
		&& newHorizonsOpportunist::hasPerk(battle, &attacker))
		state.luckyOwnAttackSequence = true;
	const bool archeryShot = strike.ranged && !strike.brace && !strike.cleaveFollowup
		&& newHorizonsArchery::isOrdinaryPhysicalShooter(&attacker);
	if(archeryShot && hero && newHorizonsArchery::hasDeadeye(hero) && state.archeryDeadeyeRound != round)
		state.archeryDeadeyeRound = round;
	if(archeryShot && !strike.counter && strike.rainOfArrows && state.archeryRainOfArrowsActivationSerial != activation)
		state.archeryRainOfArrowsActivationSerial = activation;
	const bool mireGrip = !strike.ranged && !strike.spellLike && newHorizonsCombatSkills::isOrdinaryCreatureAttacker(&attacker)
		&& !state.bulwarkMireGripApplied && std::ranges::any_of(hits, [&battle](const Hit & hit)
		{
			if(hit.damage <= 0)
				return false;
			const auto * target = battle.battleGetUnitByID(hit.victim);
			const auto * targetHero = target && target->holding() ? battle.battleGetOwnerHero(target) : nullptr;
			return target && newHorizonsCombatSkills::isOrdinaryCreatureAttacker(target)
				&& newHorizonsBulwark::hasMireGrip(targetHero);
		});
	AttackerFields result;
	if(mireGrip)
	{
		state.bulwarkMireGripApplied = true;
		result.mireGrip = true;
	}
	if(archeryShot && !strike.counter && hero && newHorizonsArchery::hasSuppression(hero)
		&& state.archerySuppressionActivationSerial != activation)
	{
		const auto firstDamaged = std::ranges::find_if(hits, [](const Hit & hit) { return hit.damage > 0; });
		if(firstDamaged != hits.end())
		{
			result.suppressed = firstDamaged->victim;
			state.archerySuppressionActivationSerial = activation;
		}
	}
	if(strike.aerialExcursion && state.creatureId() == CreatureID(CreatureID::decode("core:griffin")))
		state.aerialRetaliationRound = round;
	return result;
}

void startAction(battle::CUnitState & attacker)
{
	attacker.waiting = false;
	attacker.movedThisRound = true;
}

void victimBeforeHit(const CBattleInfoCallback & battle, const BattleAttackInfo & attack, battle::CUnitState & victim)
{
	newHorizonsForestAmbush::receiveAttack(battle, victim);
	newHorizonsSylvanAmbush::receiveAttack(battle, attack, victim);
}

bool victimAfterHit(const CBattleInfoCallback & battle, const VictimHit & hit, battle::CUnitState & victim)
{
	bool changed = false;
	const bool ordinaryAttacker = newHorizonsCombatSkills::isOrdinaryCreatureAttacker(hit.attacker);
	const bool ordinaryVictim = newHorizonsCombatSkills::isOrdinaryCreatureAttacker(hit.victim);
	if(hit.physical && ordinaryAttacker && hit.victim->holding() && ordinaryVictim
		&& newHorizonsBulwark::hasImmovable(hit.victimHero) && victim.bulwarkImmovableRound != battle.battleGetRound())
	{
		victim.bulwarkImmovableRound = battle.battleGetRound();
		changed = true;
	}
	if(hit.damage > 0 && hit.physical && hit.victim->holding() && ordinaryVictim && ordinaryAttacker
		&& newHorizonsBulwark::hasSwampRenewal(hit.victimHero))
	{
		const auto loss = std::min(hit.damage, hit.healthBefore);
		if(loss > 0 && victim.bulwarkDefendPhysicalDamage <= std::numeric_limits<int64_t>::max() - loss)
			victim.bulwarkDefendPhysicalDamage += loss;
		else if(loss > 0)
			victim.bulwarkDefendPhysicalDamage = std::numeric_limits<int64_t>::max();
		changed = true;
	}
	if(hit.spellLike && !newHorizonsCombatSkills::isMagicShot(hit.attacker, hit.shot))
		return changed;
	if(hit.damage > 0 && newHorizonsArchery::isOrdinaryPhysicalShooter(hit.attacker))
	{
		const auto side = battle.playerToSide(battle.battleGetOwner(hit.attacker));
		victim.archeryRecordCrossfireDamage(side, hit.attacker->unitId(), battle.battleGetRound());
		changed = true;
	}
	const int consumed = newHorizonsSylvanTacticsV2::disarmingShotRetaliations(battle, hit.attacker, hit.victim, hit.shot,
		hit.postShield);
	if(consumed > 0)
	{
		victim.counterAttacks.use(consumed);
		changed = true;
	}
	return changed;
}

FlankEffects flankEffects(const CBattleInfoCallback & battle, const battle::Unit & attacker,
	const battle::Unit & defender, int distance, bool ranged, bool counter)
{
	FlankEffects result;
	BattleAttackInfo attack(&attacker, &defender, distance, ranged);
	attack.retaliation = counter;
	result.flanking = battle.battleIsShroudFlankingAttack(attack);
	const auto * hero = battle.battleGetOwnerHero(&attacker);
	result.noEscape = newHorizonsShroud::hasNoEscape(hero) && result.flanking;
	result.evasiveShroud = newHorizonsShroud::hasEvasiveShroud(hero) && result.flanking;
	result.ambusher = result.flanking && newHorizonsShroud::ambusherDamagePercent(hero, &attacker) > 0;
	result.side = battle.playerToSide(battle.battleGetOwner(&attacker));
	result.shadowAssault = result.flanking
		&& newHorizonsShroud::shadowAssaultDefenseIgnorePercent(hero, &defender, result.side) > 0;
	return result;
}

namespace
{
/// Skip a debuff the target already carries at least as strongly.
std::vector<Bonus> strongerTideDebuffs(const battle::Unit & target, std::vector<Bonus> candidates)
{
	const auto existing = target.getBonuses(CSelector(newHorizonsElementalTides::isTideDebuff));
	std::erase_if(candidates, [&existing](const Bonus & candidate)
	{
		return existing && std::ranges::any_of(*existing, [&candidate](const auto & bonus)
		{
			return bonus->stacking == candidate.stacking && bonus->type == candidate.type
				&& bonus->subtype == candidate.subtype && std::abs(bonus->val) >= std::abs(candidate.val);
		});
	});
	return candidates;
}
}

std::vector<TideDebuff> tideDebuffs(const CBattleInfoCallback & battle, const battle::Unit & attacker,
	const battle::Unit * defender, const std::vector<Hit> & hits, bool melee, bool counter,
	const std::function<const battle::Unit *(uint32_t)> & unitById)
{
	namespace tides = newHorizonsElementalTides;
	std::vector<TideDebuff> result;
	if(!tides::battleHasTides(battle))
		return result;
	const auto add = [&result](const battle::Unit & unit, TideDebuff::Kind kind, int percent, std::vector<Bonus> bonuses)
	{
		bonuses = strongerTideDebuffs(unit, std::move(bonuses));
		if(!bonuses.empty())
			result.push_back({unit.unitId(), kind, percent, std::move(bonuses)});
	};
	std::vector<uint32_t> affected;
	for(const auto & hit : hits)
	{
		if(hit.damage <= 0 || std::ranges::find(affected, hit.victim) != affected.end())
			continue;
		affected.push_back(hit.victim);
		const auto * target = unitById(hit.victim);
		if(!target)
			continue;
		const auto effects = tides::attackerHitEffects(battle, attacker, *target);
		if(effects.slowPercent > 0)
			add(*target, TideDebuff::Kind::WATER_SLOW, effects.slowPercent, tides::slowBonuses(effects.slowPercent));
		if(effects.emberWakePercent > 0)
			add(*target, TideDebuff::Kind::EMBER_WAKE, effects.emberWakePercent,
				tides::emberWakeBonuses(effects.emberWakePercent));
	}
	// Riptide answers the enemy's own melee attack, not a retaliation.
	if(defender && melee && !counter && attacker.alive())
		if(const int riptide = tides::riptidePercent(battle, *defender, attacker); riptide > 0)
			add(attacker, TideDebuff::Kind::RIPTIDE, riptide, tides::slowBonuses(riptide));
	return result;
}

Bonus mireGripSlow()
{
	const int skill = SecondarySkill::decode(std::string(newHorizonsBulwark::SKILL_ID));
	return Bonus(BonusDuration::ONE_BATTLE, BonusType::STACKS_SPEED, BonusSource::OTHER, -2,
		BonusSourceID(SecondarySkill(skill)));
}

Bonus suppressionSlow()
{
	return Bonus(BonusDuration::UNTIL_NEXT_CREATURE_ACTIVATION, BonusType::STACKS_SPEED, BonusSource::OTHER, -1,
		BonusSourceID());
}

std::optional<newHorizonsArmorer::DefendStance> defendStance(const CBattleInfoCallback & battle,
	const battle::Unit & unit, bool holding)
{
	// Alagar's Brittle prevents Defending until the stack's next activation.
	if(!unit.alive() || newHorizonsRampart::brittlePermille(unit) > 0)
		return std::nullopt;
	const bool holdFastApplies = holding
		&& heroCommands::isCanonicalRules(battle.getBattle()->getHeroCommandRules())
		&& newHorizonsCombatSkills::isOrdinaryCreatureAttacker(&unit)
		&& newHorizonsDiscipline::hasHoldFast(battle.battleGetOwnerHero(&unit));
	return newHorizonsArmorer::buildDefendStance(&unit, holdFastApplies);
}

bool toxicSpinesReady(const CBattleInfoCallback & battle, const battle::CUnitState & defender, bool ranged)
{
	return !ranged && newHorizonsBulwark::hasToxicSpines(battle.battleGetOwnerHero(&defender))
		&& defender.bulwarkToxicSpinesRound != battle.battleGetRound();
}

bool applyToxicSpines(const CBattleInfoCallback & battle, battle::CUnitState & attacker,
	battle::CUnitState & defender, int64_t reflectedLoss)
{
	defender.bulwarkToxicSpinesRound = battle.battleGetRound();
	if(!physicalPoison::apply(&attacker, physicalPoison::baseFromHealthLoss(reflectedLoss),
		static_cast<int32_t>(defender.unitId())))
		return false;
	attacker.physicalPoisonDescriptor = creatureAbility::nativeAffliction(creatureAbility::Native::PHYSICAL_POISON,
		creatureAbility::Family::SKILL, battle.battleGetOwner(&defender));
	return true;
}

bool chargeConsumedByBlow(const battle::Unit & attacker, int travel, bool ranged, bool counter)
{
	return !ranged && !counter && travel >= 3 && !attacker.isGhost() && !attacker.isTurret()
		&& !attacker.hasBonusOfType(BonusType::SIEGE_WEAPON)
		&& attacker.unitSlot() != SlotID::COMMANDER_SLOT_PLACEHOLDER;
}

bool consumeCharge(const battle::Unit & attacker, int travel, bool ranged, bool counter,
	std::vector<HeroOrderState> & orders)
{
	if(!chargeConsumedByBlow(attacker, travel, ranged, counter))
		return false;
	const auto charge = std::ranges::find(orders, HeroCommand::CHARGE, &HeroOrderState::command);
	if(charge == orders.end() || charge->containsConsumed(attacker.unitId()))
		return false;
	auto & consumed = charge->consumedUnitIds;
	consumed.insert(std::lower_bound(consumed.begin(), consumed.end(), attacker.unitId()), attacker.unitId());
	return true;
}
}

VCMI_LIB_NAMESPACE_END
