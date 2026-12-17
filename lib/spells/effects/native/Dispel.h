/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../../bonuses/BonusList.h"
#include <optional>

namespace battle
{
class Unit;
}

namespace spells
{
class Mechanics;
namespace effects
{
class Effect;
}
}

namespace spells::effects::native
{
/// The effects a dispel removes from `unit`, as its apply removes them; empty when `effect`
/// is no dispel.
DLL_LINKAGE std::optional<BonusList> dispelled(const Effect & effect, const Mechanics * mechanics, const battle::Unit * unit);
}
