/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt and AUTHORS. */
#include "StdInc.h"
#include "BattleAISelection.h"

#include "AIFactory.h"
#include "../json/JsonNode.h"

namespace
{
constexpr const char * adventureKey = "ai";
constexpr const char * battleKey = "battle-ai";
constexpr const char * neutralBattleKey = "neutral-battle-ai";

bool supportedBattleOverride(const std::string & name)
{
	// Comparison runs are limited to the maintained combat profiles.
	return (name == "HorizonsBattleAI" || name == "BattleAIQuick" || name == "BattleAI")
		&& AIFactory::isAvailableBattleAI(name);
}

std::optional<std::string> rejected(const char * option, const std::string & name)
{
	return "Unavailable controller for --" + std::string(option) + ": " + name;
}

std::optional<std::string> seatOverride(const JsonNode & config, PlayerColor color, const char * key)
{
	const JsonNode & session = config["session"];
	if(!session["headless"].Bool() || !color.isValidPlayer())
		return std::nullopt;
	const JsonNode & names = session[key];
	if(!names.isVector() || static_cast<size_t>(color.getNum()) >= names.Vector().size())
		return std::nullopt;
	const JsonNode & name = names.Vector()[color.getNum()];
	if(!name.isString() || name.String().empty())
		return std::nullopt;
	return name.String();
}
}

namespace battleAISelection
{
bool automaticBattle(bool humanParticipant, bool replayAllowed,
	bool quickCombat, bool battleOnly, bool forceQuickCombat)
{
	return !humanParticipant || (replayAllowed && (quickCombat || battleOnly)) || forceQuickCombat;
}

std::optional<std::string> setCommandLineControllers(JsonNode & session, const CommandLineControllers & requested)
{
	session[adventureKey].clear();
	session[battleKey].clear();
	session[neutralBattleKey].clear();

	for(const auto & name : requested.adventure)
		if(!AIFactory::isAvailableAdventureAI(name))
			return rejected(adventureKey, name);
	for(const auto & name : requested.battle)
		if(!supportedBattleOverride(name))
			return rejected(battleKey, name);
	if(requested.neutralBattle && !supportedBattleOverride(*requested.neutralBattle))
		return rejected(neutralBattleKey, *requested.neutralBattle);

	for(const auto & name : requested.adventure)
		session[adventureKey].Vector().emplace_back(name);
	for(const auto & name : requested.battle)
		session[battleKey].Vector().emplace_back(name);
	if(requested.neutralBattle)
		session[neutralBattleKey].String() = *requested.neutralBattle;
	return std::nullopt;
}

std::optional<std::string> commandLineAdventureAI(const JsonNode & config, PlayerColor color)
{
	return seatOverride(config, color, adventureKey);
}

std::optional<std::string> commandLineBattleAI(const JsonNode & config, PlayerColor color)
{
	if(color != PlayerColor::NEUTRAL)
		return seatOverride(config, color, battleKey);
	const JsonNode & session = config["session"];
	const JsonNode & name = session[neutralBattleKey];
	if(!session["headless"].Bool() || !name.isString() || name.String().empty())
		return std::nullopt;
	return name.String();
}

std::string adventureAIName(const JsonNode & config, PlayerColor color)
{
	return commandLineAdventureAI(config, color).value_or(std::string(defaultAdventureAI));
}

std::string battleAIName(const JsonNode & config, PlayerColor color)
{
	return commandLineBattleAI(config, color).value_or(std::string(defaultBattleAI));
}
}
