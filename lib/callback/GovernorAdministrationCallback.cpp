/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CCallback.h"
#include "CGameInfoCallback.h"
#include "../gameState/CGameState.h"
#include "../IGameSettings.h"
#include "../mapObjects/CGTownInstance.h"
#include "../mapObjects/GovernorProjectState.h"
#include "../mapping/CMap.h"
#include "../networkPacks/GovernorProjectPacks.h"

bool IGameInfoCallback::areGovernorsEnabled() const
{
	return getSettings().getBoolean(EGameSettings::TOWNS_GOVERNORS);
}

newHorizonsGovernors::ProjectState IGameInfoCallback::getGovernorProject(ObjectInstanceID town) const
{
	return {};
}

newHorizonsGovernors::ProjectState CGameInfoCallback::getGovernorProject(ObjectInstanceID townId) const
{
	const auto * town = getTown(townId);
	const auto player = getPlayerID();
	if(town && (!player || *player == town->getOwner()))
		return gameState().getMap().governorProject(townId);
	return {};
}

int CGameInfoCallback::getGovernorDevelopmentLevel(ObjectInstanceID target) const
{
	return getObj(target, false) ? gameState().getMap().governorDevelopmentLevel(target) : 0;
}

int CGameInfoCallback::getGovernorProjectRank(newHorizonsGovernors::ProjectType type, ObjectInstanceID target) const
{
	const auto * object = getObj(target, false);
	const auto player = getPlayerID();
	return object && (!player || object->getOwner() == *player) ? gameState().getMap().governorProjectRank(type, target) : 0;
}

int CGameInfoCallback::getGovernorLastServiceDay(ObjectInstanceID townId) const
{
	const auto * town = getTown(townId);
	const auto player = getPlayerID();
	return town && (!player || *player == town->getOwner()) ? gameState().getMap().governorLastServiceDay(townId) : 0;
}

int CCallback::commissionGovernorProject(ObjectInstanceID town, newHorizonsGovernors::ProjectType type,
	ObjectInstanceID target, SpellID spell, const std::vector<int3> & targetTiles, newHorizonsGovernors::ProjectFocus focus)
{
	using newHorizonsGovernors::ProjectType;
	const auto player = getPlayerID();
	if(!player || !town.hasValue() || !target.hasValue() || type <= ProjectType::NONE || type > ProjectType::LAST
		|| newHorizonsGovernors::spellProjectType(type) != spell.hasValue())
		return -1;

	CommissionGovernorProject pack;
	pack.player = *player;
	pack.town = town;
	pack.type = type;
	pack.target = target;
	pack.spell = spell;
	pack.targetTiles = targetTiles;
	pack.focus = focus;
	return sendRequest(pack);
}
