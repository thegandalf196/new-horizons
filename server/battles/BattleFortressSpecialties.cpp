/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../lib/battle/NewHorizonsHydraKeeper.h"
#include "BattleFortressSpecialties.h"
#include "../CGameHandler.h"
#include "../../lib/CStack.h"
#include "../../lib/combatScripts/nativeEvents/NativeEventCommon.h"
#include "../../lib/entities/hero/NewHorizonsFortressSpecialties.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/CCreatureHandler.h"
namespace battleFortressSpecialties
{
void healHydras(CGameHandler & handler, const CBattleInfoCallback & battle)
{
	const JsonNode parameters;
	const CombatEventPayload payload;
	for(const auto * unit : battle.battleGetAllStacks(true))
	{
		const auto amount = newHorizonsHydraKeeper::healing(battle, *unit);
		if(amount <= 0) continue;
		const nativeEvents::Context context{*handler.spellcastEnvironment(), battle, unit, nullptr, parameters, payload};
		nativeEvents::heal(context, *unit, amount, EHealLevel::RESURRECT, EHealPower::PERMANENT);
	}
}
}
