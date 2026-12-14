/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "ResistanceMath.h"

VCMI_LIB_NAMESPACE_BEGIN

class IBonusBearer;
class JsonNode;
struct Bonus;

/// Turns the bonus tree into what ResistanceMath resolves. This is the only
/// reader of the RESISTANCE and RESISTANCE_PENETRATION bonus types: combat,
/// previews, AI and the interface ask here, so they cannot disagree.
///
/// Under the Resistance rules attacks reach this through ResistanceAttack and
/// spells through ResistanceMagic; a game without the rules asks nothing here.
namespace resistance
{
/// Subtype that a RESISTANCE or RESISTANCE_PENETRATION bonus of this kind carries
/// ("resistanceMelee", "resistanceRanged", "resistanceMagic" in JSON).
DLL_LINKAGE BonusSubtypeID subtypeFor(Kind kind);

/// Text identifier of the Resistance's bonus description, which names it.
DLL_LINKAGE std::string descriptionTextId(Kind kind);

/// Player-facing name of what grants a bonus: its own description when it has
/// one, else the artifact, spell, creature, Skill or hero it comes from. Empty
/// when the source cannot be named; the interface then shows its own wording.
DLL_LINKAGE std::string sourceLabel(const Bonus & bonus);

/// One Source per RESISTANCE bonus of the kind that reaches the bearer, in
/// the order the bonus system returns them, values in basis points. None is situational: a
/// bonus is what the creature normally displays.
DLL_LINKAGE std::vector<Source> collect(const IBonusBearer & bearer, Kind kind);

/// Rule values a game captures; the engine holds no number of its own.
struct DLL_LINKAGE Rules
{
	/// Most Resistance one damage instance may ignore, in basis points. A
	/// ruleset that does not define it has no Resistance penetration.
	int32_t penetrationCapBasisPoints = 0;

	/// Reads `resistance.penetrationCapBasisPoints` of the captured magic rules.
	static Rules fromCapturedRules(const JsonNode & magicRules);

	bool operator==(const Rules &) const = default;
};

/// Flat points one damage instance removes from the target's effective
/// Resistance, after the cap on Resistance.
struct Penetration
{
	std::vector<Source> sources;
	/// Plain sum of every contribution.
	int64_t rawBasisPoints = 0;
	/// clamp(raw, 0, rule cap): what the damage instance applies.
	int32_t appliedBasisPoints = 0;

	bool capped() const { return rawBasisPoints > appliedBasisPoints; }
	bool operator==(const Penetration &) const = default;
};

/// Sums the dealer's RESISTANCE_PENETRATION bonuses of the kind with the
/// contributions only this damage instance has (a charge stored on the target,
/// a mark on the attack), then applies the captured cap to the total.
DLL_LINKAGE Penetration collectPenetration(const IBonusBearer * dealer, Kind kind, const Rules & rules,
	std::vector<Source> situational = {});

/// Sum, cap, then penetration, for one bearer and one kind. `situational` are
/// the contributions that depend on this attack or on the battlefield; they are
/// marked so and follow the bonus-borne ones.
DLL_LINKAGE Breakdown resolveFor(const IBonusBearer & bearer, Kind kind, const Penetration & penetration = {},
	std::vector<Source> situational = {});

/// The value a creature displays: the same resolution without situational
/// contributions and without penetration.
DLL_LINKAGE Breakdown displayed(const IBonusBearer & bearer, Kind kind);
}

VCMI_LIB_NAMESPACE_END
