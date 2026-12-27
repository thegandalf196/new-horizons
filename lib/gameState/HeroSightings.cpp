/*
 * HeroSightings.cpp, part of New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "HeroSightings.h"

#include "CGameState.h"
#include "../CCreatureHandler.h"
#include "../CPlayerState.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../mapObjects/MiscObjects.h"
#include "../mapping/CMap.h"
#include "../networkPacks/PacksForClient.h"

uint64_t HeroSighting::getStrength() const
{
	uint64_t result = 0;
	for(const auto & [slot, stack] : army)
		result += static_cast<uint64_t>(stack.first.toCreature()->getAIValue()) * CCreature::estimateCreatureCount(stack.second);
	return result;
}

HeroSighting HeroSightings::look(const CGameState & gs, const CGHeroInstance & hero, const int3 & place)
{
	HeroSighting result;
	result.hero = hero.getHeroTypeID();
	result.owner = hero.getOwner();
	result.place = place;
	result.day = gs.day;
	result.direction = hero.moveDir;
	if(const auto * boat = hero.getBoat())
		result.boat = BoatId(boat->getObjTypeIndex().getNum());
	if(!hero.hasBonusOfType(BonusType::DISGUISED))
		for(const auto & [slot, stack] : hero.Slots())
			result.army.emplace(slot, std::pair(stack->getCreatureID(), static_cast<int32_t>(stack->getQuantityID())));
	return result;
}

std::vector<HeroSightings::Traveller> HeroSightings::findTravellers(const CGameState & gs)
{
	std::vector<Traveller> result;
	const auto & onMap = gs.getMap().getHeroesOnMap();
	result.reserve(onMap.size());
	for(const auto id : onMap)
	{
		const auto * hero = gs.getHero(id);
		const auto player = hero ? gs.players.find(hero->getOwner()) : gs.players.end();
		if(player != gs.players.end() && !hero->isGarrisoned())
			result.push_back({id, player->second.team, hero->visitablePos()});
	}
	return result;
}

HeroSightings::InView HeroSightings::rivalsInView(const CGameState & gs, TeamID team) const
{
	InView result;
	for(const auto & traveller : travellers)
		if(traveller.team != team && gs.sightWatch.isSeenNow(gs, team, traveller.place))
			result.emplace(traveller.id, traveller.place);
	return result;
}

void HeroSightings::start(const CGameState & gs)
{
	++revision;
	inView.clear();
	if(!gs.sightWatch.conceals())
	{
		sightings.clear();
		return;
	}
	std::erase_if(sightings, [&](const auto & entry) { return !gs.teams.contains(entry.first); });
	travellers = findTravellers(gs);
	sightRevision = gs.sightWatch.getRevision();
	day = gs.day;
	for(const auto & entry : gs.teams)
		inView[entry.first] = rivalsInView(gs, entry.first);
}

void HeroSightings::follow(const CGameState & gs, const CPackForClient & pack)
{
	if(!gs.sightWatch.conceals())
		return;
	// Nearly every pack leaves all of this alone. Only these two uncover or blacken land.
	const bool sameLand = !dynamic_cast<const FoWChange *>(&pack) && !dynamic_cast<const TryMoveHero *>(&pack);
	auto present = findTravellers(gs);
	if(sameLand && day == gs.day && sightRevision == gs.sightWatch.getRevision() && travellers == present)
		return;
	travellers = std::move(present);
	sightRevision = gs.sightWatch.getRevision();
	day = gs.day;
	for(auto & [team, before] : inView)
	{
		auto now = rivalsInView(gs, team);
		auto & known = sightings[team];
		const auto & uncovered = gs.sightWatch.cameIntoView(team);
		const auto ended = std::erase_if(known, [&](const auto & entry)
		{
			const auto & sighting = entry.second;
			const auto * hero = gs.getHero(entry.first);
			const auto owner = hero ? gs.players.find(hero->getOwner()) : gs.players.end();
			return now.contains(entry.first) || (owner != gs.players.end() && owner->second.team == team) // hired by this team since
				|| !gs.teams.at(team).fogOfWarMap[sighting.place] // black again
				|| static_cast<int>(gs.day) - sighting.day > LAST_DAYS
				|| (vstd::contains(uncovered, sighting.place) && gs.sightWatch.isSeenNow(gs, team, sighting.place));
		});
		if(ended)
			++revision;
		for(const auto & [id, place] : before)
		{
			// One that went into a town or fell while in view has not been lost from sight.
			const auto * hero = now.contains(id) ? nullptr : gs.getHero(id);
			if(!hero || hero->isGarrisoned() || !hero->getOwner().isValidPlayer())
				continue;
			known.insert_or_assign(id, look(gs, *hero, place));
			++revision;
		}
		before = std::move(now);
	}
}

const HeroSightings::Sightings & HeroSightings::of(TeamID team) const
{
	static const Sightings none;
	const auto known = sightings.find(team);
	return known == sightings.end() ? none : known->second;
}
