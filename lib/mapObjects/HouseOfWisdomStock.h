/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../constants/EntityIdentifiers.h"
#include <cstddef>
#include <vector>

class IGameInfoCallback;
class JsonNode;

namespace newHorizonsHouseOfWisdom
{
inline constexpr std::size_t INITIAL_STOCK_SIZE = 6;
DLL_LINKAGE bool candidate(const JsonNode & magicRules, SpellID spell, const IGameInfoCallback & callback);
DLL_LINKAGE std::vector<SpellID> candidates(const JsonNode & magicRules, const IGameInfoCallback & callback);
}
