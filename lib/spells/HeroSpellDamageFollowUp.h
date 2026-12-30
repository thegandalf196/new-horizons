/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../Global.h"
#include "../battle/BattleSide.h"
#include <span>
#include <vector>
class CGHeroInstance;
class CBattleInfoCallback;
class ServerCallback;
struct BattleStackAttacked;
namespace battle { class Unit; }

/// What a hero gains from the damage of its spells once it is dealt.
namespace heroSpellDamage
{
/// Damage of the spell on one stack, already dealt or only expected.
struct Hit
{
	const battle::Unit * unit = nullptr;
	int64_t damage = 0;
	bool survives = true;
};
/// What follows from the damage. The server applies it, and the battle AI gives it a value.
struct FollowUp
{
	/// The undead stack that recovers Health, or null.
	const battle::Unit * mended = nullptr;
	int64_t mendedHealth = 0;
	/// The stacks that take more damage from attacks until the round ends, and how much more in percent.
	std::vector<const battle::Unit *> wounded;
	int woundPercent = 0;
};
DLL_LINKAGE FollowUp plan(const CBattleInfoCallback & battle, BattleSide side, const CGHeroInstance & hero, std::span<const Hit> hits);
/// Applies it for one spell, or for one later hit of a lasting spell.
void followUp(ServerCallback & server, const CBattleInfoCallback & battle, BattleSide side, std::span<const BattleStackAttacked> injuries);
}
