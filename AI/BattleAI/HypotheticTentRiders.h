/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/battle/BattleUnitTurnReason.h"
#include "../../lib/battle/NewHorizonsTentRiders.h"
#include <optional>
class HypotheticBattle;
class StackWithBonuses;
class CBattleInfoCallback;
struct BattleAttackInfo;
namespace battle { class CUnitState; }
namespace tentRidersAI
{
void begin(StackWithBonuses & unit, BattleUnitTurnReason reason);
struct PreparedPain
{
	uint32_t attacker = 0;
	newHorizonsEquipment::TentFireShieldProfile profile;
	int64_t health = 0;
	int64_t temporary = 0;
	int64_t damageMaximum = 0;
	int64_t beforeDefenseMaximum = 0;
};
struct Reflection { uint32_t attacker; int64_t raw; };
std::optional<PreparedPain> preparePain(const CBattleInfoCallback & battle,
	const BattleAttackInfo & attack, const battle::CUnitState & target);
std::optional<Reflection> completePain(const PreparedPain & before,
	battle::CUnitState & target, int64_t appliedDamage);
std::optional<uint32_t> reflect(HypotheticBattle & battle, const Reflection & reflection);
}
