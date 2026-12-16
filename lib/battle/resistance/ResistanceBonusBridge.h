/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "ResistanceTypes.h"

VCMI_LIB_NAMESPACE_BEGIN

struct Bonus;
class IBonusBearer;
class JsonNode;

/// The bridge from the two older protection bonus types to Resistance. Game
/// data and code still grant GENERAL_DAMAGE_REDUCTION (percent) and
/// PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS, because a game without the
/// Resistance rules reads them as it always did. Under the Resistance rules
/// each such bonus is one Resistance source with its final value; when content
/// flips, each producer grants RESISTANCE itself and this bridge is deleted.
namespace resistance
{
/// The stacking key a Shield of Chaos cast with Paradox Shield gives its
/// bonuses under the Resistance rules: the shielded stack ignores penetration.
constexpr std::string_view PARADOX_SHIELD_STACKING = "new-horizons:chaosMagic.paradoxShield";

/// The final Resistance value of one older protection bonus in basis points,
/// before the cap. Zero for a bonus the bridge does not count. The level of the
/// bearer's hero feeds the specialties that grow with it (0 when unknown: the
/// value at its base).
DLL_LINKAGE int32_t bridgedValue(const Bonus & bonus, int heroLevel = 0);

/// True when the bonus protects against the kind (its subtype and effect range).
DLL_LINKAGE bool bridgedAgainst(const Bonus & bonus, Kind kind);

/// True for a bonus the Shield of Chaos spell itself granted. Only such a
/// bonus is read with the spell's formula; a "largest only" value from anything
/// else keeps its own number.
DLL_LINKAGE bool isShieldOfChaos(const Bonus & bonus);

/// Sum over the bearer's older protection bonuses: plain and base values add,
/// and of the values that claim "the largest only" the largest is added once.
/// A list is asked for only when the bearer may carry the type.
DLL_LINKAGE int64_t bridgedBasisPoints(const IBonusBearer & bearer, Kind kind, int heroLevel = 0);

/// The same as named sources, appended in the order the bonus system returns
/// them. A label is the name of the source without the number its older
/// description carried.
DLL_LINKAGE void appendBridgedSources(const IBonusBearer & bearer, Kind kind, std::vector<Source> & sources, int heroLevel = 0);

/// The Earth tide under the Resistance rules: its Resistance is 10 / 15 / 20
/// (the bridge's rule) and the rest of the older 15 / 25 / 35 becomes +2 / +4 /
/// +6 Defense, half of it for a tide at half strength. Appends that Defense to
/// the bonuses of a tide round, with the timing and the stacking key of the
/// Earth tide bonus it finds there, in a battle whose captured rules use
/// Resistance; does nothing in any other battle.
DLL_LINKAGE void appendEarthTideDefense(const JsonNode & magicRules, std::vector<Bonus> & tideBonuses);
/// The two halves of an older Earth tide value, for texts: its Resistance and its Defense.
DLL_LINKAGE int32_t earthTideResistanceBasisPoints(int32_t olderBasisPoints);
DLL_LINKAGE int32_t earthTideDefense(int32_t olderBasisPoints);

/// Paradox Shield makes a shielded stack ignore penetration, of every kind:
/// true when the bearer holds a Shield of Chaos bonus cast with it.
DLL_LINKAGE bool ignoresPenetration(const IBonusBearer & bearer);
}

VCMI_LIB_NAMESPACE_END
