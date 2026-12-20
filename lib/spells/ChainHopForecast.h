/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "ISpellMechanics.h"

VCMI_LIB_NAMESPACE_BEGIN

namespace spells
{
/// One recipient of a chain spell's direct damage, in hop order.
struct ChainHop
{
	const battle::Unit * unit = nullptr;
	int32_t hopNumber = 0;
	int64_t damage = 0;
	int64_t kills = 0;
};

/// What the cast deals each recipient of the spell's direct damage (Chain
/// Lightning hops). Each share is what the recipient adds to the effect's
/// running total, from the same per-recipient resolver as the cast, so that
/// recipient's Magic Resistance, element protection and immunity count.
/// Empty when the spell has no direct damage effect.
DLL_LINKAGE std::optional<std::vector<ChainHop>> chainHopForecast(const Mechanics & mechanics, const Target & aim);
}

VCMI_LIB_NAMESPACE_END
