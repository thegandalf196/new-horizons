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
	PlayerColor caster, SpellID cast, SpellID effect, SetStackEffect &,
	const std::map<uint32_t, int32_t> * resistanceAtCastStart = nullptr);
/// Adds the Magic Resistance each recipient of the packet holds now, for those
/// not listed yet: a cast that lands its bonuses one packet at a time keeps the
/// value from before its first bonus, so the cast never shrinks its own effects.
DLL_LINKAGE void noteResistanceAtCastStart(const CBattleInfoCallback &, const SetStackEffect &,
	std::map<uint32_t, int32_t> & resistanceAtCastStart);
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
	/// How much of that Magic Resistance shortens an effect that lasts rounds, percent.
	int32_t durationSharePercent = 100;
	/// Magic Resistance a recipient held when the cast began; one not listed is read now.
	const std::map<uint32_t, int32_t> * resistanceAtCastStart = nullptr;
};

struct EffectReport
{
	/// Bonuses whose value or duration changed.
	int32_t reduced = 0;
	/// Rows the captured table lacks, each named once; such an effect shortens as an on/off one.
	std::vector<std::string> missingRows;
};

/// The terms of one cast. The caster's Precise Casting and Insistent floor
/// count only for a hero's own cast, never for a mirrored or Runic copy.
DLL_LINKAGE EffectCast effectCastFor(const Mechanics &, const CBattleInfoCallback &,
	PlayerColor caster, SpellID cast, SpellID effect);

/// Under the Resistance rules each effect of this cast (its spell or its
/// declared effect spell) left on a unit of another owner, or on any unit when
/// the caster cannot be named, shrinks by that unit's Magic Resistance at this
/// moment, as its row in the captured effect table says: a numeric row scales
/// the listed bonus values and keeps the rounds, an on/off row shortens the
/// rounds and keeps the values. A timed effect without a row shortens like an
/// on/off one and is logged once. An effect the unit already holds unchanged
/// is a stored result and is not shrunk again. Without the rules, or for a
/// beneficial or non-magical spell, the packet is left as it is.
DLL_LINKAGE EffectReport resistAppliedEffects(const CBattleInfoCallback &, const EffectCast &, SetStackEffect &);
/// The same for a mechanics' cast; reads nothing more when the rules are absent.
DLL_LINKAGE EffectReport resistAppliedEffects(const Mechanics &, const CBattleInfoCallback &,
	PlayerColor caster, SpellID cast, SpellID effect, SetStackEffect &,
	const std::map<uint32_t, int32_t> * resistanceAtCastStart = nullptr);
/// A magnitude or a number of rounds the producer of a hostile effect resolves
/// itself (Frailty's addition, Polymorph's rounds, a preview's rounds), shrunk
/// by the target's Magic Resistance as the row of rowKey says and with the
/// caster's perks, exactly as the walker shrinks a built bonus. Unchanged
/// without the rules, for a beneficial, non-magical or own-side cast, and for
/// a row of another kind.
DLL_LINKAGE int64_t resistedCastMagnitude(const Mechanics &, const CBattleInfoCallback &,
	const battle::Unit & target, const std::string & rowKey, int64_t magnitude);
DLL_LINKAGE int32_t resistedCastRounds(const Mechanics &, const CBattleInfoCallback &,
	const battle::Unit & target, const std::string & rowKey, int32_t rounds);
/// The percentage of a hostile mark (a bonus of type NONE whose value is its
/// percentage, or a mark computed where it is read) that lands on the target:
/// its `status:<name>` row applied with the target's Magic Resistance now.
/// Without the rules, or for a target of the mark's own side, the percentage
/// as given.
DLL_LINKAGE int32_t resistedMarkPercent(const CBattleInfoCallback &, const battle::Unit & target,
	PlayerColor markOwner, std::string_view statusName, int32_t percent);
}
