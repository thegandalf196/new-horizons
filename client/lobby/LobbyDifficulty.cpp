/*
 * LobbyDifficulty.cpp, part of VCMI / New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "LobbyDifficulty.h"

#include "../../lib/json/JsonNode.h"
#include "../../lib/texts/MetaString.h"

namespace
{
std::string textId(EComputerPlay choice, const std::string & part)
{
	return "vcmi.lobby.computerPlay." + difficultyChoices::key(choice) + "." + part;
}

std::string textId(EStartingResources choice, const std::string & part)
{
	return "vcmi.lobby.startingResources." + difficultyChoices::key(choice) + "." + part;
}

std::string text(const std::string & id, const ITranslator & translator)
{
	return MetaString::createFromTextID(id).toString(&translator);
}

std::string amounts(const ResourceSet & amount, const ITranslator & translator)
{
	const int64_t wood = amount[EGameResID::WOOD];
	const int64_t mercury = amount[EGameResID::MERCURY];
	const bool paired = wood == amount[EGameResID::ORE];
	const bool level = mercury == amount[EGameResID::SULFUR] && mercury == amount[EGameResID::CRYSTAL]
		&& mercury == amount[EGameResID::GEMS];

	MetaString result = MetaString::createFromTextID(paired && level
		? "vcmi.lobby.startingResources.amounts" : "vcmi.lobby.startingResources.amountsListed");
	result.replaceNumber(amount[EGameResID::GOLD]);
	if(paired && level)
	{
		result.replaceNumber(wood);
		result.replaceNumber(mercury);
	}
	else
	{
		for(const auto resource : {EGameResID::WOOD, EGameResID::ORE, EGameResID::MERCURY, EGameResID::SULFUR,
			EGameResID::CRYSTAL, EGameResID::GEMS})
			result.replaceNumber(amount[resource]);
	}
	return result.toString(&translator);
}

std::string startsWith(const std::string & who, const ResourceSet & amount, const ITranslator & translator)
{
	const std::string id = "vcmi.lobby.startingResources." + who;
	if(!amount.nonZero())
		return text(id + "Nothing", translator);
	MetaString result = MetaString::createFromTextID(id);
	result.replaceRawString(amounts(amount, translator));
	return result.toString(&translator);
}
}

lobbyDifficulty::Choices lobbyDifficulty::remembered(const JsonNode & general)
{
	Choices result;
	if(general["lastComputerPlay"].isNumber())
		result.play = difficultyChoices::computerPlay(static_cast<int>(general["lastComputerPlay"].Integer()));

	const JsonNode & resources = general["lastStartingResources"];
	if(resources.isNumber() && resources.Integer() >= 0)
		result.resources = difficultyChoices::startingResources(static_cast<int>(resources.Integer()));
	else if(general["lastDifficulty"].isNumber())
		result.resources = difficultyChoices::startingResources(static_cast<int>(general["lastDifficulty"].Integer()));
	return result;
}

std::string lobbyDifficulty::name(EComputerPlay choice, const ITranslator & translator)
{
	return text(textId(choice, "name"), translator);
}

std::string lobbyDifficulty::name(EStartingResources choice, const ITranslator & translator)
{
	return text(textId(choice, "name"), translator);
}

std::string lobbyDifficulty::help(EComputerPlay choice, const ITranslator & translator)
{
	return "{" + name(choice, translator) + "}\n\n" + text("vcmi.lobby.computerPlay.pending", translator);
}

std::string lobbyDifficulty::help(EStartingResources choice, const difficultyChoices::Allowance & allowance,
	const ITranslator & translator)
{
	std::string result = "{" + text(textId(choice, "heading"), translator) + "}\n\n";
	result += startsWith("human", allowance.human, translator);
	if(allowance.creaturesRespectHuman)
		result += " " + text("vcmi.lobby.startingResources.respect", translator);

	result += "\n\n" + startsWith("computer", allowance.computer, translator);
	if(allowance.computerGoldIncome != 0)
	{
		MetaString income = MetaString::createFromTextID(allowance.computerGoldIncome < 0
			? "vcmi.lobby.startingResources.incomeLower" : "vcmi.lobby.startingResources.incomeHigher");
		income.replaceNumber(std::abs(allowance.computerGoldIncome));
		result += " " + income.toString(&translator);
	}
	return result;
}
