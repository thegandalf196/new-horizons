/*
 * MapRendererContextState.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */

#include "StdInc.h"
#include "MapRendererContext.h"

#include "MapRendererContextState.h"
#include "mapHandler.h"

#include "../Client.h"
#include "../CPlayerInterface.h"
#include "../CServerHandler.h"
#include "../PlayerLocalState.h"
#include "../GameInstance.h"

#include "../../lib/Point.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/battle/IBattleState.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/gameState/SightWatch.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/MiscObjects.h"
#include "../../lib/mapping/CMap.h"
#include "../../lib/pathfinder/CGPathNode.h"
#include "../../lib/spells/ISpellMechanics.h"
#include "../../lib/spells/adventure/AdventureSpellEffect.h"
#include "../../lib/spells/CSpell.h"

static std::string getAiHeroRoleDebugText(const MapRendererBaseContext::MapObjectsList & objects, const MapRendererBaseContext & context)
{
	if(!GAME->server().client)
		return {};

	for(const auto objectID : objects)
	{
		const auto * hero = dynamic_cast<const CGHeroInstance *>(context.getObject(objectID));
		if(!hero || !hero->getOwner().isValidPlayer())
			continue;

		auto interfaceIt= GAME->server().client->playerint.find(hero->getOwner());
		if(interfaceIt == GAME->server().client->playerint.end())
			return {};

		if(!interfaceIt->second)
			continue;

		auto text = interfaceIt->second->heroRoleDebugText(hero);
		if(!text.empty())
			return text;
	}

	return {};
}

static ColorRGBA getAiHeroDebugColor(const std::string & text)
{
	if(text == "MAIN/ARMY" || text == "ARMY")
		return { 255, 0, 0 };
	if(text == "MAIN")
		return { 255, 96, 160 };
	if(text == "SCOUT/ARMY")
		return { 192, 80, 0 };
	return { 255, 192, 96 };
}

static ColorRGBA getObjectOverlayColor(const CGObjectInstance * object)
{
	if(object->getOwner() == GAME->interface()->playerID)
		return { 0, 192, 0};

	if(GAME->interface()->cb->getPlayerRelations(object->getOwner(), GAME->interface()->playerID) == PlayerRelations::ALLIES)
		return { 0, 128, 255};

	if(object->getOwner().isValidPlayer() || object->ID == MapObjectID::MONSTER)
		return { 255, 0, 0};

	auto hero = GAME->interface()->localState->getCurrentHero();
	if(hero ? object->wasVisited(hero) : object->wasVisited(GAME->interface()->playerID))
		return { 160, 160, 160 };

	return { 255, 192, 0 };
}

MapRendererBaseContext::MapRendererBaseContext(const MapRendererContextState & viewState)
	: viewState(viewState)
{
}

uint32_t MapRendererBaseContext::getObjectRotation(ObjectInstanceID objectID) const
{
	const CGObjectInstance * obj = getObject(objectID);

	if(obj->ID == Obj::HERO)
	{
		const auto * hero = dynamic_cast<const CGHeroInstance *>(obj);
		return hero->moveDir;
	}

	if(obj->ID == Obj::BOAT)
	{
		const auto * boat = dynamic_cast<const CGBoat *>(obj);

		if(boat->getBoardedHero())
			return boat->getBoardedHero()->moveDir;
		return boat->direction;
	}
	return 0;
}

int3 MapRendererBaseContext::getMapSize() const
{
	return GAME->interface()->cb->getMapSize();
}

bool MapRendererBaseContext::isInMap(const int3 & coordinates) const
{
	return GAME->interface()->cb->isInTheMap(coordinates);
}

bool MapRendererBaseContext::isVisible(const int3 & coordinates) const
{
	if(settingsSessionSpectate)
		return GAME->interface()->cb->isInTheMap(coordinates);
	else
		return GAME->interface()->cb->isVisible(coordinates);
}

bool MapRendererBaseContext::showRememberedLand() const
{
	return !settingsSessionSpectate && GAME->interface()->cb->distinguishesRememberedLand();
}

TeamSight MapRendererBaseContext::getSight() const
{
	return GAME->interface()->cb->getTeamSight();
}

bool MapRendererBaseContext::isActiveHero(const CGObjectInstance * obj) const
{
	if(obj->ID == Obj::HERO)
	{
		assert(dynamic_cast<const CGHeroInstance *>(obj) != nullptr);
		if(GAME->interface()->localState->getCurrentHero() != nullptr)
		{
			if(obj->id == GAME->interface()->localState->getCurrentHero()->id)
				return true;
		}
	}

	return false;
}

int MapRendererBaseContext::attackedMonsterDirection(const CGObjectInstance * wanderingMonster) const
{
	if(wanderingMonster->ID != Obj::MONSTER)
		return -1;

	for(const auto & [battleID, battle] : GAME->interface()->cb->getActiveBattles())
	{
		if(wanderingMonster->pos != battle->getBattle()->getLocation())
			continue;
		if(const auto * attacker = battle->getBattle()->getSideHero(BattleSide::ATTACKER))
			return attacker->moveDir;
		static std::once_flag reported; // monster fights always have an attacking hero; report a broken listing once
		std::call_once(reported, [id = battleID]() { logGlobal->error("Active battle %d at a monster has no attacking hero", id.getNum()); });
		return -1;
	}
	return -1;
}

bool MapRendererBaseContext::tileAnimated(const int3 & coordinates) const
{
	return false;
}

const TerrainTile & MapRendererBaseContext::getMapTile(const int3 & coordinates) const
{
	return GAME->map().getMap()->getTile(coordinates);
}

const MapRendererBaseContext::MapObjectsList & MapRendererBaseContext::getObjects(const int3 & coordinates) const
{
	return viewState.objects[coordinates];
}

int3 MapRendererBaseContext::nearestInMap(const int3 & coordinates) const
{
	return viewState.objects.nearestInMap(coordinates);
}

const CGObjectInstance * MapRendererBaseContext::getObject(ObjectInstanceID objectID) const
{
	return viewState.find(objectID);
}

const CGPath * MapRendererBaseContext::currentPath() const
{
	return nullptr;
}

size_t MapRendererBaseContext::objectGroupIndex(ObjectInstanceID objectID) const
{
	static const std::array<size_t, 9> idleGroups = {0, 13, 0, 1, 2, 3, 4, 15, 14};
	return idleGroups[getObjectRotation(objectID)];
}

Point MapRendererBaseContext::objectImageOffset(ObjectInstanceID objectID, const int3 & coordinates) const
{
	const CGObjectInstance * object = getObject(objectID);
	int3 offsetTiles(object->anchorPos() - coordinates);
	return Point(offsetTiles) * Point(32, 32);
}

double MapRendererBaseContext::objectTransparency(ObjectInstanceID objectID, const int3 & coordinates) const
{
	// The land there is dark already, so half would hide the flag.
	if(viewState.isGhost(objectID))
		return 0.75;

	const CGObjectInstance * object = getObject(objectID);

	if(object->ID == Obj::HERO)
	{
		const auto * hero = dynamic_cast<const CGHeroInstance *>(object);

		if(hero->isGarrisoned())
			return 0;

		if(hero->inBoat())
			return 0;
	}
	return 1;
}

size_t MapRendererBaseContext::objectImageIndex(ObjectInstanceID objectID, size_t groupSize) const
{
	return 0;
}

size_t MapRendererBaseContext::terrainImageIndex(size_t groupSize) const
{
	return 0;
}

size_t MapRendererBaseContext::overlayImageIndex(const int3 & coordinates) const
{
	return std::numeric_limits<size_t>::max();
}

MapTextOverlay MapRendererBaseContext::overlayText(const int3 & coordinates) const
{
	return {};
}

double MapRendererBaseContext::viewTransitionProgress() const
{
	return 0;
}

bool MapRendererBaseContext::filterGrayscale() const
{
	return false;
}

bool MapRendererBaseContext::showRoads() const
{
	return true;
}

bool MapRendererBaseContext::showRivers() const
{
	return true;
}

bool MapRendererBaseContext::showBorder() const
{
	return false;
}

bool MapRendererBaseContext::showImageOverlay() const
{
	return false;
}

bool MapRendererBaseContext::showTextOverlay() const
{
	return false;
}

bool MapRendererBaseContext::showGrid() const
{
	return false;
}

bool MapRendererBaseContext::showVisitable() const
{
	return false;
}

bool MapRendererBaseContext::showBlocked() const
{
	return false;
}

bool MapRendererBaseContext::showInvisible() const
{
	return false;
}

bool MapRendererBaseContext::showSpellRange(const int3 & position) const
{
	return false;
}

MapRendererAdventureContext::MapRendererAdventureContext(const MapRendererContextState & viewState)
	: MapRendererBaseContext(viewState)
{
}

const CGPath * MapRendererAdventureContext::currentPath() const
{
	const auto * hero = GAME->interface()->localState->getCurrentHero();

	if(!hero)
		return nullptr;

	if(!GAME->interface()->localState->hasPath(hero))
		return nullptr;

	return &GAME->interface()->localState->getPath(hero);
}

size_t MapRendererAdventureContext::objectImageIndex(ObjectInstanceID objectID, size_t groupSize) const
{
	assert(groupSize > 0);

	if(!settingsAdventureObjectAnimation)
		return 0;

	if(groupSize == 0)
		return 0;

	// What is only remembered stands still.
	if(viewState.isGhost(objectID) || (GAME->interface()->cb->answersFromMemory() && !GAME->interface()->cb->isSeenNow(getObject(objectID))))
		return 0;

	// usign objectID for frameCounter to add pseudo-random element per-object.
	// Without it, animation of multiple visible objects of the same type will always be in sync
	size_t baseFrameTime = 180;

	// Offsetting the clock as well as the frame staggers *when* each object advances - with only
	// the frame offset the whole visible map goes dirty at once every 180 ms.
	size_t timeOffset = objectID.getNum() * 97 % baseFrameTime;
	size_t frameCounter = (animationTime + timeOffset) / baseFrameTime + objectID.getNum();
	size_t frameIndex = frameCounter % groupSize;
	return frameIndex;
}

size_t MapRendererAdventureContext::terrainImageIndex(size_t groupSize) const
{
	if(!settingsAdventureTerrainAnimation)
		return 0;

	size_t baseFrameTime = 180;
	size_t frameCounter = animationTime / baseFrameTime;
	size_t frameIndex = frameCounter % groupSize;
	return frameIndex;
}

MapTextOverlay MapRendererAdventureContext::overlayText(const int3 & coordinates) const
{
	if(!isVisible(coordinates))
		return {};

	const auto * known = GAME->interface()->cb->getTile(coordinates, false);
	const auto & tile = known ? *known : getMapTile(coordinates);

	if(!tile.visitable())
		return {};

	if(settingShowAiHeroOverlay && !settingTextOverlay)
	{
		auto text = getAiHeroRoleDebugText(tile.visitableObjects, *this);
		if(!text.empty())
		{
			auto color = getAiHeroDebugColor(text);
			return { std::move(text), color };
		}

		return {};
	}

	const auto * object = getObject(tile.visitableObjects.back());

	if(object->ID == Obj::EVENT)
		return {};

	return { object->getObjectName().toString(&GAME->translator()), getObjectOverlayColor(object) };
}

bool MapRendererAdventureContext::showBorder() const
{
	return true;
}

bool MapRendererAdventureContext::showGrid() const
{
	return settingShowGrid;
}

bool MapRendererAdventureContext::showVisitable() const
{
	return settingShowVisitable;
}

bool MapRendererAdventureContext::showBlocked() const
{
	return settingShowBlocked;
}

bool MapRendererAdventureContext::showInvisible() const
{
	return settingShowInvisible;
}

bool MapRendererAdventureContext::showTextOverlay() const
{
	return settingTextOverlay || settingShowAiHeroOverlay;
}

bool MapRendererAdventureContext::showSpellRange(const int3 & position) const
{
	auto hero = GAME->interface()->localState->getCurrentHero();
	auto spell = GAME->interface()->localState->getCurrentSpell();

	if (!hero || !spell.hasValue())
		return false;

	const auto * spellEffect = spell.toSpell()->getAdventureMechanics().getEffectAs<IAdventureSpellEffect>(hero);
	return spellEffect && !spellEffect->isTargetInRange(GAME->interface()->cb.get(), hero, position);
}

MapRendererAdventureTransitionContext::MapRendererAdventureTransitionContext(const MapRendererContextState & viewState)
	: MapRendererAdventureContext(viewState)
{
}

double MapRendererAdventureTransitionContext::viewTransitionProgress() const
{
	return progress;
}

MapRendererAdventureFadingContext::MapRendererAdventureFadingContext(const MapRendererContextState & viewState)
	: MapRendererAdventureContext(viewState)
{
}

bool MapRendererAdventureFadingContext::tileAnimated(const int3 & coordinates) const
{
	const auto & objects = getObjects(coordinates);
	if(vstd::contains(objects, target))
		return true;

	return false;
}

double MapRendererAdventureFadingContext::objectTransparency(ObjectInstanceID objectID, const int3 & coordinates) const
{
	if(objectID == target)
		return progress;

	return MapRendererAdventureContext::objectTransparency(objectID, coordinates);
}

MapRendererAdventureMovingContext::MapRendererAdventureMovingContext(const MapRendererContextState & viewState)
	: MapRendererAdventureContext(viewState)
{
}

size_t MapRendererAdventureMovingContext::objectGroupIndex(ObjectInstanceID objectID) const
{
	if(target == objectID)
	{
		static const std::array<size_t, 9> moveGroups = {0, 10, 5, 6, 7, 8, 9, 12, 11};
		return moveGroups[getObjectRotation(objectID)];
	}
	return MapRendererAdventureContext::objectGroupIndex(objectID);
}

bool MapRendererAdventureMovingContext::tileAnimated(const int3 & coordinates) const
{
	const auto & objects = getObjects(coordinates);
	if(vstd::contains(objects, target))
		return true;

	return false;
}

Point MapRendererAdventureMovingContext::objectImageOffset(ObjectInstanceID objectID, const int3 & coordinates) const
{
	if(target == objectID)
	{
		int3 offsetTilesFrom = tileFrom - coordinates;
		int3 offsetTilesDest = tileDest - coordinates;

		Point offsetPixelsFrom = Point(offsetTilesFrom) * Point(32, 32);
		Point offsetPixelsDest = Point(offsetTilesDest) * Point(32, 32);

		Point result = vstd::lerp(offsetPixelsFrom, offsetPixelsDest, progress);

		return result;
	}

	return MapRendererAdventureContext::objectImageOffset(objectID, coordinates);
}

size_t MapRendererAdventureMovingContext::objectImageIndex(ObjectInstanceID objectID, size_t groupSize) const
{
	if(target != objectID)
		return MapRendererAdventureContext::objectImageIndex(objectID, groupSize);

	int32_t baseFrameTime = 50;
	size_t frameCounter = animationTime / baseFrameTime;
	size_t frameIndex = frameCounter % groupSize;
	return frameIndex;
}

/// Structures that take a flag and pay their owner every week.
static size_t weeklyStructureOverlay(const ObjectPosInfo & object, EWeeklyWorldViewIcon icon)
{
	const int owner = object.owner.isValidPlayer() ? object.owner.getNum() : PlayerColor::PLAYER_LIMIT.getNum();
	return static_cast<size_t>(EWorldViewIcon::ICONS_TOTAL)
		+ static_cast<size_t>(owner) * static_cast<size_t>(EWeeklyWorldViewIcon::ICONS_PER_PLAYER) + static_cast<size_t>(icon);
}

size_t MapRendererWorldViewContext::selectOverlayImageForObject(const ObjectPosInfo & object) const
{
	size_t ownerIndex = PlayerColor::PLAYER_LIMIT.getNum() * static_cast<size_t>(EWorldViewIcon::ICONS_PER_PLAYER);

	if(object.owner.isValidPlayer())
		ownerIndex = object.owner.getNum() * static_cast<size_t>(EWorldViewIcon::ICONS_PER_PLAYER);

	switch(object.id)
	{
		case Obj::MONOLITH_ONE_WAY_ENTRANCE:
		case Obj::MONOLITH_ONE_WAY_EXIT:
		case Obj::MONOLITH_TWO_WAY:
			return ownerIndex + static_cast<size_t>(EWorldViewIcon::TELEPORT);
		case Obj::SUBTERRANEAN_GATE:
			return ownerIndex + static_cast<size_t>(EWorldViewIcon::GATE);
		case Obj::ARTIFACT:
			return ownerIndex + static_cast<size_t>(EWorldViewIcon::ARTIFACT);
		case Obj::TOWN:
			return ownerIndex + static_cast<size_t>(EWorldViewIcon::TOWN);
		case Obj::HERO:
			return ownerIndex + static_cast<size_t>(EWorldViewIcon::HERO);
		case Obj::MINE:
			return ownerIndex + static_cast<size_t>(EWorldViewIcon::MINE_WOOD) + object.subId;
		case Obj::RESOURCE:
			return ownerIndex + static_cast<size_t>(EWorldViewIcon::RES_WOOD) + object.subId;
		case Obj::WINDMILL:
			return weeklyStructureOverlay(object, EWeeklyWorldViewIcon::WINDMILL);
		case Obj::WATER_WHEEL:
			return weeklyStructureOverlay(object, EWeeklyWorldViewIcon::WATER_WHEEL);
		case Obj::MYSTICAL_GARDEN:
			return weeklyStructureOverlay(object, EWeeklyWorldViewIcon::MYSTICAL_GARDEN);
	}
	return std::numeric_limits<size_t>::max();
}

MapRendererWorldViewContext::MapRendererWorldViewContext(const MapRendererContextState & viewState)
	: MapRendererBaseContext(viewState)
{
}

bool MapRendererWorldViewContext::showImageOverlay() const
{
	return true;
}

size_t MapRendererWorldViewContext::overlayImageIndex(const int3 & coordinates) const
{
	if(!isVisible(coordinates))
		return std::numeric_limits<size_t>::max();

	for(const auto & objectID : getObjects(coordinates))
	{
		// The icon says who is there now; the faded picture is enough for who was.
		if(viewState.isGhost(objectID))
			continue;

		const auto * object = getObject(objectID);

		if(!object || !object->visitableAt(coordinates))
			continue;

		ObjectPosInfo info(object);

		size_t iconIndex = selectOverlayImageForObject(info);

		if(iconIndex != std::numeric_limits<size_t>::max())
			return iconIndex;
	}

	return std::numeric_limits<size_t>::max();
}

MapRendererSpellViewContext::MapRendererSpellViewContext(const MapRendererContextState & viewState)
	: MapRendererWorldViewContext(viewState)
{
}

double MapRendererSpellViewContext::objectTransparency(ObjectInstanceID objectID, const int3 & coordinates) const
{
	if(showAllTerrain)
	{
		if(getObject(objectID)->isVisitable() && !MapRendererWorldViewContext::isVisible(coordinates))
			return 0;
	}

	return MapRendererWorldViewContext::objectTransparency(objectID, coordinates);
}

bool MapRendererSpellViewContext::isVisible(const int3 & coordinates) const
{
	if(showAllTerrain)
		return isInMap(coordinates);
	return MapRendererBaseContext::isVisible(coordinates);
}

bool MapRendererSpellViewContext::showRememberedLand() const
{
	// The spell shows the whole terrain, so no part of it is a memory.
	return !showAllTerrain && MapRendererBaseContext::showRememberedLand();
}

size_t MapRendererSpellViewContext::overlayImageIndex(const int3 & coordinates) const
{
	for(const auto & entry : additionalOverlayIcons)
	{
		if(entry.pos != coordinates)
			continue;

		size_t iconIndex = selectOverlayImageForObject(entry);

		if(iconIndex != std::numeric_limits<size_t>::max())
			return iconIndex;
	}

	if (MapRendererBaseContext::isVisible(coordinates))
		return MapRendererWorldViewContext::overlayImageIndex(coordinates);
	else
		return std::numeric_limits<size_t>::max();
}

MapRendererPuzzleMapContext::MapRendererPuzzleMapContext(const MapRendererContextState & viewState)
	: MapRendererBaseContext(viewState)
{
}

MapRendererPuzzleMapContext::~MapRendererPuzzleMapContext() = default;

const CGPath * MapRendererPuzzleMapContext::currentPath() const
{
	return grailPos.get();
}

double MapRendererPuzzleMapContext::objectTransparency(ObjectInstanceID objectID, const int3 & coordinates) const
{
	const auto * object = getObject(objectID);

	if(!object)
		return 0;

	if(object->isVisitable())
		return 0;

	if(object->ID == Obj::HOLE)
		return 0;

	return MapRendererBaseContext::objectTransparency(objectID, coordinates);
}

bool MapRendererPuzzleMapContext::isVisible(const int3 & coordinates) const
{
	return GAME->interface()->cb->isInTheMap(coordinates);
}

bool MapRendererPuzzleMapContext::showRememberedLand() const
{
	return false;
}

bool MapRendererPuzzleMapContext::filterGrayscale() const
{
	return true;
}

bool MapRendererPuzzleMapContext::showRoads() const
{
	return false;
}

bool MapRendererPuzzleMapContext::showRivers() const
{
	return false;
}
