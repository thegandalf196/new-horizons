/*
 * Part of VCMI / New Horizons.
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#pragma once

#include <optional>
#include <set>
#include <string>
#include <string_view>
#include "NewHorizonsCastleAdventureSpecialties.h"

class JsonNode;
class CHero;
class CGHeroInstance;

namespace newHorizonsHeroes
{
struct SpecialtyPresentation;

/// Yog's Staffbreaker: each accepted enemy hero spell gives one stack, up to
/// `maximumStacks`; his next Order consumes them all. Each stack is worth
/// `efficiencyPercent + efficiencyPercentPerLevel x hero level` percentage points
/// of Command Efficiency (11 at level 1, 30 at level 20 for 10 + level).
struct DLL_LINKAGE StaffbreakerRules
{
	int efficiencyPercent = 0;
	int efficiencyPercentPerLevel = 0;
	int maximumStacks = 0;
	int percentPerStack(int level) const;
	bool operator==(const StaffbreakerRules &) const = default;
};

/// Revised Stronghold specialties, captured under `revisedSpecialties` (format
/// 1166 documents). An absent row keeps that hero's historical specialty, so a
/// world captured before the row existed (a 0.93.2 save) keeps Concussive Shot.
struct BattleHungryRules
{
	int charges = 0;
	int levelsPerAdditionalCharge = 0;
	int maximumCharges = 0;
	bool operator==(const BattleHungryRules &) const = default;
};
struct StrongmanRules
{
	int basePercent = 0;
	int percentOfBasePerLevel = 0;
	int primaryPointsPerBonus = 0; // Positive in Terek's revised capture. The damage fields belong to historical captures.
	bool operator==(const StrongmanRules &) const = default;
};
struct SpoilsOfRageRules
{
	int maximumGems = 0;
	int levelsPerAdditionalGem = 0;
	bool operator==(const SpoilsOfRageRules &) const = default;
};
struct DLL_LINKAGE StrongholdSpecialtyRules
{
	std::set<std::string, std::less<>> levelScalingHeroes;
	std::optional<StaffbreakerRules> staffbreaker; // Yog
	std::optional<BattleHungryRules> battleHungry;
	std::optional<LevelScaledValue> vendetta;
	std::optional<StrongmanRules> strongman;
	std::optional<LevelScaledValue> spiritTeacher;
	std::optional<LevelScaledValue> victorsMomentum;
	std::optional<LevelScaledValue> fireballPower;
	std::optional<SpoilsOfRageRules> spoilsOfRage;
	bool operator==(const StrongholdSpecialtyRules &) const = default;
};

/// Validates the Stronghold children of an already field-checked `revisedSpecialties` row.
DLL_LINKAGE bool requiresStrongholdSpecialtyFormat(const JsonNode & document);
DLL_LINKAGE void validateStrongholdSpecialtyRows(const JsonNode & row);
DLL_LINKAGE StrongholdSpecialtyRules strongholdSpecialtyRules(const JsonNode & development);
/// Independent captured opt-ins for retained Stronghold growth. Missing heroes
/// keep their preceding formulas, even when generic levelScaling was captured.
DLL_LINKAGE void validateStrongholdLevelScalingRow(const JsonNode & row);
DLL_LINKAGE bool strongholdLevelScalingEnabled(const JsonNode & development, std::string_view heroKey);
DLL_LINKAGE bool strongholdLevelScalingEnabled(const CGHeroInstance & hero, std::string_view heroKey);
/// Preserve unrelated ordinary growth while enforcing the matching Stronghold
/// opt-in and keeping retired Yog's Concussive Shot on its historical formula.
DLL_LINKAGE bool ordinaryLevelScalingEnabled(const JsonNode & development,
	std::string_view heroKey, std::string_view coefficient);
DLL_LINKAGE bool ordinaryLevelScalingEnabled(const CGHeroInstance & hero,
	std::string_view heroKey, std::string_view coefficient);

/// The captured rule when this hero is Yog in a world that captured Staffbreaker.
DLL_LINKAGE std::optional<StaffbreakerRules> staffbreakerRules(const CGHeroInstance * hero);
/// Percentage points per stack at the hero's current level; 0 when inactive.
DLL_LINKAGE int staffbreakerPercentPerStack(const CGHeroInstance * hero);
DLL_LINKAGE const StrongholdSpecialtyRules * strongholdRules(const CGHeroInstance *, const char * heroKey);
DLL_LINKAGE int victorsMomentumDamagePermille(const CGHeroInstance * hero);
DLL_LINKAGE int spoilsOfRageGemLimit(const CGHeroInstance * hero);

/// True when a captured Stronghold row replaces this hero's whole historical specialty.
DLL_LINKAGE bool strongholdSpecialtyRetiresHistorical(const CGHeroInstance & hero);
DLL_LINKAGE bool resolveStrongholdSpecialtyPresentation(const CHero & hero, const JsonNode & development,
	const CGHeroInstance * capturedHero, SpecialtyPresentation & result);
}
