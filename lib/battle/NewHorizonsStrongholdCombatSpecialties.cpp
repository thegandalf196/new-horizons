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
bool hasStrongman(const CGHeroInstance * hero)
{
	const auto * rows = newHorizonsHeroes::strongholdRules(hero, "core:terek");
	return rows && rows->strongman && rows->strongman->primaryPointsPerBonus == 0;
}
double strongmanMultiplier(const CBattleInfoCallback & callback, const BattleAttackInfo & attack)
{
	if(!attack.attacker || !attack.physicalDamage) return 1.0;
	const auto * hero = callback.battleGetOwnerHero(attack.attacker);
	const auto * rows = newHorizonsHeroes::strongholdRules(hero, "core:terek");
	if(!rows || !rows->strongman || rows->strongman->primaryPointsPerBonus || !attack.attacker->unitType()) return 1.0;
	const CreatureID base(CreatureID::decode("core:behemoth"));
	if(!base.hasValue() || !base.toCreature()) return 1.0;
	if(attack.attacker->creatureId() != base && !base.toCreature()->isMyDirectOrIndirectUpgrade(attack.attacker->unitType())) return 1.0;
	const auto & row = *rows->strongman;
	const int64_t steps = std::max(1, static_cast<int>(hero->level)) - 1;
	const double percentage = static_cast<double>(row.basePercent) * (100 + steps * row.percentOfBasePerLevel) / 100;
	return 1.0 + percentage / 100;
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
