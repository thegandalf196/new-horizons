/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../Global.h"
#include "../constants/EntityIdentifiers.h"
struct Bonus;
struct SetStackEffect;
class CBattleInfoCallback;
namespace battle
{
class Unit;
}
namespace spells
{
class Mechanics;
/// Finishes a cast's effect packet before it is applied: stamps who cast each
/// effect and, under the Resistance rules, shrinks the hostile ones with the
/// recipient's Magic Resistance (resistAppliedEffects below).
DLL_LINKAGE void stampSpellEffectOrigins(const Mechanics &, const CBattleInfoCallback &,
	PlayerColor caster, SpellID cast, SpellID effect, SetStackEffect &);
/// Current accepted effect ownership, shared by packets and numeric previews.
DLL_LINKAGE void stampSpellBonusProvenance(Bonus &, SpellID cast, SpellID effect,
	PlayerColor caster, PlayerColor recipient);

/// What decides how far the hostile effects of one cast shrink.
struct EffectCast
{
	PlayerColor casterOwner = PlayerColor::CANNOT_DETERMINE;
	SpellID castSpell = SpellID::NONE;
	SpellID effectSpell = SpellID::NONE;
	/// Effect table keys of the two spells.
	std::string castKey;
	std::string effectKey;
	/// A beneficial spell is never reduced, not even on an enemy.
	bool beneficial = false;
	/// Only a magical effect meets Magic Resistance.
	bool magical = true;
	/// Precise Casting: points taken from the Magic Resistance an effect meets.
	int32_t penetrationBasisPoints = 0;
	/// Insistent Formula: the share of an effect that is always kept; 0 for none.
	int32_t floorPercent = 0;
};

struct EffectReport
{
	/// Bonuses whose value or duration changed.
	int32_t reduced = 0;
	/// Rows the captured table lacks, each named once; such an effect lands whole.
	std::vector<std::string> missingRows;
};

/// The terms of one cast. The caster's Precise Casting and Insistent floor
/// count only for a hero's own cast, never for a mirrored or Runic copy.
DLL_LINKAGE EffectCast effectCastFor(const Mechanics &, const CBattleInfoCallback &,
	PlayerColor caster, SpellID cast, SpellID effect);

/// Under the Resistance rules each effect a hostile cast leaves on a unit of
/// another owner shrinks by that unit's Magic Resistance at this moment, as its
/// row in the captured effect table says: a numeric row scales the listed
/// bonus values and keeps the rounds, an on/off row shortens the rounds and
/// keeps the values. Without the rules, or for a beneficial or non-magical
/// spell, the packet is left as it is. A timed effect without a row lands
/// whole and is reported once in the log.
DLL_LINKAGE EffectReport resistAppliedEffects(const CBattleInfoCallback &, const EffectCast &, SetStackEffect &);
/// The same for a mechanics' cast; reads nothing more when the rules are absent.
DLL_LINKAGE EffectReport resistAppliedEffects(const Mechanics &, const CBattleInfoCallback &,
	PlayerColor caster, SpellID cast, SpellID effect, SetStackEffect &);
/// The percentage of a hostile mark (a bonus of type NONE whose value is its
/// percentage, or a mark computed where it is read) that lands on the target:
/// its `status:<name>` row applied with the target's Magic Resistance now.
/// Without the rules, or for a target of the mark's own side, the percentage
/// as given.
DLL_LINKAGE int32_t resistedMarkPercent(const CBattleInfoCallback &, const battle::Unit & target,
	PlayerColor markOwner, std::string_view statusName, int32_t percent);
}
