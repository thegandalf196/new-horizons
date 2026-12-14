/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "ResistanceCollect.h"

VCMI_LIB_NAMESPACE_BEGIN

/// The numbers of a Resistance without its explanation. A hit asks here: no
/// source list is built and no text is translated. The sums are the ones
/// ResistanceCollect.h explains, taken from the same bonus selection, so the
/// value combat applies and the breakdown the interface shows cannot differ.
namespace resistance
{
/// The value contract of RESISTANCE and RESISTANCE_PENETRATION bonuses: a
/// plain additive value (ADDITIVE_VALUE) in basis points that holds for every
/// attack (effect range NO_LIMIT). Empty when the bonus keeps it, else the
/// sentence a content author reads. The JSON loader refuses a bonus that
/// breaks it; a bonus built in code that breaks it is not counted.
DLL_LINKAGE std::string contractViolation(BonusValueType valueType, BonusLimitEffect effectRange);

/// True when the bonus keeps the value contract and is therefore counted.
DLL_LINKAGE bool isCounted(const Bonus & bonus);

/// Plain sum of the bearer's counted RESISTANCE bonuses of the kind. May be
/// negative or above the cap.
DLL_LINKAGE int64_t rawBasisPointsOf(const IBonusBearer & bearer, Kind kind);

/// The displayed statistic: clamp(raw, 0, cap).
DLL_LINKAGE int32_t effectiveBasisPointsOf(const IBonusBearer & bearer, Kind kind);

/// What one damage instance removes from the target's Resistance: the dealer's
/// counted RESISTANCE_PENETRATION bonuses plus the points only this instance
/// has, clamped to the captured cap. Equals collectPenetration().appliedBasisPoints.
DLL_LINKAGE int32_t penetrationBasisPointsOf(const IBonusBearer * dealer, Kind kind, const Rules & rules,
	int64_t situationalBasisPoints = 0);

/// The Resistance one damage instance meets: sum with the situational points,
/// cap, then penetration. Equals resolveFor().usedBasisPoints and is what
/// applyToDamage takes.
DLL_LINKAGE int32_t usedBasisPointsOf(const IBonusBearer & bearer, Kind kind, int32_t penetrationBasisPoints = 0,
	int64_t situationalBasisPoints = 0);
}

VCMI_LIB_NAMESPACE_END
