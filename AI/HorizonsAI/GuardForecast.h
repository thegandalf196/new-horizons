/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include <cstdint>

class CCreatureSet;
class CGHeroInstance;
class CArmedInstance;

namespace horizons
{
/// Scale the existing casualty estimate for an ordinary open-field encounter.
/// Only quantifies ranged attrition before melee contact; bounded explicitly
/// because deployment, terrain, spells and tactical choices remain unknown.
struct GuardForecast
{
	uint64_t visibleStrength;
	double lossFactor;
};

DLL_LINKAGE GuardForecast forecastGuard(const CGHeroInstance & hero, const CCreatureSet & army, const CArmedInstance & defender);
}
