/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include <memory>
#include <vector>
struct Bonus;
class CGHeroInstance;
class CBattleInfoCallback;
namespace battle { class Unit; }
namespace newHorizonsDungeonCreatures
{
DLL_LINKAGE std::vector<std::shared_ptr<Bonus>> mutatedBroodBonuses(const CGHeroInstance &);
/// Captured owner and exact Beholder family query for simulation and presentation.
DLL_LINKAGE bool mutatedBrood(const CBattleInfoCallback &, const battle::Unit &);
/// Prepared melee-conversion provenance, usable by the ammunition ledger.
DLL_LINKAGE bool mutatedBrood(const battle::Unit &);
DLL_LINKAGE int toxicStingChance(const CGHeroInstance *);
}
