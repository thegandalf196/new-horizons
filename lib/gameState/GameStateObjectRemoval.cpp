/*
 * GameStateObjectRemoval.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "CGameState.h"
#include "GameStatePackVisitor.h"
#include "QuestInfo.h"
#include "TavernHeroesPool.h"
#include "../CPlayerState.h"
#include "../callback/Calendar.h"
#include "../battle/BattleInfo.h"
#include "../entities/artifact/CArtifact.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../mapObjects/CGTownInstance.h"
#include "../mapObjects/MiscObjects.h"
#include "../mapping/CMap.h"
#include "../pathfinder/NewHorizonsMarchLeft.h"

void GameStatePackVisitor::visitRemoveObject(RemoveObject & pack)
{
	spellPointBonusGraphChanged = true;
	CGObjectInstance *obj = gs.getObjInstance(pack.objectID);
	logGlobal->debug("removing object id=%d; address=%x; name=%s", pack.objectID, (intptr_t)obj, obj->getObjectNameTextID());
	if(obj->ID == Obj::TOWN)
	{
		gs.suspendCaravansTo(obj->id);
		gs.getMap().removeGovernorFoundry(obj->id);
	}

	gs.getMap().cancelGovernorProjectsForLostObject(obj->id);

	if (pack.initiator.isValidPlayer())
		gs.getPlayerState(pack.initiator)->destroyedObjects.insert(pack.objectID);

	if(obj->getOwner().isValidPlayer())
		gs.getPlayerState(obj->getOwner())->removeOwnedObject(obj); //object removed via map event or hero got beaten

	if(obj->ID == Obj::HERO)
	{
		removeDefeatedHero(obj, pack.initiator);
		return;
	}

	if(obj->ID == Obj::TOWN)
	{
		auto * town = dynamic_cast<CGTownInstance *>(obj);
		town->setVisitingHero(nullptr);

		if (town->getGarrisonHero())
		{
			gs.getMap().showObject(gs.getHero(town->getGarrisonHero()->id));
			town->setGarrisonedHero(nullptr);
		}
	}

	if (obj->asQuestSource())
	{
		// Drop this object's own quest-log entry. Border guards/gates are tracked by
		// keymaster colour, not by instance, so their shared entry is not matched here
		// and correctly survives while other borders (or none) of the colour remain.
		const QuestInfo removed(obj->id);
		for (auto &player : gs.players)
			vstd::erase_if(player.second.quests, [&removed](const QuestInfo & q){ return q == removed; });
	}

	int3 objPosition = obj->anchorPos();
	int3 objDimensions(obj->getWidth(), obj->getHeight(), 1);

	obj->detachFromBonusSystem(gs);
	gs.getMap().eraseObject(pack.objectID);
	gs.getMap().calculateGuardingGreaturePositions(objPosition - objDimensions - int3(1,1,0), objPosition + int3(1,1,0));
}

void GameStatePackVisitor::removeDefeatedHero(CGObjectInstance * obj, PlayerColor initiator)
{
	// Diagnostic: heroes engaged in active battles should only be removed
	// via BattleResultProcessor::battleFinalize, which clears heroID inside
	// visitBattleResultsApplied before sending RemoveObject. If a side
	// still references this hero, something else is removing the hero
	// mid-battle - cause of A19 (iOS #7503) which we haven't pinned down.
	// Surface the call stack via the thrown exception's .what() so the
	// next Google Play / TestFlight report points at the culprit.
	for (const auto & battle : gs.currentBattles)
		for (auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
			if (battle->getSide(side).heroID == obj->id)
				throw std::runtime_error("Hero " + std::to_string(obj->id.getNum())
					+ " is being removed while still engaged in battle "
					+ std::to_string(battle->battleID.getNum()));

	auto beatenHero = dynamic_cast<CGHeroInstance*>(obj);
	assert(beatenHero);
	// Voluntary dismissal may follow an exchange of every marched stack. Keep today's spent
	// movement on the army that actually enters the tavern pool, before removing owner bonuses.
	if(initiator.isValidPlayer() && beatenHero->getOwner() == initiator)
		newHorizonsMarchLeft::recordMarch(*beatenHero, gs.getCalendar().getCurrentDay());
	beatenHero->setProtectedAdventureFlightLayer(EPathfindingLayer::LAND);

	vstd::erase_if(beatenHero->artifactsInBackpack, [](const ArtSlotInfo& asi)
	{
		return asi.getArt()->getTypeId() == ArtifactID::GRAIL;
	});

	if(beatenHero->getVisitedTown())
	{
		if(beatenHero->getVisitedTown()->getGarrisonHero() == beatenHero)
			beatenHero->getVisitedTown()->setGarrisonedHero(nullptr);
		else
			beatenHero->getVisitedTown()->setVisitingHero(nullptr);

		beatenHero->setVisitedTown(nullptr, false);
	}

	//If hero on Boat is removed, the Boat disappears
	if(beatenHero->inBoat())
	{
		auto boat = beatenHero->getBoat();
		beatenHero->setBoat(nullptr);
		gs.getMap().eraseObject(boat->id);
	}

	beatenHero->detachFromBonusSystem(gs);
	// The hero is about to leave the map and become pool-owned. BattleInfo
	// clears this borrowed link from its destructor by looking the army up on
	// the map; that lookup cannot find a hero once eraseObject has moved it
	// into the hero pool. BattleResultsApplied has already released the hero
	// from the active battle above, so it no longer needs battle-scoped rules.
	beatenHero->battle = nullptr;
	beatenHero->tempOwner = PlayerColor::NEUTRAL; //no one owns beaten hero
	auto beatenObject = gs.getMap().eraseObject(obj->id);

	//return hero to the pool, so he may reappear in tavern
	gs.heroesPool->addHeroToPool(beatenHero->getHeroTypeID());
	gs.getMap().addToHeroPool(std::dynamic_pointer_cast<CGHeroInstance>(beatenObject));
}
