/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "BattleHex.h"
#include "BattleHexArray.h"
#include <cstdint>
#include <set>
#include <vector>

VCMI_LIB_NAMESPACE_BEGIN

class CBattleInfoCallback;

namespace battle
{
class Unit;
}

namespace newHorizonsOpportunityAttack
{
DLL_LINKAGE int32_t maxPerRound(const battle::Unit & unit);
DLL_LINKAGE bool creatureExempt(const battle::Unit & mover);
DLL_LINKAGE bool canThreaten(const CBattleInfoCallback & battle, const battle::Unit & threatener);
DLL_LINKAGE bool moverExempt(const CBattleInfoCallback & battle, const battle::Unit & mover, bool crossesOccupiedHex);
DLL_LINKAGE bool pathCrossesOccupiedHex(const CBattleInfoCallback & battle, const battle::Unit & mover,
	const BattleHexArray & tiles);
DLL_LINKAGE bool threatensFrom(const CBattleInfoCallback & battle, const battle::Unit & threatener,
	const battle::Unit & mover, BattleHex moverPos);
DLL_LINKAGE std::vector<const battle::Unit *> provokersOnLeave(const CBattleInfoCallback & battle,
	const battle::Unit & mover, BattleHex fromPos, BattleHex toPos,
	const std::set<uint32_t> & alreadyStruck, bool crossesOccupiedHex);
}

VCMI_LIB_NAMESPACE_END
