/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../constants/EntityIdentifiers.h"

#include <optional>
#include <string>

class CGTownInstance;
class CMap;
class IGameSettings;
class JsonNode;
class JsonSerializeFormat;
namespace vstd { class RNG; }

namespace newHorizonsTowns
{
enum class SpecializationEffect
{
	NONE,
	RESOURCES,
	CREATURE_GROWTH,
	GOVERNOR_EXPERIENCE,
	MARKETPLACE_COUNT,
	HERO_HIRE_DISCOUNT,
	THIEVES_GUILD_COUNT,
	CONSTRUCTION_DISCOUNT,
	RECRUIT_DISCOUNT,
	MACHINE_PRICE,
	VISIT_MOVEMENT,
	WEEKLY_VISIT_EXPERIENCE
};

/// What a specialization does. Prices, income and growth ask only for this.
struct DLL_LINKAGE SpecializationRule
{
	SpecializationEffect effect = SpecializationEffect::NONE;
	int governorExperience = 0;
	GameResID resource;
	int dailyResource = 0;
	int weeklyResource = 0;
	bool requiresResourceSilo = false;
	bool resourceSiloBuilt = true;
	CreatureID creature;
	int weeklyGrowth = 0;
	int marketplaceCount = 0;
	int heroHireDiscountPercent = 0;
	int thievesGuildCount = 0;
	int constructionDiscountPercent = 0;
	int recruitDiscountPercent = 0;
	ArtifactID machineArtifact;
	ArtifactID machineDisplayArtifact;
	int machinePricePercent = 0;
	int visitMovementPercent = 0;
	int weeklyVisitExperience = 0;
	bool prerequisiteBuilt = true;
	bool weeklyVisitClaimed = false;
	/// Governor experience with nobody to receive it: the match has Governors off.
	bool inactiveWithoutGovernors = false;

	/// Daily resource income actually active today (zero if Resource Silo is required and not built).
	bool resourceProductionActive() const { return !requiresResourceSilo || resourceSiloBuilt; }
	int activeDailyResource() const { return resourceProductionActive() ? dailyResource : 0; }
	int activeWeeklyResource() const { return resourceProductionActive() ? weeklyResource : 0; }
};

/// The rule with the texts a window shows; finding them searches the town names.
struct DLL_LINKAGE Specialization : SpecializationRule
{
	std::string id;
	std::string name;
	std::string lore;

	std::string description() const;
};

inline constexpr auto SPECIALIZATION_SETTING = "specializations";
inline constexpr auto SPECIALIZATION_NONE_OVERRIDE = "none";

DLL_LINKAGE std::optional<Specialization> specialization(const CGTownInstance & town);
/// The same specialization without its texts.
DLL_LINKAGE std::optional<SpecializationRule> specializationRule(const CGTownInstance & town);
DLL_LINKAGE bool isTownNameMode(const IGameSettings & settings);
DLL_LINKAGE bool rulesRequireFormat1204(const JsonNode & rules);
void serializeSpecializationId(JsonSerializeFormat & handler, std::string & id);
void retainLoreBeforeRename(CMap & map, const CGTownInstance & town);
bool hasSpecializedTowns(const CMap & map);
void captureSpecializations(CMap & map);
DLL_LINKAGE void initTownNamesAndSpecializations(CMap & map, vstd::RNG & random);
DLL_LINKAGE void assignTownNameSpecializations(CMap & map);
DLL_LINKAGE void assignRandomSpecializations(CMap & map, vstd::RNG & random);
DLL_LINKAGE void validateSpecializationRules(const JsonNode & rules, bool supported = true, bool nameModeSupported = true);
void validateTownSpecialization(const CGTownInstance & town, const IGameSettings & settings, bool nameModeSupported = true);
DLL_LINKAGE void validateMapSpecializations(const CMap & map, bool supported, bool nameModeSupported = true);
DLL_LINKAGE void validateSpecializationOverrides(const JsonNode & overrides, bool supported, bool nameModeSupported = true);

namespace detail
{
bool matchesFaction(const CGTownInstance & town, const JsonNode & definition);
bool matchesCreatureLine(const CGTownInstance & town, const SpecializationRule & specialization);
SpecializationRule resolveDefinition(const JsonNode & definition);
std::string resolveName(const JsonNode & definition);
std::string resolveLore(const CGTownInstance & town, const JsonNode & rules, const std::string & id);
}
}
