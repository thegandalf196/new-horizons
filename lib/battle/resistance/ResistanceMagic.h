/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "ResistanceCollect.h"
#include "../../constants/EntityIdentifiers.h"

VCMI_LIB_NAMESPACE_BEGIN

class JsonNode;

/// One resolver for a magical hit under the Resistance rules: a spell, a
/// creature's magical attack or ability, a tick of damage over time. It reads
/// the target's Magic Resistance (its RESISTANCE bonuses and the bridged older
/// protections), the penetration of the hit, and Spell Grounding.
///
/// Immunities are not read here; the absolute checks stay where they are.
/// Hero and creature spell damage reaches it through magicHitFor() when the
/// captured rules opt in, ability damage through magicResistanceForAbility()
/// and a magical creature attack through magicResistanceForAttack().
namespace resistance
{
/// Who the damage answers to, which is what Spell Grounding asks.
enum class MagicOrigin : uint8_t
{
	/// A hero's cast and everything it leaves behind: the ticks of its damage
	/// over time, its obstacles, and the same spell after a mirror turned it.
	HERO_SPELL,
	CREATURE_SPELL,
	CREATURE_ABILITY,
	MAGIC_SHOT,
	/// A tick that no hero spell left: burn, ignition.
	PERIODIC,
	/// The Runic return of prevented damage. Not a mirrored spell.
	REFLECTED,
	/// A share of damage another stack already took: the Soul Chain link.
	TRANSFERRED
};

struct MagicHit
{
	const IBonusBearer * target = nullptr;
	/// Whose RESISTANCE_PENETRATION bonuses count; may be null.
	const IBonusBearer * dealer = nullptr;
	MagicOrigin origin = MagicOrigin::CREATURE_ABILITY;
	SpellID spell = SpellID::NONE;
	/// Captured New Horizons level of the spell; 0 when the hit is not a spell.
	int32_t spellLevel = 0;
	/// Points only this hit has: cast perks, a captured value, a mark on the target.
	int64_t penetrationOfTheHitBasisPoints = 0;
	/// The hit ignores Magic Resistance altogether, whatever the penetration cap.
	bool bypassesResistance = false;
	/// Spell Grounding does not stop the hit either: a named full bypass.
	bool passesGrounding = false;
	/// Magic Resistance the battlefield adds for this hit: rows computed from the battle.
	int64_t situationalBasisPoints = 0;
};

struct MagicHitRecord
{
	MagicHit hit;
	/// -1 until the hit is applied, and when the rules do not opt in.
	int32_t usedBasisPoints = -1;
	/// Damage the Magic Resistance or the Grounding kept out.
	int64_t prevented = 0;
	bool grounded = false;
};

/// True when Spell Grounding stops the damage of this hit: a hero spell whose
/// level is not above the target's SPELL_GROUNDING. Of several sources the
/// largest applies; they never add up. A mirrored hero spell is still a hero
/// spell of its level. Grounding does not depend on Resistance: a hit that
/// bypasses Resistance is still grounded, unless it is named to pass Grounding
/// as well.
DLL_LINKAGE bool groundsMagicHit(const MagicHit & hit);

/// The Magic Resistance the hit meets: sum, cap, then penetration clamped to
/// the captured cap. A target that ignores penetration loses none; a hit that
/// bypasses Resistance meets none.
DLL_LINKAGE int32_t usedForMagicHit(const Rules & rules, const MagicHit & hit);

/// Empty when the captured rules do not opt in to the Resistance rules.
DLL_LINKAGE std::optional<int32_t> usedForMagicHit(const JsonNode & magicRules, const MagicHit & hit);

/// The same resolution with its named sources, for the interface and the log.
DLL_LINKAGE std::optional<Breakdown> forMagicHit(const JsonNode & magicRules, const MagicHit & hit);

/// The record of the hit with its Magic Resistance and its Grounding decided,
/// before any damage is known. Empty when the rules do not opt in.
DLL_LINKAGE std::optional<MagicHitRecord> resolveMagicHit(const JsonNode & magicRules, const MagicHit & hit);

/// Applies a resolved record to one amount of damage and adds what was kept
/// out to the record. A record that was never resolved changes nothing.
DLL_LINKAGE int64_t applyResolvedMagicHit(MagicHitRecord & record, int64_t damage);

/// The damage that remains, and what happened in the record. Spell damage has
/// no minimum of 1. Without the Resistance rules the damage is returned as it
/// came and the record keeps -1.
DLL_LINKAGE int64_t applyMagicHit(const JsonNode & magicRules, MagicHitRecord & record, int64_t damage);
}

VCMI_LIB_NAMESPACE_END
