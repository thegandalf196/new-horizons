/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsStrongholdCombatSpecialties.h"
#include "BattleAttackInfo.h"
#include "CBattleInfoCallback.h"
#include "Unit.h"
#include "../entities/hero/NewHorizonsStrongholdSpecialties.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../CCreatureHandler.h"
#include <limits>
namespace newHorizonsStrongholdCombat
{
int battleHungryCharges(const CGHeroInstance * hero)
{
	const auto * rows = newHorizonsHeroes::strongholdRules(hero, "core:cragHack");
	if(!rows || !rows->battleHungry) return 0;
	const auto & row = *rows->battleHungry;
	return std::min(row.maximumCharges, row.charges + std::max(1, static_cast<int>(hero->level)) / row.levelsPerAdditionalCharge);
}
int spiritTeacherPermille(const CGHeroInstance * hero)
{
	const auto * rows = newHorizonsHeroes::strongholdRules(hero, "core:oris");
	return rows && rows->spiritTeacher ? rows->spiritTeacher->at(hero->level) : -1;
}
int64_t spiritTeacherAward(int64_t award, int32_t bonusPermille)
{
	if(award <= 0 || bonusPermille <= 0) return award;
	const auto maximum = std::numeric_limits<int64_t>::max();
	const int64_t multiplier = 1000 + static_cast<int64_t>(bonusPermille);
	const auto whole = award / 1000;
	const auto remainder = award % 1000 * multiplier / 1000;
	if(whole > maximum / multiplier || whole * multiplier > maximum - remainder) return maximum;
	return whole * multiplier + remainder;
}
}
