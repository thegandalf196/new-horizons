/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../lib/battle/BattleAttackInfo.h"
#include "../../lib/battle/IBattleInfoCallback.h"

VCMI_LIB_NAMESPACE_BEGIN
class CPlayerBattleCallback;
namespace battle { class Unit; }
VCMI_LIB_NAMESPACE_END

/// What the battle AI expects one attack to deal and to cost.
namespace horizonsBattleForecast
{
struct AttackForecast
{
	DamageRange damage;
	DamageRange counter;
	/// What the attack also deals to units other than the two, by unit.
	std::vector<std::pair<uint32_t, int64_t>> shared;
};

/// The blows or shots one attack action makes.
int strikeCount(const CPlayerBattleCallback & battle, const battle::Unit & unit, bool shot);
/// The middle walk of the described attack. An attack not described yet keeps the earlier
/// pricing: its first blow, the ordinary melee counter, then the further blows on detached copies.
AttackForecast forecast(const CPlayerBattleCallback & battle, BattleAttackInfo hit, int strikes, bool priceCounter);
}
