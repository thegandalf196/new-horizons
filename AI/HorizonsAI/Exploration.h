/*
 * Exploration.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 */
#pragma once

#include "AdventurePlanner.h"
#include <functional>
#include "../../lib/pathfinder/CGPathNode.h"

class CGObjectInstance;

namespace horizons
{
class Strategy;
struct Frontier
{
	Destination goal;
	CGPath path;
	double score;
};

bool routeAllowed(const CGPath & path, const HeroCampaign & campaign);
bool unexploredGate(const CGObjectInstance & obj, CCallback & cb, const CGHeroInstance & hero, const HeroCampaign & campaign);
std::optional<Advance> activateCurrentGate(CCallback & cb, const CGHeroInstance & hero, const HeroCampaign & campaign);
std::optional<Frontier> exploreFrontiers(CCallback & cb, const CGHeroInstance & hero,
	const CPathsInfo & paths, const HeroCampaign & campaign, const std::function<bool(const CGPath &)> & endangered, const Strategy & strategy);
/// Hidden tiles an observatory at this place would show.
int hiddenAround(CCallback & cb, const int3 & center);
}
