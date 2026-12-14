/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "ResistanceTypes.h"

VCMI_LIB_NAMESPACE_BEGIN

class IBonusBearer;
struct Bonus;

/// The bridge from the older magical protection bonus types to Magic
/// Resistance. Game data and code still grant SPELL_DAMAGE_REDUCTION (percent),
/// SPELL_DAMAGE_REDUCTION_BASIS_POINTS and MAGIC_RESISTANCE (percent), because a
/// game without the Resistance rules reads them as it always did. Under the
/// Resistance rules each such bonus that covers every school is one Magic
/// Resistance source; when content flips, each producer grants RESISTANCE
/// itself and this bridge is deleted.
///
/// A bonus limited to one school is not bridged: it is not one statistic for
/// all magical damage. Nothing calls the bridge yet.
namespace resistance
{
/// True for a bonus the bridge reads as Magic Resistance.
DLL_LINKAGE bool magicBridged(const Bonus & bonus);

/// The Magic Resistance of one older bonus in basis points, at most the cap.
/// Zero for a bonus the bridge does not count.
DLL_LINKAGE int32_t magicBridgedValue(const Bonus & bonus);

/// Sum over the bearer's older magical protection bonuses: plain and base
/// values add, and of the values that claim "the largest only" the largest is
/// added once. A list is asked for only when the bearer may carry the type.
DLL_LINKAGE int64_t magicBridgedBasisPoints(const IBonusBearer & bearer);

/// The same as named sources, in the order the bonus system returns them.
DLL_LINKAGE void appendMagicBridgedSources(const IBonusBearer & bearer, std::vector<Source> & sources);
}

VCMI_LIB_NAMESPACE_END
