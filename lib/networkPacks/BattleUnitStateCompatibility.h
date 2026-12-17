/*
 * BattleUnitStateCompatibility.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "BattleChanges.h"

// Write-side envelope composition only; callers retain saving guards and prefixes.
namespace battleUnitStateCompatibility
{
template <typename Handler>
void validateForEnvelope(const UnitChanges & change, Handler & h)
{
	change.validateReceiptShapes();
	change.validateTimedSummonSerialization(h);
	change.validateOverwatchSerialization(h);
	change.validateFrozenSerialization(h);
	change.validateConfusionSerialization(h);
	change.validateDreadCavalrySerialization(h);
	change.validateOpportunistSerialization(h);
}
}
