/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "Observation.h"
#include "ArmyView.h"
#include "../../lib/CCreatureHandler.h"
#include "../../lib/CPlayerState.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/IGameSettings.h"
#include "../../lib/StartInfo.h"
#include "../../lib/LeadershipMode.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/caravan/Caravan.h"
#include "../../lib/entities/artifact/CArtifact.h"
#include "../../lib/entities/artifact/CArtifactInstance.h"
#include "../../lib/entities/building/CBuilding.h"
#include "../../lib/entities/faction/CFaction.h"
#include "../../lib/entities/faction/CTown.h"
#include "../../lib/entities/hero/NewHorizonsLeadership.h"
#include "../../lib/gameState/InfoAboutArmy.h"
#include "../../lib/mapObjects/CGCreature.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/EstatesStewardship.h"
#include "../../lib/mapObjects/GovernorProjects.h"
#include "../../lib/mapObjects/MiscObjects.h"
#include "../../lib/mapObjects/TownRecruitmentOffers.h"
#include "../../lib/networkPacks/Component.h"
#include "../../lib/spells/CSpell.h"
#include "../../lib/texts/CGeneralTextHandler.h"
#include "../../lib/texts/MetaString.h"

namespace bridge
{
namespace
{
constexpr std::array projectKeys{
	"none", "jurisdiction", "mine", "dwelling", "fortifications", "spell_research", "mine_guards", "research_program",
	"guard_program", "pastures", "fishery", "cisterns", "desert_waystations", "stone_quarry", "snow_roads",
	"salt_the_earth", "land_reclamation", "relay_stables", "library_observatory", "mystic_pond", "deep_portal",
	"gate_relay", "visiting_fellows", "arcane_reservoir", "stormclouds", "mess_hall", "captains_quarters",
	"salting_program", "reclamation_program", "change_pond_focus", "change_library_focus", "foundry", "tax_reform",
	"public_works", "commodity_exchange", "forestry", "armory_drills", "scriptorium", "ossuary_rites", "post_horses",
	"royal_stables", "fountain_pilgrimage", "fire_adepts", "infernal_pact", "amplifier_attunement",
	"portal_attunement", "war_seminars", "ballista_crews", "blood_rites", "phoenix_rookery"};
static_assert(projectKeys.size() == static_cast<size_t>(newHorizonsGovernors::ProjectType::LAST) + 1);

std::string translated(const std::string & id)
{
	return LIBRARY->generaltexth->translate(id);
}

JsonNode emptyStruct()
{
	JsonNode node;
	node.setType(JsonNode::JsonType::DATA_STRUCT);
	return node;
}

JsonNode keyList(const std::vector<std::string> & keys)
{
	JsonNode node;
	node.setType(JsonNode::JsonType::DATA_VECTOR);
	for(const auto & key : keys)
		node.Vector().emplace_back(key);
	return node;
}

std::string artifactKey(const ArtSlotInfo & slot)
{
	const auto * item = slot.getArt();
	if(!item)
		return {};
	auto key = shortKey(item->getType()->getJsonKey());
	if(const auto spell = item->getScrollSpellID(); spell.hasValue())
		key += "=" + shortKey(spell.toSpell()->getJsonKey());
	return key;
}

JsonNode heroView(const CCallback & cb, const CGHeroInstance & hero)
{
	JsonNode view;
	view["name"] = JsonNode(translated(hero.getNameTextID()));
	view["class"] = JsonNode(translated(hero.getClassNameTextID()));
	view["pos"] = tile(hero.visitablePos());
	view["move"] = number(int64_t{hero.movementPointsRemaining()});
	view["move_max"] = number(int64_t{hero.movementPointsLimit()});
	view["mana"] = number(hero.getManaAvailable());
	view["mana_max"] = number(int64_t{hero.manaLimit()});
	view["level"] = number(int64_t{hero.level});
	view["experience"] = number(static_cast<int64_t>(hero.exp));
	for(const auto skill : {PrimarySkill::ATTACK, PrimarySkill::DEFENSE, PrimarySkill::SPELL_POWER, PrimarySkill::KNOWLEDGE})
		view["primary"].Vector().push_back(number(int64_t{hero.getPrimSkillLevel(skill)}));
	view["skills"] = emptyStruct();
	for(const auto & [skill, rank] : hero.secSkills)
		if(skill != SecondarySkill::NONE)
			view["skills"][shortKey(SecondarySkill::encode(skill.getNum()))] = number(int64_t{rank});
	std::vector<std::string> perks, spells, backpack;
	for(const auto & perk : hero.getPerkState().getSelected())
		perks.push_back(perk.perkId);
	view["perks"] = keyList(perks);
	for(const auto spell : hero.getSpellsInSpellbook())
		spells.push_back(shortKey(spell.toSpell()->getJsonKey()));
	view["spellbook"] = JsonNode(hero.hasSpellbook());
	view["spells"] = keyList(spells);
	view["worn"] = emptyStruct();
	for(const auto & [position, slot] : hero.artifactsWorn)
		if(auto key = artifactKey(slot); !key.empty() && position != ArtifactPosition::SPELLBOOK)
			view["worn"][std::to_string(position.getNum())] = JsonNode(key);
	for(const auto & slot : hero.artifactsInBackpack)
		backpack.push_back(artifactKey(slot));
	view["backpack"] = keyList(backpack);
	view["army"] = armyView(hero, &hero);
	view["army_value"] = number(static_cast<int64_t>(hero.getArmyStrength()));
	view["leadership"] = number(newHorizonsHeroes::leadershipHeroReadout(hero).effectiveLeadership);
	if(hero.isGarrisoned())
		view["garrisoned"] = JsonNode(true);
	if(const auto * town = hero.getVisitedTown())
		view["town"] = number(town->id);
	if(hero.inBoat())
		view["in_boat"] = JsonNode(true);
	if(const auto * home = newHorizonsEstates::stewardedTown(hero))
		view["steward_of"] = number(home->id);
	return view;
}

JsonNode townView(CCallback & cb, const CGTownInstance & town)
{
	JsonNode view;
	view["name"] = JsonNode(translated(town.getNameTextID()));
	view["faction"] = JsonNode(shortKey(town.getFaction()->getJsonKey()));
	view["pos"] = tile(town.visitablePos());
	view["hall"] = number(int64_t{town.hallLevel()});
	view["fort"] = number(static_cast<int64_t>(town.fortLevel()));
	view["income"] = resources(town.dailyIncome());
	view["built_today"] = JsonNode(town.built > 0);
	view["buildable"] = emptyStruct();
	std::vector<std::string> built;
	for(const auto & [id, building] : town.getTown()->buildings)
	{
		if(town.hasBuilt(id))
		{
			built.push_back(building->getJsonKey().substr(building->getJsonKey().find(':') + 1));
			continue;
		}
		if(building->mode != CBuilding::BUILD_NORMAL)
			continue;
		const auto state = cb.canBuildStructure(&town, id);
		if(state != EBuildingState::ALLOWED && state != EBuildingState::NO_RESOURCES && state != EBuildingState::CANT_BUILD_TODAY)
			continue;
		auto offer = resources(town.getBuildingCost(id));
		if(state == EBuildingState::NO_RESOURCES)
			offer["lacking"] = JsonNode(true);
		view["buildable"][building->getJsonKey().substr(building->getJsonKey().find(':') + 1)] = std::move(offer);
	}
	view["built"] = keyList(built);
	view["garrison"] = armyView(town, nullptr);
	if(const auto * hero = town.getVisitingHero())
		view["visitor"] = number(hero->id);
	if(const auto * hero = town.getGarrisonHero())
		view["garrison_hero"] = number(hero->id);
	view["stock"] = dwellingStock(cb, town);
	if(const auto * steward = newHorizonsEstates::townSteward(town))
		view["steward"] = number(steward->id);
	if(const auto project = cb.getGovernorProject(town.id); !project.empty())
	{
		auto & work = view["project"];
		work["type"] = JsonNode(projectKey(project.type));
		work["target"] = number(project.target);
		work["level"] = number(int64_t{project.targetLevel});
		if(project.requiredWork > 0)
			work["percent"] = number(100 * project.completedWork / project.requiredWork);
		if(const auto rate = newHorizonsGovernors::workPerDawn(town, project.type, project.spell); rate > 0)
			work["days_left"] = number((project.requiredWork - project.completedWork + rate - 1) / rate);
	}
	return view;
}

JsonNode objectView(CCallback & cb, const CGObjectInstance & object, const std::vector<const CGHeroInstance *> & heroes)
{
	const auto me = *cb.getPlayerID();
	JsonNode view;
	view["type"] = JsonNode(object.getTypeName());
	view["name"] = JsonNode(objectName(object));
	view["pos"] = tile(object.visitablePos());
	if(object.getOwner().isValidPlayer())
		view["owner"] = JsonNode(object.getOwner() == me ? "me" : colour(object.getOwner()));
	if(object.ID == Obj::MONSTER)
	{
		// A mixed neutral army shows only its leading creature on the map and in its popup.
		const InfoAboutArmy shown(dynamic_cast<const CArmedInstance *>(&object), false);
		if(!shown.army.empty())
			view["band"] = JsonNode(band(shown.army.begin()->second.getCount()));
	}
	if(object.getOwner() == me)
		if(const auto * dwelling = dynamic_cast<const CGDwelling *>(&object))
			view["stock"] = dwellingStock(cb, *dwelling);
	if(object.wasVisited(me))
		view["visited"] = JsonNode(true);
	else
		for(const auto * hero : heroes)
			if(object.wasVisited(hero))
				view["visited_by"].Vector().push_back(number(hero->id));
	if(object.ID != Obj::MONSTER)
		if(const auto guard = guardOf(cb, object.visitablePos()); guard != ObjectInstanceID::NONE)
			view["guard"] = number(guard);
	return view;
}

JsonNode rivalHeroView(CCallback & cb, const CGHeroInstance & hero)
{
	JsonNode view;
	InfoAboutHero shown;
	view["kind"] = JsonNode("hero");
	view["pos"] = tile(hero.visitablePos());
	view["owner"] = JsonNode(colour(hero.getOwner()));
	if(cb.getHeroInfo(&hero, shown))
	{
		view["name"] = JsonNode(text(shown.name));
		view["army"] = foreignArmyView(shown.army);
	}
	return view;
}

JsonNode rivalTownView(CCallback & cb, const CGTownInstance & town)
{
	JsonNode view;
	InfoAboutTown shown;
	view["kind"] = JsonNode("town");
	view["pos"] = tile(town.visitablePos());
	view["owner"] = JsonNode(colour(town.getOwner()));
	if(cb.getTownInfo(&town, shown))
	{
		view["name"] = JsonNode(text(shown.name));
		view["faction"] = JsonNode(shortKey(shown.tType->faction->getJsonKey()));
		view["fort"] = number(int64_t{shown.fortLevel});
		view["army"] = foreignArmyView(shown.army);
	}
	return view;
}

JsonNode caravanView(CCallback & cb)
{
	auto view = emptyStruct();
	for(const auto * caravan : cb.getActiveCaravans())
	{
		auto & row = view[std::to_string(caravan->id)];
		row["pos"] = tile(caravan->position);
		row["to"] = number(caravan->destination);
		row["days_left"] = number(int64_t{caravan->remainingDays});
		static constexpr std::array states{"travelling", "blocked", "needs_redirection", "waits_for_garrison_space"};
		row["state"] = JsonNode(states.at(static_cast<size_t>(caravan->status)));
		for(const auto & stack : caravan->cargo)
		{
			JsonNode cargo;
			cargo["creature"] = JsonNode(shortKey(stack->getCreatureID().toCreature()->getJsonKey()));
			cargo["count"] = number(int64_t{stack->getCount()});
			row["cargo"].Vector().push_back(std::move(cargo));
		}
	}
	return view;
}
}

std::string projectKey(newHorizonsGovernors::ProjectType type)
{
	return projectKeys.at(static_cast<size_t>(type));
}

std::string objectName(const CGObjectInstance & object)
{
	if(const auto * monster = dynamic_cast<const CGCreature *>(&object))
		return shortKey(monster->getCreatureID().toCreature()->getJsonKey());
	return text(object.getObjectName());
}

ObjectInstanceID guardOf(CCallback & cb, const int3 & pos)
{
	if(!cb.isVisible(pos))
		return ObjectInstanceID::NONE;
	const auto from = cb.guardingCreaturePosition(pos);
	if(!cb.isInTheMap(from) || !cb.isVisible(from))
		return ObjectInstanceID::NONE;
	for(const auto * object : cb.getVisitableObjs(from, false))
		if(object->ID == Obj::MONSTER)
			return object->id;
	return ObjectInstanceID::NONE;
}

JsonNode dwellingStock(CCallback & cb, const CGDwelling & dwelling)
{
	JsonNode rows;
	rows.setType(JsonNode::JsonType::DATA_VECTOR);
	for(size_t index = 0; index < dwelling.creatures.size(); ++index)
	{
		const auto offer = townRecruitmentOffers::query(dwelling, index, *cb.getPlayerID());
		if(!offer || offer->choices.empty())
			continue;
		JsonNode row;
		row["row"] = number(static_cast<int64_t>(index));
		row["count"] = number(int64_t{offer->available});
		for(const auto creature : offer->choices)
			row["creatures"].Vector().emplace_back(shortKey(creature.toCreature()->getJsonKey()));
		row["cost"] = resources(dwelling.getRecruitmentCost(offer->choices.back()));
		rows.Vector().push_back(std::move(row));
	}
	return rows;
}

JsonNode component(const Component & item)
{
	static constexpr std::array kinds{"primary", "skill", "resource", "resource_per_day", "creature", "artifact", "scroll",
		"mana", "experience", "level", "spell", "morale", "luck", "building", "hero", "player"};
	JsonNode node;
	const auto index = static_cast<size_t>(item.type);
	node["kind"] = JsonNode(index < kinds.size() ? kinds[index] : "none");
	switch(item.type)
	{
	case ComponentType::PRIM_SKILL:
	case ComponentType::SEC_SKILL:
	case ComponentType::RESOURCE:
	case ComponentType::RESOURCE_PER_DAY:
	case ComponentType::CREATURE:
	case ComponentType::ARTIFACT:
	case ComponentType::SPELL_SCROLL:
	case ComponentType::SPELL:
	case ComponentType::HERO_PORTRAIT:
	case ComponentType::FLAG:
		node["what"] = JsonNode(shortKey(item.subType.toString()));
		break;
	default:
		break;
	}
	if(item.value)
		node["value"] = number(int64_t{*item.value});
	return node;
}

JsonNode components(const std::vector<Component> & items)
{
	JsonNode node;
	node.setType(JsonNode::JsonType::DATA_VECTOR);
	for(const auto & item : items)
		node.Vector().push_back(component(item));
	return node;
}

namespace
{
/// Objects whose tile may be explored although the interface shows nothing: map events, and a
/// rival hero inside a town's garrison, whose presence only the town's own troop display hints at.
bool concealed(CCallback & cb, const CGObjectInstance & object)
{
	if(object.ID == Obj::EVENT)
		return true;
	const auto * hero = dynamic_cast<const CGHeroInstance *>(&object);
	return hero && hero->getOwner() != *cb.getPlayerID() && hero->isGarrisoned();
}
}

const CGObjectInstance & visibleObject(CCallback & cb, ObjectInstanceID id)
{
	const auto * object = cb.getObj(id, false);
	if(!object || !cb.isVisible(object) || concealed(cb, *object))
		throw Refusal("no visible object " + std::to_string(id.getNum()));
	return *object;
}

const CGHeroInstance & ownHero(CCallback & cb, ObjectInstanceID id)
{
	for(const auto * hero : cb.getHeroesInfo())
		if(hero->id == id)
			return *hero;
	throw Refusal("no own hero " + std::to_string(id.getNum()));
}

const CGTownInstance & ownTown(CCallback & cb, ObjectInstanceID id)
{
	for(const auto * town : cb.getTownsInfo())
		if(town->id == id)
			return *town;
	throw Refusal("no own town " + std::to_string(id.getNum()));
}

int3 visibleTile(CCallback & cb, const int3 & pos)
{
	if(!cb.isInTheMap(pos))
		throw Refusal("the tile is outside the map");
	if(!cb.isVisible(pos))
		throw Refusal("the tile is not explored");
	return pos;
}

std::optional<Strength> visibleStrength(CCallback & cb, const CGObjectInstance & object, const CGHeroInstance * observer)
{
	Strength total;
	const auto add = [&](const ArmyDescriptor & army, bool leaderOnly)
	{
		for(const auto & [slot, stack] : army)
		{
			const double value = stack.getCreature() ? stack.getCreature()->getAIValue() : 0;
			const auto limits = army.isDetailed ? std::pair(stack.getCount(), stack.getCount()) : bandLimits(stack.getCount());
			total.low += value * limits.first;
			total.middle += value * (limits.first + limits.second) / 2;
			total.high += value * limits.second;
			if(leaderOnly)
				break;
		}
	};
	if(object.ID == Obj::HERO)
	{
		InfoAboutHero shown;
		if(!cb.getHeroInfo(&object, shown, observer))
			return std::nullopt;
		add(shown.army, false);
	}
	else if(object.ID == Obj::TOWN || object.ID == Obj::GARRISON || object.ID == Obj::GARRISON2)
	{
		InfoAboutTown shown;
		if(!cb.getTownInfo(&object, shown, observer))
			return std::nullopt;
		add(shown.army, false);
	}
	else if(object.ID == Obj::MONSTER)
		add(InfoAboutArmy(dynamic_cast<const CArmedInstance *>(&object),
			observer && observer->hasVisions(&object, BonusCustomSubtype::visionsMonsters)).army, true);
	else
	{
		// Guards of banks and dwellings count only when the popup itself lists them.
		for(const auto & item : object.getPopupComponents(*cb.getPlayerID()))
			if(item.type == ComponentType::CREATURE && item.value)
			{
				const double value = static_cast<double>(item.subType.as<CreatureID>().toCreature()->getAIValue()) * *item.value;
				total.low += value;
				total.middle += value;
				total.high += value;
			}
	}
	return total.high > 0 ? std::optional(total) : std::nullopt;
}

std::set<ObjectInstanceID> visibleRivals(CCallback & cb)
{
	std::set<ObjectInstanceID> result;
	for(const auto * object : cb.getAllVisitableObjs())
		if((object->ID == Obj::HERO || object->ID == Obj::TOWN) && object->getOwner().isValidPlayer()
			&& object->getOwner() != *cb.getPlayerID() && !concealed(cb, *object))
			result.insert(object->id);
	return result;
}

JsonNode Observation::options(CCallback & cb)
{
	JsonNode view;
	view["leadership_mode"] = JsonNode(leadershipModes::key(cb.getLeadershipMode()));
	view["days_march"] = JsonNode(cb.isDaysMarchEnabled());
	view["caravans"] = JsonNode(cb.caravansEnabled());
	view["town_development"] = JsonNode(!newHorizonsEstates::townDevelopmentPackageOff(cb));
	view["stewards"] = JsonNode(newHorizonsEstates::stewardsAvailable(cb));
	view["projects"] = JsonNode(newHorizonsGovernors::projectsEnabled(cb));
	view["difficulty"] = number(int64_t{cb.getStartInfo()->difficulty});
	view["days_in_week"] = number(int64_t{cb.getCalendar().getDaysInWeek()});
	view["map_size"] = tile(cb.getMapSize());
	view["max_heroes_on_map"] = number(int64_t{cb.getSettings().getInteger(EGameSettings::HEROES_PER_PLAYER_ON_MAP_CAP)});
	view["max_heroes"] = number(int64_t{cb.getSettings().getInteger(EGameSettings::HEROES_PER_PLAYER_TOTAL_CAP)});
	for(const auto & [player, settings] : cb.getStartInfo()->playerInfos)
		view["players"].Vector().emplace_back(colour(player));
	return view;
}

JsonNode Observation::player() const
{
	const auto calendar = cb.getCalendar();
	JsonNode view;
	view["day"] = number(int64_t{calendar.getCurrentDay()});
	view["day_of_week"] = number(int64_t{calendar.getDayOfWeek()});
	view["week"] = number(int64_t{calendar.getWeek()});
	view["month"] = number(int64_t{calendar.getMonth()});
	view["resources"] = resources(cb.getResourceAmount());
	view["income"] = resources(cb.getPlayerState(*cb.getPlayerID())->dailyResourceIncome());
	int64_t seen = 0;
	const auto size = cb.getMapSize();
	for(int level = 0; level < size.z; ++level)
		for(int x = 0; x < size.x; ++x)
			for(int y = 0; y < size.y; ++y)
				seen += cb.isVisible(int3(x, y, level)) ? 1 : 0;
	view["explored_percent"] = number(100 * seen / std::max<int64_t>(1, int64_t{size.x} * size.y * size.z));
	if(cb.caravansEnabled())
		view["caravans"] = caravanView(cb);
	return view;
}

JsonNode Observation::rivals()
{
	const int day = cb.getCalendar().getCurrentDay();
	const auto current = visibleRivals(cb);
	for(const auto id : current)
	{
		const auto * object = cb.getObj(id, false);
		if(const auto * hero = dynamic_cast<const CGHeroInstance *>(object))
			sightings[id] = {rivalHeroView(cb, *hero), day};
		else if(const auto * town = dynamic_cast<const CGTownInstance *>(object))
			sightings[id] = {rivalTownView(cb, *town), day};
	}
	auto view = emptyStruct();
	for(auto entry = sightings.begin(); entry != sightings.end();)
	{
		const auto & [id, sighting] = *entry;
		const bool visible = current.contains(id);
		const auto & place = sighting.view["pos"].Vector();
		const int3 last(static_cast<int>(place[0].Integer()), static_cast<int>(place[1].Integer()), static_cast<int>(place[2].Integer()));
		// A town that is no longer a rival's, or was never there, would be seen at its own tile.
		if(!visible && sighting.view["kind"].String() == "town" && cb.isVisible(last))
		{
			entry = sightings.erase(entry);
			continue;
		}
		auto & row = view[std::to_string(id.getNum())];
		row = sighting.view;
		if(!visible)
		{
			row["seen_day"] = number(int64_t{sighting.day});
			row["gone_from_there"] = JsonNode(cb.isVisible(last));
		}
		++entry;
	}
	return view;
}

JsonNode Observation::snapshot()
{
	JsonNode view;
	view["player"] = player();
	for(const auto * section : {"towns", "heroes", "objects"})
		view[section] = emptyStruct();
	const auto heroes = cb.getHeroesInfo();
	for(const auto * town : cb.getTownsInfo())
		view["towns"][std::to_string(town->id.getNum())] = townView(cb, *town);
	for(const auto * hero : heroes)
		view["heroes"][std::to_string(hero->id.getNum())] = heroView(cb, *hero);
	const auto me = *cb.getPlayerID();
	for(const auto * object : cb.getAllVisitableObjs())
	{
		const bool rivalOrOwn = object->getOwner().isValidPlayer() && (object->ID == Obj::HERO || object->ID == Obj::TOWN);
		if(rivalOrOwn || concealed(cb, *object) || !object->isVisibleFor(me))
			continue;
		view["objects"][std::to_string(object->id.getNum())] = objectView(cb, *object, heroes);
	}
	view["enemies"] = rivals();
	return view;
}
}
