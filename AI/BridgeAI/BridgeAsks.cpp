/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BridgeAsks.h"
#include "ArmyView.h"
#include "BridgeCommands.h"
#include "Observation.h"
#include "../../lib/CCreatureHandler.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/TerrainHandler.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/caravan/Caravan.h"
#include "../../lib/entities/artifact/CArtifact.h"
#include "../../lib/entities/building/CBuilding.h"
#include "../../lib/entities/faction/CTown.h"
#include "../../lib/entities/hero/CHero.h"
#include "../../lib/entities/hero/NewHorizonsPerkState.h"
#include "../../lib/gameState/UpgradeInfo.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/GovernorLandUse.h"
#include "../../lib/mapObjects/GovernorProjects.h"
#include "../../lib/mapObjects/GovernorResearch.h"
#include "../../lib/mapObjects/IMarket.h"
#include "../../lib/mapObjects/MiscObjects.h"
#include "../../lib/mapping/TerrainTile.h"
#include "../../lib/networkPacks/Component.h"
#include "../../lib/networkPacks/TradeItem.h"
#include "../../lib/spells/CSpell.h"
#include "../../lib/texts/CGeneralTextHandler.h"
#include "../../lib/texts/MetaString.h"

namespace bridge
{
namespace
{
constexpr int longestSearch = 28;

JsonNode & append(JsonNode & list)
{
	return list.Vector().emplace_back();
}

JsonNode listNode()
{
	JsonNode node;
	node.setType(JsonNode::JsonType::DATA_VECTOR);
	return node;
}

std::string plainKey(const std::string & key)
{
	return key.substr(key.find(':') + 1);
}

/// "days" counts from 0 for today; "cost" is the same distance in days with fractions.
void describeRoute(JsonNode & row, const CGPath & path)
{
	const auto & last = path.lastNode();
	row["days"] = number(int64_t{last.turns});
	row["cost"] = JsonNode(std::round(static_cast<double>(last.getCost()) * 100) / 100);
	row["move_left"] = number(int64_t{last.moveRemains});
	if(Routes::fights(path))
		row["fight"] = JsonNode(true);
}

JsonNode paths(Fields & fields, CCallback & cb)
{
	const auto id = fields.object("hero");
	const int days = fields.optionalInteger("max_days", 1, longestSearch).value_or(2);
	fields.done();
	const auto & hero = ownHero(cb, id);
	const Routes routes(cb, hero, days);
	auto rows = listNode();
	for(const auto * object : cb.getAllVisitableObjs())
	{
		if(object->id == id)
			continue;
		const auto path = routes.to(object->visitablePos());
		if(!path || path->lastNode().turns >= days)
			continue;
		try
		{
			visibleObject(cb, object->id);
		}
		catch(const Refusal &)
		{
			continue;
		}
		auto & row = append(rows);
		row["object"] = number(object->id);
		row["name"] = JsonNode(objectName(*object));
		describeRoute(row, *path);
	}
	std::ranges::stable_sort(rows.Vector(), {}, [](const JsonNode & row) { return row["cost"].Float(); });
	JsonNode answer;
	answer["paths"] = std::move(rows);
	return answer;
}

JsonNode path(Fields & fields, CCallback & cb)
{
	const auto id = fields.object("hero");
	const auto pos = fields.optionalPosition("to");
	const auto object = fields.optionalObject("object");
	fields.done();
	if(pos.has_value() == object.has_value())
		throw Refusal("give either 'to' or 'object'");
	const auto target = object ? visibleObject(cb, *object).visitablePos() : visibleTile(cb, *pos);
	const Routes routes(cb, ownHero(cb, id), longestSearch);
	const auto found = routes.to(target);
	JsonNode answer;
	answer["reachable"] = JsonNode(found.has_value());
	if(!found)
		return answer;
	describeRoute(answer, *found);
	for(auto node = std::next(found->nodes.rbegin()); node != found->nodes.rend(); ++node)
	{
		auto & step = append(answer["steps"]);
		step["pos"] = tile(node->coord);
		step["day"] = number(int64_t{node->turns});
		if(node->action == EPathNodeAction::BATTLE || node->action == EPathNodeAction::TELEPORT_BATTLE)
			step["fight"] = JsonNode(true);
		if(node->isTeleportAction())
			step["teleport"] = JsonNode(true);
	}
	return answer;
}

/// Explored tiles from which the hero would see unexplored ones, best first.
JsonNode frontier(Fields & fields, CCallback & cb)
{
	const auto id = fields.object("hero");
	const int days = fields.optionalInteger("max_days", 1, longestSearch).value_or(3);
	const int most = fields.optionalInteger("limit", 1, 100).value_or(12);
	fields.done();
	const auto & hero = ownHero(cb, id);
	const Routes routes(cb, hero, days);
	const int radius = hero.getSightRadius();
	struct Spot { int3 pos; int hidden; float cost; int days; };
	std::vector<Spot> spots;
	const auto size = cb.getMapSize();
	int3 pos;
	for(pos.z = 0; pos.z < size.z; ++pos.z)
		for(pos.x = 0; pos.x < size.x; ++pos.x)
			for(pos.y = 0; pos.y < size.y; ++pos.y)
			{
				const auto * node = routes.paths().getPathInfo(pos);
				if(!node->reachable() || node->turns >= days || pos == hero.visitablePos() || !cb.isVisible(pos)
					|| node->accessible != EPathAccessibility::ACCESSIBLE)
					continue;
				int hidden = 0;
				for(int x = pos.x - radius; x <= pos.x + radius; ++x)
					for(int y = pos.y - radius; y <= pos.y + radius; ++y)
						if(const int3 other(x, y, pos.z); cb.isInTheMap(other) && other.dist2d(pos) <= radius && !cb.isVisible(other))
							++hidden;
				if(hidden)
					spots.push_back({pos, hidden, node->getCost(), node->turns});
			}
	const auto score = [](const Spot & spot) { return spot.hidden / (0.3 + spot.cost); };
	std::ranges::stable_sort(spots, std::ranges::greater{}, score);
	JsonNode answer;
	answer["tiles"] = listNode();
	std::vector<int3> chosen;
	for(const auto & spot : spots)
	{
		// Neighbouring tiles reveal nearly the same; list places that differ.
		if(std::ranges::any_of(chosen, [&](const int3 & other) { return other.z == spot.pos.z && other.dist2d(spot.pos) < radius / 2.0; }))
			continue;
		const auto route = routes.to(spot.pos);
		if(!route || Routes::fights(*route))
			continue;
		chosen.push_back(spot.pos);
		auto & row = append(answer["tiles"]);
		row["pos"] = tile(spot.pos);
		row["reveals"] = number(int64_t{spot.hidden});
		describeRoute(row, *route);
		if(static_cast<int>(chosen.size()) >= most)
			break;
	}
	return answer;
}

const char * stateName(EBuildingState state)
{
	switch(state)
	{
	case EBuildingState::ALLOWED: return "allowed";
	case EBuildingState::NO_RESOURCES: return "lacks_resources";
	case EBuildingState::CANT_BUILD_TODAY: return "built_today";
	case EBuildingState::PREREQUIRES: return "needs_buildings";
	case EBuildingState::MISSING_BASE: return "needs_base";
	case EBuildingState::TOWN_LEVEL_REQUIRED: return "needs_town_level";
	case EBuildingState::ALREADY_PRESENT: return "built";
	default: return "unavailable";
	}
}

void describeProjects(JsonNode & answer, CCallback & cb, const CGTownInstance & town)
{
	using namespace newHorizonsGovernors;
	auto & rows = answer["projects"];
	rows = listNode();
	const auto consider = [&](ProjectType type, ObjectInstanceID target, SpellID spell = SpellID::NONE, const std::vector<int3> & places = {})
	{
		const auto quote = projectQuote(town, type, target, spell, places);
		if(!quote)
			return;
		auto & row = append(rows);
		row["project"] = JsonNode(projectKey(type));
		row["target"] = number(target);
		row["level"] = number(int64_t{quote->targetLevel});
		row["cost"] = resources(quote->cost);
		if(!quote->effectDescription.empty())
			row["effect"] = JsonNode(quote->effectDescription);
		if(const auto rate = workPerDawn(town, type, spell); rate > 0)
			row["days"] = number((quote->requiredWork + rate - 1) / rate);
		if(spell != SpellID::NONE)
			row["spell"] = JsonNode(shortKey(spell.toSpell()->getJsonKey()));
		if(!places.empty())
			row["tiles"] = tiles(places);
		if(!quote->focusChoices.empty())
			for(const auto focus : quote->focusChoices)
				row["focus"].Vector().push_back(number(static_cast<int64_t>(focus)));
	};
	for(const auto * holding : cb.getMyObjects())
		if(cb.getGovernorJurisdictionObject(holding->id) == town.id)
		{
			if(dynamic_cast<const CGMine *>(holding))
			{
				consider(ProjectType::MINE, holding->id);
				consider(ProjectType::MINE_GUARDS, holding->id);
			}
			else if(dynamic_cast<const CGDwelling *>(holding) && !dynamic_cast<const CGTownInstance *>(holding))
				consider(ProjectType::DWELLING, holding->id);
		}
	for(int index = 1; index <= static_cast<int>(ProjectType::LAST); ++index)
	{
		const auto type = static_cast<ProjectType>(index);
		if(type == ProjectType::MINE || type == ProjectType::MINE_GUARDS || type == ProjectType::DWELLING || spellProjectType(type))
			continue;
		if(!landProjectType(type))
		{
			consider(type, town.id);
			continue;
		}
		auto places = eligibleGovernorLandTiles(town, type);
		places.resize(std::min(places.size(), static_cast<size_t>(std::max(0, maximumLandOrderTiles(town, type)))));
		std::ranges::sort(places);
		if(!places.empty())
			consider(type, town.id, SpellID::NONE, places);
	}
	for(const auto spell : candidates(town))
		for(const auto type : {ProjectType::SPELL_RESEARCH, ProjectType::SCRIPTORIUM})
			consider(type, town.id, spell);
}

JsonNode townDetails(Fields & fields, CCallback & cb)
{
	const auto id = fields.object("town");
	fields.done();
	const auto & town = ownTown(cb, id);
	JsonNode answer;
	for(const auto & [building, info] : town.getTown()->buildings)
	{
		if(town.hasBuilt(building) || info->mode != CBuilding::BUILD_NORMAL)
			continue;
		const auto state = cb.canBuildStructure(&town, building);
		if(state == EBuildingState::FORBIDDEN)
			continue;
		auto & row = answer["buildings"][plainKey(info->getJsonKey())];
		row["name"] = JsonNode(info->getNameTranslated());
		row["state"] = JsonNode(stateName(state));
		row["cost"] = resources(town.getBuildingCost(building));
		if(state == EBuildingState::PREREQUIRES)
			for(const auto missing : town.genBuildingRequirements(building, true).getFulfillmentCandidates([&](const BuildingID & one) { return town.hasBuilt(one); }))
				row["missing"].Vector().emplace_back(plainKey(town.getTown()->buildings.at(missing)->getJsonKey()));
	}
	answer["stock"] = dwellingStock(cb, town);
	for(auto & row : answer["stock"].Vector())
	{
		const auto index = static_cast<size_t>(row["row"].Integer());
		row["weekly_growth"] = number(town.normalWeeklyGrowth(index));
	}
	if(town.hasBuilt(BuildingID::TAVERN))
	{
		answer["hire_cost"] = number(int64_t{cb.getHeroRecruitmentGoldCost(*cb.getPlayerID(), &town)});
		answer["heroes_for_hire"] = listNode();
		for(const auto * hero : cb.getAvailableHeroes(&town))
		{
			auto & row = append(answer["heroes_for_hire"]);
			row["hero"] = JsonNode(shortKey(hero->getHeroType()->getJsonKey()));
			row["name"] = JsonNode(LIBRARY->generaltexth->translate(hero->getNameTextID()));
			row["class"] = JsonNode(LIBRARY->generaltexth->translate(hero->getClassNameTextID()));
			row["level"] = number(int64_t{hero->level});
			row["army"] = armyView(*hero, hero);
		}
	}
	answer["guild"] = listNode();
	for(size_t level = 0; level < town.spells.size(); ++level)
		for(int index = 0; index < town.spellsAtLevel(static_cast<int>(level) + 1, true) && index < static_cast<int>(town.spells[level].size()); ++index)
			answer["guild"].Vector().emplace_back(shortKey(town.spells[level][index].toSpell()->getJsonKey()));
	for(const auto & offer : town.getWarMachineShopOffers())
		answer["machines"][shortKey(offer.artifact.toArtifact()->getJsonKey())] = number(int64_t{offer.price});
	if(newHorizonsGovernors::projectsEnabled(cb))
		describeProjects(answer, cb, town);
	if(cb.caravansEnabled())
		for(const auto * other : cb.getTownsInfo())
			if(other != &town)
				if(const auto estimate = cb.estimateCaravanTravel(town.visitablePos(), other))
				{
					auto & row = append(answer["caravan_to"]);
					row["town"] = number(other->id);
					row["days"] = number(int64_t{estimate->days});
				}
	return answer;
}

JsonNode market(Fields & fields, CCallback & cb)
{
	const auto place = fields.optionalObject("market");
	fields.done();
	const IMarket * found = nullptr;
	if(place)
		found = dynamic_cast<const IMarket *>(&visibleObject(cb, *place));
	else
		for(const auto * town : cb.getTownsInfo())
			if(!found && town->allowsTrade(EMarketMode::RESOURCE_RESOURCE))
				found = town;
	if(!found || !found->allowsTrade(EMarketMode::RESOURCE_RESOURCE))
		throw Refusal("no resource market");
	JsonNode answer;
	const auto goods = found->availableItemsIds(EMarketMode::RESOURCE_RESOURCE);
	for(const auto & sold : goods)
		for(const auto & bought : goods)
		{
			const auto sell = sold.as<GameResID>();
			const auto buy = bought.as<GameResID>();
			int give = 0, receive = 0;
			if(sell == buy || !found->getOffer(sell.getNum(), buy.getNum(), give, receive, EMarketMode::RESOURCE_RESOURCE))
				continue;
			auto & rate = answer["sell"][shortKey(GameResID::encode(sell.getNum()))][shortKey(GameResID::encode(buy.getNum()))];
			rate.Vector().push_back(number(int64_t{give}));
			rate.Vector().push_back(number(int64_t{receive}));
		}
	return answer;
}

/// The text and the components of the object's own popup, with the hero selected if one is named.
JsonNode objectDetails(Fields & fields, CCallback & cb)
{
	const auto id = fields.object("object");
	const auto observer = fields.optionalObject("hero");
	fields.done();
	const auto & object = visibleObject(cb, id);
	const auto me = *cb.getPlayerID();
	JsonNode answer;
	answer["name"] = JsonNode(objectName(object));
	answer["pos"] = tile(object.visitablePos());
	if(observer)
	{
		const auto & hero = ownHero(cb, *observer);
		answer["popup"] = JsonNode(text(object.getPopupText(&hero)));
		answer["shown"] = components(object.getPopupComponents(&hero));
	}
	else
	{
		answer["popup"] = JsonNode(text(object.getPopupText(me)));
		answer["shown"] = components(object.getPopupComponents(me));
	}
	if(const auto * dwelling = dynamic_cast<const CGDwelling *>(&object); dwelling && dwelling->getOwner() == me)
		answer["stock"] = dwellingStock(cb, *dwelling);
	return answer;
}

/// Public facts only: the AI value of both armies and the primary skills the player knows.
JsonNode forecast(Fields & fields, CCallback & cb)
{
	const auto id = fields.object("hero");
	const auto target = fields.object("object");
	fields.done();
	const auto & hero = ownHero(cb, id);
	const auto theirs = visibleStrength(cb, visibleObject(cb, target), &hero);
	JsonNode answer;
	answer["own_army_value"] = number(static_cast<int64_t>(hero.getArmyStrength()));
	answer["own_value_with_hero"] = number(static_cast<int64_t>(hero.getTotalStrength()));
	answer["basis"] = JsonNode("sums of creature AI values; low, middle and high of the count bands shown; no battle is simulated");
	if(!theirs)
	{
		answer["known"] = JsonNode(false);
		return answer;
	}
	answer["known"] = JsonNode(true);
	answer["their_value"].Vector() = {number(static_cast<int64_t>(theirs->low)), number(static_cast<int64_t>(theirs->middle)), number(static_cast<int64_t>(theirs->high))};
	const double own = std::max<double>(1, static_cast<double>(hero.getTotalStrength()));
	answer["their_share_percent"].Vector() = {number(static_cast<int64_t>(100 * theirs->low / own)),
		number(static_cast<int64_t>(100 * theirs->middle / own)), number(static_cast<int64_t>(100 * theirs->high / own))};
	return answer;
}

JsonNode creature(Fields & fields, CCallback &)
{
	const auto key = fields.string("creature");
	fields.done();
	for(const auto & kind : LIBRARY->creh->objects)
	{
		if(!kind || shortKey(kind->getJsonKey()) != key)
			continue;
		JsonNode answer;
		answer["name"] = JsonNode(kind->getNamePluralTranslated());
		answer["level"] = number(int64_t{kind->getLevel()});
		answer["melee_attack"] = number(int64_t{kind->getBaseMeleeAttack()});
		answer["ranged_attack"] = number(int64_t{kind->getBaseRangedAttack()});
		answer["initiative"] = number(int64_t{kind->getBaseInitiative()});
		answer["defense"] = number(int64_t{kind->getBaseDefense()});
		answer["damage"].Vector() = {number(int64_t{kind->getBaseDamageMin()}), number(int64_t{kind->getBaseDamageMax()})};
		answer["hit_points"] = number(int64_t{kind->getBaseHitPoints()});
		answer["speed"] = number(int64_t{kind->getBaseSpeed()});
		answer["shots"] = number(int64_t{kind->getBaseShots()});
		answer["ai_value"] = number(int64_t{kind->getAIValue()});
		answer["cost"] = resources(kind->getFullRecruitCost());
		for(const auto better : kind->upgrades)
			answer["upgrades"].Vector().emplace_back(shortKey(better.toCreature()->getJsonKey()));
		return answer;
	}
	throw Refusal("no creature '" + key + "'");
}

JsonNode heroDetails(Fields & fields, CCallback & cb)
{
	const auto id = fields.object("hero");
	fields.done();
	const auto & hero = ownHero(cb, id);
	JsonNode answer;
	answer["specialty"] = JsonNode(hero.getHeroType()->getSpecialtyDescriptionTranslated());
	answer["luck"] = number(int64_t{hero.luckVal()});
	answer["morale"] = number(int64_t{hero.moraleVal()});
	answer["dig"] = JsonNode(hero.diggingStatus() == EDiggingStatus::CAN_DIG);
	for(const auto & perk : hero.getPerkState().getSelected())
		if(const auto definition = newHorizonsHeroes::perkDefinition(hero.getPerkState().getRules(), perk.skillId, perk.perkId))
			answer["perks"][perk.perkId] = JsonNode(definition->description);
	for(const auto spell : hero.getInscribedSpellsForCasting())
	{
		const auto * known = spell.toSpell();
		if(known->isAdventure())
			answer["adventure_spells"][shortKey(known->getJsonKey())] = number(int64_t{cb.getSpellCost(known, &hero)});
	}
	for(const auto & [slot, stack] : hero.Slots())
	{
		UpgradeInfo info(stack->getCreatureID());
		cb.fillUpgradeInfo(&hero, slot, info);
		for(const auto better : info.getAvailableUpgrades())
		{
			auto & row = append(answer["upgrades"]);
			row["slot"] = number(int64_t{slot.getNum()});
			row["creature"] = JsonNode(shortKey(better.toCreature()->getJsonKey()));
			row["cost_each"] = resources(info.getUpgradeCostsFor(better));
		}
	}
	return answer;
}

JsonNode armyFitAsk(Fields & fields, CCallback & cb)
{
	const auto from = fields.object("from");
	const auto to = fields.object("to");
	fields.done();
	const auto & receiver = ownHero(cb, to);
	for(const auto * town : cb.getTownsInfo())
		if(town->id == from)
			return armyFit(*town, receiver);
	return armyFit(ownHero(cb, from), receiver);
}

/// One letter per tile. The key travels with the answer.
JsonNode terrain(Fields & fields, CCallback & cb)
{
	const auto corner = fields.position("from");
	const int width = fields.optionalInteger("width", 1, 144).value_or(36);
	const int height = fields.optionalInteger("height", 1, 144).value_or(36);
	fields.done();
	if(!cb.isInTheMap(corner))
		throw Refusal("the corner is outside the map");
	JsonNode answer;
	answer["from"] = tile(corner);
	answer["key"] = JsonNode("? unexplored, # blocked, ~ water, . land, = road, o object, M monster, H hero, T town");
	const auto size = cb.getMapSize();
	for(int y = corner.y; y < std::min(size.y, corner.y + height); ++y)
	{
		std::string row;
		for(int x = corner.x; x < std::min(size.x, corner.x + width); ++x)
		{
			const int3 pos(x, y, corner.z);
			if(!cb.isVisible(pos))
			{
				row += '?';
				continue;
			}
			const auto * ground = cb.getTile(pos, false);
			char letter = !ground->entrableTerrain() || ground->blocked() ? '#' : ground->isWater() ? '~' : ground->hasRoad() ? '=' : '.';
			for(const auto * object : cb.getVisitableObjs(pos, false))
			{
				try
				{
					visibleObject(cb, object->id);
				}
				catch(const Refusal &)
				{
					continue;
				}
				letter = object->ID == Obj::MONSTER ? 'M' : object->ID == Obj::HERO ? 'H' : object->ID == Obj::TOWN ? 'T' : 'o';
			}
			row += letter;
		}
		answer["rows"].Vector().emplace_back(row);
	}
	return answer;
}

using Handler = JsonNode (*)(Fields &, CCallback &);

const std::map<std::string, Handler> & handlers()
{
	static const std::map<std::string, Handler> table{
		{"paths", paths}, {"path", path}, {"frontier", frontier}, {"town", townDetails}, {"market", market},
		{"object", objectDetails}, {"forecast", forecast}, {"creature", creature}, {"hero", heroDetails},
		{"army_fit", armyFitAsk}, {"terrain", terrain}};
	return table;
}
}

std::vector<std::string> askNames()
{
	std::vector<std::string> names;
	for(const auto & [name, handler] : handlers())
		names.push_back(name);
	return names;
}

JsonNode answerAsk(const std::string & name, Fields & fields, CCallback & cb)
{
	const auto found = handlers().find(name);
	if(found == handlers().end())
		throw Refusal("unknown question '" + name + "'");
	return found->second(fields, cb);
}
}
