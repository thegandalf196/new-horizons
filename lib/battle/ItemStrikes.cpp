/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ItemStrikes.h"

#include "BattleAttackInfo.h"
#include "Unit.h"
#include "../bonuses/Bonus.h"
#include "../bonuses/BonusSelector.h"

namespace itemStrikes
{
int32_t firstMeleeDamagePercent(const BattleAttackInfo & attack)
{
	if(!attack.attacker || attack.shooting || !attack.physicalDamage || attack.secondaryAttack
		|| !attack.attacker->mayHaveBonusType(BonusType::FIRST_MELEE_DAMAGE))
		return 0;
	static const CSelector spent = Selector::type()(BonusType::FIRST_MELEE_DAMAGE)
		.And(Selector::sourceTypeSel(BonusSource::OTHER));
	return attack.attacker->hasBonus(spent) ? 0 : attack.attacker->valOfBonuses(BonusType::FIRST_MELEE_DAMAGE);
}

int32_t holdingRetaliations(const battle::Unit & unit)
{
	return unit.mayHaveBonusType(BonusType::HOLDING_RETALIATIONS) && unit.holding()
		? std::max(0, unit.valOfBonuses(BonusType::HOLDING_RETALIATIONS)) : 0;
}

int32_t holdingRetaliationPercent(const BattleAttackInfo & attack)
{
	if(!attack.attacker || attack.shooting || !attack.physicalDamage || !attack.retaliation
		|| !attack.attacker->mayHaveBonusType(BonusType::RETALIATION_DAMAGE) || !attack.attacker->holding())
		return 0;
	return attack.attacker->valOfBonuses(BonusType::RETALIATION_DAMAGE);
}

std::optional<Bonus> spentFirstMelee(const BattleAttackInfo & attack)
{
	if(firstMeleeDamagePercent(attack) <= 0)
		return std::nullopt;
	return Bonus(BonusDuration::ONE_BATTLE, BonusType::FIRST_MELEE_DAMAGE, BonusSource::OTHER, 0, BonusSourceID());
}
}
