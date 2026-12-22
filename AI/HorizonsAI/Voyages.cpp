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
#include <cmath>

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

namespace
{
/// Fills in what sailing this water opens. `crews` are the heroes at sea and the objects are those the player knows.
void appraise(Voyage & voyage, const KnownMap & known, const Regions & regions, const std::vector<double> & worth, const std::map<int3,double> & leads,
	const Expedition & army, const std::vector<int3> & crews, const std::vector<const CGObjectInstance *> & visible, PlayerColor player)
{
	const auto & settings = adventureSettings().goals;
	Waters waters(known, regions, voyage.launch);
	double loose = std::min(settings.unexploredLimit, settings.unexploredTile * waters.frontier);
	for(const auto * afloat : visible)
		if(afloat->ID != Obj::HERO && waters.contains(known, afloat->visitablePos()))
			loose += adventureSettings().rewardFor(*afloat, player);
	for(const auto & [tile, share] : leads)
		if(waters.contains(known, tile))
			loose += share;
	double unseen = 0;
	for(const int area : waters.coasts)
	{
		if(regions.areas()[area].blocker != ObjectInstanceID::NONE)
			continue;
		if(!army.reached[area])
			voyage.coasts.insert(area);
		if(!regions.areas()[area].reached)
			unseen += worth[area];
	}
	double conquests = 0;
	for(const auto & [area, depth] : regions.opened(voyage.coasts, army.reached, army.opens))
		conquests += worth[area] * std::pow(settings.beyondShare, depth);
	voyage.worth = settings.beyondShare * (loose + conquests);
	voyage.scouting = settings.beyondShare * (loose + unseen);
	voyage.crewed = std::ranges::count_if(crews, [&](const int3 & ship) { return waters.contains(known, ship); }) >= adventureSettings().boats.fleet;
	voyage.water = std::move(waters.tiles);
}
}

std::vector<Voyage> planVoyages(CCallback & cb, const KnownMap & known, const Regions & regions, const std::vector<double> & worth,
	const std::map<int3,double> & leads, const Expedition & army)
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
		if((open || town) && area >= 0)
			yards.push_back(object);
	}
	for(const auto * object : yards)
	{
		const auto * yard = dynamic_cast<const IShipyard *>(object);
		const auto launch = yard ? yard->bestLocation() : int3(-1);
		if(!known.contains(launch))
			continue;
		const auto * town = dynamic_cast<const CGTownInstance *>(object);
		Voyage voyage;
		voyage.yard = object->id;
		if(const int area = regions.areaAt(object->visitablePos()); !regions.areas()[area].reached)
			voyage.shut = area;
		voyage.launch = launch;
		voyage.built = !town || town->hasBuilt(BuildingID::SHIPYARD);
		if(town && !voyage.built && !town->getTown()->buildings.contains(BuildingID::SHIPYARD))
			continue;
		appraise(voyage, known, regions, worth, leads, army, sailing, visible, player);
		// A boat left at another shore is of no use to whoever stands at this yard.
		const int home = regions.areaAt(object->visitablePos());
		for(const auto * boat : boats)
			if(const auto pos = boat->visitablePos(); known.contains(pos) && voyage.water[known.index(pos)] && pos.dist2d(launch) <= adventureSettings().boats.nearby
				&& std::ranges::any_of(int3::getDirs(), [&](const int3 & step) { return regions.areaAt(pos + step) == home; }))
				voyage.boat = boat->id;
		result.push_back(std::move(voyage));
	}
	for(const auto & ship : sailing)
		if(std::ranges::none_of(result, [&](const Voyage & voyage) { return voyage.shut < 0 && voyage.water[known.index(ship)]; }))
		{
			Voyage voyage;
			voyage.launch = ship;
			appraise(voyage, known, regions, worth, leads, army, sailing, visible, player);
			result.push_back(std::move(voyage));
		}
	std::erase_if(result, [](const Voyage & voyage) { return voyage.worth <= 0 && voyage.scouting <= 0; });
	std::ranges::sort(result, [](const Voyage & left, const Voyage & right)
		{ return left.worth != right.worth ? left.worth > right.worth : left.yard < right.yard; });
	return result;
}
}
