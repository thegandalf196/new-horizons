/*
 * GameSettings.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "nativeRules/PreparedPilotRules.h"
#include "GameSettings.h"
#include "entities/hero/NewHorizonsOrdinaryCreatureSpecialties.h"
#include "mapObjects/NewHorizonsNeutralArmies.h"
#include "mapObjects/NewHorizonsNeutralCalibration.h"
#include "mapObjects/NewHorizonsRecruitmentGrowth.h"
#include "mapObjects/TownSpecialization.h"
#include "json/JsonUtils.h"
#include "mapping/GovernorRules.h"

bool IGameSettings::getBoolean(EGameSettings option) const
{
	return getValue(option).Bool();
}

int64_t IGameSettings::getInteger(EGameSettings option) const
{
	return getValue(option).Integer();
}

double IGameSettings::getDouble(EGameSettings option) const
{
	return getValue(option).Float();
}

std::vector<int> IGameSettings::getVector(EGameSettings option) const
{
	return getValue(option).convertTo<std::vector<int>>();
}

int IGameSettings::getVectorValue(EGameSettings option, size_t index) const
{
	return getValue(option)[index].Integer();
}

GameSettings::GameSettings()
{
	const auto index = static_cast<size_t>(EGameSettings::CREATURES_NEUTRAL_ARMY_SIZE_PERCENT);
	baseSettings[index].Integer() = 100;
	actualSettings[index] = baseSettings[index];
	const auto recruitment = static_cast<size_t>(EGameSettings::CREATURES_RECRUITMENT_GROWTH_PERCENT);
	baseSettings[recruitment].Integer() = 100;
	actualSettings[recruitment] = baseSettings[recruitment];
	const auto calibration = static_cast<size_t>(EGameSettings::CREATURES_NEUTRAL_LEADERSHIP_CALIBRATION);
	baseSettings[calibration] = newHorizonsNeutralArmies::calibration::disabledSnapshot();
	actualSettings[calibration] = baseSettings[calibration];
	const auto caravans = static_cast<size_t>(EGameSettings::CARAVANS_RULES);
	baseSettings[caravans].Struct();
	actualSettings[caravans] = baseSettings[caravans];
	const auto governorResearch = static_cast<size_t>(EGameSettings::TOWNS_GOVERNOR_RESEARCH_POC);
	baseSettings[governorResearch].Bool() = false;
	actualSettings[governorResearch] = baseSettings[governorResearch];
	const auto governors = static_cast<size_t>(EGameSettings::TOWNS_GOVERNORS);
	baseSettings[governors].Bool() = false;
	actualSettings[governors] = baseSettings[governors];
	const auto governorRules = static_cast<size_t>(EGameSettings::TOWNS_GOVERNOR_RULES);
	baseSettings[governorRules].Struct();
	actualSettings[governorRules] = baseSettings[governorRules];
	const auto specializations = static_cast<size_t>(EGameSettings::TOWNS_SPECIALIZATIONS);
	baseSettings[specializations].Struct();
	actualSettings[specializations] = baseSettings[specializations];
}
GameSettings::~GameSettings() = default;

const std::vector<GameSettings::SettingOption> GameSettings::settingProperties = {
		{EGameSettings::BANKS_SHOW_GUARDS_COMPOSITION,                    "banks",     "showGuardsComposition"                },
		{EGameSettings::ARTIFACTS_RANDOM_POOL_EXCLUSIONS,                 "artifacts", "randomPoolExclusions"                 },
		{EGameSettings::ARTIFACTS_MERCHANTS_STOCK_COLLECTIONS,            "artifacts", "merchantsStockCollections"            },
		{EGameSettings::BONUSES_GLOBAL,                                   "bonuses",   "global"                               },
		{EGameSettings::BONUSES_PER_HERO,                                 "bonuses",   "perHero"                              },
		{EGameSettings::CAMPAIGN_UNLOCK_ALL,                              "campaign",  "unlockAll"                            },
		{EGameSettings::CARAVANS_RULES,                                   "caravans",  "rules"                                },
		{EGameSettings::CHEATS_BUILD_WITHOUT_GRAIL,                       "cheats",    "buildWithoutGrail"                    },
		{EGameSettings::COMBAT_ABILITY_BIAS,                              "combat",    "abilityBias"                          },
		{EGameSettings::COMBAT_AREA_SHOT_CAN_TARGET_EMPTY_HEX,            "combat",    "areaShotCanTargetEmptyHex"            },
		{EGameSettings::COMBAT_ATTACK_POINT_DAMAGE_FACTOR,                "combat",    "attackPointDamageFactor"              },
		{EGameSettings::COMBAT_ATTACK_POINT_DAMAGE_FACTOR_CAP,            "combat",    "attackPointDamageFactorCap"           },
		{EGameSettings::COMBAT_DEFENSE_POINT_DAMAGE_FACTOR,               "combat",    "defensePointDamageFactor"             },
		{EGameSettings::COMBAT_DEFENSE_POINT_DAMAGE_FACTOR_CAP,           "combat",    "defensePointDamageFactorCap"          },
		{EGameSettings::COMBAT_GOOD_MORALE_CHANCE,                        "combat",    "goodMoraleChance"                     },
		{EGameSettings::COMBAT_BAD_MORALE_CHANCE,                         "combat",    "badMoraleChance"                      },
		{EGameSettings::COMBAT_MORALE_DICE_SIZE,                          "combat",    "moraleDiceSize"                       },
		{EGameSettings::COMBAT_MORALE_BIAS,                               "combat",    "moraleBias"                           },
		{EGameSettings::COMBAT_GOOD_LUCK_CHANCE,                          "combat",    "goodLuckChance"                       },
		{EGameSettings::COMBAT_BAD_LUCK_CHANCE,                           "combat",    "badLuckChance"                        },
		{EGameSettings::COMBAT_LUCK_DICE_SIZE,                            "combat",    "luckDiceSize"                         },
		{EGameSettings::COMBAT_LUCK_BIAS,                                 "combat",    "luckBias"                             },
		{EGameSettings::COMBAT_NEW_HORIZONS_FINAL_LUCK,                    "combat",    "newHorizonsFinalLuck"                  },
		{EGameSettings::COMBAT_MORALE_EXTRA_DAMAGE_PERCENT,               "combat",    "moraleExtraDamagePercent"             },
		{EGameSettings::COMBAT_LUCKY_STRIKE_AFFECTS_ALL_TARGETS,          "combat",    "luckyStrikeAffectsAllTargets"         },
		{EGameSettings::COMBAT_HERO_COMMANDS,                             "combat",    "heroCommands"                        },
		{EGameSettings::MAGIC_NEW_HORIZONS,                              "magic",     "newHorizons"                         },
		{EGameSettings::HEROES_NEW_HORIZONS,                             "heroes",    "newHorizons"                         },
		{EGameSettings::HEROES_NEW_HORIZONS_CAPABILITIES,                "heroes",    "newHorizonsCapabilities"             },
		{EGameSettings::HEROES_NEW_HORIZONS_MASTERIES,                   "heroes",    "newHorizonsMasteries"                },
		{EGameSettings::HEROES_NEW_HORIZONS_PERKS,                       "heroes",    "newHorizonsPerks"                    },
		{EGameSettings::CREATURES_NEW_HORIZONS_CATEGORIES,               "creatures", "newHorizonsCategories"               },
		{EGameSettings::COMBAT_LAYOUTS,                                   "combat",    "layouts"                              },
		{EGameSettings::COMBAT_ONE_HEX_TRIGGERS_OBSTACLES,                "combat",    "oneHexTriggersObstacles"              },
		{EGameSettings::COMBAT_NO_SPELL_HIT_AND_RUN_ROUNDS,               "combat",    "noSpellHitAndRunRounds"               },
		{EGameSettings::COMBAT_SURRENDER_COST_DIVISOR,                    "combat",    "surrenderCostDivisor"                 },
		{EGameSettings::CREATURES_ALLOW_ALL_FOR_DOUBLE_MONTH,             "creatures", "allowAllForDoubleMonth"               },
		{EGameSettings::CREATURES_ALLOW_JOINING_FOR_FREE,                 "creatures", "allowJoiningForFree"                  },
		{EGameSettings::CREATURES_ALLOW_RANDOM_SPECIAL_WEEKS,             "creatures", "allowRandomSpecialWeeks"              },
		{EGameSettings::CREATURES_DAILY_STACK_EXPERIENCE,                 "creatures", "dailyStackExperience"                 },
		{EGameSettings::CREATURES_JOINING_PERCENTAGE,                     "creatures", "joiningPercentage"                    },
		{EGameSettings::CREATURES_WEEKLY_GROWTH_CAP,                      "creatures", "weeklyGrowthCap"                      },
		{EGameSettings::CREATURES_NEUTRAL_ARMY_SIZE_PERCENT,               "creatures", "neutralArmySizePercent"               },
		{EGameSettings::CREATURES_NEUTRAL_LEADERSHIP_CALIBRATION,          "creatures", "neutralLeadershipCalibration"          },
		{EGameSettings::CREATURES_RECRUITMENT_GROWTH_PERCENT,           "creatures", "recruitmentGrowthPercent"              },
		{EGameSettings::CREATURES_WEEKLY_GROWTH_PERCENT,                  "creatures", "weeklyGrowthPercent"                  },
		{EGameSettings::CREATURES_ADDITIONAL_WEEKLY_GROWTH_SPECIAL_WEEK,  "creatures", "additionalWeeklyGrowthSpecialWeek"    },
		{EGameSettings::CREATURES_MONTH_DOUBLE_GROWTH_PROBABILITY,        "creatures", "monthDoubleGrowthProbability"         },
		{EGameSettings::CREATURES_MONTH_PLAGUE_PROBABILITY,               "creatures", "monthPlagueProbability"               },
		{EGameSettings::CREATURES_WEEK_SPECIAL_PROBABILITY,               "creatures", "weekSpecialProbability"               },
		{EGameSettings::DWELLINGS_ACCUMULATE_WHEN_NEUTRAL,                "dwellings", "accumulateWhenNeutral"                },
		{EGameSettings::DWELLINGS_ACCUMULATE_WHEN_OWNED,                  "dwellings", "accumulateWhenOwned"                  },
		{EGameSettings::DWELLINGS_MERGE_ON_RECRUIT,                       "dwellings", "mergeOnRecruit"                       },
		{EGameSettings::GENERAL_DAYS_PER_WEEK,                            "general",   "daysPerWeek"                          },
		{EGameSettings::GENERAL_WEEKS_PER_MONTH,                          "general",   "weeksPerMonth"                        },
		{EGameSettings::HEROES_BACKPACK_CAP,                              "heroes",    "backpackSize"                         },
		{EGameSettings::HEROES_BASE_SCOUNTING_RANGE,                      "heroes",    "baseScoutingRange"                    },
		{EGameSettings::HEROES_MAXIMAL_PRIMARY_SKILLS,                    "heroes",    "maximalPrimarySkills"                 },
		{EGameSettings::HEROES_MINIMAL_PRIMARY_SKILLS,                    "heroes",    "minimalPrimarySkills"                 },
		{EGameSettings::HEROES_PER_PLAYER_ON_MAP_CAP,                     "heroes",    "perPlayerOnMapCap"                    },
		{EGameSettings::HEROES_PER_PLAYER_TOTAL_CAP,                      "heroes",    "perPlayerTotalCap"                    },
		{EGameSettings::HEROES_RETREAT_ON_WIN_WITHOUT_TROOPS,             "heroes",    "retreatOnWinWithoutTroops"            },
		{EGameSettings::HEROES_STARTING_STACKS_CHANCES,                   "heroes",    "startingStackChances"                 },
		{EGameSettings::HEROES_TAVERN_INVITE,                             "heroes",    "tavernInvite"                         },
		{EGameSettings::HEROES_MOVEMENT_COST_BASE,                        "heroes",    "movementCostBase"                     },
		{EGameSettings::HEROES_MOVEMENT_POINTS_LAND,                      "heroes",    "movementPointsLand"                   },
		{EGameSettings::HEROES_MOVEMENT_POINTS_SEA,                       "heroes",    "movementPointsSea"                    },
		{EGameSettings::HEROES_SKILL_PER_HERO,                            "heroes",    "skillPerHero"                         },
		{EGameSettings::HEROES_SPECIALTY_CREATURE_GROWTH,                 "heroes",    "specialtyCreatureGrowth"              },
		{EGameSettings::HEROES_SPECIALTY_SECONDARY_SKILL_GROWTH,          "heroes",    "specialtySecondarySkillGrowth"        },
		{EGameSettings::HEROES_SPECIALTY_SPELL_SCALING,                   "heroes",    "specialtySpellScaling"                },
		{EGameSettings::LEVEL_UP_TOTAL_SKILLS_AMOUNT,                     "heroes",    "levelupTotalSkillsAmount"             },
		{EGameSettings::LEVEL_UP_UPGRADED_SKILLS_AMOUNT,                  "heroes",    "levelupUpgradedSkillsAmount"          },
		{EGameSettings::MAP_FORMAT_ARMAGEDDONS_BLADE,                     "mapFormat", "armageddonsBlade"                     },
		{EGameSettings::MAP_FORMAT_CHRONICLES,                            "mapFormat", "chronicles"                           },
		{EGameSettings::MAP_FORMAT_HORN_OF_THE_ABYSS,                     "mapFormat", "hornOfTheAbyss"                       },
		{EGameSettings::MAP_FORMAT_IN_THE_WAKE_OF_GODS,                   "mapFormat", "inTheWakeOfGods"                      },
		{EGameSettings::MAP_FORMAT_JSON_VCMI,                             "mapFormat", "jsonVCMI"                             },
		{EGameSettings::MAP_FORMAT_RESTORATION_OF_ERATHIA,                "mapFormat", "restorationOfErathia"                 },
		{EGameSettings::MAP_FORMAT_SHADOW_OF_DEATH,                       "mapFormat", "shadowOfDeath"                        },
		{EGameSettings::MAP_OBJECTS_H3_BUG_QUEST_TAKES_ENTIRE_ARMY,       "mapObjects","h3BugQuestTakesEntireArmy"            },
		{EGameSettings::MARKETS_BLACK_MARKET_RESTOCK_PERIOD,              "markets",   "blackMarketRestockPeriod"             },
		{EGameSettings::MARKETS_UNIVERSITY_GOLD_COST,                     "markets",   "universityGoldCost"                   },
		{EGameSettings::MARKETS_NEW_HORIZONS_UNIVERSITY_COST,             "markets",   "newHorizonsUniversityCost"            },
		{EGameSettings::MODULE_COMMANDERS,                                "modules",   "commanders"                           },
		{EGameSettings::MODULE_STACK_ARTIFACT,                            "modules",   "stackArtifact"                        },
		{EGameSettings::MODULE_STACK_ARTIFACT_INDICATION,                 "modules",   "stackArtifactIndication"              },
		{EGameSettings::MODULE_STACK_EXPERIENCE,                          "modules",   "stackExperience"                      },
		{EGameSettings::PATHFINDER_BLOCK_DISEMBARK_ON_HOLE,               "pathfinder", "blockDisembarkOnHole"                },
		{EGameSettings::PATHFINDER_IGNORE_GUARDS,                         "pathfinder", "ignoreGuards"                        },
		{EGameSettings::PATHFINDER_ORIGINAL_FLY_RULES,                    "pathfinder", "originalFlyRules"                    },
		{EGameSettings::PATHFINDER_USE_BOAT,                              "pathfinder", "useBoat"                             },
		{EGameSettings::PATHFINDER_USE_MONOLITH_ONE_WAY_RANDOM,           "pathfinder", "useMonolithOneWayRandom"             },
		{EGameSettings::PATHFINDER_USE_MONOLITH_ONE_WAY_UNIQUE,           "pathfinder", "useMonolithOneWayUnique"             },
		{EGameSettings::PATHFINDER_USE_MONOLITH_TWO_WAY,                  "pathfinder", "useMonolithTwoWay"                   },
		{EGameSettings::PATHFINDER_USE_WHIRLPOOL,                         "pathfinder", "useWhirlpool"                        },
		{EGameSettings::RESOURCES_WEEKLY_BONUSES_AI,                      "resources", "weeklyBonusesAI"                      },
		{EGameSettings::SPELLS_DIMENSION_DOOR_TRIGGERS_GUARDS,            "spells",    "dimensionDoorTriggersGuards"          },
		{EGameSettings::SPELLS_TOMES_GRANT_BANNED_SPELLS,                 "spells",    "tomesGrantBannedSpells"               },
		{EGameSettings::TEXTS_ARTIFACT,                                   "textData",  "artifact"                             },
		{EGameSettings::TEXTS_CREATURE,                                   "textData",  "creature"                             },
		{EGameSettings::TEXTS_FACTION,                                    "textData",  "faction"                              },
		{EGameSettings::TEXTS_HERO,                                       "textData",  "hero"                                 },
		{EGameSettings::TEXTS_HERO_CLASS,                                 "textData",  "heroClass"                            },
		{EGameSettings::TEXTS_OBJECT,                                     "textData",  "object"                               },
		{EGameSettings::TEXTS_RIVER,                                      "textData",  "river"                                },
		{EGameSettings::TEXTS_ROAD,                                       "textData",  "road"                                 },
		{EGameSettings::TEXTS_SPELL,                                      "textData",  "spell"                                },
		{EGameSettings::TEXTS_TERRAIN,                                    "textData",  "terrain"                              },
		{EGameSettings::TOWNS_BASE_SCOUNTING_RANGE,                       "towns",     "baseScoutingRange"                    },
		{EGameSettings::TOWNS_DEVELOPMENT_PREREQUISITES,                 "towns",     "developmentPrerequisites"           },
		{EGameSettings::TOWNS_BUILDINGS_PER_TURN_CAP,                     "towns",     "buildingsPerTurnCap"                  },
		{EGameSettings::TOWNS_STARTING_DWELLING_CHANCES,                  "towns",     "startingDwellingChances"              },
		{EGameSettings::TOWNS_SPELL_RESEARCH,                             "towns",     "spellResearch"                        },
		{EGameSettings::TOWNS_GOVERNOR_RULES,                             "towns",     "governorRules"                        },
		{EGameSettings::TOWNS_SPECIALIZATIONS,                             "towns",     newHorizonsTowns::SPECIALIZATION_SETTING},
		{EGameSettings::TOWNS_GOVERNORS,                                  "towns",     "governors"                            },
		{EGameSettings::TOWNS_GOVERNOR_RESEARCH_POC,                      "towns",     "governorResearchPoc"                  },
		{EGameSettings::TOWNS_SPELL_RESEARCH_COST,                        "towns",     "spellResearchCost"                    },
		{EGameSettings::TOWNS_SPELL_RESEARCH_PER_DAY,                     "towns",     "spellResearchPerDay"                  },
		{EGameSettings::TOWNS_SPELL_RESEARCH_COST_MULTIPLIER_PER_RESEARCH, "towns",     "spellResearchCostMultiplierPerResearch" },
		{EGameSettings::TOWNS_SPELL_RESEARCH_COST_MULTIPLIER_PER_REROLL,    "towns",     "spellResearchCostMultiplierPerReroll" },
		{EGameSettings::INTERFACE_PLAYER_COLORED_BACKGROUND,              "interface", "playerColoredBackground"              },
	};

namespace
{
void validateOrdinaryHeroRuleMerge(const JsonNode & base, const JsonNode & input)
{
	JsonNode candidate = base;
	JsonUtils::mergeCopy(candidate, input);
	nativeRules::validatePilotCreatures(candidate);
	newHorizonsHeroes::validateOrdinaryCreatureSpecialtiesSerialization(candidate, true);
}
void validatePilotPerkMerge(const JsonNode & base, const JsonNode & input)
{
	JsonNode candidate = base;
	JsonUtils::mergeCopy(candidate, input);
	nativeRules::validatePilotPerks(candidate);
}
}

void GameSettings::loadBase(const JsonNode & input)
{
	if(input.isVector())
	{
		loadBase(JsonUtils::assembleFromFiles(input));
		return;
	}
	JsonUtils::validate(input, "vcmi:gameSettings", input.getModScope());
	validateGovernorOverrides(input, true);
	newHorizonsTowns::validateTownConstructionOverrides(input, true);
	newHorizonsTowns::validateSpecializationOverrides(input, true);
	validatePilotPerkMerge(baseSettings[static_cast<size_t>(EGameSettings::HEROES_NEW_HORIZONS_PERKS)], input["heroes"]["newHorizonsPerks"]);
	validateOrdinaryHeroRuleMerge(baseSettings[static_cast<size_t>(EGameSettings::HEROES_NEW_HORIZONS)],
		input["heroes"]["newHorizons"]);
	newHorizonsNeutralArmies::validateOverrides(input, true);
	newHorizonsRecruitmentGrowth::validateOverrides(input, true);
	newHorizonsNeutralArmies::calibration::validate(input["creatures"][newHorizonsNeutralArmies::calibration::SETTING_KEY]);

	for(const auto & option : settingProperties)
	{
		const JsonNode & optionValue = input[option.group][option.key];
		size_t index = static_cast<size_t>(option.setting);

		if(optionValue.isNull())
			continue;

		if(option.setting == EGameSettings::CREATURES_NEUTRAL_LEADERSHIP_CALIBRATION)
			baseSettings[index] = optionValue; // One authored definition/capture, never a hybrid.
		else
			JsonUtils::mergeCopy(baseSettings[index], optionValue);
	}
	actualSettings = baseSettings;
}

void GameSettings::validateCombatScalarOverrides(const JsonNode & input, bool finalLuckSupported, bool moraleSupported)
{
	if(!input.isNull() && !input.isStruct())
		throw std::runtime_error("Saved settings must be an object");
	const auto & combat = input["combat"];
	if(!combat.isNull() && !combat.isStruct())
		throw std::runtime_error("Saved combat settings must be an object");
	if(combat.Struct().contains("newHorizonsFinalLuck"))
	{
		const auto & value = combat["newHorizonsFinalLuck"];
		if(!value.isBool())
			throw std::runtime_error("Saved final Luck policy must be boolean");
		if(!finalLuckSupported && value.Bool())
			throw std::runtime_error("Final Luck policy requires the new save format");
	}
	if(combat.Struct().contains("moraleExtraDamagePercent"))
	{
		const auto & value = combat["moraleExtraDamagePercent"];
		if(value.getType() != JsonNode::JsonType::DATA_INTEGER || value.Integer() < 1 || value.Integer() > 100)
			throw std::runtime_error("Saved Morale extra damage percentage must be an integer in [1,100]");
		if(!moraleSupported && value.Integer() != 100)
			throw std::runtime_error("Reduced Morale damage requires the new save format");
	}
}

void GameSettings::validateCombatScalarSerialization(bool finalLuckSupported, bool moraleSupported) const
{
	validateCombatScalarOverrides(getAllOverrides(), finalLuckSupported, moraleSupported);
}

void GameSettings::validateLegacyTownDevelopmentSerialization() const
{
	const auto overrides = getAllOverrides();
	validateGovernorOverrides(overrides, true, true, false, true, false);
	newHorizonsTowns::validateSpecializationOverrides(overrides, false);
	newHorizonsTowns::validateTownConstructionOverrides(overrides, false);
}

void GameSettings::validateGovernorOverrides(const JsonNode & input, bool supported, bool tracksSupported, bool developmentExperienceSupported, bool terrainProvisioningSupported, int expansionLevel)
{
	const auto & towns = input["towns"];
	if(towns.isStruct() && towns.Struct().contains("governorRules"))
		governors::validateRules(towns["governorRules"], supported, tracksSupported, developmentExperienceSupported, terrainProvisioningSupported, expansionLevel);
	if(!towns.isStruct() || !towns.Struct().contains("governors"))
		return;
	const auto & value = towns["governors"];
	if(!value.isBool() || (!supported && value.Bool()))
		throw std::runtime_error("Governors require a boolean capture and save format 1183");
}

void GameSettings::validateGovernorResearchOverrides(const JsonNode & input, bool supported)
{
	const auto & towns = input["towns"];
	if(towns.isStruct() && towns.Struct().contains("governorResearchPoc"))
	{
		const auto & value = towns["governorResearchPoc"];
		if(!value.isBool())
			throw std::runtime_error("Saved governor research profile must be boolean");
		if(value.Bool() && !supported)
			throw std::runtime_error("Governor research requires its supported save format");
	}
}

void GameSettings::loadSavedOverrides(const JsonNode & input)
{
	JsonNode saved = input;
	// Only binary save loading normalizes absence. Fresh map/RMG overrides
	// inherit installed defaults until fresh world initialization captures them.
	// Do this even for current-format absence, so resaving cannot opt a legacy
	// profile into mechanics that were never captured by that game.
	if(!saved["combat"].Struct().contains("newHorizonsFinalLuck"))
		saved["combat"]["newHorizonsFinalLuck"].Bool() = false;
	if(!saved["combat"].Struct().contains("moraleExtraDamagePercent"))
		saved["combat"]["moraleExtraDamagePercent"].Integer() = 100;
	if(!saved["creatures"].Struct().contains(newHorizonsNeutralArmies::SETTING_KEY))
		saved["creatures"][newHorizonsNeutralArmies::SETTING_KEY].Integer() = 100;
	if(!saved["creatures"].Struct().contains(newHorizonsRecruitmentGrowth::SETTING_KEY))
		saved["creatures"][newHorizonsRecruitmentGrowth::SETTING_KEY].Integer() = 100;
	if(!saved["creatures"].Struct().contains(newHorizonsNeutralArmies::calibration::SETTING_KEY))
		saved["creatures"][newHorizonsNeutralArmies::calibration::SETTING_KEY] = newHorizonsNeutralArmies::calibration::disabledSnapshot();
	if(!saved["towns"].Struct().contains("governorResearchPoc"))
		saved["towns"]["governorResearchPoc"].Bool() = false;
	if(!saved["towns"].Struct().contains("governors"))
		saved["towns"]["governors"].Bool() = false;
	if(!saved["towns"].Struct().contains("governorRules"))
		saved["towns"]["governorRules"].Struct();
	if(!saved["towns"].Struct().contains("developmentPrerequisites"))
		saved["towns"]["developmentPrerequisites"].Bool() = false;
	if(!saved["towns"].Struct().contains(newHorizonsTowns::SPECIALIZATION_SETTING))
		saved["towns"][newHorizonsTowns::SPECIALIZATION_SETTING].Struct();
	loadOverrides(saved);
}

void GameSettings::validateSpecialtyOverrideSerialization(const JsonNode & overrides,
	const newHorizonsHeroes::SpecialtySerializationContext & context) const
{
	nativeRules::validatePilotOverrides(overrides);
	newHorizonsHeroes::validateCapturedSpecialtiesSerialization(overrides["heroes"]["newHorizons"], context, true);
}

void GameSettings::loadOverrides(const JsonNode & input)
{
	validatePilotPerkMerge(baseSettings[static_cast<size_t>(EGameSettings::HEROES_NEW_HORIZONS_PERKS)], input["heroes"]["newHorizonsPerks"]);
	// Reject a malformed effective hero policy before changing any option.
	validateOrdinaryHeroRuleMerge(baseSettings[static_cast<size_t>(EGameSettings::HEROES_NEW_HORIZONS)],
		input["heroes"]["newHorizons"]);
	// Validate the two new scalar rows together before any option is changed.
	// This is admission only; absence normalization remains binary-load-only.
	newHorizonsHeroes::validatePassiveFactionPolicies(input["heroes"]["newHorizonsPerks"]);
	validateCombatScalarOverrides(input, true, true);
	newHorizonsNeutralArmies::validateOverrides(input, true);
	newHorizonsRecruitmentGrowth::validateOverrides(input, true);
	validateGovernorResearchOverrides(input, true);
	validateGovernorOverrides(input, true);
	newHorizonsTowns::validateTownConstructionOverrides(input, true);
	newHorizonsTowns::validateSpecializationOverrides(input, true);
	newHorizonsNeutralArmies::calibration::validate(input["creatures"][newHorizonsNeutralArmies::calibration::SETTING_KEY]);
	for(const auto & option : settingProperties)
	{
		const JsonNode & optionValue = input[option.group][option.key];
		const bool explicitVersionedContext = (option.setting == EGameSettings::MAGIC_NEW_HORIZONS
			|| option.setting == EGameSettings::COMBAT_HERO_COMMANDS
			|| option.setting == EGameSettings::CREATURES_NEUTRAL_LEADERSHIP_CALIBRATION)
			&& input[option.group].Struct().contains(option.key);
		if (!optionValue.isNull() || explicitVersionedContext)
			addOverride(option.setting, optionValue);
	}
}

void GameSettings::addOverride(EGameSettings option, const JsonNode & input)
{
	if(option == EGameSettings::HEROES_NEW_HORIZONS)
		validateOrdinaryHeroRuleMerge(baseSettings[static_cast<size_t>(option)], input);
	if(option == EGameSettings::HEROES_NEW_HORIZONS_PERKS)
	{
		validatePilotPerkMerge(baseSettings[static_cast<size_t>(option)], input);
		newHorizonsHeroes::validatePassiveFactionPolicies(input);
	}
	if(option == EGameSettings::CREATURES_NEUTRAL_LEADERSHIP_CALIBRATION)
		newHorizonsNeutralArmies::calibration::validate(input);
	if(option == EGameSettings::COMBAT_NEW_HORIZONS_FINAL_LUCK
		|| option == EGameSettings::COMBAT_MORALE_EXTRA_DAMAGE_PERCENT)
	{
		JsonNode scalar;
		scalar["combat"][option == EGameSettings::COMBAT_NEW_HORIZONS_FINAL_LUCK
			? "newHorizonsFinalLuck" : "moraleExtraDamagePercent"] = input;
		validateCombatScalarOverrides(scalar, true, true);
	}
	if(option == EGameSettings::CREATURES_NEUTRAL_ARMY_SIZE_PERCENT)
	{
		JsonNode scalar;
		scalar["creatures"][newHorizonsNeutralArmies::SETTING_KEY] = input;
		newHorizonsNeutralArmies::validateOverrides(scalar, true);
	}
	if(option == EGameSettings::CREATURES_RECRUITMENT_GROWTH_PERCENT)
	{
		JsonNode scalar;
		scalar["creatures"][newHorizonsRecruitmentGrowth::SETTING_KEY] = input;
		newHorizonsRecruitmentGrowth::validateOverrides(scalar, true);
	}
	if((option == EGameSettings::TOWNS_GOVERNOR_RESEARCH_POC || option == EGameSettings::TOWNS_GOVERNORS) && !input.isBool())
		throw std::runtime_error("Governor research profile must be boolean");
	if(option == EGameSettings::TOWNS_DEVELOPMENT_PREREQUISITES && !input.isBool())
		throw std::runtime_error("Town construction prerequisites must be boolean");
	if(option == EGameSettings::TOWNS_GOVERNOR_RULES)
		governors::validateRules(input, true);
	if(option == EGameSettings::TOWNS_SPECIALIZATIONS)
		newHorizonsTowns::validateSpecializationRules(input);
	size_t index = static_cast<size_t>(option);

	overridenSettings[index] = input;
	if(option == EGameSettings::MAGIC_NEW_HORIZONS)
	{
		// Version, roster and formulas constitute one authored context.
		magicOverridePresent = true;
		actualSettings[index] = input;
	}
	else if(option == EGameSettings::COMBAT_HERO_COMMANDS)
	{
		// Command definitions and their version are one authored snapshot. Merging
		// a saved profile over the installed one could invent a mixed ruleset.
		heroCommandsOverridePresent = true;
		actualSettings[index] = input;
	}
	else if(option == EGameSettings::CREATURES_NEUTRAL_LEADERSHIP_CALIBRATION
		|| option == EGameSettings::TOWNS_GOVERNOR_RULES || option == EGameSettings::TOWNS_SPECIALIZATIONS)
		actualSettings[index] = input; // Captured absence/disabled must not inherit new installed defaults.
	else
	{
		JsonNode newValue = baseSettings[index];
		JsonUtils::mergeCopy(newValue, input);
		actualSettings[index] = newValue;
	}
}

const JsonNode & GameSettings::getValue(EGameSettings option) const
{
	auto index = static_cast<size_t>(option);

	assert(option == EGameSettings::MAGIC_NEW_HORIZONS
		|| option == EGameSettings::CARAVANS_RULES
		|| option == EGameSettings::COMBAT_HERO_COMMANDS
		|| option == EGameSettings::COMBAT_NEW_HORIZONS_FINAL_LUCK
		|| option == EGameSettings::HEROES_NEW_HORIZONS
		|| option == EGameSettings::HEROES_NEW_HORIZONS_CAPABILITIES
		|| option == EGameSettings::HEROES_NEW_HORIZONS_MASTERIES
		|| option == EGameSettings::HEROES_NEW_HORIZONS_PERKS
		|| option == EGameSettings::CREATURES_NEW_HORIZONS_CATEGORIES
		|| option == EGameSettings::CREATURES_NEUTRAL_LEADERSHIP_CALIBRATION
		|| option == EGameSettings::ARTIFACTS_RANDOM_POOL_EXCLUSIONS
		|| !actualSettings.at(index).isNull());
	return actualSettings.at(index);
}

std::optional<JsonNode> GameSettings::getMagicOverride() const
{
	if(!magicOverridePresent)
		return std::nullopt;
	return overridenSettings[static_cast<size_t>(EGameSettings::MAGIC_NEW_HORIZONS)];
}

JsonNode GameSettings::getFullConfig() const
{
	JsonNode result;
	for(const auto & option : settingProperties)
		result[option.group][option.key] = getValue(option.setting);

	return result;
}

JsonNode GameSettings::perkSerializationContext(const JsonNode & overrides) const
{
	const auto & fragment = overrides["heroes"]["newHorizonsPerks"];
	if(fragment.isNull())
		return JsonNode();
	// Settings persist an override fragment, not a complete hero capture. Resolve
	// it against this settings owner's admitted base only for validation. A whole
	// captured context retains its override flag and therefore replaces the base.
	JsonNode result = baseSettings[static_cast<size_t>(EGameSettings::HEROES_NEW_HORIZONS_PERKS)];
	JsonUtils::mergeCopy(result, fragment);
	return result;
}

JsonNode GameSettings::getAllOverrides() const
{
	JsonNode result;
	for(const auto & option : settingProperties)
	{
		const JsonNode & value = overridenSettings[static_cast<int32_t>(option.setting)];
		const bool explicitVersionedNull =
			(option.setting == EGameSettings::MAGIC_NEW_HORIZONS && magicOverridePresent)
			|| (option.setting == EGameSettings::COMBAT_HERO_COMMANDS && heroCommandsOverridePresent);
		if (!value.isNull() || explicitVersionedNull)
			result[option.group][option.key] = value;
	}

	return result;
}
