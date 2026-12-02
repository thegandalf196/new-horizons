/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsQuartermasterTent.h"
#include "IBattleState.h"
#include "../CStack.h"
#include "../CCreatureHandler.h"
#include "../entities/hero/NewHorizonsQuartermaster.h"
#include "../mapObjects/CGHeroInstance.h"

namespace newHorizonsQuartermasterTent
{
void apply(const IBattleInfo & battle, CStack & stack)
{
	using newHorizonsQuartermaster::Perk;
	const auto side = stack.unitSide();
	if((side != BattleSide::ATTACKER && side != BattleSide::DEFENDER) || stack.creatureId() != CreatureID::FIRST_AID_TENT)
		return;
	const auto * hero = battle.getSideHero(side);
	if(!hero || hero->getCapabilityRules()["rulesetVersion"].Integer() < 3)
		return;
	const auto * type = stack.unitType();
	if(newHorizonsQuartermaster::hasPerk(hero, Perk::SwiftOrderlies))
	{
		auto bonus = std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, BonusType::STACKS_INITIATIVE_FLAT,
			BonusSource::SECONDARY_SKILL, 3, BonusSourceID(SecondarySkill(SecondarySkill::decode("new-horizons:quartermaster"))));
		bonus->stacking = "new-horizons:quartermaster:swift-orderlies";
		stack.addNewBonus(bonus);
	}
	if(type && newHorizonsQuartermaster::hasPerk(hero, Perk::ReinforcedPavilion))
	{
		const int extra = newHorizonsQuartermaster::tentMaxHealth(hero, type->getMaxHealth()) - type->getMaxHealth();
		auto bonus = std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, BonusType::STACK_HEALTH,
			BonusSource::SECONDARY_SKILL, extra, BonusSourceID(SecondarySkill(SecondarySkill::decode("new-horizons:quartermaster"))));
		bonus->stacking = "new-horizons:quartermaster:reinforced-pavilion";
		stack.addNewBonus(bonus);
	}
}
}
