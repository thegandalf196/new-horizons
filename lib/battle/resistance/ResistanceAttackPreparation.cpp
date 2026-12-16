/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ResistanceAttackPreparation.h"

#include "ResistanceAttack.h"
#include "ResistanceSources.h"
#include "../ArcaneInspiration.h"
#include "../BattleAttackInfo.h"
#include "../CBattleInfoCallback.h"
#include "../CUnitState.h"
#include "../ConsecratedArmsCombat.h"
#include "../DamagePayloadPreparation.h"
#include "../HeroCommandRevision.h"
#include "../IBattleState.h"
#include "../NewHorizonsAcademySpecialties.h"
#include "../NewHorizonsBattlecraft.h"
#include "../NewHorizonsBulwark.h"
#include "../NewHorizonsElementalTides.h"
#include "../NewHorizonsPassiveSpecialties.h"
#include "../NewHorizonsSpecialtyEvents.h"
#include "../Unit.h"
#include "../../entities/hero/NewHorizonsFortressSpecialties.h"
#include "../../entities/hero/NewHorizonsOrdinaryCreatureSpecialties.h"
#include "../../mapObjects/CGHeroInstance.h"
#include "../../spells/IncomingMagicalDamage.h"
#include "../../spells/MagicHitForCast.h"

VCMI_LIB_NAMESPACE_BEGIN

namespace resistance
{
namespace
{
bool magicShotImmunityNegated(const battle::Unit & target)
{
	return target.hasBonusOfType(BonusType::NEGATE_ALL_NATURAL_IMMUNITIES, BonusCustomSubtype::immunityBattleWide);
}

int16_t resistanceFactValue(double value)
{
	return static_cast<int16_t>(std::clamp(std::lround(value), 0L, 10000L));
}

/// Orders: the payload lists one reduction per Order in the order of the
/// recorded causes, after the Shield of Faith rider when there is one.
void resistanceOrderFacts(const DamagePayloadPreparation & p, AttackFacts & facts)
{
	const auto & percents = p.payload.heroOrderDamageReductionPercents;
	const auto & causes = p.causes.defenderOrderCauses;
	if(percents.size() < causes.size())
		return;
	const size_t riders = percents.size() - causes.size();
	for(size_t index = 0; index < riders; ++index)
		facts.shieldOfFaithPercent = std::max(facts.shieldOfFaithPercent, resistanceFactValue(percents[index]));
	for(size_t index = 0; index < causes.size(); ++index)
	{
		const auto value = resistanceFactValue(percents[riders + index]);
		switch(causes[index])
		{
		case HeroCommand::HOLD_THE_LINE: facts.holdTheLinePercent = std::max(facts.holdTheLinePercent, value); break;
		case HeroCommand::RIPOSTE: facts.ripostePercent = std::max(facts.ripostePercent, value); break;
		case HeroCommand::PROTECT: facts.protectPercent = std::max(facts.protectPercent, value); break;
		case HeroCommand::FEINT: facts.feintPercent = std::max(facts.feintPercent, value); break;
		default: break;
		}
	}
}

/// Arcane Supremacy pierces 10 points of Magic Resistance too, as it does of
/// Melee and Ranged (ResistanceSources.cpp). The hero's spell perks are not
/// read: a creature's attack is not his spell.
int64_t magicPenetrationOfTheAttack(const CBattleInfoCallback & battle, const BattleAttackInfo & attack)
{
	return arcaneInspiration::attackPlan(battle, attack).protectionIgnorePercent > 0 ? 1000 : 0;
}

/// Bulwark of the Mire with its final values: the rank formula under its
/// ceiling of 10 / 15 / 20, Mireborn +5, Tazar's Holdout as flat points
/// (5, +1 per 4 hero levels, at most 10) and Shared Cover as half of the
/// Bulwark value. The trigger is the older one: the payload carries a Bulwark
/// reduction, and Shared Cover raised it.
void resistanceBulwarkFacts(const CBattleInfoCallback & battle, const CGHeroInstance * hero,
	const DamageAttackInfo & payload, AttackFacts & facts)
{
	if(payload.bulwarkDamageReductionBasisPoints <= 0 || !hero)
		return;
	const int rank = std::clamp(newHorizonsBulwark::rank(hero), 0, 3);
	const int defense = hero->getPrimSkillLevel(PrimarySkill::DEFENSE);
	const auto terrain = battle.getBattle()->getTerrainType();
	const bool mire = newHorizonsBulwark::hasMireborn(hero) && (terrain == TerrainId::SWAMP || terrain == TerrainId::ROUGH);
	const int bulwark = newHorizonsBulwark::resistanceBasisPoints(rank, defense);
	facts.bulwarkBasisPoints = static_cast<int16_t>(bulwark);
	facts.mirebornBasisPoints = mire ? 500 : 0;
	const int older = newHorizonsBulwark::reductionBasisPoints(rank, defense, mire);
	const int olderWithHoldout = newHorizonsHeroes::holdoutProtectionBasisPoints(hero, older);
	if(olderWithHoldout != older)
		facts.holdoutBasisPoints = static_cast<int16_t>(std::min(1000, 500 + 100 * (std::max(1, int(hero->level)) / 4)));
	if(payload.bulwarkDamageReductionBasisPoints > olderWithHoldout)
		facts.sharedCoverBasisPoints = static_cast<int16_t>(std::min(1000, bulwark / 2));
}

}

int64_t magicShotShareDamage(const battle::Unit & target, int64_t share)
{
	if(share <= 0 || newHorizonsPassiveSpecialties::magicalDamageImmune(target))
		return 0;
	if(target.valOfBonuses(BonusType::LEVEL_SPELL_IMMUNITY) >= 5 && !magicShotImmunityNegated(target))
		return share / 2;
	return share;
}

std::optional<Breakdown> forMagicalAttack(const CBattleInfoCallback & battle, const BattleAttackInfo & attack)
{
	if(attack.physicalDamage || !attack.defender)
		return std::nullopt;
	return magicBreakdownForAttack(battle, attack.attacker, *attack.defender, magicPenetrationOfTheAttack(battle, attack), attack.magicShot);
}

void prepareAttackFacts(const CBattleInfoCallback & battle, const BattleAttackInfo & attack, DamagePayloadPreparation & p)
{
	const auto * state = battle.getBattle();
	if(!state || !attack.defender)
		return;
	auto & facts = p.payload.resistanceFacts;
	// The one place that asks the captured rules for this attack.
	facts.rulesChecked = true;
	if(!rulesActive(state->getMagicRules()))
		return;
	facts.prepared = true;
	if(!attack.physicalDamage)
	{
		facts.magicUsedBasisPoints = magicResistanceForAttack(battle, attack.attacker, *attack.defender,
			magicPenetrationOfTheAttack(battle, attack), attack.magicShot).value_or(-1);
		facts.magicVulnerabilityPercent = static_cast<int32_t>(std::clamp<int64_t>(
			spells::incomingMagicalDamagePercent(*attack.defender), 0, std::numeric_limits<int32_t>::max()));
		facts.magicShot = attack.magicShot;
		if(facts.magicShot)
		{
			facts.magicShotImmunityNegated = magicShotImmunityNegated(*attack.defender);
			facts.magicShotReferenceDefense = static_cast<int16_t>(state->getMagicRules()["resistance"]["magicShotReferenceDefense"].Integer());
		}
		return;
	}
	facts.defenderDefending = p.defenderDefended(attack);
	facts.phantomForm = attack.defender->getPhantomIntegrity() > 0;
	resistanceOrderFacts(p, facts);
	const auto & payload = p.payload;
	// The hero is asked for only when a number of the payload needs its origin.
	const bool heroBorne = facts.holdTheLinePercent > 0 || payload.newHorizonsArmorerReductionPercent > 0
		|| payload.battlecraftDefendReductionPercent > 0 || payload.bulwarkDamageReductionBasisPoints > 0;
	const auto * hero = p.readDefenderHero(battle, attack);
	facts.defenderHeroLevel = hero ? static_cast<int16_t>(std::clamp<int>(hero->level, 1, 1000)) : 0;
	if(!heroBorne || !hero)
		return;
	facts.shieldMaster = facts.holdTheLinePercent > 0
		&& heroCommands::revisedPerkBonus(state->getHeroCommandRules(), hero, HeroCommand::HOLD_THE_LINE) > 0;
	facts.armorerSpecialist = payload.newHorizonsArmorerReductionPercent > 0
		&& hero->getSkillSpecialtyCoreBonusPercent(SecondarySkill(SecondarySkill::ARMORER)) > 0;
	if(payload.battlecraftDefendReductionPercent > 0)
	{
		// The rank value without a stack is the value before Battlefield Mastery.
		facts.battlecraftDefendPercent = resistanceFactValue(newHorizonsBattlecraft::defendReductionPercent(hero, nullptr));
		const auto * stack = dynamic_cast<const battle::CUnitState *>(attack.defender);
		if(stack && stack->defended() && stack->battlecraftDefendMasteryDoubled)
			facts.masteryDefense = MASTERY_DEFENSE;
	}
	resistanceBulwarkFacts(battle, hero, payload, facts);
}

double intrinsicProtectionPercent(const CBattleInfoCallback & battle, const BattleAttackInfo & attack, AttackFacts & facts)
{
	if(!attack.physicalDamage || !attack.defender)
		return 0;
	const auto graveplate = attack.defender->intrinsicPhysicalDamageReductionPercent();
	const auto stoneSentinel = newHorizonsHeroes::ordinaryCreatureProtectionPercent(battle, attack);
	const auto evasiveFlight = newHorizonsSpecialtyEvents::retaliationReduction(battle, attack);
	const auto bedrock = newHorizonsElementalTides::bedrockReductionPercent(battle, attack);
	if(facts.prepared)
	{
		facts.graveplatePercent = resistanceFactValue(graveplate);
		facts.stoneSentinelPercent = resistanceFactValue(stoneSentinel);
		facts.evasiveFlightPercent = resistanceFactValue(evasiveFlight);
		facts.bedrockPercent = resistanceFactValue(bedrock);
	}
	// The sum finalisation always made, in its order.
	return graveplate + stoneSentinel + evasiveFlight + bedrock;
}

void finishAttackFacts(const BattleAttackInfo & attack, AttackFacts & facts)
{
	if(!facts.prepared || !attack.defender)
		return;
	// A weakened retaliation is the attacker's output, magical or not.
	facts.dauntlessBasisPoints = resistanceFactValue(consecratedArms::retaliationReductionBasisPoints(attack));
	if(!attack.physicalDamage)
		return;
	facts.hardenedPermille = resistanceFactValue(newHorizonsAcademy::hardenedPermille(*attack.defender));
}

void recordRangedCover(AttackFacts & facts, bool coveringFire, int olderPercent)
{
	if(!facts.prepared || olderPercent <= 0)
		return;
	const auto value = static_cast<int16_t>(rangedCoverBasisPoints(coveringFire, olderPercent));
	if(coveringFire)
		facts.coveringFireBasisPoints = value;
	else
		facts.dappledCoverBasisPoints = std::max<int16_t>(facts.dappledCoverBasisPoints, value);
}

int32_t rangedCoverBasisPoints(bool coveringFire, int olderPercent)
{
	if(olderPercent <= 0)
		return 0;
	return coveringFire || olderPercent < 25 ? 1500 : 2000;
}
}

VCMI_LIB_NAMESPACE_END
