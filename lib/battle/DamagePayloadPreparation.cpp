/*
 * DamagePayloadPreparation.cpp, part of VCMI engine
 * Authors: listed in file AUTHORS in main folder
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#include "StdInc.h"
#include "NewHorizonsBallistaPerks.h"
#include "../entities/hero/NewHorizonsDungeonAdventureSpecialties.h"
#include "../entities/hero/NewHorizonsFortressSpecialties.h"
#include "CBattleInfoCallback.h"
#include "DamagePayloadPreparation.h"
#include "IBattleState.h"
#include "CUnitState.h"
#include "../mapObjects/CGHeroInstance.h"
#include "NewHorizonsArchery.h"
#include "NewHorizonsCombatSkills.h"
#include "NewHorizonsBattlecraft.h"
#include "NewHorizonsShroud.h"
#include "NewHorizonsBloodrage.h"
#include "NewHorizonsBulwark.h"
#include "../entities/hero/NewHorizonsNecropolisCombatSpecialties.h"
#include "../spells/NewHorizonsMagic.h"

namespace
{
constexpr int EXECUTIONER_DAMAGE_PERCENT = 20;
constexpr int ARMOR_PIERCER_DEFENSE_IGNORE_PERCENT = 20;
constexpr int BREAKTHROUGH_DAMAGE_REDUCTION_IGNORE_PERCENT = 50;
constexpr int PIERCING_BOLTS_DEFENSE_IGNORE_PERCENT = 50;
}

const CGHeroInstance * DamagePayloadPreparation::readAttackerHero(const CBattleInfoCallback & callback,
	const BattleAttackInfo & info)
{
	if(!attackerHero.has_value())
		attackerHero = callback.battleGetOwnerHero(info.attacker);
	return *attackerHero;
}

PlayerColor DamagePayloadPreparation::readAttackerOwner(const CBattleInfoCallback & callback,
	const BattleAttackInfo & info)
{
	if(!attackerOwner.has_value())
		attackerOwner = callback.battleGetOwner(info.attacker);
	return *attackerOwner;
}

const CGHeroInstance * DamagePayloadPreparation::readDefenderHero(const CBattleInfoCallback & callback,
	const BattleAttackInfo & info)
{
	if(!defenderHero.has_value())
		defenderHero = callback.battleGetOwnerHero(info.defender);
	return *defenderHero;
}

PlayerColor DamagePayloadPreparation::readDefenderOwner(const CBattleInfoCallback & callback,
	const BattleAttackInfo & info)
{
	if(!defenderOwner.has_value())
		defenderOwner = callback.battleGetOwner(info.defender);
	return *defenderOwner;
}

bool DamagePayloadPreparation::defenderDefended(const BattleAttackInfo & info)
{
	if(!defended.has_value())
		defended = info.defender->defended();
	return *defended;
}

bool DamagePayloadPreparation::defenderHolding(const BattleAttackInfo & info)
{
	if(!holding.has_value())
		holding = info.defender->holding();
	return *holding;
}

void CBattleInfoCallback::prepareAttackDamageContext(const BattleAttackInfo & info,
	DamagePayloadPreparation & p) const
{
	p.payload.attacker = info.attacker;
	p.payload.defender = info.defender;
	// the script is told where the blow happens rather than left to work it out, so that an
	// attack being weighed reads the same as one being dealt
	p.payload.attackerHex = info.attackerPos.isValid() ? info.attackerPos : info.attacker->getPosition();
	p.payload.defenderHex = info.defenderPos.isValid() ? info.defenderPos : info.defender->getPosition();
	p.payload.sampledBaseDamage = info.sampledBaseDamage;
	p.payload.chargeDistance = info.chargeDistance;
	p.payload.shooting = info.shooting;
	p.payload.physicalDamage = info.physicalDamage;
	p.payload.activationOutputPercent = battleGetDirectActivationOutputPercent(info);
	p.payload.archeryRangedDamageMultiplierPercent = info.archeryRangedDamageMultiplierPercent;
	if(info.shooting && info.physicalDamage && info.attacker && info.attacker->isBallista())
		p.payload.rangedFollowUpDamagePercent = battleGetRangedFollowUpDamagePercent(info.attacker);
	p.payload.relentlessAssaultDamagePercent = info.relentlessAssaultDamagePercent;
	p.currentBattle = getBattle();
	if(p.currentBattle)
		p.payload.physicalDamageReductionCapPercent = newHorizonsMagic::physicalDamageReductionCapPercent(p.currentBattle->getMagicRules());
	if(p.currentBattle && info.physicalDamage && info.shooting && info.defender
		&& newHorizonsMagic::rulesActive(p.currentBattle->getMagicRules()))
	{
		const auto galeBonuses = info.defender->getBonusesOfType(BonusType::HEAVENLY_GALE);
		if(galeBonuses && !galeBonuses->empty())
		{
			for(const auto & bonus : *galeBonuses)
				p.payload.heavenlyGaleDamageReductionBasisPoints = std::max(
					p.payload.heavenlyGaleDamageReductionBasisPoints, bonus->val);
		}
	}
	p.payload.targetedRangedCommand = battleIsTargetedRangedCommand(
		info.attacker, info.defender, info.shooting, info.secondaryAttack);
	p.payload.targetedRangedCommandPercent = battleTargetedRangedCommandPercent(
		info.attacker, info.defender, info.shooting, info.secondaryAttack);
	if(p.payload.targetedRangedCommandPercent > 0)
	{
		p.causes.attackerOrderCause = HeroCommand::FOCUS_FIRE;
		p.causes.attackerOrderCauses.push_back(HeroCommand::FOCUS_FIRE);
	}
	if(info.shooting && (info.physicalDamage || info.magicShot) && info.attacker)
	{
		const BattleHexArray noTarget;
		const auto & targetHexes = info.defender ? info.defender->getHexes(p.payload.defenderHex) : noTarget;
		if(prepareRangedPenaltyFlags(*info.attacker, p.readAttackerHero(*this, info), targetHexes, p.payload))
			p.payload.targetedRangedCommandPercent += newHorizonsArchery::TARGET_CALLER_DAMAGE_PERCENT;
	}
	const auto * archeryHero = info.attacker ? p.readAttackerHero(*this, info) : nullptr;
	if(info.physicalDamage && info.shooting
		&& battleIsCounterBatteryMachineTarget(info.attacker, info.defender))
		p.payload.counterBatteryFinalDamageMultiplier = 150;
	p.payload.warMachinesSpellMarkedQuarryPercent = newHorizonsBallistaPerks::spellMarkedQuarryPercent(*this, info);
	p.payload.warMachinesRunicBoltsPart = info.runicBoltsPart;
	if(info.physicalDamage && info.shooting && info.attacker && info.attacker->isBallista() && info.defender)
	{
		const auto * controllerHero = p.readAttackerHero(*this, info);
		if(controllerHero && controllerHero->hasActivePerk(
			"new-horizons:warMachines", "new-horizons:warMachines.piercingBolts"))
			p.payload.warMachinesPiercingBoltsDefenseIgnorePercent = PIERCING_BOLTS_DEFENSE_IGNORE_PERCENT;
		p.payload.warMachinesPiercingBoltsDefenseIgnorePercent = newHorizonsHeroes::siegeSapperDefenseIgnorePercent(
			controllerHero, p.payload.warMachinesPiercingBoltsDefenseIgnorePercent);
	}
	const bool ordinaryArcheryShot = (info.physicalDamage || info.magicShot) && info.shooting
		&& newHorizonsArchery::isOrdinaryPhysicalShooter(info.attacker) && archeryHero;
	if(ordinaryArcheryShot)
	{
		if(newHorizonsArchery::hasArmorPiercingShot(archeryHero))
			p.payload.archeryRangedDefenseIgnorePercent += newHorizonsArchery::ARMOR_PIERCING_DEFENSE_IGNORE_PERCENT;
		if(newHorizonsArchery::hasDeadeye(archeryHero))
		{
			const auto attackerState = info.attacker->acquireState();
			if(attackerState->archeryDeadeyeRound != battleGetRound())
			{
				p.payload.archeryMaximumCreatureDamage = true;
				p.payload.archeryRangedDefenseIgnorePercent += newHorizonsArchery::DEADEYE_DEFENSE_IGNORE_PERCENT;
			}
		}

		if(newHorizonsArchery::hasCrossfire(archeryHero) && info.defender)
		{
			const auto attackerSide = playerToSide(p.readAttackerOwner(*this, info));
			const auto defenderState = std::dynamic_pointer_cast<battle::CUnitState>(info.defender->acquireState());
			if(defenderState && defenderState->archeryCrossfireAvailable(
				attackerSide, info.attacker->unitId(), battleGetRound()))
				p.payload.archeryCrossfireDamagePercent = newHorizonsArchery::CROSSFIRE_DAMAGE_PERCENT;
		}
	}
	if(p.payload.targetedRangedCommand && p.payload.targetedRangedCommandPercent > 0)
		p.causes.attackerOrderCause = HeroCommand::FOCUS_FIRE;
}

bool CBattleInfoCallback::prepareRangedPenaltyFlags(const battle::Unit & attacker, const CGHeroInstance * hero,
	const BattleHexArray & targetHexes, DamageAttackInfo & payload) const
{
	const auto & adjacentHexes = attacker.getSurroundingHexes(payload.attackerHex);
	payload.archeryAdjacentRangedTarget = std::ranges::any_of(targetHexes, [&adjacentHexes](BattleHex hex)
	{
		return adjacentHexes.contains(hex);
	});
	payload.archeryIgnoreAdjacentRangedPenalty = payload.archeryAdjacentRangedTarget
		&& newHorizonsArchery::hasPointBlankShot(hero);
	if(payload.archeryIgnoreAdjacentRangedPenalty && getBattle())
	{
		const auto & rules = getBattle()->getMagicRules();
		if(newHorizonsMagic::rulesActive(rules)
			&& rules["rulesetVersion"].Integer() == newHorizonsMagic::CURRENT_RULESET_VERSION)
		{
			const auto & precedence = rules["pointBlankPreservesAdjacentExemption"];
			payload.pointBlankPreservesAdjacentExemption = precedence.getType() == JsonNode::JsonType::DATA_BOOL && precedence.Bool();
		}
	}
	const bool targetCaller = payload.targetedRangedCommand
		&& newHorizonsCombatSkills::isOrdinaryCreatureAttacker(&attacker)
		&& newHorizonsArchery::hasTargetCaller(hero);
	if(targetCaller)
		payload.archeryIgnoreObstaclePenalty = true;
	if(hero && newHorizonsArchery::isOrdinaryPhysicalShooter(&attacker))
	{
		payload.archeryHighArc = newHorizonsArchery::hasHighArc(hero);
		if(payload.archeryHighArc)
			payload.archeryIgnoreObstaclePenalty = true;
	}
	return targetCaller;
}

void CBattleInfoCallback::preparePhysicalDamageModifiers(const BattleAttackInfo & info,
	DamagePayloadPreparation & p) const
{
	if(info.physicalDamage && !info.shooting && info.attacker && info.defender
		&& p.readAttackerOwner(*this, info) != p.readDefenderOwner(*this, info))
	{
		if(const auto * hero = p.readAttackerHero(*this, info))
		{
			const auto hasOffensePerk = [hero](newHorizonsHeroes::BuiltinCombatPerk perk)
			{
				return hero->hasActivePerk(perk);
			};
			if(hasOffensePerk(newHorizonsHeroes::BuiltinCombatPerk::Executioner)
				&& info.defender->getAvailableHealth() * 100 < info.defender->getTotalHealth() * 40)
				p.payload.executionerDamagePercent = EXECUTIONER_DAMAGE_PERCENT;
			if(hasOffensePerk(newHorizonsHeroes::BuiltinCombatPerk::ArmorPiercer))
				p.payload.meleeDefenseIgnorePercent = ARMOR_PIERCER_DEFENSE_IGNORE_PERCENT;
			if(hasOffensePerk(newHorizonsHeroes::BuiltinCombatPerk::Breakthrough) && p.defenderDefended(info))
			{
				p.payload.defensiveStanceDamageReductionIgnorePercent = BREAKTHROUGH_DAMAGE_REDUCTION_IGNORE_PERCENT;
				p.payload.defensiveStanceDefenseBonus = std::max(0, info.defender->getDefense(false)
					- info.defender->getDefenseIgnoringDefensiveStance(false));
			}
		}
	}
	// Bloodrage scales Magic Shots as well as physical attacks. Actual casts use
	// spell mechanics, never this attack payload.
	const bool ordinaryCreatureAttack = (info.physicalDamage || info.magicShot || (info.shooting && !info.secondaryAttack))
		&& newHorizonsCombatSkills::isOrdinaryCreatureAttacker(info.attacker);
	if(info.physicalDamage || info.magicShot)
		p.payload.bloodrageDamagePercent = battleGetBloodrageDamagePercent(info.attacker, info.defender);
	if(info.shooting && (info.physicalDamage || info.magicShot) && ordinaryCreatureAttack)
		p.payload.newHorizonsArcheryDamagePercent = newHorizonsCombatSkills::archeryDamagePercent(
			p.readAttackerHero(*this, info));
	if(info.physicalDamage)
	{
		if(info.defender && newHorizonsCombatSkills::isPhysicalCreatureAttack(info.attacker, info.physicalDamage)
			&& p.readAttackerOwner(*this, info) != p.readDefenderOwner(*this, info)
			&& newHorizonsBloodrage::hasAvatarOfRage(p.readAttackerHero(*this, info)))
		{
			const auto side = playerToSide(p.readAttackerOwner(*this, info));
			if(side == BattleSide::ATTACKER || side == BattleSide::DEFENDER)
			{
				const int ignored = newHorizonsBloodrage::avatarDefenseIgnorePercent(
					p.readAttackerHero(*this, info), p.payload.bloodrageDamagePercent,
					getBattle()->getBloodrageRank(side), getBattle()->getBloodrageCapPercent(side));
				// Blood Scent's higher Rage belongs to this attack only. Reuse the
				// target Creature Defense channels, never hero attributes or Frenzy.
				if(info.shooting)
					p.payload.archeryRangedDefenseIgnorePercent += ignored;
				else
					p.payload.meleeDefenseIgnorePercent += ignored;
			}
		}
		if(info.physicalDamage)
			p.payload.unyieldingBonesReductionBasisPoints = 10 * newHorizonsHeroes::unyieldingBonesPermille(
				p.readDefenderHero(*this, info));
		if(ordinaryCreatureAttack && info.attacker->battlecraftWaitBonusAvailable())
			p.payload.battlecraftWaitDamagePercent = newHorizonsBattlecraft::waitDamagePercent(
				p.readAttackerHero(*this, info), dynamic_cast<const battle::CUnitState *>(info.attacker));
		if(ordinaryCreatureAttack)
			p.payload.newHorizonsArmorerReductionPercent = newHorizonsCombatSkills::armorerReductionPercent(
				p.readDefenderHero(*this, info));
		if(info.defender && battleHasFormationFightingProtection(info.defender, info.defenderPos))
			p.payload.formationFightingReductionPercent = newHorizonsCombatSkills::formationFightingReductionPercent(
				p.readDefenderHero(*this, info));
		if(ordinaryCreatureAttack && info.defender && p.defenderHolding(info))
		{
			p.payload.battlecraftDefendReductionPercent = newHorizonsBattlecraft::defendReductionPercent(
				p.readDefenderHero(*this, info), dynamic_cast<const battle::CUnitState *>(info.defender));
			if(info.shooting)
				p.payload.paviseDamageReductionPercent = newHorizonsCombatSkills::paviseReductionPercent(
					p.readDefenderHero(*this, info));
		}
		if(newHorizonsCombatSkills::isPhysicalCreatureAttack(info.attacker, info.physicalDamage)
			&& battleHasBastionProtection(info.defender))
			p.payload.armorerBastionFinalDamageMultiplier = newHorizonsCombatSkills::BASTION_FINAL_DAMAGE_MULTIPLIER;
		if(battleIsShroudFlankingAttack(info))
		{
			const auto * attackerHero = p.readAttackerHero(*this, info);
			p.payload.shroudFlankingDamagePercent = newHorizonsShroud::flankingDamagePercent(
				newHorizonsShroud::rank(attackerHero))
				+ newHorizonsShroud::backstabDamagePercent(attackerHero)
				+ newHorizonsShroud::ambusherDamagePercent(attackerHero, info.attacker);
			p.payload.shroudFlankingDamagePercent += battleEncircledDoomDamagePercent(info);
			p.payload.meleeDefenseIgnorePercent += newHorizonsShroud::shadowAssaultDefenseIgnorePercent(
				attackerHero, info.defender, playerToSide(p.readAttackerOwner(*this, info)));
		}
		if(info.defender && p.defenderHolding(info) && ordinaryCreatureAttack
			&& newHorizonsCombatSkills::isOrdinaryCreatureAttacker(info.defender)
			&& !info.magicShot)
		{
			const auto reductionForHero = [this](const CGHeroInstance * hero)
			{
				const auto terrain = getBattle()->getTerrainType();
				const bool mireTerrain = newHorizonsBulwark::hasMireborn(hero)
					&& (terrain == TerrainId::SWAMP || terrain == TerrainId::ROUGH);
				return newHorizonsHeroes::holdoutProtectionBasisPoints(hero, newHorizonsBulwark::reductionBasisPoints(
					newHorizonsBulwark::rank(hero), hero ? hero->getPrimSkillLevel(PrimarySkill::DEFENSE) : 0, mireTerrain));
			};
			const auto * hero = p.readDefenderHero(*this, info);
			const int baseReduction = reductionForHero(hero);
			const auto defenderState = info.defender->acquireState();
			if(newHorizonsBulwark::hasImmovable(hero) && defenderState
				&& defenderState->bulwarkImmovableRound != battleGetRound())
				p.payload.bulwarkImmovableFinalDamageMultiplier = 75;
			p.payload.bulwarkDamageReductionBasisPoints = baseReduction;
			if(baseReduction > 0 && newHorizonsBulwark::hasSharedCover(hero))
			{
				const auto friends = battleAdjacentUnits(info.defender);
				for(const auto * friendUnit : friends)
				{
					if(friendUnit->unitSide() != info.defender->unitSide() || !friendUnit->holding()
						|| !newHorizonsCombatSkills::isOrdinaryCreatureAttacker(friendUnit))
						continue;
					p.payload.bulwarkDamageReductionBasisPoints = std::min(10000,
						baseReduction + newHorizonsBulwark::sharedCoverBasisPoints(baseReduction));
					break;
				}
			}
		}
	}
	p.payload.shroudDeepFlankDamagePercent = battleDeepFlankDamagePercent(info);
	if(info.preemptiveDamagePercent > 0)
		p.payload.preemptiveDamageMultiplier = info.preemptiveDamagePercent;
	if(info.cleaveDamagePercent > 0)
		p.payload.cleaveFinalDamageMultiplier = info.cleaveDamagePercent;
}
