/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsHydraKeeper.h"
#include "CBattleInfoCallback.h"
#include "Unit.h"
#include "../CCreatureHandler.h"
#include "../entities/hero/NewHorizonsFortressSpecialties.h"
#include "../mapObjects/CGHeroInstance.h"
namespace newHorizonsHydraKeeper
{
bool active(const CBattleInfoCallback & battle, const battle::Unit & unit)
{
	const auto family = CreatureID(CreatureID::decode("core:hydra"));
	if(unit.creatureId() != family && !family.toCreature()->isMyDirectOrIndirectUpgrade(unit.unitType())) return false;
	const auto * rules = newHorizonsHeroes::fortressRules(battle.battleGetOwnerHero(&unit), "core:merist");
	return rules && rules->hydraKeeper.has_value();
}
int64_t healing(const CBattleInfoCallback & battle, const battle::Unit & unit)
{
	if(!unit.alive() || unit.isGhost() || !active(battle, unit)
		|| unit.getAvailableHealth() >= unit.getTotalHealth()) return 0;
	const auto * hero = battle.battleGetOwnerHero(&unit);
	const auto & rule = *newHorizonsHeroes::fortressRules(hero, "core:merist")->hydraKeeper;
	return unit.getTotalHealth() * rule.at(hero->level) / 10000;
}
}
