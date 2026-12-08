/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsQuartermasterTent.h"
#include "IBattleState.h"
#include "SupportMachineMarkers.h"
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
	const bool tent = stack.creatureId() == CreatureID::FIRST_AID_TENT;
	const bool cart = stack.creatureId() == CreatureID::AMMO_CART;
	if((side != BattleSide::ATTACKER && side != BattleSide::DEFENDER) || (!tent && !cart))
		return;
	const auto * hero = battle.getSideHero(side);
	if(!hero || hero->getCapabilityRules()["rulesetVersion"].Integer() < 3)
		return;
	const BonusSourceID quartermaster(SecondarySkill(SecondarySkill::decode("new-horizons:quartermaster")));
	if(tent && newHorizonsQuartermaster::hasPerk(hero, Perk::SwiftOrderlies))
	{
		auto bonus = std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, BonusType::STACKS_INITIATIVE_FLAT,
			BonusSource::SECONDARY_SKILL, 3, quartermaster);
		bonus->stacking = "new-horizons:quartermaster:swift-orderlies";
		stack.addNewBonus(bonus);
	}
	const auto * type = stack.unitType();
	const int extra = type ? supportMachineMarkers::startingMarkers(hero, cart) - static_cast<int>(type->getMaxHealth()) : 0;
	if(extra > 0)
	{
		auto bonus = std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, BonusType::STACK_HEALTH,
			BonusSource::SECONDARY_SKILL, extra, quartermaster);
		bonus->stacking = "new-horizons:quartermaster:hit-markers";
		stack.addNewBonus(bonus);
	}
}
}
