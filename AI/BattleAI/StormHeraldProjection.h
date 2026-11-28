/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/battle/BattleHex.h"
#include <cstdint>
#include <memory>
#include <vector>
class CBattleInfoCallback;
class HypotheticBattle;
class StackWithBonuses;
class DamageCache;
class PhysicalStrikeProjection;
struct BattleAttackInfo;
struct FortuneStrikeProjection;
namespace stormHeraldAI
{
struct Hit { uint32_t target; int64_t damage; };
struct Plan
{
	bool active = false;
	int64_t sampledBase = -1;
	int64_t primaryDamage = 0;
	std::vector<Hit> jumps;
};
/// Prepares every native target defense against one expected raw base before
/// any injury or one-use outgoing modifier is consumed. Never draws RNG.
Plan prepare(const CBattleInfoCallback &, const BattleAttackInfo &);
float value(const Plan &, const BattleAttackInfo &, const std::shared_ptr<HypotheticBattle> &, DamageCache &);
struct ResolvedHit
{
	std::shared_ptr<StackWithBonuses> unit;
	int64_t requested = 0, applied = 0;
};
struct Outcome { float damageReduce = 0; std::vector<ResolvedHit> hits; };
Outcome apply(const Plan &, const BattleAttackInfo &, const std::shared_ptr<HypotheticBattle> &,
	DamageCache &, PhysicalStrikeProjection &);
}
