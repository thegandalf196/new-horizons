/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsRunningStart.h"
#include "SideInBattle.h"
#include "../CStack.h"
#include "../entities/hero/NewHorizonsDungeonSpecialties.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../pathfinder/TurnInfo.h"
namespace newHorizonsRunningStart
{
void capture(SideInBattle & side, const CGHeroInstance * hero, bool attacking)
{
	if(!attacking)
		return;
	const auto * rules = newHorizonsHeroes::dungeonRules(hero, "core:gunnar");
	if(!rules || !rules->runningStart)
		return;
	const auto & row = *rules->runningStart;
	const auto maximum = hero->getTurnInfo(0)->getMovePointsLimitLand();
	if(maximum <= 0)
		return;
	const int64_t movement = std::clamp<int64_t>(hero->movementPointsRemaining(), 0, maximum);
	const int64_t steps = movement * 100 / (int64_t{maximum} * row.movementStepPercent);
	const int64_t initiativeBasisPoints = std::min<int64_t>(int64_t{row.maximumInitiativePerStepPercent} * 100,
		int64_t{row.initiativePerStepPercent} * 100
			+ int64_t{row.initiativePerStepBasisPointsPerLevel} * std::max(0, static_cast<int>(hero->level) - 1));
	side.runningStartSpeed = static_cast<int32_t>(steps * row.speedPerStep);
	side.runningStartInitiativePercent = static_cast<int32_t>(steps * initiativeBasisPoints / 100);
}

void apply(CStack & stack, const SideInBattle & side)
{
	if(!side.getHero())
		return;
	if(stack.isCatapult() || stack.isBallista() || stack.isFirstAidTent() || stack.isAmmoCart() || stack.isTurret())
		return;
	for(const auto & [type, amount] : {std::pair{BonusType::STACKS_SPEED, side.runningStartSpeed},
		std::pair{BonusType::STACKS_INITIATIVE, side.runningStartInitiativePercent}})
	{
		if(amount <= 0)
			continue;
		auto bonus = std::make_shared<Bonus>(BonusDuration::N_TURNS, type, BonusSource::HERO_SPECIAL,
			amount, BonusSourceID(side.getHero()->getHeroTypeID()));
		bonus->turnsRemain = 1;
		bonus->stacking = "runningStart";
		stack.addNewBonus(bonus);
	}
}
}
