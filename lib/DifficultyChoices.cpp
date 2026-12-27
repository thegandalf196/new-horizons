/*
 * DifficultyChoices.cpp, part of VCMI / New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "DifficultyChoices.h"

#include "GameLibrary.h"
#include "GameSettings.h"
#include "constants/StringConstants.h"
#include "json/JsonNode.h"
#include "json/JsonUtils.h"
#include "modding/ModScope.h"

namespace
{
constexpr int LEVELS = static_cast<int>(EComputerPlay::COUNT);
static_assert(LEVELS == static_cast<int>(EStartingResources::COUNT));
static_assert(LEVELS == std::size(GameConstants::DIFFICULTY_NAMES));

const std::array<std::string, LEVELS> resourceKeys = {"lavish", "ample", "fair", "meagre", "none"};
constexpr std::array<int, LEVELS> ratings = {80, 100, 130, 160, 200};
constexpr int DAYS_IN_WEEK = 7;

int clampLevel(int number)
{
	return std::clamp(number, 0, LEVELS - 1);
}
}

EComputerPlay difficultyChoices::computerPlay(int number)
{
	return static_cast<EComputerPlay>(clampLevel(number));
}

EStartingResources difficultyChoices::startingResources(int number)
{
	return static_cast<EStartingResources>(clampLevel(number));
}

const std::string & difficultyChoices::key(EComputerPlay choice)
{
	return GameConstants::DIFFICULTY_NAMES[clampLevel(static_cast<int>(choice))];
}

const std::string & difficultyChoices::key(EStartingResources choice)
{
	return resourceKeys[clampLevel(static_cast<int>(choice))];
}

std::optional<EComputerPlay> difficultyChoices::computerPlayFromKey(const std::string & wanted)
{
	for(int number = 0; number < LEVELS; ++number)
		if(GameConstants::DIFFICULTY_NAMES[number] == wanted)
			return static_cast<EComputerPlay>(number);
	return std::nullopt;
}

std::optional<EStartingResources> difficultyChoices::startingResourcesFromKey(const std::string & wanted)
{
	for(int number = 0; number < LEVELS; ++number)
		if(resourceKeys[number] == wanted)
			return static_cast<EStartingResources>(number);
	return std::nullopt;
}

const std::string & difficultyChoices::configRow(EStartingResources choice)
{
	return GameConstants::DIFFICULTY_NAMES[clampLevel(static_cast<int>(choice))];
}

int difficultyChoices::ratingPercent(EComputerPlay play, EStartingResources resources)
{
	return (ratings[clampLevel(static_cast<int>(play))] + ratings[clampLevel(static_cast<int>(resources))]) / 2;
}

difficultyChoices::Allowance difficultyChoices::allowance(EStartingResources choice)
{
	const std::string & row = configRow(choice);
	JsonNode config = JsonUtils::assembleFromFiles("config/difficulty.json");
	config.setModScope(ModScope::scopeGame());

	Allowance result;
	result.human.resolveFromJson(config["human"][row]["resources"]);
	result.computer.resolveFromJson(config["ai"][row]["resources"]);
	for(const auto & bonus : config["human"][row]["globalBonuses"].Vector())
		result.creaturesRespectHuman |= bonus["type"].String() == "WANDERING_CREATURES_JOIN_BONUS";

	// The setting is a share of one day's income that is spread over a week.
	const JsonNode & weekly = LIBRARY->engineSettings()->getValue(EGameSettings::RESOURCES_WEEKLY_BONUSES_AI);
	result.computerGoldIncome = static_cast<int>(weekly[row]["gold"].Integer()) / DAYS_IN_WEEK;
	return result;
}
