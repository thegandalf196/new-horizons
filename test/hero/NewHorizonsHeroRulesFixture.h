/*
 * NewHorizonsHeroRulesFixture.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "../../lib/entities/hero/NewHorizonsHeroRules.h"
#include "../../lib/entities/hero/NewHorizonsPerkRules.h"
#include "../../lib/entities/hero/CHeroClassHandler.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/IGameSettings.h"
#include "../../lib/mapping/CMap.h"
#include <array>

namespace historicalHeroRulesTest
{
inline constexpr std::array<const char *, 17> extendedOrdinaryKeys = {
	"scorchingImpactDamageReductionPercent", "cruelOverseerDefenseReduction",
	"lanceFormationDefensePerHex", "lanceFormationMaximumDefense",
	"stormWingsDefenseIgnorePercent", "stormWingsMinimumFlightDistance",
	"consecratedTargetDefenseIgnorePercent", "featheredFeintPhysicalReductionIgnorePercent",
	"demonicSolidarityReductionPercent", "ironHideReductionPercent",
	"graveDustHealingReductionBasisPoints", "cinderReprisalDamagePercent",
	"emberbrandDamagePercent", "toxicStingChancePercent", "gnollHarriersDamagePercent",
	"prismaticVanguardPhysicalDamagePercent", "siegeSapperCreatureDefenseIgnorePercent"
};

inline constexpr const char * nativeRedesignKeys[] = {
	"packPursuitSpeed", "undertowDefensePerAttack", "goblinFrenzyDamagePercent",
	"evasiveFlightReductionPercentPerHex", "risingTideCreaturesPerRound", "undyingHealingHP",
	"bloodScentMaximumDamagePercent", "treantmootProtection", "chillingPresenceReductionPercent",
	"chillingPresenceMoraleReduction", "chillingPresenceLuckReduction", "boneFormationFirstBandSize",
	"boneFormationFirstBandLimit", "boneFormationSecondBandSize", "boneFormationSecondBandLimit",
	"boneFormationRemainingBandSize", "perfectMountMagicalDamageImmunity", "furyOfTheHordeAttack",
	"furyOfTheHordeDefense", "furyOfTheHordeDamage", "orcRageMaximumDamagePercent",
	"wyvernVenomPolicyVersion", "dispellingShotMageChancePercent", "dispellingShotArchMageChancePercent",
	"cyclopeanStunChancePercent", "stonecallerAmmunition", "archshamanSpellMastery", "goldStandardUpgrade",
	"relentlessBarrageDamagePercent", "pointBlankShotDamageBonusPercent", "cripplingBoltSpeedReduction",
	"cripplingBoltDuration", "incendiaryShotPolicyVersion", "ogreBloodlustPolicyVersion", "runicReflectionPolicyVersion"
};

// An explicit pre1153 fixture must not inherit any later ordinary specialty
// from installed defaults, even when its own tested coefficient is absent.
inline void omitPost1152OrdinarySpecialties(JsonNode & rules)
{
	auto & policy = rules["additionalSpecialties"]["ordinaryCreatureSpecialties"];
	for(const auto * key : extendedOrdinaryKeys)
		policy.Struct().erase(key);
	for(const auto * key : nativeRedesignKeys)
		policy.Struct().erase(key);
}
}

inline JsonNode testHeroRules()
{
	JsonNode rules;
	// This is a complete legacy rules context, not a patch over installed
	// profiles. In particular, do not inherit their progressionVersion field.
	rules.setOverrideFlag(true);
	rules["schemaVersion"].Integer() = 1;
	rules["rulesetVersion"].Integer() = 1;
	rules["powerDivisor"].Integer() = 1;
	rules["maxPrimary"].Integer() = 1000000;
	JsonNode profile;
	for(int value : {15, 20, 5, 10})
		profile["starting"].Vector().push_back(JsonNode(value));
	for(int value : {4, 4, 1, 1})
		profile["growth"].Vector().push_back(JsonNode(value));
	for(const auto & heroClass : LIBRARY->heroclassesh->objects)
		rules["classProfiles"][heroClass->getJsonKey()] = profile;
	for(const auto & [skill, primary] : {std::pair<SecondarySkill, PrimarySkill>{SecondarySkill::OFFENCE, PrimarySkill::ATTACK},
		std::pair<SecondarySkill, PrimarySkill>{SecondarySkill::ARMORER, PrimarySkill::DEFENSE}})
	{
		JsonNode extra;
		extra["skill"].String() = SecondarySkill::encode(skill.getNum());
		extra["primary"].Integer() = primary.getNum();
		for(int value : {0, 100, 100, 100})
			extra["chances"].Vector().push_back(JsonNode(value));
		rules["extraGrowth"].Vector().push_back(extra);
	}
	return rules;
}

/// The Skill growth rolls that games started before 0.95.0-beta.1 captured. The
/// installed rules have none, so a test of those rolls has to put them back.
/// Class profiles of the games that also rolled Attribute points for Skills: every level
/// gave the same points on the older, large scale.
inline void captureEarlierProfiles(JsonNode & rules)
{
	for(auto & [id, profile] : rules["classProfiles"].Struct())
	{
		(void)id;
		profile["progressionVersion"].Integer() = newHorizonsHeroes::PRIMARY_PROFILE_VERSION_TWENTY_POINT;
		profile["starting"].Vector().clear();
		profile["growth"].Vector().clear();
		for(int value : {30, 45, 10, 15})
			profile["starting"].Vector().emplace_back(value);
		for(int value : {6, 9, 2, 3})
			profile["growth"].Vector().emplace_back(value);
	}
}

inline void captureEarlierSkillGrowth(JsonNode & rules)
{
	auto & rows = rules["extraGrowth"].Vector();
	rows.clear();
	for(const auto & [skill, primary] : {std::pair<const char *, PrimarySkill>{"new-horizons:offense", PrimarySkill::ATTACK},
		std::pair<const char *, PrimarySkill>{"new-horizons:armorer", PrimarySkill::DEFENSE},
		std::pair<const char *, PrimarySkill>{"new-horizons:archery", PrimarySkill::ATTACK},
		std::pair<const char *, PrimarySkill>{"new-horizons:spellcraft", PrimarySkill::SPELL_POWER},
		std::pair<const char *, PrimarySkill>{"new-horizons:wisdom", PrimarySkill::KNOWLEDGE}})
	{
		JsonNode row;
		row["skill"].String() = skill;
		row["primary"].Integer() = primary.getNum();
		for(int chance : {0, 10, 20, 30})
			row["chances"].Vector().emplace_back(chance);
		rows.push_back(std::move(row));
	}
}

/// Use only in fixtures that explicitly capture testHeroRules() (or their
/// corresponding empty legacy development context), after final perk overrides.
/// Keep every perk definition/status/rank unchanged; do not fabricate a current
/// skill-weight table in a historical mechanics scenario.
inline void captureLegacyPerkOfferPolicy(CMap & map)
{
	JsonNode perks = map.getSettings().getValue(EGameSettings::HEROES_NEW_HORIZONS_PERKS);
	newHorizonsHeroes::validatePerkRules(perks);
	if(!newHorizonsHeroes::usesPerkRules(perks))
		return;
	perks.Struct().erase("offerWeightPolicyVersion");
	perks.Struct().erase("perkOfferNormalization");
	perks.Struct().erase("perkProgressionPolicyVersion");
	perks.Struct().erase("unifiedSkillProgressionVersion");
	perks.Struct().erase("fourOfferProgressionVersion");
	perks.setOverrideFlag(true);
	map.overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, perks);
}
