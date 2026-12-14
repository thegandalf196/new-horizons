/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "ResistanceTypes.h"

VCMI_LIB_NAMESPACE_BEGIN

struct Bonus;
class IBonusBearer;

/// The bridge from the two older protection bonus types to Resistance. Game
/// data and code still grant GENERAL_DAMAGE_REDUCTION (percent) and
/// PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS, because a game without the
/// Resistance rules reads them as it always did. Under the Resistance rules
/// each such bonus is one Resistance source with its final value; when content
/// flips, each producer grants RESISTANCE itself and this bridge is deleted.
namespace resistance
{
/// The final Resistance value of one older protection bonus in basis points,
/// before the cap. Zero for a bonus the bridge does not count.
DLL_LINKAGE int32_t bridgedValue(const Bonus & bonus);

/// True when the bonus protects against the kind (its subtype and effect range).
DLL_LINKAGE bool bridgedAgainst(const Bonus & bonus, Kind kind);

/// Sum over the bearer's older protection bonuses: plain and base values add,
/// and of the values that claim "the largest only" the largest is added once.
/// A list is asked for only when the bearer may carry the type.
DLL_LINKAGE int64_t bridgedBasisPoints(const IBonusBearer & bearer, Kind kind);

/// The same as named sources, appended in the order the bonus system returns them.
DLL_LINKAGE void appendBridgedSources(const IBonusBearer & bearer, Kind kind, std::vector<Source> & sources);

/// Paradox Shield makes a shielded stack ignore penetration. The older data
/// has no marker for it, so nothing ignores penetration until content grants one.
DLL_LINKAGE bool ignoresPenetration(const IBonusBearer & bearer);
}

VCMI_LIB_NAMESPACE_END
