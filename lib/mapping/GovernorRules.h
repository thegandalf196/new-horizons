/* Part of VCMI engine; GNU General Public License v2.0 or later. */
#pragma once
class JsonNode;
namespace governors
{
DLL_LINKAGE void validateTerrainProvisioningSerialization(const JsonNode & rules, bool supported);
/// Whether a captured rule belongs to the project expansion policy, which save format 1193 introduced.
DLL_LINKAGE bool projectExpansionRule(std::string_view key);
/// Format level 0 predates the expansion, 1 is the project expansion and 2 adds the faction programs.
DLL_LINKAGE void validateProjectExpansionSerialization(const JsonNode & rules, int formatLevel);
DLL_LINKAGE void validateRules(const JsonNode & rules, bool supported, bool tracksSupported = true,
	bool developmentExperienceSupported = true, bool terrainProvisioningSupported = true, int expansionLevel = 2);
}
