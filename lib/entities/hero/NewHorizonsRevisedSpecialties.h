/*
 * Part of VCMI / New Horizons.
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

class JsonNode;
class CHero;
class CGHeroInstance;
class CGTownInstance;
struct Bonus;

namespace newHorizonsHeroes
{
struct SpecialtyPresentation;

/// Captured hero specialties revised on 2026-11-20. Absence keeps every historical
/// specialty; each child row selects only its own hero's revised behaviour.
struct DLL_LINKAGE LordOfTheCryptsRules
{
	int skeletonGrowthPerLevel = 0;
};

/// Clavius's Grave Profiteer (owner decision, 2026-12-07), which retires Lord of the
/// Crypts for new matches: after each battle, Gold equal to a level-scaled percentage
/// of the ordinary recruit Gold cost of the creatures his Necromancy added to his army.
struct DLL_LINKAGE GraveProfiteerRules
{
	int goldPercent = 0;
	int goldPercentPerLevel = 0;
	int maximumGoldPercent = 0;
	/// goldPercent + goldPercentPerLevel x level, capped; level 10 gives 35% at 25/1/50.
	int percentAt(int level) const;
};

/// The all-faction level rule for flat specialty values: the authored value is the
/// level 1 value and grows by this percentage of itself per further level.
struct DLL_LINKAGE SpecialtyLevelScaling
{
	int percentOfBasePerLevel = 0;
};

DLL_LINKAGE void validateRevisedSpecialtiesSerialization(const JsonNode & development);
/// Retired revised-specialty rows: still accepted from a capture, never in the shipped rules.
/// The list lives in one place (NewHorizonsRevisedSpecialties.cpp) and on the wiki Graveyard page.
DLL_LINKAGE bool isRetiredRevisedSpecialtyRow(std::string_view row);
/// Captured content that requires NEW_HORIZONS_REVISED_SPECIALTIES (1166): revised hero
/// specialties, Estates policy 2 (core Stewardship) or Spellcraft policy 2 (Precise Casting).
DLL_LINKAGE bool requiresRevisedSpecialtyFormat(const JsonNode & document);
DLL_LINKAGE std::optional<SpecialtyLevelScaling> specialtyLevelScaling(const JsonNode & development);
/// Level-scaled value of one captured ordinary specialty coefficient; unlisted
/// coefficients and historical captures return the authored value unchanged.
DLL_LINKAGE int levelScaledOrdinaryValue(const CGHeroInstance & hero, std::string_view coefficient, int authored);
/// Same rule for an explicit level, used by presentation and tests.
DLL_LINKAGE int levelScaledOrdinaryValue(const SpecialtyLevelScaling & scaling, std::string_view coefficient,
	int authored, int level);
DLL_LINKAGE bool scalesWithLevel(std::string_view coefficient);
/// After a level-up, replace this hero's level-scaled ordinary specialty bonus.
/// Historical captures without the level rule are left untouched.
DLL_LINKAGE void refreshLevelScaledSpecialtyBonus(CGHeroInstance & hero);
/// Tamika's Dread Cavalry follow-up damage on the +3%/level rule, at most 100%.
DLL_LINKAGE int levelScaledDreadCavalryPercent(const CGHeroInstance & hero, int authored);
/// Ignatius's Mana Leeches: +1 Mana stolen per hit for every 10 hero levels.
DLL_LINKAGE int levelScaledManaLeeches(const CGHeroInstance & hero, int authored);
/// Player text for the level rule of one coefficient, or empty when it does not scale.
DLL_LINKAGE std::string levelScalingDescription(const SpecialtyLevelScaling & scaling, std::string_view coefficient);
/// Captured content that requires NEW_HORIZONS_GOVERNOR_ONLY_STEWARDS: Estates policy 3
/// (governor-only stewards, Stewardship Hall bonus) or Clavius's Grave Profiteer row.
DLL_LINKAGE bool requiresGovernorOnlyStewardFormat(const JsonNode & document);
DLL_LINKAGE std::optional<LordOfTheCryptsRules> lordOfTheCryptsRules(const JsonNode & development);
DLL_LINKAGE std::optional<GraveProfiteerRules> graveProfiteerRules(const JsonNode & development);
/// Clavius's current Grave Profiteer percentage, or 0 for any other hero or capture.
DLL_LINKAGE int graveProfiteerPercent(const CGHeroInstance & hero);
/// Gold earned from raised creatures worth this much ordinary recruit Gold, rounded down.
DLL_LINKAGE int32_t graveProfiteerGold(int percent, int64_t raisedRecruitGold);
/// Weekly growth Clavius adds to the Skeleton dwelling of the Necropolis town he stewards.
DLL_LINKAGE int lordOfTheCryptsGrowth(const CGHeroInstance & steward, const CGTownInstance & town, int level);
/// True when the hero's captured revised specialty replaces this prototype specialty bonus.
DLL_LINKAGE bool retiresSpecialtyBonus(const CGHeroInstance & hero, const Bonus & bonus);
/// True when a captured revised (Castle, Rampart or Stronghold) specialty replaces this hero's
/// whole historical specialty: its prototype bonuses, skill-specialty markers and
/// identity-bound historical rules.
DLL_LINKAGE bool revisedSpecialtyRetiresHistorical(const CGHeroInstance & hero);
/// True when this hero's revised specialty gains value from being a steward.
DLL_LINKAGE bool benefitsFromStewardship(const CGHeroInstance & hero, const CGTownInstance & town);
DLL_LINKAGE bool resolveRevisedSpecialtyPresentation(const CHero & hero, const JsonNode & development,
	const CGHeroInstance * capturedHero, SpecialtyPresentation & result);
}
