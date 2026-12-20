/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "BattleHexArray.h"

namespace battle
{
/// The hexes an attacker's body covers where it strikes from, when that is not where it stands:
/// a typed non-displacing excursion, or an attack after a move the battle has not made yet.
/// Ordinary callers keep the geometry of the attacker's own position.
struct MeleeContactFootprint
{
	const BattleHexArray & hexes;
};
}
