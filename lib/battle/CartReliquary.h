/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include <cstdint>
class IBattleState;
class CBattleInfoCallback;
namespace battle { class Unit; }
namespace newHorizonsCartEffects
{
/// Soul Reliquary: a creature that just lost creatures (from previousCount to its current count)
/// gives one soul per creature killed to the opposing side while that side's Reliquary stands.
/// Clones, phantoms and machines give none. Server, client and AI projections share this rule.
DLL_LINKAGE void harvestSouls(IBattleState & state, const CBattleInfoCallback & battle,
	const battle::Unit & victim, int32_t previousCount);
/// The opposing side of this unit holds a standing Reliquary (the AI projects souls only then).
DLL_LINKAGE bool reliquaryHarvests(const CBattleInfoCallback & battle, const battle::Unit & victim);
}
