/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/battle/StrongholdArmyCasualties.h"
#include <optional>
class CBattleInfoCallback;
class HypotheticBattle;
struct BattleStackAttacked;
namespace battle { class Unit; }
namespace vendettaAI
{
bool configured(const CBattleInfoCallback &);
std::optional<newHorizonsStrongholdCombat::ArmyCasualtyReceipt> capture(const CBattleInfoCallback &,
	const battle::Unit * source, const battle::Unit & target);
std::vector<newHorizonsStrongholdCombat::ArmyCasualtyReceipt> capture(const CBattleInfoCallback &,
	std::span<const BattleStackAttacked>);
void apply(HypotheticBattle &, std::span<const newHorizonsStrongholdCombat::ArmyCasualtyReceipt>);
}
