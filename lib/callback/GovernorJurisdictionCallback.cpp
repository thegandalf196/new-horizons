/* Part of VCMI engine; GNU General Public License v2.0 or later. */
#include "StdInc.h"
#include "CGameInfoCallback.h"
#include "../battle/BattleInfo.h"
#include "../IGameSettings.h"
#include "../mapping/CMap.h"
#include "../mapObjects/CGTownInstance.h"
#include "../gameState/CGameState.h"
#include "../networkPacks/PacksForLobby.h"

ObjectInstanceID CGameInfoCallback::getGovernorJurisdictionTown(const int3 & tile) const
{
	const auto * map = getMapConstPtr();
	if(!map || !map->isInTheMap(tile) || !isVisible(tile))
		return ObjectInstanceID::NONE;
	const auto townId = map->governorJurisdictionTown(tile);
	const auto * town = dynamic_cast<const CGTownInstance *>(map->getObject(townId));
	// Enemy administration, including the identity of a hidden rival town, is private.
	if(getPlayerID() && (!town || town->getOwner() != *getPlayerID()))
		return ObjectInstanceID::NONE;
	return townId;
}

ObjectInstanceID CGameInfoCallback::getGovernorJurisdictionObject(ObjectInstanceID objectId) const
{
	const auto * object = getObj(objectId, false);
	return object ? getGovernorJurisdictionTown(object->visitablePos()) : ObjectInstanceID::NONE;
}

std::vector<int3> CGameInfoCallback::getGovernorJurisdictionTiles(ObjectInstanceID townId) const
{
	const auto * map = getMapConstPtr();
	const auto * town = map ? dynamic_cast<const CGTownInstance *>(map->getObject(townId)) : nullptr;
	if(!town || (getPlayerID() && town->getOwner() != *getPlayerID()))
		return {};
	auto tiles = map->governorJurisdictionTiles(townId);
	std::erase_if(tiles, [this](const int3 & tile) { return !isVisible(tile); });
	return tiles;
}

int CGameInfoCallback::getGovernorJurisdictionExpansion(ObjectInstanceID townId) const
{
	const auto * map = getMapConstPtr();
	const auto * town = map ? dynamic_cast<const CGTownInstance *>(map->getObject(townId)) : nullptr;
	if(!town || (getPlayerID() && town->getOwner() != *getPlayerID()))
		return -1;
	return map->governorJurisdictionExpansion(townId);
}

bool CGameInfoCallback::canGovernorJurisdictionClaimNext(ObjectInstanceID townId, ObjectInstanceID objectId) const
{
	const auto * map = getMapConstPtr();
	const auto * town = map ? dynamic_cast<const CGTownInstance *>(map->getObject(townId)) : nullptr;
	const auto * target = getObj(objectId, false);
	if(!town || !target || !isVisible(target))
		return false;
	if(getPlayerID() && (town->getOwner() != *getPlayerID() || target->getOwner() != *getPlayerID()))
		return false;
	return map->canGovernorJurisdictionClaimNext(townId, target->visitablePos());
}

void CGameState::validateGovernorJurisdictionSerialization(bool supported) const
{
	governorInterregnum.validateSerialization(supported);
	if(map)
	{
		map->validateGovernorJurisdictionSerialization(supported);
		map->validateGovernorAdministrationSerialization(supported, &getMagicRules());
	}
	if(!governorInterregnum.empty() && (!map || !getSettings().getBoolean(EGameSettings::TOWNS_GOVERNORS)))
		throw std::runtime_error("Governor interregnum requires enabled Governors");
	for(const auto & battle : currentBattles)
		battle->si.validateSerialization(supported);
}

void CGameState::validateGovernorFoundrySerialization(bool supported) const
{
	if(map)
		map->validateGovernorFoundrySerialization(supported);
}

void LobbyStartGame::validateGovernorJurisdictionSerialization(bool supported, bool tracksSupported, bool terrainProvisioningSupported) const
{
	if(initializedGameState)
	{
		initializedGameState->validateGovernorJurisdictionSerialization(supported);
		initializedGameState->validateGovernorProjectTracksSerialization(tracksSupported);
		initializedGameState->validateGovernorFoundrySerialization(terrainProvisioningSupported);
	}
}
