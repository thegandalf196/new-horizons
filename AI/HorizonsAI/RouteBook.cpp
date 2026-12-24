/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "RouteBook.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/pathfinder/CGPathNode.h"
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
}

const CPathsInfo & RouteBook::of(CCallback & cb, const CGHeroInstance & hero)
{
	if(pages.empty())
		heroes = heroesOnMap(cb);
	auto & page = pages[hero.id];
	if(!page.paths)
	{
		constexpr int daysAhead = 5;
		std::shared_ptr<CPathsInfo> paths;
		if(blank.empty())
			paths = std::make_shared<CPathsInfo>(cb.getMapSize(), &hero);
		else
		{
			paths = std::move(blank.back());
			blank.pop_back();
			paths->prepareForReuse(&hero);
		}
		auto config = std::make_shared<SingleHeroPathfinderConfig>(*paths, cb, &hero);
		config->options.turnLimit = daysAhead;
		cb.calculatePaths(config);
		page = {std::move(paths), hero.movementPointsRemaining()};
	}
	return *page.paths;
}

void RouteBook::clear()
{
	for(auto & [hero, page] : pages)
		if(page.paths)
			blank.push_back(std::move(page.paths));
	pages.clear();
}

void RouteBook::recheck(CCallback & cb)
{
	if(pages.empty())
		return;
	if(heroesOnMap(cb) != heroes)
	{
		clear();
		return;
	}
	std::erase_if(pages, [&](auto & entry)
	{
		auto & page = entry.second;
		const auto * hero = cb.getHero(entry.first);
		// Skills, artifacts and the creatures in the army all count in the bonus tree.
		if(page.paths && hero && hero->getTreeVersion() == page.paths->heroBonusTreeVersion && hero->movementPointsRemaining() == page.movement)
			return false;
		if(page.paths)
			blank.push_back(std::move(page.paths));
		return true;
	});
}
}
