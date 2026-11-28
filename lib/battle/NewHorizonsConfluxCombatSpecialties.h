/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include <memory>
#include <vector>
class CBattleInfoCallback;
class CGHeroInstance;
struct Bonus;
struct BattleAttackInfo;
namespace battle { class Unit; }
namespace newHorizonsConfluxCombat
{
DLL_LINKAGE std::vector<std::shared_ptr<Bonus>> passiveBonuses(const CGHeroInstance &);
DLL_LINKAGE bool passiveBonusesScale(const CGHeroInstance &);
DLL_LINKAGE bool replacesGeneric(const CGHeroInstance *);
DLL_LINKAGE std::vector<const battle::Unit *> stormHeraldTargets(const CBattleInfoCallback &,
	const battle::Unit & source, const battle::Unit & primary, int jumps);
DLL_LINKAGE int stormHeraldJumps(const CBattleInfoCallback &, const battle::Unit &);
DLL_LINKAGE double damageMultiplier(const CBattleInfoCallback &, const BattleAttackInfo &);
DLL_LINKAGE int earthshaperHealth(const CGHeroInstance *, int fallback);
DLL_LINKAGE int undertowDefense(const CGHeroInstance *, int fallback);
DLL_LINKAGE int risingTideGrowth(const CGHeroInstance *, int fallback);
DLL_LINKAGE int livingInfernoDamage(const CGHeroInstance *, int64_t baseDamage);
}
