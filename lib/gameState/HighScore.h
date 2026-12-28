/*
 * HighScore.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "../DifficultyChoices.h"
#include "../GameConstants.h"
#include "../texts/MetaString.h"

class CGameState;

class DLL_LINKAGE HighScoreParameter
{
public:
	int difficulty;
	EStartingResources startingResources = EStartingResources::AMPLE;
	EStartingResources computerStartingResources = EStartingResources::MEAGRE;
	int day;
	int townAmount;
	bool usedCheat;
	bool hasGrail;
	bool allEnemiesDefeated;
	std::string campaignName;
	/// map name lives in a map overlay, so it stays unresolved until the client displays it
	MetaString scenarioName;
	std::string playerName;

	template <typename Handler> void serialize(Handler &h)
	{
		h & difficulty;
		h & day;
		h & townAmount;
		h & usedCheat;
		h & hasGrail;
		h & allEnemiesDefeated;
		h & campaignName;
		if(h.hasFeature(Handler::Version::RECORD_TEXTS_METASTRING))
		{
			h & scenarioName;
		}
		else
		{
			// older saves stored the name already rendered in the writer's language
			std::string legacyScenarioName;
			h & legacyScenarioName;
			scenarioName = MetaString::createFromRawString(legacyScenarioName);
		}
		h & playerName;
		if(h.hasFeature(Handler::Version::NEW_HORIZONS_DIFFICULTY_CHOICES))
		{
			h & startingResources;
			h & computerStartingResources;
		}
		else if(!h.saving)
		{
			const auto choices = difficultyChoices::ofLevel(difficulty);
			startingResources = choices.human;
			computerStartingResources = choices.computer;
		}
	}

	/// Share of the basic score that the three difficulty choices grant.
	int ratingPercent() const
	{
		return difficultyChoices::ratingPercent(getDifficultyChoices());
	}

	difficultyChoices::Choices getDifficultyChoices() const
	{
		return {difficultyChoices::computerPlay(difficulty), startingResources, computerStartingResources};
	}
};
class DLL_LINKAGE HighScore
{
public:
	static HighScoreParameter prepareHighScores(const CGameState * gs, PlayerColor player, bool victory);
};

class DLL_LINKAGE HighScoreCalculation
{
public:
	struct Result
	{
		int basic = 0;
		int total = 0;
		int sumDays = 0;
		bool cheater = false;
	};

	std::vector<HighScoreParameter> parameters;
	bool isCampaign = false;

	Result calculate();
	static CreatureID getCreatureForPoints(int points, bool campaign);
};
