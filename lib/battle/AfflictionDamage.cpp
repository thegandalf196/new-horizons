/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "AfflictionDamage.h"

#include "../bonuses/IBonusBearer.h"

namespace afflictionDamage
{
int64_t received(const IBonusBearer & creature, int64_t damage)
{
	if(damage <= 0 || !creature.hasBonusOfType(BonusType::AFFLICTION_DAMAGE_RECEIVED))
		return damage;
	const int64_t kept = std::max(0, 100 + creature.valOfBonuses(BonusType::AFFLICTION_DAMAGE_RECEIVED));
	return damage / 100 * kept + damage % 100 * kept / 100;
}
}
