/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "Engagement.h"

VCMI_LIB_NAMESPACE_BEGIN

struct AccessibilityInfo;
struct ReachabilityInfo;

namespace battle::engagement::path
{
/// The pauses of the mover's way to `engagement.leg.from` at which moveStack resolves an Overwatch
/// shot or an obstacle: OVERWATCH blows and hazards. Returns why the move is one this does not
/// follow; empty when it is followed.
std::string describe(const CBattleInfoCallback & battle, const Unit & mover, Engagement & engagement);

/// Describes any unit movement (plain voluntary move, attack approach, or forced displacement to a
/// reachable hex) as ordered segments consumed by server moveStack and forecast callers.
DLL_LINKAGE MovementPlan describeMove(const CBattleInfoCallback & battle, const Unit & mover, BattleHex destination,
	MoveKind kind, bool voluntary, int movementRange,
	const ReachabilityInfo * reachability = nullptr, const AccessibilityInfo * accessibility = nullptr);

/// Describes a forced hex-by-hex displacement along an explicit ordered list of traversed hexes
/// (such as a push or pull), recording obstacles met along the way.
DLL_LINKAGE MovementPlan describeForcedMove(const CBattleInfoCallback & battle, const Unit & mover,
	const std::vector<BattleHex> & hexes);
}

VCMI_LIB_NAMESPACE_END
