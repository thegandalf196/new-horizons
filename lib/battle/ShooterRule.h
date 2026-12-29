/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../bonuses/IBonusBearer.h"

namespace battle
{
/// Whether a creature shoots, for anything that looks at an army outside a battle: it has the ability and
/// ammunition, and nothing turned it into melee troops, as Jabarkas does with his Orcs. A stack carries its
/// hero's bonuses; the bare kind of a creature does not. In a battle ask battle::Unit::isShooter.
inline bool shoots(const IBonusBearer & creature)
{
	return creature.hasBonusOfType(BonusType::SHOOTER) && !creature.hasBonusOfType(BonusType::CANNOT_SHOOT)
		&& creature.valOfBonuses(BonusType::SHOTS) > 0;
}
}
