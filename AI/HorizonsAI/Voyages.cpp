/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "Voyages.h"
#include "Regions.h"
#include "RewardRows.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/entities/faction/CTown.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/IObjectInterface.h"
#include "../../lib/mapObjects/MiscObjects.h"

namespace horizons
{
Waters::Waters(const KnownMap & known, const Regions & regions, const int3 & launch)
	: tiles(known.tiles.size())
{
	if(!known.contains(launch) || known.tiles[known.index(launch)] != KnownMap::Tile::WATER)
		return;
	std::vector<int3> pending{launch};
	tiles[known.index(launch)] = true;
	while(!pending.empty())
	{
		const auto here = pending.back();
		pending.pop_back();
		bool edge = false;
		for(const auto & direction : int3::getDirs())
		{
			const int3 next = here + direction;
			if(!known.contains(next))
				continue;
			const auto kind = known.tiles[known.index(next)];
			edge = edge || kind == KnownMap::Tile::HIDDEN;
			if(const int area = kind == KnownMap::Tile::OPEN ? regions.areaAt(next) : -1; area >= 0)
				coasts.insert(area);
			if(kind != KnownMap::Tile::WATER || tiles[known.index(next)])
				continue;
			tiles[known.index(next)] = true;
			pending.push_back(next);
		}
		frontier += edge ? 1 : 0;
	}
}

bool Waters::contains(const KnownMap & known, const int3 & tile) const
{
	return known.contains(tile) && tiles[known.index(tile)];
}

const IShipyard * yardAt(CCallback & cb, ObjectInstanceID yard)
{
	return dynamic_cast<const IShipyard *>(cb.getObj(yard, false));
}

std::vector<Voyage> planVoyages(CCallback & cb, const KnownMap & known, const Regions & regions, const std::vector<double> & worth,
	const std::map<int3,double> & leads)
{
	std::vector<Voyage> result;
	std::vector<int3> sailing;
	std::vector<const CGObjectInstance *> boats;
	std::vector<const CGObjectInstance *> yards;
	const auto player = *cb.getPlayerID();
	const auto visible = cb.getAllVisitableObjs();
	for(const auto * object : visible)
	{
		const auto pos = object->visitablePos();
		const auto * hero = object->ID == Obj::HERO && object->getOwner() == player ? dynamic_cast<const CGHeroInstance *>(object) : nullptr;
		if(hero && hero->inBoat())
			sailing.push_back(pos);
		if(object->ID == Obj::BOAT && cb.isVisible(pos))
			boats.push_back(object);
		const auto * town = object->ID == Obj::TOWN && object->getOwner() == player ? dynamic_cast<const CGTownInstance *>(object) : nullptr;
		const bool open = object->ID == Obj::SHIPYARD && cb.isVisible(pos)
			&& cb.getPlayerRelations(object->getOwner(), player) != PlayerRelations::ALLIES;
		const int area = regions.areaAt(pos);
		if((open || town) && area >= 0 && regions.areas()[area].reached)
			yards.push_back(object);
	}
	const auto & goals = adventureSettings().goals;
	for(const auto * object : yards)
	{
		const auto * yard = dynamic_cast<const IShipyard *>(object);
		const auto launch = yard ? yard->bestLocation() : int3(-1);
		if(!known.contains(launch))
			continue;
		const auto * town = dynamic_cast<const CGTownInstance *>(object);
		Voyage voyage{object->id, launch, 0, {}, ObjectInstanceID::NONE, !town || town->hasBuilt(BuildingID::SHIPYARD)};
		if(town && !voyage.built && !town->getTown()->buildings.contains(BuildingID::SHIPYARD))
			continue;
		const Waters waters(known, regions, launch);
		const auto & settings = adventureSettings().boats;
		if(std::ranges::count_if(sailing, [&](const int3 & ship) { return waters.contains(known, ship); }) >= settings.fleet)
			continue;
		for(const auto * boat : boats)
			if(waters.contains(known, boat->visitablePos()) && boat->visitablePos().dist2d(launch) <= settings.nearby)
				voyage.boat = boat->id;
		double opened = std::min(goals.unexploredLimit, goals.unexploredTile * waters.frontier);
		for(const int area : waters.coasts)
			if(!regions.areas()[area].reached && regions.areas()[area].blocker == ObjectInstanceID::NONE)
			{
				voyage.coasts.insert(area);
				opened += worth[area];
			}
		for(const auto * afloat : visible)
			if(afloat->ID != Obj::HERO && waters.contains(known, afloat->visitablePos()))
				opened += adventureSettings().rewardFor(*afloat, player);
		for(const auto & [tile, share] : leads)
			if(waters.contains(known, tile))
				opened += share;
		voyage.worth = goals.beyondShare * opened;
		if(voyage.worth > 0)
			result.push_back(std::move(voyage));
	}
	std::ranges::sort(result, [](const Voyage & left, const Voyage & right)
		{ return left.worth != right.worth ? left.worth > right.worth : left.yard < right.yard; });
	return result;
}
}
