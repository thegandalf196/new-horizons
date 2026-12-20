/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include <optional>

class CMap;
struct StartInfo;

namespace newHorizonsGovernors
{
/// Hall rule policy for a match with Governors off (owner decision, 2026-12-06):
/// vanilla Heroes III Hall Gold income and construction cost. The reduced Hall
/// values exist to leave room for governor projects, which an Off match lacks.
/// Set to true to keep the reduced Hall rules in Off matches instead.
inline constexpr bool GOVERNORS_OFF_KEEPS_REDUCED_HALLS = false;

/// Writes an explicit Governors request into the map's captured setting. The
/// legacy research preview is always cleared: Governors On replace it, Off removes both.
DLL_LINKAGE void applyGovernorsRequest(CMap & map, std::optional<bool> request);
/// Admits a new-game or campaign-chapter request before map objects initialize.
/// Loading a saved game never re-reads it.
DLL_LINKAGE void applyGovernorsStartOption(CMap & map, const StartInfo & start);
}
