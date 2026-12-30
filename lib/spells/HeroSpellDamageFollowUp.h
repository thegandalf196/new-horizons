/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../Global.h"
#include "../battle/BattleSide.h"
#include <span>
class CBattleInfoCallback;
class ServerCallback;
struct BattleStackAttacked;
namespace battle { class Unit; }

/// What a hero gains from the damage of its spells once it is dealt.
namespace heroSpellDamage
{
/// The undead stack of the side that lost the most Health, with the Health it misses; null when none lost any.
DLL_LINKAGE const battle::Unit * mostWoundedUndead(const CBattleInfoCallback & battle, BattleSide side, int64_t & missing);
/// Applies it for one spell, or for one later hit of a lasting spell.
void followUp(ServerCallback & server, const CBattleInfoCallback & battle, BattleSide side, std::span<const BattleStackAttacked> injuries);
}
