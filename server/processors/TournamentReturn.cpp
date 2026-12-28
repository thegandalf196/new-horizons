/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "TournamentReturn.h"

#include "../CGameHandler.h"
#include "../TurnStartVisitScheduler.h"

#include "../../lib/CPlayerState.h"
#include "../../lib/gameState/CGameState.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapping/CMap.h"
#include "../../lib/networkPacks/PacksForClient.h"
#include "../../lib/networkPacks/StackLocation.h"
#include "../../lib/tournament/Tournament.h"

namespace tournamentReturn
{
namespace
{
const CGTownInstance * nearestTown(CGameHandler & gameHandler, PlayerColor side, const int3 & place)
{
	const CGTownInstance * nearest = nullptr;
	const auto remoteness = [&place](const CGTownInstance * town)
	{
		const auto gate = town->visitablePos();
		// In a straight line; of two equally near towns the one on the same level.
		return std::tuple(gate.dist2dSQ(place), gate.z != place.z, town->id.getNum());
	};
	for(const auto * town : gameHandler.gameInfo().getPlayerState(side)->getTowns())
		if(!town->getVisitingHero() && (!nearest || remoteness(town) < remoteness(nearest)))
			nearest = town;
	return nearest;
}

void leaveTroopsBehind(CGameHandler & gameHandler, const CGHeroInstance & hero)
{
	std::vector<SlotID> slots;
	for(const auto & [slot, stack] : hero.Slots())
		slots.push_back(slot);
	for(const auto & slot : slots)
		gameHandler.eraseStack(StackLocation(hero.id, slot), true);
}
}

void bringHome(CGameHandler & gameHandler, const CGHeroInstance * hero, PlayerColor side, PlayerColor enemy)
{
	const auto & match = gameHandler.gameState().tournamentMatch;
	if(!match || !match->heroesReturn() || !match->isSide(side) || enemy.isValidPlayer())
		return;
	if(!hero || gameHandler.gameState().getMap().isHeroOnMap(hero->id))
		return;
	const auto * town = nearestTown(gameHandler, side, hero->visitablePos());
	if(!town)
		return;

	HeroRecruited arrival;
	arrival.tid = town->id;
	arrival.hid = hero->getHeroTypeID();
	arrival.player = side;
	arrival.tile = hero->convertFromVisitablePos(town->visitablePos());
	gameHandler.sendAndApply(arrival);
	leaveTroopsBehind(gameHandler, *hero);
	SetMovePoints rest(hero->id, 0);
	gameHandler.sendAndApply(rest);
	gameHandler.adoptHeroChoices(hero);
	gameHandler.changeFogOfWar(hero->getSightCenter(), hero->getSightRadius(), side, ETileVisibility::REVEALED);
	// The movement and the visit that led to the battle are still open.
	gameHandler.turnStartVisitScheduler->append({side, town->id, hero->id});
	logGlobal->info("Tournament: %s of %s was beaten by neutral troops and returns to %s",
		hero->getNameTextID(), side.toString(), town->getNameTextID());

	InfoWindow message;
	message.player = side;
	message.text.appendTextID("vcmi.tournament.heroReturned");
	message.text.replaceTextID(hero->getNameTextID());
	message.text.replaceTextID(town->getNameTextID());
	message.components.emplace_back(ComponentType::HERO_PORTRAIT, hero->getHeroTypeID());
	gameHandler.sendAndApply(message);
}
}
