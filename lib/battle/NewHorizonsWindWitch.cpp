/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsWindWitch.h"
#include "IBattleState.h"
#include "../CStack.h"
#include "../CCreatureHandler.h"
#include "../entities/hero/NewHorizonsFortressAdventureSpecialties.h"
#include "../mapObjects/CGHeroInstance.h"
namespace newHorizonsWindWitch
{
void apply(const IBattleInfo & battle, CStack & stack)
{
	const auto side = stack.unitSide();
	if(side != BattleSide::ATTACKER && side != BattleSide::DEFENDER) return;
	const auto * hero = battle.getSideHero(side);
	const int speed = newHorizonsHeroes::windWitchSpeed(hero);
	const auto * type = stack.unitType();
	if(speed <= 0 || !type || type->hasBonusOfType(BonusType::SIEGE_WEAPON)
		|| type->warMachine != ArtifactID::NONE) return;
	auto bonus = std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, BonusType::STACKS_SPEED,
		BonusSource::HERO_SPECIAL, speed, BonusSourceID(hero->getHeroTypeID()));
	bonus->stacking = "new-horizons:fortress-specialty:wind-witch";
	stack.addNewBonus(bonus);
}
}
