/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "ResistanceCollect.h"

#include <optional>

VCMI_LIB_NAMESPACE_BEGIN

struct DamageAttackInfo;

/// The Resistance an ordinary physical attack meets. A battle uses it when its
/// captured magic rules are the current ruleset and carry a `resistance` block;
/// a battle without the block (every game started before the block existed, and
/// every game started from rules that do not define it) keeps the older
/// physical protection and its own cap, and nothing here is consulted.
namespace resistance
{
constexpr int RULES_VERSION = 1;

/// True when the captured magic rules are the current ruleset and opt in to the
/// Resistance rules.
DLL_LINKAGE bool rulesActive(const JsonNode & magicRules);

/// Stacking key of the Health each Living Armor gains under the Resistance rules.
inline constexpr std::string_view SUMMON_HEALTH_STACKING = "new-horizons:resistance.summonHealth";

/// Living Armor and Phantoms lose half of what their older protection kept out
/// (75% becomes 50), so under the Resistance rules they are twice as durable:
/// each Living Armor has double Health (same number, same damage) and a Phantom
/// has double Integrity. 2 under the rules, 1 in any other battle.
DLL_LINKAGE int summonHealthFactor(const JsonNode & magicRules);

/// Refuses a malformed `resistance` block and one in an older magic ruleset.
/// Rules without the block are valid, whatever their ruleset.
DLL_LINKAGE void validateRules(const JsonNode & magicRules);

/// Melee or Ranged, from the kind the attack was given when its payload was
/// prepared (battle::damageKind of the BattleAttackInfo, the one derivation).
/// Empty for an attack that deals no physical creature damage or answers to
/// Magic Resistance, which is resolved elsewhere, and for a payload that names
/// no kind.
DLL_LINKAGE std::optional<Kind> kindOfAttack(const DamageAttackInfo & attack);

/// Protection that depends on this attack and is therefore not a bonus the
/// defender displays: the sources of ResistanceSources.h (Skills, perks,
/// Orders, specialties, stance and battlefield) and the defender's bonuses of
/// the older protection types, each with its final value (ResistanceBonusBridge.h).
/// Each is one additive contribution in basis points.
DLL_LINKAGE std::vector<Source> attackSources(const DamageAttackInfo & attack, Kind kind);

/// What only this attack pierces with, beside the attacker's own bonuses.
DLL_LINKAGE std::vector<Source> attackPenetrationSources(const DamageAttackInfo & attack, Kind kind);

/// Sum of attackSources() without building the list or naming anything.
DLL_LINKAGE int64_t attackBasisPoints(const DamageAttackInfo & attack, Kind kind);

/// Full explanation of the Resistance this attack meets: the defender's
/// bonuses, then the attack's own sources, the cap, then the attacker's
/// penetration. Empty for a non-physical attack.
DLL_LINKAGE std::optional<Breakdown> forAttack(const DamageAttackInfo & attack, const Rules & rules);

/// The one number damage applies, equal to forAttack().usedBasisPoints, or -1
/// when the attack is not physical. No list is built and no text translated.
DLL_LINKAGE int32_t usedForAttack(const DamageAttackInfo & attack, const Rules & rules);

/// The same number for a battle's captured magic rules, and -1 when they do not
/// opt in. A bonus list is asked for only when the unit's presence bits say the
/// bonus type may be there, and the penetration cap is read from the rules only
/// when the attacker may carry penetration.
DLL_LINKAGE int32_t usedForAttack(const DamageAttackInfo & attack, const JsonNode & magicRules);
}

VCMI_LIB_NAMESPACE_END
