/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../Global.h"
#include <cstdint>
#include <vector>
class CBattleInfoCallback;
class ServerCallback;
struct BattleAttackInfo;
namespace spells { class Mechanics; }
namespace newHorizonsIronAndShadow
{
DLL_LINKAGE void markRecipients(ServerCallback &, const CBattleInfoCallback &,
	const spells::Mechanics &, const std::vector<uint32_t> &);
DLL_LINKAGE double attackDamageMultiplier(const CBattleInfoCallback &, const BattleAttackInfo &);
}
