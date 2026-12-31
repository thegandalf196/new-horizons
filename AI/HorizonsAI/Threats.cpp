/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "Threats.h"
#include "GuardForecast.h"
#include "MatchPlan.h"
#include "Regions.h"
#include "RewardRows.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/CCreatureHandler.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/TerrainHandler.h"
#include "../../lib/entities/faction/CFaction.h"
#include "../../lib/entities/hero/CHeroClass.h"
#include "../../lib/gameState/HeroSightings.h"
#include "../../lib/gameState/InfoAboutArmy.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/pathfinder/NewHorizonsMovement.h"
#include <array>
#include <limits>

namespace horizons
{
namespace
{
/// An enemy's own movement is hidden. It is taken for a hero without travel skills: the daily
/// allowance every hero has, and one point for each level after the first.
int assumedMarch(int level)
{
	return newHorizonsMovement::BASE_DAILY_MOVEMENT + std::max(0, level - 1);
}

int days(const int3 & from, const int3 & to)
{
	const int straight = std::max(std::abs(from.x - to.x), std::abs(from.y - to.y));
	return straight * newHorizonsMovement::ORTHOGONAL_STEP_COST / newHorizonsMovement::BASE_DAILY_MOVEMENT;
}

std::vector<const CGHeroInstance *> visibleEnemies(CCallback & cb)
{
	std::vector<const CGHeroInstance *> result;
	for(const auto * object : cb.getAllVisitableObjs())
		if(object->ID == Obj::HERO && cb.isVisible(object->visitablePos()) && object->getOwner().isValidPlayer()
			&& cb.getPlayerRelations(object->getOwner(), *cb.getPlayerID()) == PlayerRelations::ENEMIES)
			result.push_back(static_cast<const CGHeroInstance *>(object));
	return result;
}
}

namespace
{
/// The cost of a step, worked out once for each case: a flood asks for it at every edge.
class StepCosts
{
	std::array<std::array<std::array<int,2>,2>,3> costs; ///< by ground, whether both tiles have a road, and diagonal
public:
	enum Ground : uint8_t { HOME, FOREIGN, DESERT };
	StepCosts()
	{
		for(const auto ground : {HOME, FOREIGN, DESERT})
			for(const bool road : {false, true})
				for(const bool diagonal : {false, true})
					costs[ground][road][diagonal] = newHorizonsMovement::stepCost(diagonal, ground == HOME, ground == DESERT, road);
	}
	int of(Ground ground, bool road, bool diagonal) const { return costs[ground][road][diagonal]; }
};
}

std::vector<bool> homeGround(const CFaction * faction, const ArmyDescriptor & army)
{
	std::vector<bool> result;
	for(const auto & terrain : LIBRARY->terrainTypeHandler->objects)
	{
		const auto id = terrain->getId();
		result.push_back(newHorizonsMovement::terrainAffinity(faction && faction->isNativeTerrain(id), army,
			[id](const auto & stack) { return stack.second.getCreature()->getFactionID().toEntity(LIBRARY)->isNativeTerrain(id); }));
	}
	return result;
}

std::vector<int> marchCosts(const KnownMap & known, const int3 & from, int movement, const std::vector<bool> & home)
{
	static const StepCosts steps;
	std::vector<int> best(known.tiles.size(), beyondReach);
	if(!known.contains(from))
		return best;
	std::vector<bool> closed(known.tiles.size());
	for(const auto & blocker : known.blockers)
		for(const auto & tile : blocker.tiles)
			closed[known.index(tile)] = true;
	const auto groundOf = [&](size_t tile)
	{
		const auto terrain = known.terrain[tile];
		if(home.empty() || known.tiles[tile] == KnownMap::Tile::WATER || (terrain.getNum() >= 0 && terrain.getNum() < static_cast<int>(home.size()) && home[terrain.getNum()]))
			return StepCosts::HOME;
		return terrain == ETerrainId::SAND ? StepCosts::DESERT : StepCosts::FOREIGN;
	};
	std::multimap<size_t,size_t> exits;
	for(const auto & [entrance, exit] : known.passages)
		if(known.contains(exit))
			exits.emplace(known.index(entrance), known.index(exit));
	// Every tile waits in the list of its cost, so the next one is found without sorting.
	constexpr size_t none = std::numeric_limits<size_t>::max();
	struct Waiting
	{
		size_t tile, next;
	};
	std::vector<Waiting> waiting;
	std::vector<size_t> first(static_cast<size_t>(std::max(0, movement)) + 1, none); // by cost, into `waiting`
	const auto wait = [&](size_t tile, int spent)
	{
		waiting.push_back({tile, first[spent]});
		first[spent] = waiting.size() - 1;
	};
	const auto element = known.tiles[known.index(from)] == KnownMap::Tile::WATER ? KnownMap::Tile::WATER : KnownMap::Tile::OPEN;
	const auto arrive = [&](size_t index, int spent)
	{
		if(spent > movement || spent >= best[index])
			return;
		const auto kind = known.tiles[index];
		if((kind != KnownMap::Tile::OPEN && kind != KnownMap::Tile::WATER) || closed[index])
			return;
		best[index] = spent;
		if(kind == element)
			wait(index, spent);
	};
	best[known.index(from)] = 0;
	wait(known.index(from), 0);
	const int width = known.size.x, height = known.size.y;
	for(int spent = 0; spent < static_cast<int>(first.size()); ++spent)
		while(first[spent] != none) // A passage costs nothing and adds to this very list.
		{
			const auto [index, next] = waiting[first[spent]];
			first[spent] = next;
			if(spent != best[index])
				continue;
			for(auto [exit, end] = exits.equal_range(index); exit != end; ++exit)
				arrive(exit->second, spent);
			const int x = static_cast<int>(index % width), y = static_cast<int>(index / width % height);
			const auto ground = groundOf(index);
			const bool road = known.road[index];
			for(int dy = y > 0 ? -1 : 0; dy <= (y + 1 < height ? 1 : 0); ++dy)
				for(int dx = x > 0 ? -1 : 0; dx <= (x + 1 < width ? 1 : 0); ++dx)
					if(dx || dy)
					{
						const auto neighbour = static_cast<size_t>(static_cast<int>(index) + dy * width + dx);
						if(best[neighbour] > spent)
							arrive(neighbour, spent + steps.of(ground, road && known.road[neighbour], dx && dy));
					}
		}
	return best;
}

size_t Threats::index(const int3 & tile) const
{
	return (static_cast<size_t>(tile.z) * size.y + tile.y) * size.x + tile.x;
}

double Threats::heldPower(const CGTownInstance & town, double power)
{
	return (static_cast<double>(town.getUpperArmy()->getArmyStrength()) + power) * (1 + 0.2 * std::max(0, static_cast<int>(town.fortLevel())));
}

std::vector<int64_t> Threats::enemyOutlook(CCallback & cb)
{
	std::vector<int64_t> result;
	for(const auto * enemy : visibleEnemies(cb))
	{
		const auto place = enemy->visitablePos();
		result.insert(result.end(), {enemy->id.getNum(), place.x, place.y, place.z});
	}
	return result;
}

std::vector<int64_t> Threats::townOutlook(CCallback & cb) const
{
	std::vector<int64_t> result;
	if(menaces.empty())
		return result; // Without an enemy in reach no garrison is too small.
	for(const auto * town : cb.getTownsInfo())
		result.insert(result.end(), {town->id.getNum(), static_cast<int64_t>(town->getUpperArmy()->getArmyStrength())});
	for(const auto * hero : cb.getHeroesInfo())
		result.insert(result.end(), {hero->id.getNum(), static_cast<int64_t>(hero->getArmyStrength())});
	return result;
}

void Threats::look(CCallback & cb)
{
	const int today = cb.getCalendar().getCurrentDay();
	const auto heroes = cb.getHeroesInfo();
	const double margin = MatchPlan::read(cb) ? adventureSettings().tournament.rivalStrength : 1;
	std::set<ObjectInstanceID> seen;
	for(const auto * enemy : visibleEnemies(cb))
	{
		const auto * witness = heroes.empty() ? enemy : heroes.front();
		const double strength = margin * assessOpposition(*enemy, *witness, cb).expected;
		InfoAboutHero shown;
		cb.getHeroInfo(enemy, shown, witness);
		sightings[enemy->id] = {enemy->visitablePos(), today, static_cast<int>(enemy->level), strength,
			homeGround(enemy->getHeroClass()->faction.toFaction(), shown.army)};
		auto & rival = rivals[enemy->getOwner()];
		rival = {today, rival.day == today ? std::max(rival.strength, strength) : strength};
		seen.insert(enemy->id);
	}
	std::erase_if(sightings, [&](const auto & entry)
	{
		// Enemies do not move in our turn. One seen earlier today was beaten or moved by ourselves, unless we only lost
		// sight of it: then the game remembers it for us.
		const int age = today - entry.second.day;
		return !seen.contains(entry.first) && (age <= 0 ? !cb.getHeroSightings().contains(entry.first) : age > adventureSettings().safety.memoryDays);
	});
}

void Threats::lookAtTowns(CCallback & cb, const KnownMap & known)
{
	strongholds.clear();
	const double reach = adventureSettings().safety.townReach;
	if(reach <= 0)
		return;
	const auto heroes = cb.getHeroesInfo();
	const int march = assumedMarch(1);
	// Nobody seen is not nobody there.
	double own = 0;
	for(const auto * hero : heroes)
		own = std::max(own, fieldPower(*hero));
	const double unseen = adventureSettings().safety.unseenShare * own;
	for(const auto * object : cb.getAllVisitableObjs())
	{
		const auto place = object->visitablePos();
		const double strength = object->ID == Obj::TOWN && object->getOwner().isValidPlayer()
			&& cb.getPlayerRelations(object->getOwner(), *cb.getPlayerID()) == PlayerRelations::ENEMIES ? std::max(unseen, strongestOf(object->getOwner())) : 0;
		if(strength <= 0 || std::ranges::none_of(heroes, [&](const CGHeroInstance * hero) { return days(hero->visitablePos(), place) <= 2; }))
			continue;
		// Whose army comes out is not known; most heroes are at home where their town is.
		const auto home = homeGround(static_cast<const CGTownInstance *>(object)->getFactionID().toFaction(), ArmyDescriptor());
		// It counts as two days away at the rim, so only heroes who keep that far from any army mind it.
		Menace stronghold{object->id, strength, march, marchCosts(known, place, static_cast<int>(reach * march), home)};
		for(auto & cost : stronghold.costs)
			if(cost != beyondReach)
				cost += static_cast<int>((2 - reach) * march);
		strongholds.push_back(std::move(stronghold));
	}
}

void Threats::reconsider(CCallback & cb, const KnownMap & known)
{
	size = known.size;
	menaces.clear();
	invaded.clear();
	look(cb);
	lookAtTowns(cb, known);
	const auto heroes = cb.getHeroesInfo();
	const auto towns = cb.getTownsInfo();
	if(sightings.empty() || (heroes.empty() && towns.empty()))
		return;
	const int today = cb.getCalendar().getCurrentDay();
	std::vector<std::pair<int,ObjectInstanceID>> order;
	for(const auto & [id, sighting] : sightings)
	{
		int distance = std::numeric_limits<int>::max();
		const auto measure = [&](const int3 & own) { distance = std::min(distance, days(own, sighting.place)); };
		for(const auto * hero : heroes) measure(hero->visitablePos());
		for(const auto * town : towns) measure(town->visitablePos());
		distance -= today - sighting.day;
		// Further away it reaches neither a hero next turn, wherever that walks today, nor the last town in two.
		if(distance <= 2 && sighting.strength > 0)
			order.emplace_back(distance, id);
	}
	std::ranges::sort(order);
	for(const auto & [distance, id] : order)
	{
		if(menaces.size() == maximumMenaces)
			break;
		const auto & sighting = sightings.at(id);
		const int march = assumedMarch(sighting.level);
		const int walked = (today - sighting.day) * march;
		Menace menace{id, sighting.strength, march, marchCosts(known, sighting.place, 2 * march + walked, sighting.home)};
		if(walked)
			for(auto & cost : menace.costs)
				if(cost != beyondReach)
					cost = std::max(0, cost - walked);
		menaces.push_back(std::move(menace));
	}
	reviewTowns(cb);
}

void Threats::reviewTowns(CCallback & cb)
{
	invaded.clear();
	const auto heroes = cb.getHeroesInfo();
	const auto towns = cb.getTownsInfo();
	for(const auto * town : towns)
	{
		const auto pos = town->visitablePos();
		const double garrison = static_cast<double>(town->getUpperArmy()->getArmyStrength());
		const bool last = towns.size() == 1;
		for(const auto & menace : menaces)
		{
			if(!menace.reaches(index(pos), last ? 2 : 1) || garrison * 1.3 >= menace.strength)
				continue;
			const auto * enemy = cb.getObj(menace.hero, false);
			const double distance = enemy ? enemy->visitablePos().dist2d(pos) : 0;
			const double value = 18000 + 3500 * town->hallLevel() + (last ? 12000 + (MatchPlan::read(cb) ? adventureSettings().tournament.lastTown : 0) : 0);
			auto & invasion = invaded[town->id];
			invasion.priority = std::max(invasion.priority, value / (1 + 0.08 * distance));
			invasion.strength = std::max(invasion.strength, menace.strength);
			invasion.attackers.insert(menace.hero);
		}
		const auto invasion = invaded.find(town->id);
		if(invasion == invaded.end())
			continue;
		double closest = std::numeric_limits<double>::max();
		for(const auto * hero : heroes)
		{
			const double distance = hero->visitablePos().z == pos.z ? hero->visitablePos().dist2d(pos) : 100;
			if(heldPower(*town, fieldPower(*hero)) >= invasion->second.strength && distance < closest)
			{
				closest = distance;
				invasion->second.defender = hero->id;
			}
		}
		if(last && invasion->second.defender == ObjectInstanceID::NONE && !heroes.empty())
			invasion->second.defender = (*std::ranges::max_element(heroes, {}, [](const auto * hero) { return fieldPower(*hero); }))->id;
	}
}

bool Threats::exposes(const CGTownInstance & town, double days) const
{
	const auto * visitor = town.getVisitingHero();
	const double held = heldPower(town, visitor ? fieldPower(*visitor) : 0);
	return std::ranges::any_of(menaces, [&](const Menace & menace) { return menace.strength > held && menace.reaches(index(town.visitablePos()), days); });
}

double Threats::relief(const int3 & tile, double days, ObjectInstanceID besides) const
{
	double strongest = 0;
	for(const auto & menace : menaces)
		if(menace.hero != besides && menace.strength > strongest && menace.reaches(index(tile), std::min(2.0, days)))
			strongest = menace.strength;
	return strongest;
}

double Threats::respite(const int3 & tile, double power) const
{
	const size_t place = index(tile);
	double first = 2;
	for(const auto * group : {&menaces, &strongholds})
		for(const auto & menace : *group)
			if(menace.strength > power && place < menace.costs.size())
				first = std::min(first, static_cast<double>(menace.costs[place]) / menace.march);
	return first;
}

double Threats::strongestOf(PlayerColor player) const
{
	const auto found = rivals.find(player);
	return found == rivals.end() ? 0 : found->second.strength;
}

const Menace * Threats::endangers(CCallback & cb, const int3 & tile, double power, double days) const
{
	const Menace * worst = nullptr;
	for(const auto * group : {&menaces, &strongholds})
		for(const auto & menace : *group)
			if(menace.reaches(index(tile), days) && (!worst || menace.strength > worst->strength))
				worst = &menace;
	if(!worst || power >= worst->strength)
		return nullptr;
	for(const auto * object : cb.getVisitableObjs(tile, false))
		if(object->ID == Obj::TOWN && object->visitablePos() == tile)
		{
			const auto & town = static_cast<const CGTownInstance &>(*object);
			// Of a town still to be taken only the walls are left.
			const bool ours = town.getOwner() == *cb.getPlayerID();
			const double held = ours ? heldPower(town, power) : power * (1 + 0.2 * std::max(0, static_cast<int>(town.fortLevel())));
			return held >= worst->strength ? nullptr : worst;
		}
	return worst;
}
}
