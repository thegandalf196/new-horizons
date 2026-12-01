/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../json/JsonNode.h"
#include "../../constants/EntityIdentifiers.h"
#include <vector>

namespace newHorizonsHeroes
{
DLL_LINKAGE void validateFactionEquipmentShop(const JsonNode & shop);
/// Presence, including malformed values, claims the equipment save boundary.
DLL_LINKAGE bool requiresFactionEquipmentFormat(const JsonNode & rules);
DLL_LINKAGE void validateFactionEquipmentSerialization(const JsonNode & rules, bool supported);
DLL_LINKAGE std::vector<ArtifactID> capabilityWarMachineShopInventory(const JsonNode & rules, FactionID faction);
/// A faction's favoured machine discount covers that machine and, for the Ammo Cart,
/// every local Cart variant. Local Tent variants keep their ordinary price.
DLL_LINKAGE bool favoredMachineCovers(ArtifactID favored, ArtifactID offered);
}
