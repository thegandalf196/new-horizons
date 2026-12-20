/*
 * HeroStartingProjection.h, part of VCMI engine
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#pragma once
#include "CHero.h"
#include "NewHorizonsHeroRules.h"
#include "NewHorizonsCapabilityRules.h"
#include <set>

class IGameSettings;
class CGHeroInstance;
class CMap;

namespace newHorizonsHeroes
{
/// Explicit immutable creation context. Empty snapshots mean legacy, never
/// permission to consult installed defaults. Resolved contexts belong to a hero.
struct DLL_LINKAGE StartingHeroContext
{
	JsonNode development;
	JsonNode capabilities;
	JsonNode perks;
	JsonNode magic;
	bool resolved = false;
	/// Explicit legacy display bounds; NH bounds come from captured development.
	std::vector<int> minimumPrimary;
	std::vector<int> maximumPrimary;
	bool freshEquipmentDefaults = true;
};

/// Map-authored PRESET values are independent: absence requests the default.
struct DLL_LINKAGE StartingHeroOverrides
{
	std::optional<std::array<int, GameConstants::PRIMARY_SKILLS>> primary;
	std::optional<std::vector<std::pair<SecondarySkill, ui8>>> skills;
	std::optional<std::set<SpellID>> spells;
	std::optional<std::vector<CHero::InitialArmyStack>> army;
	std::optional<bool> spellBook;
	/// Only bonuses already present before initArmy, not eventual Skills/perks.
	int leadershipBonus = 0;
	std::optional<bool> defaultEquipment;
	std::optional<bool> authoredFirstAidTent;
	std::optional<ArtifactID> authoredFirstAidTentArtifact;
};

struct DLL_LINKAGE StartingHeroProjection
{
	std::array<int, GameConstants::PRIMARY_SKILLS> primary{};
	std::vector<std::pair<SecondarySkill, ui8>> skills;
	std::vector<PerkSelection> perks;
	std::set<SpellID> spells;
	std::vector<CHero::InitialArmyStack> army;
	bool spellBook = false;
	std::optional<int> firstAidTentChance;
	/// Exact equipment identity; the army row can represent only its shared creature family.
	std::optional<ArtifactID> firstAidTentArtifact;
};

DLL_LINKAGE StartingHeroContext startingHeroContext(const IGameSettings & settings);
/// Generated DEFAULT rows only. The caller supplies resolved specialty eligibility;
/// this pure captured-policy substitution never rolls or changes stack amounts.
DLL_LINKAGE CreatureID defaultStartingArmyCreature(const CHero & hero, const JsonNode & capabilities,
	CreatureID creature, bool commandSpecialist);
DLL_LINKAGE bool guaranteesDefaultFirstAidTent(HeroTypeID hero, const JsonNode & development);
DLL_LINKAGE std::optional<ArtifactID> defaultStartingFirstAidTent(const CHero & hero,
	const JsonNode & development, const JsonNode & capabilities);
DLL_LINKAGE std::vector<int> startingArmyChances(const StartingHeroProjection & projection,
	const StartingHeroOverrides & overrides, std::vector<int> ordinary);
/// Every listed starting stack and war machine is certain, so a preview has no chance to state.
DLL_LINKAGE bool startingArmyIsCertain(const StartingHeroProjection & projection, const std::vector<int> & chances);
/// Only for an uninitialized loader hero, not a saved/current hero's inventory.
DLL_LINKAGE StartingHeroOverrides authoredStartingHeroOverrides(const CGHeroInstance & hero, const CMap * map = nullptr);
DLL_LINKAGE StartingHeroProjection projectStartingHero(const CHero & hero,
	const StartingHeroContext & context, const StartingHeroOverrides & overrides = {});
/// Exact runtime inscription precedence; no cast, artifact allocation or RNG.
DLL_LINKAGE std::optional<SpellID> startingHeroSpellReplacement(const CHero & hero,
	const JsonNode & development, const JsonNode & magic, SpellID source);
DLL_LINKAGE std::optional<SpellID> authoredRemainingSpellReplacement(const CHero & hero,
	const JsonNode & development, const JsonNode & magic, SpellID source);
DLL_LINKAGE std::optional<SpellID> authoredDamageSpellReplacement(const CHero & hero,
	const JsonNode & development, const JsonNode & magic, SpellID source);
DLL_LINKAGE std::optional<SpellID> authoredNonDamageSpellReplacement(const CHero & hero,
	const JsonNode & development, const JsonNode & magic, SpellID source);
/// Shared clamp primitive, supplied the actual per-slot capacity by runtime.
DLL_LINKAGE int64_t clampStartingArmyCount(int64_t count, std::optional<int64_t> maximum);
DLL_LINKAGE void applyStartingLeadershipBonus(LeadershipSlotCapacity & capacity, int bonus);
DLL_LINKAGE void selectStartingHeroPerks(PerkState & state,
	const std::vector<PerkSelection> & profile, const std::vector<PerkSelection> & prototype,
	const std::function<int(const std::string &)> & rank);
/// Creation only: explicit choices win, followed by captured hero defaults and
/// deterministic completion for map-authored initial rank overrides.
DLL_LINKAGE void initializeStartingHeroPerks(PerkState & state, const JsonNode & development, HeroTypeID hero,
	const std::vector<PerkSelection> & profile, const std::vector<PerkSelection> & prototype,
	const std::function<int(const std::string &)> & rank);
}

