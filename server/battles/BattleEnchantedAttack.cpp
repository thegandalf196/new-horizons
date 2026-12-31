/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleEnchantedAttack.h"

#include "../CGameHandler.h"
#include "../ServerSpellCastEnvironment.h"
#include "../../lib/battle/BattleAction.h"
#include "../../lib/battle/CBattleInfoCallback.h"
#include "../../lib/battle/EnchantedAttack.h"
#include "../../lib/battle/Unit.h"
#include "../../lib/mapObjects/CGHeroInstance.h"

int battleEnchantedAttack::pay(CGameHandler & game, const CBattleInfoCallback & battle, const BattleAction & action)
{
	if(!action.enchantedAttack)
		return 0;
	// Read again: the approach may have cost the attacker or the hero what the request still had.
	const auto * attacker = battle.battleGetUnitByID(action.stackNumber);
	const int percent = enchantedAttack::damagePercent(battle, attacker);
	if(percent > 0)
		enchantedAttack::payingHero(battle, attacker)->spendMana(game.spellEnv.get(), enchantedAttack::manaCost(*attacker));
	return percent;
}
