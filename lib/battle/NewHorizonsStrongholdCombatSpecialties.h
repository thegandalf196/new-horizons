/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include <cstdint>
#include <span>
#include <utility>
#include <vector>
#include "../bonuses/Bonus.h"
class CGHeroInstance;
class BattleInfo;
namespace battle { class Unit; }
class CBattleInfoCallback;
struct BattleAttackInfo;
namespace newHorizonsStrongholdCombat
{
struct ArmyCasualtyReceipt;
DLL_LINKAGE std::vector<std::pair<uint32_t, Bonus>> vendettaMarks(const CBattleInfoCallback &, std::span<const ArmyCasualtyReceipt>);
DLL_LINKAGE void applyVendettaCasualties(BattleInfo &, std::span<const ArmyCasualtyReceipt>);
DLL_LINKAGE int64_t vendettaDamage(const CBattleInfoCallback &, const battle::Unit &, const battle::Unit &, int64_t);
DLL_LINKAGE double vendettaMultiplier(const CBattleInfoCallback &, const BattleAttackInfo &);
DLL_LINKAGE int battleHungryCharges(const CGHeroInstance *);
DLL_LINKAGE bool hasStrongman(const CGHeroInstance *);
DLL_LINKAGE double strongmanMultiplier(const CBattleInfoCallback &, const BattleAttackInfo &);
DLL_LINKAGE int spiritTeacherPermille(const CGHeroInstance *);
DLL_LINKAGE int64_t spiritTeacherAward(int64_t award, int32_t bonusPermille);
}
