/*
 * NewHorizonsHeroRules.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "NewHorizonsSpecialtySerialization.h"
#include "NewHorizonsPrimaryProfile.h"
#include "NewHorizonsIndividualSpecialties.h"
#include "NewHorizonsAdditionalSpecialties.h"
#include "NewHorizonsRecoverySpecialties.h"
#include "NewHorizonsSchoolSpellcraft.h"
#include "NewHorizonsPrimaryGrowth.h"
#include "NewHorizonsPerkTypes.h"
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

class CHero;
class CGHeroInstance;

namespace newHorizonsHeroes
{
class PerkState;
/// Explicit-context read-only presentation; optional targets identify existing
/// registered resources. An absent conversion retains the prototype identity.
struct DLL_LINKAGE SpecialtyPresentation
{
	std::string name;
	std::string description;
	std::optional<CreatureID> creature;
	std::optional<SpellID> spell;
	std::optional<SecondarySkill> skill;
	// Resolved presentation only; never serialized or used for eligibility.
	std::optional<std::string> artwork;
	// Optional plain effect summary; description retains the complete explanation.
	std::string summary;
	std::optional<PrimarySkill> primarySkill;
};

DLL_LINKAGE SpecialtyPresentation resolveSpecialtyPresentation(const CHero & hero,
	const JsonNode & development, const JsonNode & magic, std::optional<CreatureID> target,
	const CGHeroInstance * capturedHero = nullptr);

constexpr int HERO_RULESET_VERSION = 1;
/// The current offer table covers 34 Skills (32 plus Warcasting and Quartermaster);
/// the explicit policy markers select it.
/// Keep this count beside the runtime validator
/// so an incomplete table cannot silently fall back to legacy chances.
constexpr size_t HERO_SKILL_OFFER_COUNT = 34;

struct DLL_LINKAGE SkillGrowthChance
{
	SecondarySkill skill;
	PrimarySkill attribute;
	int chancePercent = 0;
};

/// Saved, versioned conversion of the legacy `specialty.creature` alias.
/// The only supported payload is the canonical Version 1 rule set.
struct DLL_LINKAGE CreatureLineSpecialtyRules
{
	int version = 1;
	int speed = 1;
	int initiative = 1;
	int attributePerStep = 1;
	int levelStep = 5;
	int attributeMaximum = 6;
};

/// Saved New Horizons conversion of legacy damage-spell specialties to the
/// Spell Power-derived damage component. The only supported payload is V1.
struct DLL_LINKAGE DamageSpellSpecialtyRules
{
	int version = 1;
	int componentPercent = 15;
};

/// Saved New Horizons conversion of supported non-damage spell specialties
/// to the Spell Power-derived numerical component. V1 supports Cure and Resurrection.
struct DLL_LINKAGE NonDamageSpellSpecialtyRules
{
	int version = 1;
	int componentPercent = 20;
	std::vector<SpellID> spells;
};

/// Saved New Horizons conversion of supported core Skill specialties.
/// V1 uses an explicit allowlist so legacy and unsupported aliases remain inert.
struct DLL_LINKAGE SkillSpecialtyRules
{
	int version = 1;
	int coreBonusPercent = 20;
	std::vector<SecondarySkill> skills;
};

enum class DruidSpecialtyKind { HIGH_LORE, RESTORATIVE_SORCERESS, NATURAL_PHILOSOPHER };

struct DLL_LINKAGE LevelScaledSpecialty
{
	int percentPerLevel = 0;
	int maximumPercent = 0;
};

/// Explicit captured coefficients for three authored identities, not faction bonuses.
struct DLL_LINKAGE DruidSpecialtyRules
{
	int version = 1;
	LevelScaledSpecialty highLore;
	LevelScaledSpecialty restorativeSorceress;
	LevelScaledSpecialty naturalPhilosopher;
	int knowledgeObjectExperiencePercent = 0;
};

DLL_LINKAGE std::optional<DruidSpecialtyRules> druidSpecialtyRules(const JsonNode & development);
DLL_LINKAGE void validateDruidSpecialtySerialization(const JsonNode & development, bool supported);
DLL_LINKAGE int druidSpecialtyPercent(int level, const LevelScaledSpecialty & rule);
/// Floor the extra contribution; saturation prevents overflow before existing caps.
DLL_LINKAGE int64_t druidSpecialtyExtra(int64_t ordinaryContribution, int percent);

/// Captured Daremyth coefficients; absence preserves the earlier spell specialty.
struct DLL_LINKAGE FortuneChildSpecialtyRules
{
	int luckPerStep = 1;
	int levelStep = 5;
};
DLL_LINKAGE std::optional<FortuneChildSpecialtyRules> fortuneChildSpecialtyRules(const JsonNode & development);
struct DLL_LINKAGE ArcanePreparationSpecialtyRules
{
	int initialPercent = 25;
	int percentPerLevel = 5;
	int maximumPercent = 100;
};
DLL_LINKAGE std::optional<ArcanePreparationSpecialtyRules> arcanePreparationSpecialtyRules(const JsonNode & development);
DLL_LINKAGE void validateIndividualSpecialtiesSerialization(const JsonNode & development, bool supported, bool ridersSupported = false, bool schoolSupported = false, bool additionalSupported = false, bool recoverySupported = false);

/// Captured Andra capacity coefficient; absent historical policy is inert.
struct DLL_LINKAGE BottomlessMindSpecialtyRules
{
	int pointsPerLevel = 2;
};
DLL_LINKAGE std::optional<BottomlessMindSpecialtyRules> bottomlessMindSpecialtyRules(const JsonNode & development);
DLL_LINKAGE void validateBottomlessMindSerialization(const JsonNode & development, bool supported);

/// Captured Thorgrim scaling of the existing Spellward source.
struct DLL_LINKAGE MasterSpellwardSpecialtyRules
{
	int percentPerLevel = 5;
	int maximumExtraPercent = 100;
};
DLL_LINKAGE std::optional<MasterSpellwardSpecialtyRules> masterSpellwardSpecialtyRules(const JsonNode & development);
DLL_LINKAGE void validateMasterSpellwardSerialization(const JsonNode & development, bool supported);

/// Read-only live-hero presentation. No secondary attributes or masteries are
/// fabricated here. Primary growth is the fixed class vector; version 3 also
/// exposes the owned skills' independent bonus opportunities.
struct DLL_LINKAGE PrimaryGrowthView
{
	PrimaryProfile profile;
	std::array<int, GameConstants::PRIMARY_SKILLS> base{};
	std::array<int, GameConstants::PRIMARY_SKILLS> modified{};
	std::vector<SkillGrowthChance> extraGrowth;
	std::array<int, GameConstants::PRIMARY_SKILLS> lastGains{};
	int powerDivisor = 1;
	int maximumPrimary = 0;
	std::array<int, GameConstants::PRIMARY_SKILLS> fixedSpecialtyGrowth{};
};

DLL_LINKAGE bool usesRules(const JsonNode & rules);
/// Whether a resolved hero snapshot carries the canonical per-class offer map.
/// Old snapshots intentionally return false and retain legacy behaviour.
DLL_LINKAGE bool usesSkillOfferWeights(const JsonNode & resolvedRules);
/// Captured split layout: an upgrade on the left, a new Skill on the right.
DLL_LINKAGE bool usesSplitSkillOffers(const JsonNode & resolvedRules);
/// Returns the configured offer weight.  A present zero is meaningful (the
/// skill is excluded); nullopt means that this is an old or incomplete
/// snapshot and callers should use their legacy path.
DLL_LINKAGE std::optional<int> skillOfferWeight(const JsonNode & resolvedRules, SecondarySkill skill);
/// Returns whether a skill is explicitly retired from ordinary level-up
/// offers (for example Mysticism, which is now a perk).
DLL_LINKAGE bool isExcludedSkill(const JsonNode & resolvedRules, SecondarySkill skill);
/// Normalizes a skill authored by an adventure-map reward. In a New Horizons
/// world, legacy skills with a kind=skill migration resolve to their canonical
/// replacement; perk-only and otherwise retired skills are rejected. An empty
/// result means that the reward must not publish or grant that skill. Empty
/// rules retain legacy behaviour and return the authored identity unchanged.
DLL_LINKAGE std::optional<SecondarySkill> normalizeRewardSkill(const JsonNode & resolvedRules, SecondarySkill skill);
/// New-game completeness differs from validation of an existing saved roster.
DLL_LINKAGE void validateHeroRules(const JsonNode & rules, bool requireAllClasses);
DLL_LINKAGE void validateResolvedHeroRules(const JsonNode & rules);
DLL_LINKAGE JsonNode resolveHeroRules(const JsonNode & rules, HeroClassID heroClass);
/// Returns the creature-line conversion saved in the hero snapshot. Old or
/// otherwise legacy snapshots intentionally return nullopt.
DLL_LINKAGE std::optional<CreatureLineSpecialtyRules> creatureLineSpecialtyRules(const JsonNode & resolvedRules);
/// Returns the damage-spell conversion captured by this hero. Missing rules
/// intentionally retain the legacy specialty behavior for older saves.
DLL_LINKAGE std::optional<DamageSpellSpecialtyRules> damageSpellSpecialtyRules(const JsonNode & resolvedRules);
/// Returns the converted non-damage spell specialties captured by this hero.
/// Missing rules intentionally preserve legacy specialty behavior for older saves.
DLL_LINKAGE std::optional<NonDamageSpellSpecialtyRules> nonDamageSpellSpecialtyRules(const JsonNode & resolvedRules);
/// Checks the captured raw supported list without consulting installed defaults.
DLL_LINKAGE bool usesRemainingSpellSpecialties(const JsonNode & rules);
DLL_LINKAGE void validateRemainingSpellSpecialtySerialization(const JsonNode & rules, bool supported);
DLL_LINKAGE bool hasHasteSpecialtyRules(const JsonNode & rules);
DLL_LINKAGE void validateHasteSpecialtySerialization(const JsonNode & rules, bool supported);
DLL_LINKAGE bool hasReanimateSpecialtyRules(const JsonNode & rules);
DLL_LINKAGE void validateReanimateSpecialtySerialization(const JsonNode & rules, bool supported);
DLL_LINKAGE bool hasFrailtySpecialtyRules(const JsonNode & rules);
DLL_LINKAGE void validateFrailtySpecialtySerialization(const JsonNode & rules, bool supported);
DLL_LINKAGE void validateAenainFrailtySpecialtySerialization(const JsonNode & rules, bool supported);
DLL_LINKAGE void validateDefensiveStartSpecialtySerialization(const JsonNode & rules, bool supported);
DLL_LINKAGE void validateOffensiveStartSpecialtySerialization(const JsonNode & rules, bool supported);
struct DLL_LINKAGE StartingDevelopmentProfile
{
	std::vector<std::pair<SecondarySkill, ui8>> skills;
	std::vector<PerkSelection> perks;
};
/// Exact captured default-start profile. Validates class, parent and active
/// Basic perk admission before callers change a hero's skills or selections.
DLL_LINKAGE std::optional<StartingDevelopmentProfile> startingDevelopmentProfile(
	const JsonNode & rules, const PerkState & perks, HeroTypeID hero, HeroClassID heroClass);
DLL_LINKAGE void validateStartingDevelopmentSerialization(const JsonNode & rules, bool supported);
DLL_LINKAGE bool usesNavigationStartReplacement(const JsonNode & rules);
DLL_LINKAGE void validateNavigationStartSerialization(const JsonNode & rules, bool supported);
DLL_LINKAGE void validateDefaultCreatureLineSerialization(const JsonNode & rules, bool supported);
DLL_LINKAGE std::optional<CreatureID> defaultCreatureLineTarget(const JsonNode & rules, HeroTypeID hero);
DLL_LINKAGE void validateStartingBookSerialization(const JsonNode & rules, bool supported);
DLL_LINKAGE std::optional<SpellID> startingBookReplacement(
	const JsonNode & rules, const JsonNode & magicRules, HeroTypeID hero, SpellID original);
DLL_LINKAGE void validateRemainingStartSerialization(const JsonNode & rules, bool supported);
DLL_LINKAGE void validateCoroniusHolyWrathSerialization(const JsonNode & rules, bool supported);
/// Returns the converted skill specialties captured by this hero. Missing
/// rules intentionally preserve legacy specialty behavior for older saves.
DLL_LINKAGE std::optional<SkillSpecialtyRules> skillSpecialtyRules(const JsonNode & resolvedRules);
/// Fully validates captured rules, without constructing the typed Skill vector.
DLL_LINKAGE int skillSpecialtyCoreBonusPercent(const JsonNode & resolvedRules, SecondarySkill skill);
/// Legacy compatibility accessor. New Horizons primary growth is deterministic
/// for older profiles. Version 3 returns the configured owned-skill chances.
DLL_LINKAGE std::vector<SkillGrowthChance> skillGrowthChances(const JsonNode & resolvedRules,
	const std::function<int(SecondarySkill)> & rank);

/// Returns the canonical New Horizons faction skill for a faction in a
/// resolved hero-rules snapshot. An empty result means that the snapshot does
/// not carry faction-skill rules (for example, an old saved hero).
DLL_LINKAGE std::optional<SecondarySkill> factionSkill(const JsonNode & resolvedRules, FactionID faction);

/// Converts the legacy skills authored in a hero type/map into the canonical
/// New Horizons skill identities for a newly-created hero. Perk-only legacy
/// skills are intentionally removed until a real perk-at-start path exists;
/// this function never invents the parent skill. Duplicate targets retain the
/// first position and the highest source rank. The input is never modified.
DLL_LINKAGE std::vector<std::pair<SecondarySkill, ui8>> migrateStartingSkills(
	const JsonNode & resolvedRules, FactionID faction,
	const std::vector<std::pair<SecondarySkill, ui8>> & initialSkills);

/// Returns whether a skill is one of the faction-unique skills in a resolved
/// snapshot. Legacy aliases are included so they cannot become foreign
/// faction choices when a saved roster still carries the old identity.
DLL_LINKAGE bool isFactionSkill(const JsonNode & resolvedRules, SecondarySkill skill);

/// Returns whether a skill belongs to the requested faction, accepting its
/// configured legacy alias as the same identity.
DLL_LINKAGE bool isFactionSkillForFaction(const JsonNode & resolvedRules, FactionID faction, SecondarySkill skill);

/// Applies the faction skill promised by the active New Horizons rules to a
/// newly-created hero's default skill list. Existing saved heroes are not
/// passed here: their serialized skill identities remain authoritative.
DLL_LINKAGE std::vector<std::pair<SecondarySkill, ui8>> applyStartingFactionSkill(
	const JsonNode & resolvedRules, bool magicHero, FactionID faction,
	const std::vector<std::pair<SecondarySkill, ui8>> & initialSkills);
}
