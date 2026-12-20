/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleInfo.h"
#include "BattleProxy.h"
#include "../mapObjects/CGTownInstance.h"

EWallState BattleInfo::getWallState(EWallPart partOfWall) const
{
	if(si.canonicalStructuralHP)
		if(const auto it = si.structuralHP.find(partOfWall); it != si.structuralHP.end())
		{
			if(it->second == getWallStructuralMaximumHP(partOfWall))
				return si.wallState.at(partOfWall); // preserve full-strength REINFORCED visuals
			return SiegeInfo::stateFromStructuralHP(it->second, getWallStructuralMaximumHP(partOfWall));
		}
	return si.wallState.at(partOfWall);
}

int32_t BattleInfo::getWallStructuralHP(EWallPart partOfWall) const
{
	if(!si.canonicalStructuralHP)
		return 0;
	if(const auto it = si.structuralHP.find(partOfWall); it != si.structuralHP.end())
		return it->second;
	return 0;
}

int32_t BattleInfo::getWallStructuralMaximumHP(EWallPart partOfWall) const
{
	if(!si.canonicalStructuralHP || si.wallState.at(partOfWall) == EWallState::NONE)
		return 0;
	return si.structuralMaximum(partOfWall);
}

void BattleInfo::setWallState(EWallPart partOfWall, EWallState state)
{
	si.wallState[partOfWall] = state;
	if(si.canonicalStructuralHP && state == EWallState::DESTROYED)
		si.structuralHP[partOfWall] = 0;
}

void BattleInfo::setWallStructuralHP(EWallPart partOfWall, int32_t hp)
{
	if(!si.canonicalStructuralHP)
		return;
	si.structuralHP[partOfWall] = std::clamp(hp, 0, getWallStructuralMaximumHP(partOfWall));
	si.wallState[partOfWall] = SiegeInfo::stateFromStructuralHP(si.structuralHP[partOfWall], getWallStructuralMaximumHP(partOfWall));
}


int32_t CBattleInfoEssentials::getWallStructuralHP(EWallPart partOfWall) const
{
	if(!getBattle())
		return 0;
	if(battleGetFortifications().wallsHealth == 0)
		return 0;

	return getBattle()->getWallStructuralHP(partOfWall);
}

int32_t CBattleInfoEssentials::getWallStructuralMaximumHP(EWallPart partOfWall) const
{
	if(!getBattle())
		return 0;
	return getBattle()->getWallStructuralMaximumHP(partOfWall);
}

int32_t BattleProxy::getWallStructuralHP(EWallPart partOfWall) const
{
	return subject->getWallStructuralHP(partOfWall);
}

int32_t BattleProxy::getWallStructuralMaximumHP(EWallPart partOfWall) const
{
	return subject->getWallStructuralMaximumHP(partOfWall);
}
