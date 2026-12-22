/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "RouteBook.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/pathfinder/CGPathNode.h"
#include "../../lib/pathfinder/PathfinderOptions.h"

namespace horizons
{
const CPathsInfo & RouteBook::of(CCallback & cb, const CGHeroInstance & hero)
{
	auto & page = pages[hero.id];
	if(!page)
	{
		constexpr int daysAhead = 5;
		auto paths = std::make_shared<CPathsInfo>(cb.getMapSize(), &hero);
		auto config = std::make_shared<SingleHeroPathfinderConfig>(*paths, cb, &hero);
		config->options.turnLimit = daysAhead;
		cb.calculatePaths(config);
		page = std::move(paths);
	}
	return *page;
}
}
