/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../Global.h"
#include "BattleHex.h"
#include <optional>

class CBattleInfoCallback;
namespace battle { class Unit; }

namespace newHorizonsCartEffects
{
inline constexpr int FORCE_ARROW_MAX_PUSH_HEXES = 3;

/// Walks up to `maxSteps` legal hexes away from `shooter` for a NON_MAGICAL push.
/// Stops at the first illegal hex (obstacle, unit, boundary, siege wall, or displacement immunity).
/// Returns std::nullopt if the target cannot move even one hex.
DLL_LINKAGE std::optional<BattleHex> forceArrowPushDestination(const CBattleInfoCallback & battle,
	const battle::Unit & shooter, const battle::Unit & target, int maxSteps = FORCE_ARROW_MAX_PUSH_HEXES);
}
