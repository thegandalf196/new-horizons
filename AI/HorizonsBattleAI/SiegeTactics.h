/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../lib/battle/BattleAction.h"
#include "../../lib/constants/Enumerations.h"
#include <optional>

VCMI_LIB_NAMESPACE_BEGIN
class BattleHexArray;
class CPlayerBattleCallback;
struct ReachabilityInfo;
namespace battle { class Unit; }
VCMI_LIB_NAMESPACE_END

namespace horizonsCombat
{
/// The part of the fortifications the catapult should hit next: the gate first, then what shoots.
std::optional<EWallPart> catapultTarget(const CPlayerBattleCallback & battle);

/// For an attacker of a walled town with no way to any enemy, because the walls are closed or the
/// breach is full: a move towards the breach, or towards the part under fire while there is none.
/// It keeps out of the moat. Towers reach the whole field, so standing back saves nothing.
/// Empty when some enemy can be walked to, or when no tile in reach is nearer.
std::optional<BattleAction> closeUpToTheWalls(const CPlayerBattleCallback & battle, const battle::Unit & actor,
	const ReachabilityInfo & reach, const BattleHexArray & destinations);
}
