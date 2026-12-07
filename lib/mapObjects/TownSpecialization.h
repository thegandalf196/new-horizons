/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../constants/EntityIdentifiers.h"

#include <optional>

class CGTownInstance;
class CMap;
class IGameSettings;
class JsonNode;
class JsonSerializeFormat;
namespace vstd { class RNG; }

namespace newHorizonsTowns
{
struct DLL_LINKAGE Specialization
{
	std::string name;
	int governorExperience = 0;
	GameResID resource;
	int dailyResource = 0;
	CreatureID creature;
	int weeklyGrowth = 0;
	/// Governor experience with nobody to receive it: the match has Governors off.
	bool inactiveWithoutGovernors = false;

	std::string description() const;
};

inline constexpr auto SPECIALIZATION_SETTING = "specializations";

DLL_LINKAGE std::optional<Specialization> specialization(const CGTownInstance & town);
void serializeSpecializationId(JsonSerializeFormat & handler, std::string & id);
bool hasSpecializedTowns(const CMap & map);
void captureSpecializations(CMap & map);
DLL_LINKAGE void assignRandomSpecializations(CMap & map, vstd::RNG & random);
void validateSpecializationRules(const JsonNode & rules, bool supported = true);
void validateTownSpecialization(const CGTownInstance & town, const IGameSettings & settings);
DLL_LINKAGE void validateMapSpecializations(const CMap & map, bool supported);
DLL_LINKAGE void validateSpecializationOverrides(const JsonNode & overrides, bool supported);
}
