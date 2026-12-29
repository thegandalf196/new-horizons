/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "RewardRows.h"
#include "../../lib/CCreatureHandler.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/json/JsonNode.h"
#include "../../lib/json/JsonUtils.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/modding/IdentifierStorage.h"
#include "../../lib/modding/ModScope.h"

namespace horizons
{
namespace
{
std::set<MapObjectID> readTypes(const JsonNode & names)
{
	std::set<MapObjectID> result;
	for(const auto & name : names.Vector())
		if(const auto type = LIBRARY->identifiers()->getIdentifier(ModScope::scopeGame(), "object", name.String()))
			result.insert(MapObjectID(*type));
	return result;
}

TournamentSettings readTournament(const JsonNode & source)
{
	TournamentSettings result;
	const auto limits = [](const JsonNode & each)
	{
		return TournamentSettings::Limits{each["guardRatio"].Float(), each["rivalRatio"].Float(), each["reachMargin"].Float()};
	};
	result.even = limits(source["even"]);
	result.ahead = limits(source["ahead"]);
	const auto & returning = source["heroReturns"];
	result.returnRatio = returning["guardRatio"].Float();
	result.returnRatioBeforeFight = returning["ratioBeforeFight"].Float();
	result.returnDays = static_cast<int>(returning["daysBeforeFight"].Integer());
	const auto & lost = source["heroLost"];
	result.smallArmy = lost["smallArmy"].Float();
	result.smallArmyRatio = lost["smallArmyRatio"].Float();
	result.rivalStrength = source["rivalStrength"].Float();
	result.rivalHero = source["rivalHero"].Float();
	result.huntDays = source["huntDays"].Float();
	result.rivalTown = source["rivalTown"].Float();
	result.lastTown = source["lastTown"].Float();
	result.growthWeight = source["growthWeight"].Float();
	result.growth = readTypes(source["growth"]);
	result.income = readTypes(source["income"]);
	result.troopLimit = source["troopLimit"].Float();
	result.troopShare = source["troopShare"].Float();
	result.spellPointShare = source["spellPointShare"].Float();
	result.spareDays = source["spareDays"].Float();
	result.troopDays = static_cast<int>(source["troopDays"].Integer());
	result.hallDays = static_cast<int>(source["hallDays"].Integer());
	result.urgentShare = source["urgentShare"].Float();
	result.authorityWorth = source["authorityWorth"].Float();
	return result;
}
}

AdventureSettings::AdventureSettings(const JsonNode & node)
	: guardStrength(node["guardStrength"])
{
	for(const auto & [name, row] : node["rewards"].Struct())
	{
		const auto type = LIBRARY->identifiers()->getIdentifier(ModScope::scopeGame(), "object", name);
		if(!type)
			continue; // The identifier storage has reported the unknown name.
		const auto & once = row["once"].String();
		rewards[MapObjectID(*type)] = {row["value"].Float(), once == "hero" ? RewardRow::Once::HERO
			: once == "player" ? RewardRow::Once::PLAYER : RewardRow::Once::NEVER, {}};
		for(const auto & [resource, amount] : row["price"].Struct())
			if(const auto id = LIBRARY->identifiers()->getIdentifier(ModScope::scopeGame(), "resource", resource))
				rewards[MapObjectID(*type)].price[GameResID(*id)] = static_cast<int>(amount.Integer());
	}
	experiencePoint = node["experiencePoint"].Float();
	const auto & source = node["goals"];
	goals.horizonDays = source["horizonDays"].Float();
	goals.townDailyGold = source["townDailyGold"].Float();
	goals.townWeeklyTroops = source["townWeeklyTroops"].Float();
	goals.beyondShare = source["beyondShare"].Float();
	goals.unexploredTile = source["unexploredTile"].Float();
	goals.unexploredLimit = source["unexploredLimit"].Float();
	goals.powerMargin = source["powerMargin"].Float();
	goals.expectedMargin = source["expectedMargin"].Float();
	goals.patienceDays = static_cast<int>(source["patienceDays"].Integer());
	goals.shortHallShare = source["shortHallShare"].Float();
	goals.hallDays = source["hallDays"].Float();
	goals.leadSteps = static_cast<int>(source["leadSteps"].Integer());
	goals.leadShare = source["leadShare"].Float();
	escortExperience = node["escortExperience"].Float();
	const auto & fight = node["fights"];
	fights.acceptRatio = fight["acceptRatio"].Float();
	fights.lossExponent = fight["lossExponent"].Float();
	fights.lossShare = fight["lossShare"].Float();
	for(size_t level = 0; level < fights.walls.size(); ++level)
	{
		fights.walls[level] = fight["walls"][level].Float();
		fights.wallLoss[level] = fight["wallLoss"][level].Float();
	}
	fights.ruinFrom = fight["ruinFrom"].Float();
	fights.ruinAtParity = fight["ruinAtParity"].Float();
	fights.experienceMargin = fight["experienceMargin"].Float();
	fights.heroFactor = fight["heroFactor"].Float();
	fights.heroLevelFactor = fight["heroLevelFactor"].Float();
	fights.heroFactorLimit = fight["heroFactorLimit"].Float();
	const auto & tavern = node["heroes"];
	for(const auto & step : tavern["targets"].Vector())
		heroes.targets[static_cast<int>(step["day"].Integer())] = static_cast<int>(step["heroes"].Integer());
	heroes.perTown = static_cast<int>(tavern["perTown"].Integer());
	heroes.dayWorth = tavern["dayWorth"].Float();
	heroes.seatWorth = tavern["seatWorth"].Float();
	heroes.goldWorth = tavern["goldWorth"].Float();
	heroes.commandWorth = tavern["commandWorth"].Float();
	heroes.escortArmy = tavern["escortArmy"].Float();
	heroes.escortTroops = tavern["escortTroops"].Float();
	heroes.secondArmy = tavern["secondArmy"].Float();
	heroes.stationShare = tavern["stationShare"].Float();
	heroes.artifactShare = tavern["artifactShare"].Float();
	const auto & caution = node["safety"];
	safety.reachMargin = caution["reachMargin"].Float();
	safety.escortReach = caution["escortReach"].Float();
	safety.memoryDays = static_cast<int>(caution["memoryDays"].Integer());
	safety.fleeRatio = caution["fleeRatio"].Float();
	safety.fleeLevel = static_cast<int>(caution["fleeLevel"].Integer());
	const auto & look = caution["secondLook"].String();
	safety.secondLook = look == "all" ? SecondLook::ALL : look == "holds" ? SecondLook::HOLDS : SecondLook::NONE;
	safety.hireDays = caution["hireDays"].Float();
	safety.unseenShare = caution["unseenShare"].Float();
	safety.homeDays = caution["homeDays"].Float();
	safety.townReach = caution["townReach"].Float();
	safety.boldScore = caution["boldScore"].Float();
	const auto & war = node["attacks"];
	attacks.reachDays = war["reachDays"].Float();
	attacks.weakOwnerBonus = war["weakOwnerBonus"].Float();
	attacks.threatShare = war["threatShare"].Float();
	const auto & sea = node["boats"];
	boats.fleet = static_cast<int>(sea["fleet"].Integer());
	boats.nearby = static_cast<int>(sea["nearby"].Integer());
	boats.reserved = static_cast<int>(sea["reserved"].Integer());
	boats.escortShare = sea["escortShare"].Float();
	const auto & road = node["caravans"];
	caravans.minimumStrength = road["minimumStrength"].Float();
	caravans.maximumDays = static_cast<int>(road["maximumDays"].Integer());
	caravans.detour = road["detour"].Float();
	for(const auto & [name, worth] : node["projects"].Struct())
		projects.emplace(name, worth.Float());
	const auto & schooling = node["visits"];
	visits.primaryPoint = schooling["primaryPoint"].Float();
	visits.training = schooling["training"].Float();
	visits.blessing = schooling["blessing"].Float();
	visits.spellPoint = schooling["spellPoint"].Float();
	visits.spellLevel = schooling["spellLevel"].Float();
	tournament = readTournament(node["tournament"]);
	const auto & scouting = node["exploration"];
	exploration.sample = scouting["sample"].Float();
	exploration.townlessFactor = scouting["townlessFactor"].Float();
	exploration.tile = scouting["tile"].Float();
	exploration.armyRisk = scouting["armyRisk"].Float();
}

int HeroSettings::target(int day, int towns) const
{
	const auto step = targets.upper_bound(day);
	return (step == targets.begin() ? 0 : std::prev(step)->second) + perTown * std::max(0, towns - 1);
}

double AdventureSettings::value(MapObjectID type) const
{
	const auto row = rewards.find(type);
	return row == rewards.end() ? 0 : row->second.value;
}

const ResourceSet * AdventureSettings::priceOf(MapObjectID type) const
{
	const auto row = rewards.find(type);
	return row == rewards.end() || !row->second.price.nonZero() ? nullptr : &row->second.price;
}

double AdventureSettings::strengthOf(CreatureID creature) const
{
	return guardStrength.of(*creature.toCreature());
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

int chooseReward(const std::vector<Component> & offered, double experiencePoint, double goldWorth)
{
	int best = 0;
	double worth = -1;
	for(size_t index = 0; index < offered.size(); ++index)
	{
		const auto & each = offered[index];
		const double value = !each.value ? 0 : each.type == ComponentType::EXPERIENCE ? experiencePoint * *each.value
			: each.type == ComponentType::RESOURCE && each.subType.as<GameResID>() == GameResID::GOLD ? goldWorth * *each.value : 0;
		if(value > worth)
		{
			worth = value;
			best = static_cast<int>(index) + 1;
		}
	}
	return best;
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
