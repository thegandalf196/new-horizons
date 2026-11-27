/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleFortressSpecialties.h"
#include "../CGameHandler.h"
#include "../../lib/combatScripts/nativeEvents/NativeEventCommon.h"
#include "../../lib/entities/hero/NewHorizonsFortressSpecialties.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/CCreatureHandler.h"
namespace battleFortressSpecialties
{
void healHydras(CGameHandler & handler, const CBattleInfoCallback & battle)
{
	const auto family = CreatureID(CreatureID::decode("core:hydra"));
	const JsonNode parameters;
	const CombatEventPayload payload;
	for(const auto * unit : battle.battleGetAllStacks(true))
	{
		if(!unit->alive() || unit->isGhost() || (unit->creatureId() != family
			&& !family.toCreature()->isMyDirectOrIndirectUpgrade(unit->unitType()))) continue;
		const auto * hero = battle.battleGetOwnerHero(unit);
		const auto * rules = newHorizonsHeroes::fortressRules(hero, "core:merist");
		if(!rules || !rules->hydraKeeper || unit->getAvailableHealth() >= unit->getTotalHealth()) continue;
		const int64_t amount = unit->getTotalHealth() * rules->hydraKeeper->at(hero->level) / 10000;
		const nativeEvents::Context context{*handler.spellcastEnvironment(), battle, unit, nullptr, parameters, payload};
		nativeEvents::heal(context, *unit, amount, EHealLevel::RESURRECT, EHealPower::PERMANENT);
	}
}
}
