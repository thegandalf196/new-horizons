/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "TownDevelopment.h"
#include "CGTownInstance.h"
#include "../IGameSettings.h"
#include "../callback/IGameInfoCallback.h"
#include "../entities/building/CBuilding.h"
#include "../entities/faction/CTown.h"
#include "../json/JsonNode.h"

namespace newHorizonsTowns
{
int developmentLevel(const CGTownInstance & town)
{
	const auto * factionTown = town.getTown();
	if(!factionTown)
		return 1;

	int64_t built = 0;
	int64_t possible = 0;
	for(const auto & [id, building] : factionTown->buildings)
	{
		if(!building)
			continue;
		const auto points = building->developmentPoints;
		possible += points;
		if(points > 0 && town.hasBuilt(id))
			built += points;
	}
	if(possible == 0)
		return 1;
	return 1 + static_cast<int>(built * (MAX_DEVELOPMENT_LEVEL - 1) / possible);
}

int requiredConstructionLevel(const CGTownInstance & town, const CBuilding & building)
{
	// Town Levels belong to the Governors package: with Governors off, construction follows classic prerequisites.
	return town.cb->areGovernorsEnabled() && town.cb->getSettings().getBoolean(EGameSettings::TOWNS_DEVELOPMENT_PREREQUISITES)
		? building.requiredTownLevel : 1;
}

bool meetsConstructionLevel(const CGTownInstance & town, const CBuilding & building)
{
	const int required = requiredConstructionLevel(town, building);
	return required <= 1 || developmentLevel(town) >= required;
}

void validateTownConstructionOverrides(const JsonNode & input, bool supported)
{
	const auto & towns = input["towns"];
	if(!towns.isStruct() || !towns.Struct().contains("developmentPrerequisites"))
		return;
	const auto & enabled = towns["developmentPrerequisites"];
	if(!enabled.isBool() || (!supported && enabled.Bool()))
		throw std::runtime_error("Town construction prerequisites require a boolean capture and save format 1186");
}
}
