/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NeutralEncounter.h"

#include "CGPathNode.h"

#include "../CPlayerState.h"
#include "../callback/IGameInfoCallback.h"
#include "../mapObjects/CGCreature.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../mapObjects/Quest.h"
#include "../mapObjects/MiscObjects.h"
#include "../mapping/TerrainTile.h"

namespace neutralEncounter
{
const CGObjectInstance * attackingGuard(const IGameInfoCallback & gameInfo, const CGHeroInstance & hero, const int3 & tile)
{
	const auto guards = gameInfo.getGuardingCreatures(tile, &hero);
	if(guards.empty())
		return nullptr;

	const int3 preferred = gameInfo.guardingCreaturePosition(tile);
	const auto own = std::ranges::find_if(guards, [&preferred](const CGObjectInstance * guard)
	{
		return guard->visitablePos() == preferred;
	});
	return own == guards.end() ? guards.front() : *own;
}

namespace
{
const CGCreature * contactedArmy(const IGameInfoCallback & gameInfo, const CGHeroInstance & hero, const CGPathNode & node)
{
	// The client asks to pass over these tiles, which neither visits nor wakes anything.
	const bool passesOver = node.layer == EPathfindingLayer::AIR || node.layer == EPathfindingLayer::WATER;
	const auto * tile = gameInfo.getTile(node.coord, false);
	if(!tile || (passesOver && !node.isTeleportAction()))
		return nullptr;

	const auto * boat = hero.inBoat() ? hero.getBoat() : nullptr;
	const auto * top = tile->visitableObjects.empty() ? nullptr : gameInfo.getObjInstance(tile->visitableObjects.back());
	if(!boat && top && top->ID == Obj::BOAT)
		return nullptr;

	const bool disembarks = boat && tile->isLand() && node.layer == EPathfindingLayer::LAND;
	if(!disembarks)
	{
		for(const auto & objectID : tile->visitableObjects)
		{
			const auto * object = gameInfo.getObjInstance(objectID);
			if(!object)
				continue;
			if(boat && !object->isBlockedVisitable() && !boat->onboardVisitAllowed)
				return nullptr;

			const auto * questSource = object->asQuestSource();
			const bool stopsHero = object->isBlockedVisitable() || (questSource && questSource->requiresQuestToPass());
			if(object->id == hero.id || !stopsHero || object->passableFor(&hero))
				continue;
			return boat && !boat->onboardVisitAllowed ? nullptr : dynamic_cast<const CGCreature *>(object);
		}
	}

	// A teleport arrives without looking for guards, and so does a boat that cannot fight.
	if(node.isTeleportAction() || (!disembarks && boat && !boat->onboardAssaultAllowed))
		return nullptr;

	if(const auto * guard = attackingGuard(gameInfo, hero, node.coord))
		return dynamic_cast<const CGCreature *>(guard);
	return dynamic_cast<const CGCreature *>(top);
}
}

const CGCreature * armyMetAt(const IGameInfoCallback & gameInfo, const CGHeroInstance & hero, const CGPathNode & node)
{
	if(!gameInfo.isVisibleFor(node.coord, hero.getOwner()))
		return nullptr;
	const auto * army = contactedArmy(gameInfo, hero, node);
	return army && army->isVisibleFor(hero.getOwner()) ? army : nullptr;
}

bool canStandAt(const CGPathNode & node)
{
	if(node.layer != EPathfindingLayer::LAND && node.layer != EPathfindingLayer::SAIL)
		return false;

	return node.accessible == EPathAccessibility::ACCESSIBLE
		|| node.accessible == EPathAccessibility::VISITABLE
		|| node.accessible == EPathAccessibility::GUARDED;
}

const CGCreature * armyMetBeforeNextStop(const IGameInfoCallback & gameInfo, const CGHeroInstance & hero,
	const std::vector<CGPathNode> & nodes, size_t from)
{
	for(size_t index = std::min(from, nodes.size()); index-- > 0;)
	{
		const auto & node = nodes[index];
		if(node.turns != 0)
			return nullptr;
		if(const auto * army = armyMetAt(gameInfo, hero, node))
			return army;

		// Entering a teleporter carries the hero on to its exit in the same step.
		const bool carriedOn = index > 0 && nodes[index - 1].isTeleportAction();
		if(canStandAt(node) && !carriedOn)
			return nullptr;
	}
	return nullptr;
}

const CGCreature * armyToAskAbout(const IGameInfoCallback & gameInfo, const CGHeroInstance & hero,
	const std::vector<CGPathNode> & nodes, size_t from, bool questionEnabled, ObjectInstanceID agreed)
{
	const auto * player = gameInfo.getPlayerState(hero.getOwner(), false);
	if(!questionEnabled || !player || !player->human)
		return nullptr;

	const auto * army = armyMetBeforeNextStop(gameInfo, hero, nodes, from);
	return army && army->id != agreed ? army : nullptr;
}

bool wantsQuickCombat(const std::optional<FightChoice> & choice, ObjectInstanceID army, bool generalSetting)
{
	return choice && choice->army == army ? choice->quickCombat : generalSetting;
}
}
