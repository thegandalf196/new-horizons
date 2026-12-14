/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ResistanceAttackPreparation.h"

#include "ResistanceAttack.h"
#include "../BattleAttackInfo.h"
#include "../CBattleInfoCallback.h"
#include "../DamagePayloadPreparation.h"
#include "../HeroCommandRevision.h"
#include "../IBattleState.h"
#include "../NewHorizonsBulwark.h"
#include "../NewHorizonsElementalTides.h"
#include "../NewHorizonsSpecialtyEvents.h"
#include "../NewHorizonsSylvanTactics.h"
#include "../Unit.h"
#include "../../entities/hero/NewHorizonsFortressSpecialties.h"
#include "../../entities/hero/NewHorizonsOrdinaryCreatureSpecialties.h"
#include "../../mapObjects/CGHeroInstance.h"

VCMI_LIB_NAMESPACE_BEGIN

namespace resistance
{
namespace
{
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
	static constexpr std::array<int, 4> ceilings{0, 1000, 1500, 2000};
	const int bulwark = std::min(ceilings[rank], newHorizonsBulwark::reductionBasisPoints(rank, defense, false));
	facts.bulwarkBasisPoints = static_cast<int16_t>(bulwark);
	facts.mirebornBasisPoints = mire ? 500 : 0;
	const int older = newHorizonsBulwark::reductionBasisPoints(rank, defense, mire);
	const int olderWithHoldout = newHorizonsHeroes::holdoutProtectionBasisPoints(hero, older);
	if(olderWithHoldout != older)
		facts.holdoutBasisPoints = static_cast<int16_t>(std::min(1000, 500 + 100 * (std::max(1, int(hero->level)) / 4)));
	if(payload.bulwarkDamageReductionBasisPoints > olderWithHoldout)
		facts.sharedCoverBasisPoints = static_cast<int16_t>(std::min(1000, bulwark / 2));
}

/// Sylvan ranged cover: Covering Fire 15, Dappled Cover 20 / 25 become 15 / 20.
void resistanceSylvanFacts(const CBattleInfoCallback & battle, const BattleAttackInfo & attack, AttackFacts & facts)
{
	if(!attack.shooting)
		return;
	for(const int percent : newHorizonsSylvanTactics::rangedProtection(battle, attack.defender))
	{
		if(percent == newHorizonsSylvanTactics::COVERING_FIRE_REDUCTION_PERCENT && facts.coveringFireBasisPoints == 0)
			facts.coveringFireBasisPoints = 1500;
		else if(percent > 0)
			facts.dappledCoverBasisPoints = std::max<int16_t>(facts.dappledCoverBasisPoints, percent >= 25 ? 2000 : 1500);
	}
}
}

void prepareAttackFacts(const CBattleInfoCallback & battle, const BattleAttackInfo & attack, DamagePayloadPreparation & p)
{
	const auto * state = battle.getBattle();
	if(!state || !attack.defender || !rulesActive(state->getMagicRules()))
		return;
	auto & facts = p.payload.resistanceFacts;
	facts = AttackFacts{};
	facts.prepared = true;
	if(!attack.physicalDamage)
		return;
	facts.defenderDefending = p.defenderDefended(attack);
	facts.phantomForm = attack.defender->getPhantomIntegrity() > 0;
	facts.graveplatePercent = resistanceFactValue(attack.defender->intrinsicPhysicalDamageReductionPercent());
	facts.stoneSentinelPercent = resistanceFactValue(newHorizonsHeroes::ordinaryCreatureProtectionPercent(battle, attack));
	facts.evasiveFlightPercent = resistanceFactValue(newHorizonsSpecialtyEvents::retaliationReduction(battle, attack));
	facts.bedrockPercent = resistanceFactValue(newHorizonsElementalTides::bedrockReductionPercent(battle, attack));
	resistanceOrderFacts(p, facts);
	const auto * hero = p.readDefenderHero(battle, attack);
	facts.shieldMaster = facts.holdTheLinePercent > 0
		&& heroCommands::revisedPerkBonus(state->getHeroCommandRules(), hero, HeroCommand::HOLD_THE_LINE) > 0;
	resistanceBulwarkFacts(battle, hero, p.payload, facts);
	resistanceSylvanFacts(battle, attack, facts);
}
}

VCMI_LIB_NAMESPACE_END
