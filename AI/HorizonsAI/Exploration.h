/*
 * Exploration.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 */
#pragma once

#include "AdventurePlanner.h"
#include "../../lib/pathfinder/CGPathNode.h"

class CGObjectInstance;

namespace horizons
{
inline constexpr double marchRadius = 9;
inline constexpr double unexploredGateReward = 1400;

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
	const CPathsInfo & paths, const HeroCampaign & campaign, const std::vector<int3> & enemies);
}
