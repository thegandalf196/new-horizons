/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../../bonuses/Bonus.h"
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
/// The bonus one more Frailty leaves on `unit` in place of its earlier one, before the packet
/// recorder stamps it; empty when `effect` is not Frailty's.
DLL_LINKAGE std::optional<Bonus> frailtyForecast(const Effect & effect, const Mechanics * mechanics, const battle::Unit * unit);
}
