/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../Global.h"
class IBonusBearer;

namespace afflictionDamage
{
/// Damage of one tick of Poison or Plague after the protection of the creature.
DLL_LINKAGE int64_t received(const IBonusBearer & creature, int64_t damage);
}
