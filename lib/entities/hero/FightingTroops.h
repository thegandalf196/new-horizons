/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../constants/EntityIdentifiers.h"
#include "../../GameConstants.h"

class CBattleInfoCallback;
class CCreatureSet;
class CGHeroInstance;
enum class BattleSide : int8_t;

/// How many creatures of each stack go into battle. This is the only place that decides it:
/// the battlefield, army strength and every window ask here.
namespace newHorizonsHeroes
{
using TroopCounts = std::map<SlotID, TQuantity>;

/// The creatures of `army` that would fight under this hero. In Capped Leadership a stack fights
/// with no more than its maximum and the rest wait outside; a stack of which nobody fights is
/// absent. If the hero can command none of the army, one creature of every stack fights, so that
/// a hero always has someone on the field. In the other modes, and without a hero, everybody fights.
DLL_LINKAGE TroopCounts fightingTroops(const CGHeroInstance * hero, const CCreatureSet & army);
/// The same for an army under its own hero, if it is one.
DLL_LINKAGE TroopCounts fightingTroops(const CCreatureSet & army);
/// Creatures of the side's army that wait outside this battle, taken from what entered it.
DLL_LINKAGE TroopCounts waitingTroops(const CBattleInfoCallback & battle, BattleSide side);
}
