/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "Destination.h"

#include <functional>

VCMI_LIB_NAMESPACE_BEGIN

class CBattleInfoCallback;
struct CObstacleInstance;
struct SpellCreatedObstacle;

namespace battle
{
class Unit;
class CUnitState;
}

namespace spells
{
class BattleCast;
}

/// What an obstacle does to a unit whose move pauses on it: asked by the server as it resolves
/// the move and by the attack forecast before it.
namespace obstacleTriggers
{
/// A Land Mine or Fire Wall that leaves this unit alone now: no reveal, no effect and no stop.
DLL_LINKAGE bool exempt(const CBattleInfoCallback & battle, const battle::Unit & unit, const SpellCreatedObstacle & obstacle,
	bool airborneTransit);
/// A hidden obstacle acts only on a unit whose side cannot see it.
DLL_LINKAGE bool reveals(const CBattleInfoCallback & battle, const battle::Unit & unit, const SpellCreatedObstacle & obstacle);
/// Hands `use` the cast of the obstacle's trigger spell on `unit` when that spell can land on it.
DLL_LINKAGE bool withCast(const CBattleInfoCallback & battle, const battle::Unit & unit, const SpellCreatedObstacle & obstacle,
	const std::function<void(spells::BattleCast &, const battle::Target &)> & use);
/// The damage the trigger spell deals, struck on `unit`; 0 when it does not land.
DLL_LINKAGE int64_t strike(const CBattleInfoCallback & battle, battle::CUnitState & unit, const SpellCreatedObstacle & obstacle);
/// A moat or a trap ends the move of a unit that does not fly.
DLL_LINKAGE bool stops(const CObstacleInstance & obstacle, const battle::Unit & unit);
}

VCMI_LIB_NAMESPACE_END
