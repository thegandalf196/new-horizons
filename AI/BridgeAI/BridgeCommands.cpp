/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BridgeCommands.h"
#include "Observation.h"
#include "../../lib/CCreatureHandler.h"
#include "../../lib/IGameSettings.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/entities/artifact/ArtifactUtils.h"
#include "../../lib/entities/artifact/CArtifactInstance.h"
#include "../../lib/caravan/Caravan.h"
#include "../../lib/entities/creature/NewHorizonsMusterRules.h"
#include "../../lib/entities/artifact/CArtifact.h"
#include "../../lib/entities/building/CBuilding.h"
#include "../../lib/entities/faction/CTown.h"
#include "../../lib/entities/hero/HardLeadershipAdmission.h"
#include "../../lib/entities/hero/NewHorizonsLeadership.h"
#include "../../lib/entities/hero/CHero.h"
#include "../../lib/gameState/UpgradeInfo.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/ElementalNexus.h"
#include "../../lib/mapObjects/GovernorFactionFocus.h"
#include "../../lib/mapObjects/GovernorProjects.h"
#include "../../lib/mapObjects/GovernorResearch.h"
#include "../../lib/mapObjects/EstatesStewardship.h"
#include "../../lib/mapObjects/IMarket.h"
#include "../../lib/mapObjects/TownRecruitmentOffers.h"
#include "../../lib/networkPacks/ArtifactLocation.h"
#include "../../lib/networkPacks/TradeItem.h"
#include "../../lib/pathfinder/NewHorizonsTravelSafety.h"
#include "../../lib/pathfinder/PathfinderOptions.h"
#include "../../lib/spells/CSpell.h"

namespace bridge
{
Routes::Routes(CCallback & cb, const CGHeroInstance & hero, int days)
	: info(cb.getMapSize(), &hero)
{
	auto config = std::make_shared<SingleHeroPathfinderConfig>(info, cb, &hero);
	config->options.turnLimit = static_cast<ui8>(days);
	cb.calculatePaths(config);
}

std::optional<CGPath> Routes::to(const int3 & pos) const
{
	CGPath path;
	if(!info.getPath(path, pos) || !path.hasNextNode())
		return std::nullopt;
	return path;
}

bool Routes::fights(const CGPath & path)
{
	return std::ranges::any_of(path.nodes, [](const CGPathNode & node)
	{
		return node.action == EPathNodeAction::BATTLE || node.action == EPathNodeAction::TELEPORT_BATTLE;
	});
}

namespace
{
constexpr int maximumPathDays = 7;
constexpr int maximumSteps = 128;

void demand(bool condition, const std::string & otherwise)
{
	if(!condition)
		throw Refusal(otherwise);
}

SlotID armySlot(Fields & fields, const std::string & name)
{
	return SlotID(fields.integer(name, 0, GameConstants::ARMY_SIZE - 1));
}

/// A hero or town of the player that holds troops.
const CArmedInstance & ownArmy(CCallback & cb, ObjectInstanceID id)
{
	for(const auto * hero : cb.getHeroesInfo())
		if(hero->id == id)
			return *hero;
	for(const auto * town : cb.getTownsInfo())
		if(town->id == id)
			return *town;
	const auto * army = dynamic_cast<const CArmedInstance *>(&visibleObject(cb, id));
	demand(army && army->getOwner() == *cb.getPlayerID(), "object " + std::to_string(id.getNum()) + " holds no own army");
	return *army;
}

const CStackInstance & stackAt(const CArmedInstance & army, SlotID slot)
{
	const auto found = army.Slots().find(slot);
	demand(found != army.Slots().end(), "slot " + std::to_string(slot.getNum()) + " of object " + std::to_string(army.id.getNum()) + " is empty");
	return *found->second;
}

/// The one offered creature with this key. The offers are always a short list of legal choices.
template<typename Range>
CreatureID creatureAmong(const Range & offered, const std::string & key)
{
	for(const CreatureID creature : offered)
		if(shortKey(creature.toCreature()->getJsonKey()) == key)
			return creature;
	throw Refusal("creature '" + key + "' is not offered there");
}

BuildingID buildingOf(const CGTownInstance & town, const std::string & key)
{
	for(const auto & [id, building] : town.getTown()->buildings)
		if(building->getJsonKey().ends_with(':' + key))
			return id;
	throw Refusal("this town has no building '" + key + "'");
}

GameResID resourceOf(const std::string & key)
{
	for(size_t index = 0; index < ResourceSet().size(); ++index)
		if(shortKey(GameResID::encode(static_cast<si32>(index))) == key)
			return GameResID(static_cast<si32>(index));
	throw Refusal("no resource '" + key + "'");
}

/// Moves the hero one request further. Returns false when the destination is reached or out of reach today.
struct Walk
{
	ObjectInstanceID hero;
	int3 target;
	bool fight = false;
	bool careful = false;
	bool activate = false;
	int3 before;
	std::string stopped;
};

void requestStep(CCallback & cb, Walk & walk, Submitter & submitter)
{
	const auto & hero = ownHero(cb, walk.hero);
	demand(!hero.isGarrisoned(), "the hero is inside the garrison; use garrison_swap first");
	walk.before = hero.visitablePos();
	const Routes routes(cb, hero, maximumPathDays);
	const auto path = routes.to(walk.target);
	demand(path.has_value(), "no known route to that tile");
	const auto & next = path->nextNode();
	demand(next.turns == 0, "not enough movement left today; the route takes " + std::to_string(int{path->lastNode().turns} + 1) + " days");
	demand(walk.fight || !Routes::fights(*path), "the route leads into a fight; add \"fight\":true to accept it");
	if(next.isTeleportAction())
	{
		submitter.expectExit(next.coord);
		cb.moveHero(&hero, hero.pos, false, next.layer);
		return;
	}
	// A step onto a portal opens its exit dialog at once, so the exit of the leg after it matters.
	std::optional<int3> exit;
	if(path->nodes.size() > 2)
		if(const auto & after = path->nodes[path->nodes.size() - 3]; after.isTeleportAction())
			exit = after.coord;
	submitter.expectExit(exit);
	const bool transit = next.layer == EPathfindingLayer::AIR || next.layer == EPathfindingLayer::WATER;
	cb.moveHero(&hero, {hero.convertFromVisitablePos(next.coord)}, transit, next.layer);
}

JsonNode move(Fields & fields, Submitter & submitter)
{
	Walk walk;
	walk.hero = fields.object("hero");
	const auto pos = fields.optionalPosition("to");
	const auto object = fields.optionalObject("object");
	walk.fight = fields.flag("fight", false);
	walk.careful = fields.flag("careful", false);
	fields.done();
	demand(pos.has_value() != object.has_value(), "give either 'to' or 'object'");
	std::set<ObjectInstanceID> rivals, seen;
	const auto look = [&](CCallback & cb, std::set<ObjectInstanceID> & into)
	{
		into = visibleRivals(cb);
		if(walk.careful)
			for(const auto * visible : cb.getAllVisitableObjs())
				into.insert(visible->id);
	};
	submitter.inspect([&](CCallback & cb)
	{
		const auto & hero = ownHero(cb, walk.hero);
		walk.target = object ? visibleObject(cb, *object).visitablePos() : visibleTile(cb, *pos);
		walk.activate = walk.target == hero.visitablePos();
		look(cb, rivals);
	});
	int steps = 0;
	if(walk.activate)
	{
		// The same request as pressing the visit key: use the object under the hero again.
		submitter.submit([&](CCallback & cb)
		{
			const auto & hero = ownHero(cb, walk.hero);
			demand(cb.getVisitableObjs(hero.visitablePos(), false).size() > 1, "the hero already stands there and there is nothing to visit");
			cb.moveHero(&hero, hero.pos, false, EPathfindingLayer::LAND);
		});
		walk.stopped = "visited";
	}
	while(walk.stopped.empty())
	{
		try
		{
			submitter.submit([&](CCallback & cb) { requestStep(cb, walk, submitter); });
		}
		catch(const Refusal & refusal)
		{
			submitter.expectExit(std::nullopt);
			if(!steps)
				throw;
			walk.stopped = refusal.what();
			break;
		}
		submitter.expectExit(std::nullopt);
		++steps;
		if(submitter.fought())
			walk.stopped = "fought";
		else if(submitter.questionOpen())
			walk.stopped = "question";
		if(!submitter.playing())
			walk.stopped = "turn over";
		submitter.inspect([&](CCallback & cb)
		{
			const auto heroes = cb.getHeroesInfo();
			const auto found = std::ranges::find(heroes, walk.hero, &CGHeroInstance::id);
			if(found == heroes.end())
			{
				walk.stopped = "hero lost";
				return;
			}
			const auto here = (*found)->visitablePos();
			if(here == walk.target)
				walk.stopped = "arrived";
			else if(walk.stopped.empty() && here == walk.before)
				walk.stopped = "visited"; // An object that is used from the neighbouring tile.
			look(cb, seen);
			if(walk.stopped.empty() && !std::ranges::includes(rivals, seen))
				walk.stopped = walk.careful ? "something new in sight" : "a rival came into sight";
		});
		if(walk.stopped.empty() && steps >= maximumSteps)
			walk.stopped = "step limit";
	}
	JsonNode answer;
	answer["steps"] = number(int64_t{steps});
	answer["stopped"] = JsonNode(walk.stopped);
	submitter.inspect([&](CCallback & cb)
	{
		for(const auto * hero : cb.getHeroesInfo())
			if(hero->id == walk.hero)
				answer["pos"] = tile(hero->visitablePos());
	});
	return answer;
}

JsonNode build(Fields & fields, Submitter & submitter)
{
	const auto town = fields.object("town");
	const auto key = fields.string("building");
	fields.done();
	submitter.submit([&](CCallback & cb)
	{
		const auto & site = ownTown(cb, town);
		const auto building = buildingOf(site, key);
		switch(cb.canBuildStructure(&site, building))
		{
		case EBuildingState::ALLOWED: break;
		case EBuildingState::ALREADY_PRESENT: throw Refusal("already built");
		case EBuildingState::CANT_BUILD_TODAY: throw Refusal("this town has already built today");
		case EBuildingState::NO_RESOURCES: throw Refusal("not enough resources");
		case EBuildingState::PREREQUIRES: throw Refusal("other buildings are required first; ask the town");
		case EBuildingState::MISSING_BASE: throw Refusal("the building it upgrades is missing");
		case EBuildingState::TOWN_LEVEL_REQUIRED: throw Refusal("the town level is too low");
		case EBuildingState::HAVE_CAPITAL: throw Refusal("another town already has a capitol");
		case EBuildingState::NO_WATER: throw Refusal("the town has no access to water");
		default: throw Refusal("the building is not available in this town");
		}
		cb.buildBuilding(&site, building);
	});
	return {};
}

JsonNode recruit(Fields & fields, Submitter & submitter)
{
	const auto from = fields.object("from");
	const auto key = fields.string("creature");
	const auto wanted = fields.optionalInteger("count", 1, 1000000);
	const auto to = fields.optionalObject("to");
	const auto selectedRow = fields.optionalInteger("row", 0, 100);
	fields.done();
	int64_t bought = 0;
	submitter.submit([&](CCallback & cb)
	{
		const auto * dwelling = dynamic_cast<const CGDwelling *>(&visibleObject(cb, from));
		demand(dwelling, "nothing can be recruited there");
		const auto * town = dynamic_cast<const CGTownInstance *>(dwelling);
		const CArmedInstance * army = nullptr;
		if(to)
			army = &ownArmy(cb, *to);
		else if(town)
			army = town->getVisitingHero() ? static_cast<const CArmedInstance *>(town->getVisitingHero()) : town->getUpperArmy();
		demand(army, "say which army receives the recruits with 'to'");
		if(town)
			demand(army == town || army == town->getVisitingHero() || army == town->getGarrisonHero(), "that army is not in the town");
		if(town && army == town && town->getGarrisonHero())
			army = town->getGarrisonHero();
		std::optional<townRecruitmentOffers::RowOffer> offer;
		size_t row = 0;
		for(size_t index = 0; index < dwelling->creatures.size() && !offer; ++index)
		{
			if(selectedRow && *selectedRow != static_cast<int>(index))
				continue;
			auto candidate = townRecruitmentOffers::query(*dwelling, index, *cb.getPlayerID());
			if(candidate && std::ranges::any_of(candidate->choices, [&](CreatureID id) { return shortKey(id.toCreature()->getJsonKey()) == key; }))
			{
				offer = std::move(candidate);
				row = index;
			}
		}
		demand(offer.has_value(), "creature '" + key + "' is not offered there");
		demand(offer->available > 0, "none are left to recruit");
		const auto creature = creatureAmong(offer->choices, key);
		const auto * hero = dynamic_cast<const CGHeroInstance *>(army);
		const int stock = static_cast<int>(std::min<uint32_t>(offer->available, std::numeric_limits<int>::max()));
		int64_t most = dwelling->getRecruitmentAmount(creature, cb.getResourceAmount(), stock, hero);
		demand(most > 0, "not enough resources for even one");
		if(hero && newHorizonsHeroes::hardLeadership::active(*hero))
		{
			most = newHorizonsHeroes::hardLeadership::admissibleRecruitment(*hero, newHorizonsHeroes::hardLeadership::slotsOf(*hero), creature, most);
			demand(most > 0, "the hero's Leadership or free slots admit none of them");
		}
		bought = wanted ? *wanted : most;
		demand(bought <= most, "at most " + std::to_string(most) + " can be recruited into that army now");
		if(hero && hero->getArmyCommand())
			demand(newHorizonsHeroes::planCommandRecruitment(*hero, newHorizonsHeroes::commandArmySlots(*hero), creature,
				static_cast<int>(bought)).has_value(), "no army slot can take them");
		else
			demand(newHorizonsHeroes::recruitmentSlot(army, creature, bought).validSlot(), "no army slot can take them");
		cb.recruitCreatures(dwelling, army, creature, static_cast<ui32>(bought), static_cast<si32>(row));
	});
	JsonNode answer;
	answer["count"] = number(bought);
	return answer;
}

JsonNode upgrade(Fields & fields, Submitter & submitter)
{
	const auto id = fields.object("army");
	const auto slot = armySlot(fields, "slot");
	const auto key = fields.optionalString("creature");
	fields.done();
	submitter.submit([&](CCallback & cb)
	{
		const auto & army = ownArmy(cb, id);
		const auto & stack = stackAt(army, slot);
		UpgradeInfo info(stack.getCreatureID());
		cb.fillUpgradeInfo(&army, slot, info);
		demand(!info.getAvailableUpgrades().empty(), "this stack cannot be upgraded here");
		const auto target = key ? creatureAmong(info.getAvailableUpgrades(), *key) : info.getUpgrade();
		demand(cb.getResourceAmount().canAfford(info.getUpgradeCostsFor(target) * stack.getCount()), "not enough resources");
		cb.upgradeCreature(&army, slot, target);
	});
	return {};
}

JsonNode hire(Fields & fields, Submitter & submitter)
{
	const auto place = fields.object("town");
	const auto name = fields.string("hero");
	fields.done();
	submitter.submit([&](CCallback & cb)
	{
		const auto & tavern = visibleObject(cb, place);
		const auto * town = dynamic_cast<const CGTownInstance *>(&tavern);
		demand((town && town->getOwner() == *cb.getPlayerID()) || tavern.ID == Obj::TAVERN, "heroes are hired in an own town or a visited tavern");
		if(town)
		{
			demand(town->hasBuilt(BuildingID::TAVERN), "the town has no tavern");
			demand(!town->getVisitingHero(), "a visiting hero occupies the gate");
		}
		demand(cb.howManyHeroes(false) < cb.getSettings().getInteger(EGameSettings::HEROES_PER_PLAYER_ON_MAP_CAP)
			&& cb.howManyHeroes(true) < cb.getSettings().getInteger(EGameSettings::HEROES_PER_PLAYER_TOTAL_CAP), "the hero limit is reached");
		demand(cb.getResourceAmount(GameResID::GOLD) >= cb.getHeroRecruitmentGoldCost(*cb.getPlayerID(), town), "not enough gold");
		for(const auto * hero : cb.getAvailableHeroes(&tavern))
			if(shortKey(hero->getHeroType()->getJsonKey()) == name)
			{
				cb.recruitHero(&tavern, hero);
				return;
			}
		throw Refusal("hero '" + name + "' is not for hire there");
	});
	return {};
}

JsonNode dismissHero(Fields & fields, Submitter & submitter)
{
	const auto hero = fields.object("hero");
	fields.done();
	submitter.submit([&](CCallback & cb) { cb.dismissHero(&ownHero(cb, hero)); });
	return {};
}

JsonNode trade(Fields & fields, Submitter & submitter)
{
	const auto place = fields.optionalObject("market");
	const auto sell = resourceOf(fields.string("sell"));
	const auto buy = resourceOf(fields.string("buy"));
	const int units = fields.integer("units", 1, 1000000);
	fields.done();
	JsonNode answer;
	submitter.submit([&](CCallback & cb)
	{
		const IMarket * market = nullptr;
		ObjectInstanceID id = ObjectInstanceID::NONE;
		if(place)
		{
			const auto & object = visibleObject(cb, *place);
			market = dynamic_cast<const IMarket *>(&object);
			id = object.id;
		}
		else
			for(const auto * town : cb.getTownsInfo())
				if(town->allowsTrade(EMarketMode::RESOURCE_RESOURCE))
				{
					market = town;
					id = town->id;
					break;
				}
		demand(market && market->allowsTrade(EMarketMode::RESOURCE_RESOURCE), "no resource market there");
		int give = 0, receive = 0;
		demand(sell != buy && market->getOffer(sell.getNum(), buy.getNum(), give, receive, EMarketMode::RESOURCE_RESOURCE)
			&& give > 0 && receive > 0, "this market does not make that exchange");
		demand(units <= cb.getResourceAmount(sell), "not enough to sell");
		demand(units % give == 0, "this market takes multiples of " + std::to_string(give) + " for " + std::to_string(receive) + " each");
		answer["received"] = number(int64_t{units} / give * receive);
		cb.trade(id, EMarketMode::RESOURCE_RESOURCE, TradeItemSell(sell), TradeItemBuy(buy), static_cast<ui32>(units));
	});
	return answer;
}

/// Two own armies that can exchange troops where they stand. While a meeting or garrison window
/// is open its two armies qualify; the server has the last word on that.
struct Exchange
{
	const CArmedInstance & from;
	const CArmedInstance & to;

	Exchange(CCallback & cb, ObjectInstanceID first, ObjectInstanceID second, bool windowOpen)
		: from(ownArmy(cb, first)), to(ownArmy(cb, second))
	{
		demand(first == second || windowOpen || atTown(from, to) || atTown(to, from),
			"these armies cannot exchange troops; move one hero onto the other first");
	}

	static bool atTown(const CArmedInstance & place, const CArmedInstance & hero)
	{
		const auto * town = dynamic_cast<const CGTownInstance *>(&place);
		if(town)
			return town->getVisitingHero() == &hero || town->getGarrisonHero() == &hero;
		const auto * visitor = dynamic_cast<const CGHeroInstance *>(&place);
		return visitor && visitor->getVisitedTown() && (visitor->getVisitedTown()->getVisitingHero() == &hero
			|| visitor->getVisitedTown()->getGarrisonHero() == &hero);
	}
};

JsonNode armyMove(Fields & fields, Submitter & submitter)
{
	const auto from = fields.object("from");
	const auto to = fields.object("to");
	const auto keep = fields.optionalInteger("keep_slot", 0, GameConstants::ARMY_SIZE - 1);
	fields.done();
	demand(from != to, "'from' and 'to' are the same army");
	submitter.submit([&](CCallback & cb)
	{
		const Exchange pair(cb, from, to, submitter.questionOpen());
		demand(pair.from.stacksCount() > 0, "there are no troops to move");
		const auto slot = keep ? SlotID(*keep) : pair.from.Slots().begin()->first;
		stackAt(pair.from, slot);
		cb.bulkMoveArmy(from, to, slot);
	});
	return {};
}

JsonNode armyStacks(Fields & fields, Submitter & submitter, const std::string & action)
{
	const auto from = fields.object("from");
	const auto source = armySlot(fields, "slot");
	const auto to = fields.optionalObject("to").value_or(from);
	const auto target = armySlot(fields, "to_slot");
	const int count = action == "army_split" ? fields.integer("count", 1, 1000000) : 0;
	fields.done();
	demand(from != to || source != target, "source and target are the same slot");
	submitter.submit([&](CCallback & cb)
	{
		const Exchange pair(cb, from, to, submitter.questionOpen());
		const auto & stack = stackAt(pair.from, source);
		const auto occupant = pair.to.Slots().find(target);
		const bool lastStack = from != to && pair.from.stacksCount() == 1 && pair.from.needsLastStack();
		const auto demandRoom = [&](int64_t size)
		{
			namespace hard = newHorizonsHeroes::hardLeadership;
			const auto * leader = dynamic_cast<const CGHeroInstance *>(&pair.to);
			if(!leader || !hard::active(*leader))
				return;
			const auto maximum = hard::maximum(*leader, stack.getCreatureID(), hard::slotsOf(pair.to));
			demand(size <= maximum, "the hero commands at most " + std::to_string(maximum) + " of them in one stack");
		};
		if(action == "army_split")
		{
			// The server reads the number as the size the target stack will have.
			demand(count < stack.getCount() || (count == stack.getCount() && !lastStack), "the stack holds only " + std::to_string(stack.getCount()));
			int total = count;
			if(occupant != pair.to.Slots().end())
			{
				demand(occupant->second->getCreatureID() == stack.getCreatureID(), "another creature occupies the target slot");
				total += occupant->second->getCount();
			}
			demandRoom(total);
			cb.splitStack(&pair.from, &pair.to, source, target, total);
		}
		else if(action == "army_merge")
		{
			demand(occupant != pair.to.Slots().end() && occupant->second->getCreatureID() == stack.getCreatureID(), "the target slot holds no stack of this creature");
			demand(!lastStack, "a hero must keep one stack");
			demandRoom(int64_t{occupant->second->getCount()} + 1); // The server fills the stack and leaves the rest.
			cb.mergeStacks(&pair.from, &pair.to, source, target);
		}
		else
		{
			demand(!lastStack || occupant != pair.to.Slots().end(), "a hero must keep one stack");
			cb.swapCreatures(&pair.from, &pair.to, source, target);
		}
	});
	return {};
}

JsonNode armyDismiss(Fields & fields, Submitter & submitter)
{
	const auto id = fields.object("army");
	const auto slot = armySlot(fields, "slot");
	fields.done();
	submitter.submit([&](CCallback & cb)
	{
		const auto & army = ownArmy(cb, id);
		stackAt(army, slot);
		demand(army.stacksCount() > 1 || !army.needsLastStack(), "a hero must keep one stack");
		cb.dismissCreature(&army, slot);
	});
	return {};
}

JsonNode garrisonSwap(Fields & fields, Submitter & submitter)
{
	const auto id = fields.object("town");
	fields.done();
	submitter.submit([&](CCallback & cb)
	{
		const auto & town = ownTown(cb, id);
		const auto * visitor = town.getVisitingHero();
		const auto * resident = town.getGarrisonHero();
		demand(visitor || resident, "no hero is in this town");
		if(visitor && !resident)
			demand(visitor->canBeMergedWith(town), "the hero has no room for the garrison's troops");
		if(resident && !visitor)
			demand(cb.howManyHeroes(false) < cb.getSettings().getInteger(EGameSettings::HEROES_PER_PLAYER_ON_MAP_CAP), "too many heroes are on the map");
		cb.swapGarrisonHero(&town);
	});
	return {};
}

JsonNode artifactMove(Fields & fields, Submitter & submitter)
{
	const auto from = fields.object("from");
	const int source = fields.integer("slot", 0, 1000);
	const auto to = fields.optionalObject("to").value_or(from);
	const auto target = fields.optionalInteger("to_slot", 0, 1000);
	fields.done();
	submitter.submit([&](CCallback & cb)
	{
		const auto & giver = ownHero(cb, from);
		const auto & taker = ownHero(cb, to);
		const Exchange pair(cb, from, to, submitter.questionOpen());
		const ArtifactPosition position(source);
		const auto * artifact = giver.getArt(position);
		demand(artifact, "no artifact in slot " + std::to_string(source));
		const auto place = target ? ArtifactPosition(*target) : ArtifactUtils::getArtAnyPosition(&taker, artifact->getTypeId());
		const auto unlocked = [](const CGHeroInstance & hero, ArtifactPosition slot) { return !hero.getSlot(slot) || !hero.getSlot(slot)->locked; };
		demand(position != ArtifactPosition::MACH4, "the catapult stays with its hero");
		demand(from != to || place != position, "the artifact is already there");
		demand(ArtifactUtils::checkIfSlotValid(taker, place) && unlocked(taker, place) && unlocked(giver, position)
			&& (ArtifactUtils::isSlotBackpack(place) || artifact->canBePutAt(&taker, place, true)), "that artifact cannot go there");
		cb.swapArtifacts(ArtifactLocation(giver.id, position), ArtifactLocation(taker.id, place));
	});
	return {};
}

JsonNode artifactBuy(Fields & fields, Submitter & submitter)
{
	const auto id = fields.object("hero");
	const auto key = fields.string("artifact");
	fields.done();
	submitter.submit([&](CCallback & cb)
	{
		const auto & hero = ownHero(cb, id);
		const auto * town = hero.getVisitedTown();
		demand(town, "the hero is not in a town");
		if(key == "spellBook")
		{
			demand(town->hasBuilt(BuildingID::MAGES_GUILD_1) && !hero.hasSpellbook(), "no spell book is needed or sold here");
			demand(cb.getResourceAmount(GameResID::GOLD) >= GameConstants::SPELLBOOK_GOLD_COST, "not enough gold");
			cb.buyArtifact(&hero, ArtifactID::SPELLBOOK);
			return;
		}
		for(const auto & offer : town->getWarMachineShopOffers())
			if(shortKey(offer.artifact.toArtifact()->getJsonKey()) == key)
			{
				demand(!hero.hasArt(offer.artifact), "the hero already has one");
				cb.buyArtifact(&hero, offer.artifact);
				return;
			}
		throw Refusal("'" + key + "' is not sold here");
	});
	return {};
}

JsonNode cast(Fields & fields, Submitter & submitter)
{
	const auto id = fields.object("hero");
	const auto key = fields.string("spell");
	const auto pos = fields.optionalPosition("to");
	fields.done();
	submitter.submit([&](CCallback & cb)
	{
		const auto & hero = ownHero(cb, id);
		const CSpell * spell = nullptr;
		for(const auto known : hero.getInscribedSpellsForCasting())
			if(shortKey(known.toSpell()->getJsonKey()) == key)
				spell = known.toSpell();
		demand(spell && spell->isAdventure(), "the hero knows no adventure spell '" + key + "'");
		demand(hero.canCastThisSpell(spell), "the hero cannot cast it now");
		demand(hero.getManaAvailable() >= cb.getSpellCost(spell, &hero), "not enough mana");
		if(pos)
			visibleTile(cb, *pos);
		cb.castSpell(&hero, spell->getId(), pos.value_or(int3(-1, -1, -1)));
	});
	return {};
}

JsonNode dig(Fields & fields, Submitter & submitter)
{
	const auto id = fields.object("hero");
	fields.done();
	submitter.submit([&](CCallback & cb)
	{
		const auto & hero = ownHero(cb, id);
		demand(hero.diggingStatus() == EDiggingStatus::CAN_DIG, "the hero cannot dig here today; it takes a full day's movement on free land");
		cb.dig(&hero);
	});
	return {};
}

JsonNode buildBoat(Fields & fields, Submitter & submitter)
{
	const auto id = fields.object("shipyard");
	fields.done();
	submitter.submit([&](CCallback & cb)
	{
		const auto & object = visibleObject(cb, id);
		const auto * yard = dynamic_cast<const IShipyard *>(&object);
		demand(yard && object.getOwner() == *cb.getPlayerID(), "no own shipyard there");
		if(const auto * town = dynamic_cast<const CGTownInstance *>(&object))
			demand(town->hasBuilt(BuildingID::SHIPYARD), "the town has no shipyard");
		demand(yard->shipyardStatus() == IBoatGenerator::GOOD, "no boat can be placed there");
		ResourceSet cost;
		yard->getBoatCost(cost);
		demand(cb.getResourceAmount().canAfford(cost), "not enough resources");
		cb.buildBoat(yard);
	});
	return {};
}

const CGTownInstance & caravanGoal(CCallback & cb, ObjectInstanceID id)
{
	demand(cb.caravansEnabled(), "caravans are off in this match");
	const auto * town = dynamic_cast<const CGTownInstance *>(&visibleObject(cb, id));
	demand(town && cb.isCaravanDestination(town), "that is no caravan destination");
	return *town;
}

JsonNode caravanRecruit(Fields & fields, Submitter & submitter)
{
	const auto to = fields.object("to");
	const auto & orders = fields.list("orders");
	fields.done();
	submitter.submit([&](CCallback & cb)
	{
		caravanGoal(cb, to);
		std::vector<caravans::DwellingOrder> selections;
		for(const auto & node : orders)
		{
			demand(node.isStruct(), "each order must be an object");
			Fields order(node);
			caravans::DwellingOrder selection;
			selection.dwelling = order.object("from");
			selection.row = order.integer("row", 0, 100);
			const auto key = order.string("creature");
			selection.count = order.integer("count", 1, 1000000);
			order.done();
			const auto * dwelling = dynamic_cast<const CGDwelling *>(&visibleObject(cb, selection.dwelling));
			demand(caravans::isExternalDwelling(dwelling) && dwelling->getOwner() == *cb.getPlayerID(),
				"these caravans load only at own dwellings outside towns; use caravan_send for a town's garrison");
			const auto offer = townRecruitmentOffers::query(*dwelling, static_cast<size_t>(selection.row), *cb.getPlayerID());
			demand(offer.has_value(), "no such row");
			demand(static_cast<uint32_t>(selection.count) <= offer->available, "not that many are available");
			selection.creature = creatureAmong(offer->choices, key);
			selections.push_back(selection);
		}
		cb.dispatchDwellingCaravans(to, selections);
	});
	return {};
}

JsonNode caravanSend(Fields & fields, Submitter & submitter)
{
	const auto from = fields.object("from");
	const auto to = fields.object("to");
	const auto & orders = fields.list("orders");
	fields.done();
	submitter.submit([&](CCallback & cb)
	{
		const auto & origin = ownTown(cb, from);
		caravanGoal(cb, to);
		std::vector<caravans::TownOrder> selections;
		for(const auto & node : orders)
		{
			demand(node.isStruct(), "each order must be an object");
			Fields order(node);
			caravans::TownOrder selection;
			selection.slot = armySlot(order, "slot");
			selection.count = order.integer("count", 1, 1000000);
			order.done();
			const auto & stack = stackAt(origin, selection.slot);
			demand(selection.count <= stack.getCount(), "not that many are in the slot");
			selection.creature = stack.getCreatureID();
			selections.push_back(selection);
		}
		cb.dispatchTownCaravan(from, to, selections);
	});
	return {};
}

JsonNode caravanRedirect(Fields & fields, Submitter & submitter)
{
	const int id = fields.integer("caravan", 0, std::numeric_limits<int>::max());
	const auto to = fields.object("to");
	fields.done();
	submitter.submit([&](CCallback & cb)
	{
		caravanGoal(cb, to);
		const auto active = cb.getActiveCaravans();
		demand(std::ranges::any_of(active, [&](const auto * caravan) { return caravan->id == static_cast<uint32_t>(id); }), "no such caravan");
		cb.redirectCaravan(static_cast<uint32_t>(id), to);
	});
	return {};
}

JsonNode steward(Fields & fields, Submitter & submitter)
{
	const auto town = fields.object("town");
	const auto hero = fields.optionalObject("hero");
	fields.done();
	submitter.submit([&](CCallback & cb)
	{
		demand(newHorizonsEstates::stewardsAvailable(cb), "stewards are off in this match");
		const auto & seat = ownTown(cb, town);
		if(hero)
		{
			const auto & candidate = ownHero(cb, *hero);
			demand(newHorizonsEstates::eligibleSteward(&candidate), "this hero cannot be a steward");
			demand(!newHorizonsGovernors::enabled(cb) || newHorizonsGovernors::canAppoint(seat, candidate), "the hero must be in the town and free for the office");
		}
		else
			demand(newHorizonsEstates::townSteward(seat), "the town has no steward to dismiss");
		cb.assignTownSteward(town, hero.value_or(ObjectInstanceID(ObjectInstanceID::NONE)));
	});
	return {};
}

JsonNode project(Fields & fields, Submitter & submitter)
{
	using namespace newHorizonsGovernors;
	const auto id = fields.object("town");
	const auto key = fields.string("project");
	const auto target = fields.optionalObject("target").value_or(id);
	const auto spellKey = fields.optionalString("spell");
	const auto places = fields.positions("tiles");
	const auto focus = static_cast<ProjectFocus>(fields.optionalInteger("focus", 0, static_cast<int>(ProjectFocus::CHAOS)).value_or(0));
	fields.done();
	submitter.submit([&](CCallback & cb)
	{
		demand(projectsEnabled(cb), "town projects are off in this match");
		const auto & town = ownTown(cb, id);
		demand(cb.getGovernorProject(id).empty(), "the town already works on a project");
		demand(canWorkOnProject(town), "nobody in this town can work on a project; appoint a steward");
		visibleObject(cb, target);
		auto type = ProjectType::NONE;
		for(int index = 1; index <= static_cast<int>(ProjectType::LAST); ++index)
			if(projectKey(static_cast<ProjectType>(index)) == key)
				type = static_cast<ProjectType>(index);
		demand(type != ProjectType::NONE, "no project '" + key + "'");
		SpellID spell = SpellID::NONE;
		if(spellKey)
			for(const auto candidate : candidates(town))
				if(shortKey(candidate.toSpell()->getJsonKey()) == *spellKey)
					spell = candidate;
		demand(!spellKey || spell != SpellID::NONE, "that spell cannot be researched here");
		const auto quote = projectQuote(town, type, target, spell, places, focus);
		demand(quote.has_value(), "this project is not available there");
		demand(cb.getResourceAmount().canAfford(quote->cost), "not enough resources");
		cb.commissionGovernorProject(id, type, target, spell, places, focus);
	});
	return {};
}

JsonNode research(Fields & fields, Submitter & submitter)
{
	const auto id = fields.object("town");
	const auto key = fields.string("spell");
	const bool accept = fields.flag("accept", true);
	fields.done();
	submitter.submit([&](CCallback & cb)
	{
		const auto & town = ownTown(cb, id);
		demand(cb.getSettings().getBoolean(EGameSettings::TOWNS_SPELL_RESEARCH) && town.spellResearchAllowed, "spell research is off in this town");
		for(size_t level = 0; level < town.spells.size(); ++level)
			for(int index = 0; index < town.spellsAtLevel(static_cast<int>(level) + 1, true) && index < static_cast<int>(town.spells[level].size()); ++index)
				if(shortKey(town.spells[level][index].toSpell()->getJsonKey()) == key)
				{
					cb.spellResearch(&town, town.spells[level][index], accept);
					return;
				}
		throw Refusal("the guild does not show that spell");
	});
	return {};
}

JsonNode nexusMode(Fields & fields, Submitter & submitter)
{
	using newHorizonsElementalNexus::Mode;
	const auto id = fields.object("town");
	const auto key = fields.string("mode");
	fields.done();
	static const std::map<std::string, Mode> modes{{"rainbow", Mode::RAINBOW}, {"air", Mode::AIR}, {"water", Mode::WATER},
		{"fire", Mode::FIRE}, {"earth", Mode::EARTH}};
	demand(modes.contains(key), "mode is one of rainbow, air, water, fire, earth");
	submitter.submit([&](CCallback & cb)
	{
		const auto & town = ownTown(cb, id);
		demand(newHorizonsElementalNexus::isBuilt(town), "the town has no Elemental Nexus");
		demand(newHorizonsElementalNexus::refusal(town, *cb.getPlayerID(), modes.at(key),
			newHorizonsElementalNexus::currentWeek(cb)).empty(), "the mode cannot be changed now");
		cb.changeElementalNexusMode(id, modes.at(key));
	});
	return {};
}

JsonNode muster(Fields & fields, Submitter & submitter)
{
	const auto id = fields.object("hero");
	const auto place = fields.object("at");
	const auto key = fields.string("creature");
	fields.done();
	submitter.submit([&](CCallback & cb)
	{
		const auto & hero = ownHero(cb, id);
		const auto * dwelling = dynamic_cast<const CGDwelling *>(&visibleObject(cb, place));
		demand(dwelling && dwelling->getOwner() == *cb.getPlayerID(), "muster needs an own town or dwelling");
		demand(hero.visitablePos() == dwelling->visitablePos(), "the hero must be there to muster");
		demand(hero.getPerkSkillRank(std::string(newHorizonsMuster::RECRUITMENT_SKILL)) > 0, "the hero does not have the Recruitment skill");
		for(const auto & [count, creatures] : dwelling->creatures)
			for(const auto creature : creatures)
				if(shortKey(creature.toCreature()->getJsonKey()) == key)
				{
					cb.musterCreatures(&hero, dwelling, creature);
					return;
				}
		throw Refusal("creature '" + key + "' does not live there");
	});
	return {};
}

using Handler = JsonNode (*)(Fields &, Submitter &);

const std::map<std::string, Handler> & handlers()
{
	static const std::map<std::string, Handler> table{
		{"move", move}, {"build", build}, {"recruit", recruit}, {"upgrade", upgrade}, {"hire", hire},
		{"dismiss_hero", dismissHero}, {"trade", trade}, {"army_move", armyMove},
		{"army_split", [](Fields & fields, Submitter & submitter) { return armyStacks(fields, submitter, "army_split"); }},
		{"army_merge", [](Fields & fields, Submitter & submitter) { return armyStacks(fields, submitter, "army_merge"); }},
		{"army_swap", [](Fields & fields, Submitter & submitter) { return armyStacks(fields, submitter, "army_swap"); }},
		{"army_dismiss", armyDismiss}, {"garrison_swap", garrisonSwap}, {"artifact_move", artifactMove},
		{"artifact_buy", artifactBuy}, {"cast", cast}, {"dig", dig}, {"build_boat", buildBoat},
		{"caravan_recruit", caravanRecruit}, {"caravan_send", caravanSend}, {"caravan_redirect", caravanRedirect},
		{"steward", steward}, {"project", project}, {"research", research}, {"nexus_mode", nexusMode}, {"muster", muster},
		{"end_turn", [](Fields & fields, Submitter & submitter) { fields.done(); return endTurn(submitter); }},
	};
	return table;
}
}

std::vector<std::string> commandNames()
{
	std::vector<std::string> names{"answer"};
	for(const auto & [name, handler] : handlers())
		names.push_back(name);
	return names;
}

JsonNode endTurn(Submitter & submitter)
{
	for(int landings = 0; landings < 32; ++landings)
	{
		bool walked = false;
		const auto land = [&](CCallback & cb)
		{
			for(const auto * hero : cb.getHeroesInfo())
			{
				const auto plan = newHorizonsTravel::planRequiredLanding(cb, *hero);
				if(!plan)
					throw Refusal("hero " + std::to_string(hero->id.getNum()) + " cannot reach a tile where the day may end");
				if(plan->steps.empty())
					continue;
				const auto & step = plan->steps.front();
				cb.moveHero(hero, hero->convertFromVisitablePos(step.destination), step.layer != EPathfindingLayer::LAND, step.layer);
				walked = true;
				return;
			}
			cb.endTurn();
		};
		submitter.submit(land);
		if(!walked)
			return {};
		if(submitter.questionOpen())
			throw Refusal("a landing hero met a question; answer it and end the turn again");
	}
	throw Refusal("the heroes in flight could not all be landed");
}

JsonNode runCommand(const std::string & name, Fields & fields, Submitter & submitter)
{
	const auto found = handlers().find(name);
	demand(found != handlers().end(), "unknown command '" + name + "'");
	return found->second(fields, submitter);
}
}
