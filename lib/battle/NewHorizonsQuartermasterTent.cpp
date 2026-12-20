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
	const bool quartermaster = hero && hero->getCapabilityRules()["rulesetVersion"].Integer() >= 3;
	const BonusSourceID quartermasterSource(SecondarySkill(SecondarySkill::decode("new-horizons:quartermaster")));
	if(quartermaster && tent && newHorizonsQuartermaster::hasPerk(hero, Perk::SwiftOrderlies))
	{
		auto bonus = std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, BonusType::STACKS_INITIATIVE_FLAT,
			BonusSource::SECONDARY_SKILL, 3, quartermasterSource);
		bonus->stacking = "new-horizons:quartermaster:swift-orderlies";
		stack.addNewBonus(bonus);
	}
	const auto * type = stack.unitType();
	const int maximum = quartermaster || !hero
		? supportMachineMarkers::startingMarkers(hero, cart) : supportMachineMarkers::LEGACY_BASE_MARKERS;
	const int extra = type ? maximum - static_cast<int>(type->getMaxHealth()) : 0;
	if(extra != 0)
		stack.addNewBonus(supportMachineMarkers::capacityBonus(extra));
}
}
