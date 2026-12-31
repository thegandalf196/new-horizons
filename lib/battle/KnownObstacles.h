/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "BattleHex.h"
#include "BattleSide.h"
#include <memory>
#include <vector>

class CBattleInfoCallback;
struct CObstacleInstance;

/// The obstacles that decide whether a side may choose a hex: those it can see.
/// The server holds every obstacle, so a check of a player's request must ask here. Asking for all of
/// them would refuse a hex over a concealed trap, and the refusal would give the trap away.
/// A player's own view always answers with what that player sees, whichever side is named.
namespace knownObstacles
{
DLL_LINKAGE std::vector<std::shared_ptr<const CObstacleInstance>> all(const CBattleInfoCallback & battle, BattleSide actingSide);
/// Those that block or affect the hex.
DLL_LINKAGE std::vector<std::shared_ptr<const CObstacleInstance>> on(const CBattleInfoCallback & battle, const BattleHex & hex, BattleSide actingSide);
}
