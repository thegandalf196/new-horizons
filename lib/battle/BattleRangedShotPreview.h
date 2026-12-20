/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include <cstdint>

namespace battle
{
/// The outcome of an ordinary shot at one hex, as CBattleInfoCallback::battleRangedShotPreview decides it.
enum class RangedShotPreview : uint8_t
{
	FULL,       ///< possible, with no distance, wall or adjacent-target reduction
	REDUCED,    ///< possible, reduced by at least one of those rules
	IMPOSSIBLE  ///< not possible
};
}
