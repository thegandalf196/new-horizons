/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "BattleHexArray.h"

#include <optional>

class CBattleInfoCallback;
namespace battle { class Unit; }

/// Stronghold Secret Tunnel: in a siege of a town whose buildings grant
/// SIEGE_SORTIE, a defending melee stack that starts inside the walls may attack
/// from outside them. The tunnel ignores walls, gate and moat on the way out; the
/// stack still spends movement for every hex and always returns to its starting
/// hex after the attack. Ordinary movement never uses the tunnel.
namespace newHorizonsSecretTunnel
{
/// Every footprint hex lies left of the siege wall line.
DLL_LINKAGE bool outsideWalls(const battle::Unit & unit, const BattleHex & position);
/// Every footprint hex lies on or right of the siege wall line.
DLL_LINKAGE bool insideWalls(const battle::Unit & unit, const BattleHex & position);
/// Siege, Secret Tunnel, defending controller, melee walker; position not checked.
DLL_LINKAGE bool hasTunnelAccess(const CBattleInfoCallback & battle, const battle::Unit & unit);
/// hasTunnelAccess() from a starting position inside the walls, ready to move now.
DLL_LINKAGE bool canSortie(const CBattleInfoCallback & battle, const battle::Unit & unit);
/// Tunnel travel distance to a legal sortie attack position, if it is one.
DLL_LINKAGE std::optional<int> sortieDistance(const CBattleInfoCallback & battle, const battle::Unit & unit,
	const BattleHex & attackFrom);
/// Legal sortie attack positions within the stack's movement range.
DLL_LINKAGE BattleHexArray sortieSources(const CBattleInfoCallback & battle, const battle::Unit & unit);
/// Ordinary reachable positions plus sortie positions, for melee targeting only.
DLL_LINKAGE BattleHexArray meleeSources(const CBattleInfoCallback & battle, const battle::Unit & unit,
	const BattleHexArray & available);
/// The stack started inside the walls and now stands outside after a sortie.
DLL_LINKAGE bool returnsFrom(const CBattleInfoCallback & battle, const battle::Unit & unit, const BattleHex & start);
}
