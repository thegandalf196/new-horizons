/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/entities/hero/NewHorizonsCapabilityRules.h"
#include <optional>
#include <string>

class CGHeroInstance;

/// Right-click texts of the hero window's Siege and Supply cells.
namespace heroCapabilityText
{
std::string siege(const CGHeroInstance & hero, const std::optional<newHorizonsHeroes::SiegeCapabilities> & capabilities);
std::string supply(const CGHeroInstance & hero, const std::optional<newHorizonsHeroes::SiegeCapabilities> & capabilities);
}
