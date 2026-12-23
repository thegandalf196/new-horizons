/*
 * Exploration.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 */
#include "StdInc.h"
#include "Exploration.h"
#include "RewardRows.h"
#include "Strategy.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/MiscObjects.h"

namespace horizons
{
bool routeAllowed(const CGPath & path, const HeroCampaign & campaign)
{
	return path.hasNextNode() && !path.nextNode().turns
		&& !campaign.crossed.contains({path.currNode().coord, path.nextNode().coord});
}

bool unexploredGate(const CGObjectInstance & obj, CCallback & cb, const CGHeroInstance & hero, const HeroCampaign & campaign)
{
	if(obj.ID != Obj::SUBTERRANEAN_GATE)
		return false;
	const auto * gate = dynamic_cast<const CGTeleport *>(&obj);
	if(!gate || !gate->isEntrance() || campaign.impassable.contains(gate->channel))
		return false;
	// Player visibility is essential. An unknown far end and a broken gate
	// look the same until an actual visit yields the server's answer.
	const auto known = cb.getTeleportChannelExits(gate->channel, hero.getOwner());
	return std::ranges::none_of(known, [&](auto id){ return id != obj.id; });
}

std::optional<Advance> activateCurrentGate(CCallback & cb, const CGHeroInstance & hero, const HeroCampaign & campaign)
{
	const auto here = hero.visitablePos();
	for(const auto * object : cb.getVisitableObjs(here, false))
	{
		const Destination entrance{object->id, here};
		if(campaign.exhausted.contains(entrance) || !unexploredGate(*object, cb, hero, campaign))
			continue;
		Advance step{entrance, {here}, EPathfindingLayer::LAND, static_cast<float>(adventureSettings().value(Obj::SUBTERRANEAN_GATE)), 0,
			std::nullopt, true, SpellID::NONE};
		return step;
	}
	return {};
}

namespace
{
bool crossesBattle(const CGPath & path)
{
	return std::ranges::any_of(path.nodes, [](const auto & node)
	{
		return node.action == EPathNodeAction::BATTLE || node.action == EPathNodeAction::TELEPORT_BATTLE;
	});
}

int hiddenSamples(CCallback & cb, const int3 & pos, int radius)
{
	int hidden = 0;
	for(const auto & dir : int3::getDirs())
	{
		const int reach = dir.x && dir.y ? static_cast<int>(radius * 0.7071) : radius;
		const int3 sample(pos.x + dir.x * reach, pos.y + dir.y * reach, pos.z);
		if(cb.isInTheMap(sample) && !cb.isVisible(sample))
			++hidden;
	}
	return hidden;
}
}

int hiddenAround(CCallback & cb, const int3 & center)
{
	constexpr int radius = 20; // An observatory's sight.
	constexpr int stride = 4; // One point stands for the tiles around it.
	int hidden = 0;
	for(int x = -radius; x <= radius; x += stride)
		for(int y = -radius; y <= radius; y += stride)
			if(const int3 tile = center + int3(x, y, 0); x * x + y * y <= radius * radius && cb.isInTheMap(tile) && !cb.isVisible(tile))
				hidden += stride * stride;
	return hidden;
}

std::optional<Frontier> exploreFrontiers(CCallback & cb, const CGHeroInstance & hero,
	const CPathsInfo & paths, const HeroCampaign & campaign, const std::function<bool(const CGPath &)> & endangered, const Strategy & strategy)
{
	const auto & settings = adventureSettings().exploration;
	const double sample = settings.sample * (strategy.knowsTown() ? 1 : settings.townlessFactor);
	const auto size = cb.getMapSize();
	const auto here = hero.visitablePos();
	const int radius = hero.getSightRadius();
	// Nobody knows what waits beyond the fog: an escort does not carry an army into it for a look around.
	const double risk = strategy.commands(hero) ? 0 : settings.armyRisk * hero.getArmyStrength();
	std::optional<Frontier> best;
	// Prefer this level on a tie. Known gates may connect to unexplored land
	// beyond an already revealed exit, even when this level is fully mapped.
	for(int offset = 0; offset < size.z; ++offset)
	{
		const int level = (here.z + offset) % size.z;
		for(int x = 0; x < size.x; ++x)
			for(int y = 0; y < size.y; ++y)
			{
				const int3 pos(x, y, level);
				const auto * node = paths.getPathInfo(pos);
				if(!node->reachable() || node->turns > 2 || pos == here
					|| node->accessible != EPathAccessibility::ACCESSIBLE || !cb.isVisible(pos))
					continue;
				const int hidden = hiddenSamples(cb, pos, radius);
				const double score = hidden ? (sample * hidden + strategy.leadWorth(pos, radius) - risk) / (0.6 + node->cost) : 0;
				const Destination goal{ObjectInstanceID::NONE, pos};
				if(score <= (best ? best->score : 0) || campaign.exhausted.contains(goal))
					continue;
				CGPath route;
				if(!paths.getPath(route, pos) || !routeAllowed(route, campaign) || crossesBattle(route) || endangered(route))
					continue;
				best = Frontier{goal, std::move(route), score};
			}
	}
	return best;
}
}
