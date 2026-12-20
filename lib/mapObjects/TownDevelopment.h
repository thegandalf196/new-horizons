/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

class CBuilding;
class CGTownInstance;
class JsonNode;

namespace newHorizonsTowns
{
inline constexpr int MAX_DEVELOPMENT_LEVEL = 30;

/// A town's weighted, constructed share of its faction's infrastructure, on a 1–30 scale.
DLL_LINKAGE int developmentLevel(const CGTownInstance & town);
DLL_LINKAGE int requiredConstructionLevel(const CGTownInstance & town, const CBuilding & building);
DLL_LINKAGE bool meetsConstructionLevel(const CGTownInstance & town, const CBuilding & building);
DLL_LINKAGE void validateTownConstructionOverrides(const JsonNode & input, bool supported);
}
