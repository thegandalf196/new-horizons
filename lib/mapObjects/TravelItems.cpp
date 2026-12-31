/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "TravelItems.h"

#include "CGHeroInstance.h"
#include "../bonuses/BonusList.h"
#include "../entities/artifact/CArtifact.h"
#include "../entities/artifact/CArtifactInstance.h"
#include "../gameState/CGameState.h"
#include "../mapping/CMap.h"

namespace newHorizonsItemDay
{
namespace
{
bool isWayToTravel(const Bonus & bonus)
{
	switch(bonus.type)
	{
		case BonusType::FLYING_MOVEMENT:
		case BonusType::WATER_WALKING:
		case BonusType::FREE_SHIP_BOARDING:
		case BonusType::WHIRLPOOL_PROTECTION:
		case BonusType::NO_TERRAIN_PENALTY:
		case BonusType::ROUGH_TERRAIN_DISCOUNT:
			return true;
		default:
			return false;
	}
}

/// The first hero other than this one whom the item or one of its parts serves today.
HeroTypeID otherServed(const CArtifactInstance & item, HeroTypeID hero)
{
	const auto refuses = [hero](const CArtifactInstance & piece)
	{
		return piece.servesToday.hasValue() && piece.servesToday != hero;
	};
	if(refuses(item))
		return item.servesToday;
	for(const auto & part : item.getPartsInfo())
		if(refuses(*part.getArtifact()))
			return part.getArtifact()->servesToday;
	return HeroTypeID::NONE;
}

bool givesWayToTravel(const CArtifactInstance & item)
{
	const auto & bonuses = item.getType()->getExportedBonusList();
	return std::ranges::any_of(bonuses, [](const auto & bonus) { return isWayToTravel(*bonus); });
}
}

bool servesWearer(const CGHeroInstance & hero, const Bonus & bonus)
{
	if(bonus.source != BonusSource::ARTIFACT || !isWayToTravel(bonus))
		return true;
	const auto item = bonus.sid.as<ArtifactID>();
	const auto wearer = hero.getHeroTypeID();
	bool refused = false;
	const auto serves = [&](const CArtifactInstance & piece)
	{
		if(piece.getTypeId() != item)
			return false;
		const bool free = !otherServed(piece, wearer).hasValue();
		refused |= !free;
		return free;
	};
	// Asks the bonus graph, not the slots: bonuses are also read while the map of the slots' items is still loading.
	for(const auto * parent : hero.getParentNodes())
	{
		if(parent->getNodeType() != BonusNodeType::ARTIFACT_INSTANCE)
			continue;
		const auto & worn = static_cast<const CArtifactInstance &>(*parent);
		if(serves(worn))
			return true;
		for(const auto & part : worn.getPartsInfo())
			if(serves(*part.getArtifact()))
				return true;
	}
	return !refused;
}

HeroTypeID servesAnother(const CGHeroInstance & hero, ArtifactPosition slot)
{
	const auto * place = hero.getSlot(slot);
	const auto * item = place && !place->locked ? place->getArt() : nullptr;
	if(!item)
		return HeroTypeID::NONE;
	const auto wearer = hero.getHeroTypeID();
	if(givesWayToTravel(*item))
		if(const auto other = otherServed(*item, wearer); other.hasValue())
			return other;
	for(const auto & part : item->getPartsInfo())
		if(givesWayToTravel(*part.getArtifact()))
			if(const auto other = otherServed(*part.getArtifact(), wearer); other.hasValue())
				return other;
	return HeroTypeID::NONE;
}

void claimWorn(CGameState & gs, const CGHeroInstance & hero)
{
	const auto claim = [&](const CArtifactInstance & item)
	{
		auto * mutableItem = gs.getArtInstance(item.getId());
		if(mutableItem && !mutableItem->servesToday.hasValue())
			mutableItem->servesToday = hero.getHeroTypeID();
	};
	for(const auto & [slot, info] : hero.artifactsWorn)
	{
		const auto * item = info.locked ? nullptr : info.getArt();
		if(!item)
			continue;
		claim(*item);
		for(const auto & part : item->getPartsInfo())
			claim(*part.getArtifact());
	}
}

void beginServiceDay(CGameState & gs)
{
	auto & map = gs.getMap();
	std::vector<CGHeroInstance *> heroes;
	for(auto * hero : map.getObjects<CGHeroInstance>())
		heroes.push_back(hero);
	for(const auto type : map.getHeroesInPool())
		if(auto * hero = map.tryGetFromHeroPool(type))
			heroes.push_back(hero);

	std::vector<CGHeroInstance *> refused;
	for(auto * hero : heroes)
		if(hero->usesNewHorizonsMovement() && std::ranges::any_of(hero->artifactsWorn, [hero](const auto & worn)
			{ return servesAnother(*hero, worn.first).hasValue(); }))
			refused.push_back(hero);
	map.forgetServedHeroes();
	for(auto * hero : heroes)
		if(hero->usesNewHorizonsMovement())
			claimWorn(gs, *hero);
	// The items that refused these heroes yesterday serve them now.
	for(auto * hero : refused)
		hero->nodeHasChanged();
}
}
