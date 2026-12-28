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

std::string textId(EResourceOwner owner)
{
	return owner == EResourceOwner::HUMAN ? "vcmi.lobby.startingResources" : "vcmi.lobby.computerStartingResources";
}

std::string text(const std::string & id, const ITranslator & translator)
{
	return MetaString::createFromTextID(id).toString(&translator);
}

std::string amounts(EStartingResources choice, const ITranslator & translator)
{
	const ResourceSet given = difficultyChoices::startingAmounts(choice);
	if(!given.nonZero())
		return text("vcmi.lobby.startingResources.nothing", translator);

	const auto wood = given[EGameResID::WOOD];
	const auto mercury = given[EGameResID::MERCURY];
	// A mod may set every amount apart.
	const bool even = wood == given[EGameResID::ORE] && mercury == given[EGameResID::SULFUR]
		&& mercury == given[EGameResID::CRYSTAL] && mercury == given[EGameResID::GEMS];
	MetaString result = MetaString::createFromTextID(even
		? "vcmi.lobby.startingResources.amounts" : "vcmi.lobby.startingResources.amountsListed");
	result.replaceNumber(given[EGameResID::GOLD]);
	if(even)
	{
		result.replaceNumber(wood);
		result.replaceNumber(mercury);
		return result.toString(&translator);
	}
	for(const auto resource : {EGameResID::WOOD, EGameResID::ORE, EGameResID::MERCURY, EGameResID::SULFUR,
		EGameResID::CRYSTAL, EGameResID::GEMS})
		result.replaceNumber(given[resource]);
	return result.toString(&translator);
}

/// The title of a line as the heading of its help, without the colon.
std::string heading(std::string title)
{
	if(title.ends_with(':'))
		title.pop_back();
	return "{" + title + "}\n\n";
}
}

difficultyChoices::Choices lobbyDifficulty::remembered(const JsonNode & general)
{
	difficultyChoices::Choices result;
	if(general["lastDifficulty"].isNumber())
		result = difficultyChoices::ofLevel(static_cast<int>(general["lastDifficulty"].Integer()));

	result.play = difficultyChoices::DEFAULT_PLAY;
	if(general["lastComputerPlay"].isNumber())
		result.play = difficultyChoices::computerPlay(static_cast<int>(general["lastComputerPlay"].Integer()));

	const auto read = [&general](const std::string & name, EStartingResources & choice)
	{
		if(general[name].isNumber() && general[name].Integer() >= 0)
			choice = difficultyChoices::startingResources(static_cast<int>(general[name].Integer()));
	};
	read("lastStartingResources", result.human);
	read("lastComputerStartingResources", result.computer);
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

std::string lobbyDifficulty::playHelp(const ITranslator & translator)
{
	return heading(text("vcmi.lobby.computerPlay.title", translator)) + text("vcmi.lobby.computerPlay.help", translator);
}

std::string lobbyDifficulty::title(EResourceOwner owner, const ITranslator & translator)
{
	return text(textId(owner) + ".title", translator);
}

std::string lobbyDifficulty::asSaved(const ITranslator & translator)
{
	return text("vcmi.lobby.computerStartingResources.asSaved", translator);
}

std::string lobbyDifficulty::help(EResourceOwner owner, std::optional<EStartingResources> chosen, const ITranslator & translator)
{
	std::string result = heading(title(owner, translator)) + text(textId(owner) + ".help", translator);
	if(chosen)
	{
		MetaString line = MetaString::createFromTextID(textId(owner) + ".chosen");
		line.replaceRawString(name(*chosen, translator));
		line.replaceRawString(amounts(*chosen, translator));
		result += "\n\n" + line.toString(&translator);
	}
	result += "\n";
	for(int step = 0; step < static_cast<int>(EStartingResources::COUNT); ++step)
	{
		const auto choice = static_cast<EStartingResources>(step);
		result += "\n" + name(choice, translator) + ": " + amounts(choice, translator);
	}
	return result;
}
