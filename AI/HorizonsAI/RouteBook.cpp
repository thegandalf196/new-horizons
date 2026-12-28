/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "RouteBook.h"
#include "../HorizonsBattleAI/PlayLevels.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/pathfinder/CGPathNode.h"
#include "../../lib/pathfinder/CPathfinder.h"
#include "../../lib/pathfinder/PathfinderOptions.h"

namespace horizons
{
namespace
{
/// Own heroes in the way of others, and where.
std::vector<std::pair<ObjectInstanceID,int3>> heroesOnMap(CCallback & cb)
{
	std::vector<std::pair<ObjectInstanceID,int3>> result;
	for(const auto * hero : cb.getHeroesInfo())
		if(!hero->isGarrisoned())
			result.emplace_back(hero->id, hero->visitablePos());
	return result;
}

/// Nothing is left to search.
constexpr float complete = std::numeric_limits<float>::max();
}

RouteBook::Page::Page() = default;
RouteBook::Page::~Page() = default;

RouteBook::Page & RouteBook::open(CCallback & cb, const CGHeroInstance & hero)
{
	if(pages.empty())
	{
		heroes = heroesOnMap(cb);
		memory = cb.getMemoryRevision();
	}
	auto & page = pages[hero.id];
	if(page.search || page.settled == complete)
		return page;
	// Nothing yet, or a search that a command cut short: that one starts again.
	if(!page.paths && !blank.empty())
	{
		page.paths = std::move(blank.back());
		blank.pop_back();
	}
	if(page.paths)
		page.paths->prepareForReuse(&hero);
	else
		page.paths = std::make_shared<CPathsInfo>(cb.getMapSize(), &hero);
	auto config = std::make_shared<SingleHeroPathfinderConfig>(*page.paths, cb, &hero);
	config->options.turnLimit = playLevel(cb).routeDays;
	page.search = cb.beginPaths(config);
	page.settled = page.search->frontier();
	page.movement = hero.movementPointsRemaining();
	return page;
}

const RouteBook::Page & RouteBook::settle(CCallback & cb, const CGHeroInstance & hero, const int3 & tile, double limit)
{
	const auto known = [&](const Page & page)
	{
		if(page.settled == complete)
			return true;
		// A way over land goes before one by ship, however long, so a ship's says nothing before the end.
		const auto * land = page.paths->getNode(tile, EPathfindingLayer::LAND);
		if(land->reachable() && land->getCost() < page.settled)
			return true;
		return page.settled >= limit && (land->reachable() || !page.paths->getNode(tile, EPathfindingLayer::SAIL)->reachable());
	};
	if(const auto found = pages.find(hero.id); found != pages.end() && found->second.paths && known(found->second))
		return found->second;
	auto & page = open(cb, hero);
	while(!known(page))
	{
		page.search->step();
		page.settled = page.search->frontier();
	}
	if(page.settled == complete)
		page.search.reset();
	return page;
}

const CPathsInfo & RouteBook::of(CCallback & cb, const CGHeroInstance & hero)
{
	auto & page = open(cb, hero);
	if(page.search)
	{
		while(page.search->step())
			;
		page.settled = complete;
		page.search.reset();
	}
	return *page.paths;
}

const CPathsInfo & RouteBook::toward(CCallback & cb, const CGHeroInstance & hero, const int3 & tile)
{
	return *settle(cb, hero, tile, unreachable).paths;
}

double RouteBook::days(CCallback & cb, const CGHeroInstance & hero, const int3 & tile, double limit)
{
	const auto & page = settle(cb, hero, tile, limit);
	const auto * node = page.paths->getPathInfo(tile);
	if(node->reachable() && (page.settled == complete || node->getCost() < page.settled))
		return node->getCost();
	return page.settled == complete ? unreachable : limit;
}

void RouteBook::retire(Page & page)
{
	page.search.reset();
	if(page.paths)
		blank.push_back(std::move(page.paths));
}

void RouteBook::clear()
{
	for(auto & [hero, page] : pages)
		retire(page);
	pages.clear();
}

void RouteBook::recheck(CCallback & cb)
{
	if(pages.empty())
		return;
	if(cb.getMemoryRevision() != memory || heroesOnMap(cb) != heroes)
	{
		clear();
		return;
	}
	std::erase_if(pages, [&](auto & entry)
	{
		auto & page = entry.second;
		page.search.reset(); // What it settled stays; the rest would mix two states of the game.
		const auto * hero = cb.getHero(entry.first);
		// Skills, artifacts and the creatures in the army all count in the bonus tree.
		if(page.paths && hero && hero->getTreeVersion() == page.paths->heroBonusTreeVersion && hero->movementPointsRemaining() == page.movement)
			return false;
		retire(page);
		return true;
	});
}
}
