/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "Retreat.h"
#include "AdventurePlanner.h"
#include "RewardRows.h"
#include "../../lib/CCreatureHandler.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/battle/Unit.h"
#include "../../lib/mapObjects/CGHeroInstance.h"

namespace horizons
{
bool hopeless(double own, double enemy, int level)
{
	const auto & safety = adventureSettings().safety;
	return level >= safety.fleeLevel && own < safety.fleeRatio * enemy;
}

bool fleesFrom(const CPlayerBattleCallback & battle, bool ownsTown)
{
	// Without a town there is no tavern to come back from.
	const auto * hero = battle.battleGetMyHero();
	if(!hero || !ownsTown || !battle.battleCanFlee())
		return false;
	const auto side = battle.battleGetMySide();
	double own = 0;
	double enemy = 0;
	for(const auto * unit : battle.battleGetUnitsIf([](const battle::Unit * each) { return each->alive() && !each->isTurret(); }))
		(unit->unitSide() == side ? own : enemy) += static_cast<double>(unit->getCount()) * unit->creatureId().toCreature()->getAIValue();
	const auto * opponent = battle.battleGetFightingHero(battle.otherSide(side));
	return hopeless(own * std::max(1.0, hero->getHeroStrength()), enemy * (opponent ? enemyHeroFactor(opponent->level) : 1), hero->level);
}
}
