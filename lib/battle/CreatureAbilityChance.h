/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../Global.h"
#include <cstdint>
#include <string>
class IBonusBearer;
struct Bonus;
namespace creatureAbilityChance
{
struct Rounding
{
	int wholePercent = 0;
	int remainderBasisPoints = 0;
	bool operator==(const Rounding &) const = default;
};
/// No RNG. Native owns the optional fractional draw, then its unchanged biased stream.
DLL_LINKAGE Rounding rounding(const IBonusBearer & unit, int percentageChance);

/// The chance that a text names for this creature: with everything that raises or lowers it, as the server rolls it.
DLL_LINKAGE int effectiveBasisPoints(const IBonusBearer & unit, int basisPoints);
/// Whether the amount of the ability is a chance that effectiveBasisPoints applies to.
DLL_LINKAGE bool isChance(const Bonus & ability);
/// "24" or "12.5", for a text that brings its own percent sign.
DLL_LINKAGE std::string amountText(const IBonusBearer & unit, int percentageChance);
/// An authored description of an ability names its chance as "${val}".
DLL_LINKAGE std::string fillDescription(std::string text, const Bonus & ability, const IBonusBearer & unit);
}
