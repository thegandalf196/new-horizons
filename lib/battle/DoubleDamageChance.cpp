/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "DoubleDamageChance.h"

#include "Unit.h"
#include "../bonuses/BonusSelector.h"
#include "../combatScripts/NativePreparedBonuses.h"

namespace battle
{
int doubleDamageChance(const Unit & attacker, bool ranged)
{
	if(!attacker.mayHaveBonusType(BonusType::DOUBLE_DAMAGE_CHANCE))
		return 0;
	static const CSelector meleeSources = nativeDamage::preparedRangeSelector(BonusType::DOUBLE_DAMAGE_CHANCE, false);
	static const CSelector rangedSources = nativeDamage::preparedRangeSelector(BonusType::DOUBLE_DAMAGE_CHANCE, true);
	static const std::string meleeKey = "doubleDamageChance_melee";
	static const std::string rangedKey = "doubleDamageChance_ranged";
	return ranged ? attacker.valOfBonuses(rangedSources, rangedKey) : attacker.valOfBonuses(meleeSources, meleeKey);
}
}
