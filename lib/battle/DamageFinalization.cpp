/*
 * DamageFinalization.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "NewHorizonsCartEffects.h"
#include "NewHorizonsTentRiders.h"
#include "NewHorizonsIronAndShadow.h"
#include "../combatScripts/NativeDamageFacts.h"
#include <cmath>
#include "NewHorizonsSpecialtyEvents.h"
#include "OrdinarySpecialtyDamage.h"
#include "NewHorizonsAttackControllers.h"
#include "ArcaneInspiration.h"
#include "NewHorizonsSylvanTactics.h"
#include "CBattleInfoCallback.h"
#include "IBattleState.h"
#include "NewHorizonsPrismaticVanguard.h"
#include "NewHorizonsArchery.h"
#include "NewHorizonsCombatSkills.h"
#include "NewHorizonsWarfare.h"
#include "NewHorizonsFrozen.h"
#include "NewHorizonsReactiveDefense.h"
#include "NewHorizonsRampartSpecialties.h"
#include "NewHorizonsAcademySpecialties.h"
#include "NewHorizonsStrongholdCombatSpecialties.h"
#include "NewHorizonsConfluxCombatSpecialties.h"
#include "NewHorizonsCoordinatedMarks.h"
#include "NewHorizonsChargeSpecialties.h"
#include "../GameLibrary.h"
#include "../IGameSettings.h"
#include "../combatScripts/IDamageCalculatorScript.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../mapObjects/CGTownInstance.h"
#include "../entities/hero/NewHorizonsCapabilityRules.h"
#include "../entities/hero/NewHorizonsHeroRules.h"
#include "../entities/hero/NewHorizonsLeadership.h"

namespace
{
constexpr int ELVEN_PRECISION_DEFENSE_IGNORE_PERCENT = 25;
constexpr int LUCKY_AIM_DEFENSE_IGNORE_PERCENT = 25;
constexpr int FORTIFICATION_ENGINEER_SIEGE_PERCENT = 125;
}

void CBattleInfoCallback::finalizeDamagePayload(const BattleAttackInfo & info,
	DamageAttackInfo & payload, const IBattleInfo * currentBattle) const
{
	payload.equipmentDefenseIgnoreBasisPoints = std::max(newHorizonsCartEffects::rangedPenetration(*this, info),
		newHorizonsEquipment::tentAttackPenetrationBasisPoints(*this, info));
	const auto attunement = info.attacker->elementalAttunementPassives();
	payload.elementalAttunementDamagePercent = info.shooting
		? attunement.rangedDamagePercent : attunement.meleeDamagePercent;
	payload.stoneboundPhysicalReductionBasisPoints = info.physicalDamage && info.defender
		? info.defender->elementalAttunementPassives().physicalReductionBasisPoints : 0;
	payload.intrinsicPhysicalDamageReductionPercent = info.physicalDamage && info.defender
		? info.defender->intrinsicPhysicalDamageReductionPercent()
			+ newHorizonsHeroes::ordinaryCreatureProtectionPercent(*this, info)
			+ newHorizonsSpecialtyEvents::retaliationReduction(*this, info) : 0;
	const auto coordinatedPenetration = newHorizonsCoordinatedMarks::penetration(*this, info);
	payload.coordinatedMeleeDefenseIgnorePercent = coordinatedPenetration.creatureDefensePercent;
	payload.coordinatedPhysicalProtectionIgnorePercent = coordinatedPenetration.physicalProtectionPercent;
	payload.stormWingsDefenseIgnorePercent = newHorizonsChargeSpecialties::stormWingsDefenseIgnorePercent(*this, info);
	const auto inspiration = arcaneInspiration::attackPlan(*this, info);
	payload.arcaneInspirationDamageBonusPercent = inspiration.damageBonusPercent;
	payload.spellshockOutputPenaltyPercent = inspiration.outputPenaltyPercent;
	payload.arcaneInspirationDefenseIgnorePercent = std::min(100, payload.arcaneInspirationDefenseIgnorePercent + inspiration.defenseIgnorePercent); // + Enchanted Steel
	payload.arcaneBulwarkReductionPercent = inspiration.physicalReductionPercent;
	if(info.physicalDamage)
		payload.physicalDamageReductionIgnorePercent = std::min(100,
			payload.physicalDamageReductionIgnorePercent + inspiration.protectionIgnorePercent);
	const int existingProtectionIgnore = payload.physicalDamageReductionIgnorePercent;
	if(coordinatedPenetration.physicalProtectionPercent > 0)
		payload.physicalDamageReductionIgnorePercent = std::min(100, payload.physicalDamageReductionIgnorePercent
			+ coordinatedPenetration.physicalProtectionPercent);
	payload.runicEnduranceReductionPercent = 0; // Reserved numeric envelope; the retired specialty has no producer.
	payload.ironHideReductionPercent = newHorizonsReactiveDefense::ironHidePercent(*this, info);
	payload.useTheGroundReductionBasisPoints = newHorizonsRampart::useTheGroundBasisPoints(*this, info);
	// Compose the revised faction-specialty factors at the common damage boundary.
	payload.rampartSpecialtyDamageMultiplier = newHorizonsRampart::attackDamageMultiplier(*this, info)
		* newHorizonsAcademy::attackDamageMultiplier(*this, info)
		* newHorizonsIronAndShadow::attackDamageMultiplier(*this, info)
		* newHorizonsStrongholdCombat::strongmanMultiplier(*this, info)
		* newHorizonsStrongholdCombat::vendettaMultiplier(*this, info)
		* newHorizonsConfluxCombat::damageMultiplier(*this, info)
		* (10000.0 + newHorizonsEquipment::tentAttackDamageBasisPoints(*this, info)) / 10000.0;
	payload.legacyPhysicalDamageReductionIgnorePercent = existingProtectionIgnore;
	const bool finalLuckPolicy = getBattle()->getRawFinalDirectPhysicalLuckPolicy();
	const bool luckEligible = newHorizonsCombatSkills::isPhysicalCreatureLuckAttack(info.attacker, info.physicalDamage);
	payload.luckyStrike = info.luckyStrike && (!finalLuckPolicy || luckEligible);
	payload.newHorizonsFinalLuck = finalLuckPolicy && luckEligible;
	if(info.physicalDamage && info.shooting && info.luckyStrike
		&& newHorizonsArchery::isOrdinaryPhysicalShooter(info.attacker))
	{
		if(const auto * hero = battleGetOwnerHero(info.attacker))
		{
			if(!newHorizonsSylvanTactics::enabled(hero) && hero->hasActivePerk(newHorizonsHeroes::BuiltinCombatPerk::ElvenPrecision))
				payload.luckyRangedDefenseIgnorePercent += ELVEN_PRECISION_DEFENSE_IGNORE_PERCENT;
			if(hero->hasActivePerk(newHorizonsHeroes::BuiltinCombatPerk::LuckyAim))
				payload.luckyRangedDefenseIgnorePercent += LUCKY_AIM_DEFENSE_IGNORE_PERCENT;
		}
	}
	newHorizonsSylvanTactics::finalizeDamage(*this, info, payload);
	payload.unluckyStrike = info.unluckyStrike && (!finalLuckPolicy || luckEligible);
	payload.ordinaryCreatureSpecialtyDamagePercent = newHorizonsPassiveSpecialties::ordinarySpecialtyDamagePercent(*this, info);
	payload.deathBlow = info.deathBlow;
	payload.doubleDamage = info.doubleDamage;
	if(!info.attacker->hasBonusOfType(BonusType::SIEGE_WEAPON))
	{
		const auto * prepared = preparedUnitDamageFacts(*info.attacker, info.shooting);
		const auto efficiency = prepared ? prepared->leadershipEfficiency : std::nullopt;
		payload.leadershipEfficiency = efficiency && std::isfinite(*efficiency) && *efficiency >= 0.0 && *efficiency <= 1.0
			? *efficiency : battleLeadershipReadout(info.attacker).efficiency;
	}
	else
	{
		payload.leadershipEfficiency = 1.0;
	}
	if(info.attacker->hasBonusOfType(BonusType::SIEGE_WEAPON))
	{
		if(const auto * hero = battleGetOwnerHero(info.attacker))
		{
			if(const auto siege = hero->getSiegeCapabilities())
			{
				const auto & capabilityRules = hero->getCapabilityRules();
				if(capabilityRules["rulesetVersion"].Integer() >= 3)
				{
					if(info.attacker->isBallista())
					{
						const auto base = hero->getCapturedSiegeOutput(0, "ballistaDamage");
						payload.machineBaseDamage = siege->ballistaDamage;
						if(newHorizonsCartEffects::equipped(*this, hero, FactionID::CASTLE))
							payload.machineEquipmentDamage = std::max(0, base)
								* (newHorizonsCartEffects::wagonBasisPoints(newHorizonsCartEffects::cartScaling(hero)) / 10000.0);
					}
					else if(info.attacker->isTurret())
					{
						int towerSiegeRating = siege->siegeRating;
						if(battleCanUseFortificationEngineer(info.attacker))
						{
							const int64_t boostedRating = static_cast<int64_t>(siege->siegeRating)
								* FORTIFICATION_ENGINEER_SIEGE_PERCENT / 100;
							const auto clampedRating = std::clamp<int64_t>(boostedRating, 0,
								static_cast<int64_t>(std::numeric_limits<int>::max()));
							towerSiegeRating = static_cast<int>(clampedRating);
						}
						payload.machineBaseDamage = hero->getCapturedSiegeOutput(towerSiegeRating, "defensiveTowerDamage");
					}
				}
				else
					payload.siegeSkillMultiplier = siege->ballistaDamageMultiplier;
			}
		}
		else if(info.attacker->isTurret())
		{
			if(const auto * town = battleGetDefendedTown())
			{
				if(const auto baseDamage = town->getNewHorizonsDefensiveTowerBaseDamage())
					payload.machineBaseDamage = *baseDamage;
			}
		}
	}
	payload.attackFactorPerPoint = LIBRARY->engineSettings()->getDouble(EGameSettings::COMBAT_ATTACK_POINT_DAMAGE_FACTOR);
	payload.attackFactorCap = LIBRARY->engineSettings()->getDouble(EGameSettings::COMBAT_ATTACK_POINT_DAMAGE_FACTOR_CAP);
	payload.defenseFactorPerPoint = LIBRARY->engineSettings()->getDouble(EGameSettings::COMBAT_DEFENSE_POINT_DAMAGE_FACTOR);
	payload.defenseFactorCap = LIBRARY->engineSettings()->getDouble(EGameSettings::COMBAT_DEFENSE_POINT_DAMAGE_FACTOR_CAP);

	if(currentBattle && newHorizonsFrozen::qualifiesForShatter(info, currentBattle->getMagicRules()))
		payload.frozenShatterFinalDamageMultiplier = 100
			+ newHorizonsFrozen::shatterBonusPercent(currentBattle->getMagicRules());
	newHorizonsWarfare::appendAttackModifiers(*this, info, payload);
}
