/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "RewardRows.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/json/JsonNode.h"
#include "../../lib/json/JsonUtils.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/modding/IdentifierStorage.h"
#include "../../lib/modding/ModScope.h"

namespace horizons
{
AdventureSettings::AdventureSettings(const JsonNode & node)
{
	for(const auto & [name, row] : node["rewards"].Struct())
	{
		const auto type = LIBRARY->identifiers()->getIdentifier(ModScope::scopeGame(), "object", name);
		if(!type)
			continue; // The identifier storage has reported the unknown name.
		const auto & once = row["once"].String();
		rewards[MapObjectID(*type)] = {row["value"].Float(), once == "hero" ? RewardRow::Once::HERO
			: once == "player" ? RewardRow::Once::PLAYER : RewardRow::Once::NEVER};
	}
	for(const auto & [name, factor] : node["guardStrength"].Struct())
		if(const auto creature = LIBRARY->identifiers()->getIdentifier(ModScope::scopeGame(), "creature", name))
			guardStrength[CreatureID(*creature)] = factor.Float();
	experiencePoint = node["experiencePoint"].Float();
	const auto & source = node["goals"];
	goals.horizonDays = source["horizonDays"].Float();
	goals.townDailyGold = source["townDailyGold"].Float();
	goals.townWeeklyTroops = source["townWeeklyTroops"].Float();
	goals.beyondShare = source["beyondShare"].Float();
	goals.unexploredTile = source["unexploredTile"].Float();
	goals.unexploredLimit = source["unexploredLimit"].Float();
	goals.powerMargin = source["powerMargin"].Float();
}

double AdventureSettings::value(MapObjectID type) const
{
	const auto row = rewards.find(type);
	return row == rewards.end() ? 0 : row->second.value;
}

double AdventureSettings::strengthOf(CreatureID creature) const
{
	const auto entry = guardStrength.find(creature);
	return entry == guardStrength.end() ? 1 : entry->second;
}

double AdventureSettings::rewardFor(const CGObjectInstance & object, PlayerColor player, const CGHeroInstance * hero) const
{
	const auto row = rewards.find(object.ID);
	if(row == rewards.end())
		return 0;
	const bool used = row->second.once == RewardRow::Once::PLAYER ? object.wasVisited(player)
		: row->second.once == RewardRow::Once::HERO && hero && object.wasVisited(hero);
	return used ? 0 : row->second.value;
}

const AdventureSettings & adventureSettings()
{
	static const AdventureSettings settings = []
	{
		const JsonNode node(JsonPath::builtin("config/ai/horizons/adventure"));
		JsonUtils::validate(node, "vcmi:horizonsAdventureAI", "HorizonsAI adventure settings");
		return AdventureSettings(node);
	}();
	return settings;
}
}
