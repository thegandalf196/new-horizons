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

/// Why a move provokes no attack of opportunity. TAIL: the mover's Caudal Autotomy is
/// unspent, so its first move that would provoke sheds the tail instead (shedsTail).
enum class Exemption : uint8_t
{
	NONE,
	ALWAYS,
	TAIL
};
DLL_LINKAGE Exemption exemption(const CBattleInfoCallback & battle, const battle::Unit & mover, bool crossesOccupiedHex);
DLL_LINKAGE bool moverExempt(const CBattleInfoCallback & battle, const battle::Unit & mover, bool crossesOccupiedHex);
/// The mover's Caudal Autotomy is unspent and leaving fromPos for toPos would provoke:
/// the server spends it here (CUnitState::caudalAutotomyActivationSerial) and the rest of
/// the activation's movement is exempt too.
DLL_LINKAGE bool shedsTail(const CBattleInfoCallback & battle, const battle::Unit & mover, BattleHex fromPos,
	BattleHex toPos, const std::set<uint32_t> & alreadyStruck, bool crossesOccupiedHex);
DLL_LINKAGE bool pathCrossesOccupiedHex(const CBattleInfoCallback & battle, const battle::Unit & mover,
	const BattleHexArray & tiles);
/// Whether the mover, standing with its first hex on `position`, would share any hex of its footprint
/// with another living unit. It passes such places on its way (Shroud of Malassa, Passing Lines) and
/// can not halt there, so leaving one draws no attack of opportunity: a strike could root it on the spot.
DLL_LINKAGE bool sharesFootprint(const CBattleInfoCallback & battle, const battle::Unit & mover, BattleHex position);
DLL_LINKAGE bool threatensFrom(const CBattleInfoCallback & battle, const battle::Unit & threatener,
	const battle::Unit & mover, BattleHex moverPos);
DLL_LINKAGE std::vector<const battle::Unit *> provokersOnLeave(const CBattleInfoCallback & battle,
	const battle::Unit & mover, BattleHex fromPos, BattleHex toPos,
	const std::set<uint32_t> & alreadyStruck, bool crossesOccupiedHex);
}

VCMI_LIB_NAMESPACE_END
