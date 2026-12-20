/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include <functional>
#include <memory>
#include <vector>
class CBattleInfoCallback;
class CGHeroInstance;
struct Bonus;
struct BattleAttackInfo;
struct DamageEstimation;
namespace battle { class Unit; }
namespace newHorizonsConfluxCombat
{
DLL_LINKAGE std::vector<std::shared_ptr<Bonus>> passiveBonuses(const CGHeroInstance &);
DLL_LINKAGE bool passiveBonusesScale(const CGHeroInstance &);
DLL_LINKAGE bool replacesGeneric(const CGHeroInstance *);
/// `alive`: whether a unit still stands, when a forecast's walk has it otherwise than the battle.
DLL_LINKAGE std::vector<const battle::Unit *> stormHeraldTargets(const CBattleInfoCallback &,
	const battle::Unit & source, const battle::Unit & primary, int jumps,
	const std::function<bool(const battle::Unit &)> & alive = nullptr);
DLL_LINKAGE int stormHeraldJumps(const CBattleInfoCallback &, const battle::Unit &);
/// Exact endpoints of the native integer shared-base domain; no RNG or target mutation.
DLL_LINKAGE bool stormHeraldPreviewDamage(const CBattleInfoCallback &, const BattleAttackInfo &, DamageEstimation &);
DLL_LINKAGE double damageMultiplier(const CBattleInfoCallback &, const BattleAttackInfo &);
DLL_LINKAGE int earthshaperHealth(const CGHeroInstance *, int fallback);
DLL_LINKAGE int undertowDefense(const CGHeroInstance *, int fallback);
DLL_LINKAGE int risingTideGrowth(const CGHeroInstance *, int fallback);
DLL_LINKAGE int livingInfernoDamage(const CGHeroInstance *, int64_t baseDamage);
}
