/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../battle/Destination.h"
#include "effects/Effects.h"
#include <optional>

class CBattleInfoCallback;
class ServerCallback;
struct BattleStackAttacked;
struct StacksInjured;
namespace spells { class Mechanics; }
namespace battle { class Unit; }

/// Damage of a hero's cast that lands on a stack other than the target after the cast has resolved: the spill of
/// overkill and the second hit of SPELL_SECOND_TARGET. It is no cast and no recipient of one: nothing that a cast
/// or its hits set off follows from it.
namespace secondarySpellHits
{
/// The hit on the stack, applied to a copy of it. It replays the impact of the spell.
BattleStackAttacked prepared(ServerCallback & server, const CBattleInfoCallback & battle,
	const spells::Mechanics & mechanics, const battle::Unit & target, int64_t damage);
void publish(ServerCallback & server, const CBattleInfoCallback & battle, StacksInjured & hits);

struct DLL_LINKAGE SecondHit
{
	uint32_t recipient = 0;
	int64_t damage = 0; ///< what the stack loses
	int32_t killed = 0;
	bool destroyed = false;
};

/// The share of the spell's damage that also hits the enemy nearest to the target, in percent; 0 for all but a hero's own cast.
DLL_LINKAGE int32_t percent(const spells::Mechanics & mechanics);
/// The second hit of this cast aimed so, or none.
DLL_LINKAGE std::optional<SecondHit> forecast(const spells::Mechanics & mechanics, const spells::Target & aim);

/// The stack to hit, chosen before the effects of the cast change the battlefield. None when the cast hits no enemy.
std::optional<uint32_t> chooseSecondTarget(const spells::Mechanics & mechanics, const spells::Target & aim,
	const spells::effects::Effects::EffectsToApply & effects);
/// Deals the second hit after the effects of the cast.
void strikeSecondTarget(ServerCallback & server, const CBattleInfoCallback & battle, const spells::Mechanics & mechanics,
	uint32_t recipient);
}
