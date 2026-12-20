/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleDungeonRewards.h"
#include "../CGameHandler.h"
#include "../../lib/battle/BattleInfo.h"
#include "../../lib/entities/hero/NewHorizonsDungeonSpecialties.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
namespace battleDungeonSpecialties
{
CrystalRewards captureCrystallizedMana(const BattleInfo & battle)
{
	CrystalRewards result;
	for(const auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
	{
		const auto * hero = battle.getSideHero(side);
		const auto & state = battle.getSide(side);
		const int crystal = newHorizonsHeroes::crystallizedManaCrystal(hero,
			std::max<int64_t>(0, state.acceptedHeroManaSpent - state.acceptedHeroManaRefunded));
		if(hero && hero->getOwner().isValidPlayer() && crystal > 0)
			result.emplace_back(hero->getOwner(), crystal);
	}
	return result;
}
void awardCrystallizedMana(CGameHandler & handler, const CrystalRewards & rewards)
{
	for(const auto & [owner, crystal] : rewards)
		handler.giveResource(owner, GameResID::CRYSTAL, crystal);
}
}
