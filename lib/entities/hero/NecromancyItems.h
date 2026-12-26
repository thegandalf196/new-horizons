/*
 * NecromancyItems.h, part of VCMI engine
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#pragma once

#include <cstdint>

class CGHeroInstance;

/// Worn items in the Necromancy of the New Horizons rules.
namespace newHorizonsNecromancy
{
struct NecromancyResult;
/// Single items together raise at most this many percentage points more of the fallen.
/// What a combined artifact adds of its own comes on top.
inline constexpr int32_t MAX_ITEM_PERCENTAGE_POINTS = 15;

/// The rank at which the hero raises Skeletons: the Skill's, or without the Skill the rank
/// a worn item lends. 0 when the hero raises none, and for a hero outside these rules.
DLL_LINKAGE int raisingRank(const CGHeroInstance & hero);
/// Percentage points from worn items, within that limit.
DLL_LINKAGE int32_t itemPercentagePoints(const CGHeroInstance & hero);
/// Whether the Homeland Regalia works on the Necromancy of this hero.
DLL_LINKAGE bool strengthensNecromancy(const CGHeroInstance & hero);
/// The same creatures, one in ten of them a Wight instead of a Skeleton.
DLL_LINKAGE NecromancyResult withWights(const NecromancyResult & raised);
}
