/*
 * MagicalPenetrationReaders.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "../../Global.h"

#include <cstdint>
#include <vector>

class IBattleInfo;
class JsonNode;
namespace battle { class Unit; }

namespace spells
{
/// Formula contributes 50% dynamically only when the battle admits its saved
/// token. Missing context retains the historical captured-array behavior.
/// Malformed ordinary contributors retain their fail-closed behavior; invalid
/// Formula metadata contributes no 50% while valid ordinary sources remain.
DLL_LINKAGE std::vector<int> capturedMdrPenetrations(const JsonNode & captured, uint32_t targetUnitId,
	const IBattleInfo * battle = nullptr);

/// Generic target-side relative penetration. No source/hero identity dispatch.
DLL_LINKAGE std::vector<int> targetMdrPenetrations(const battle::Unit & target);
}
