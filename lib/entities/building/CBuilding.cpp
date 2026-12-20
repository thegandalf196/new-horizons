/*
 * CBuilding.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "CBuilding.h"

#include "../../GameLibrary.h"
#include "../../json/JsonNode.h"
#include "../../mapObjects/TownDevelopment.h"
#include "../../texts/CGeneralTextHandler.h"
#include "../faction/CFaction.h"
#include "../faction/CTown.h"

const std::map<std::string, CBuilding::EBuildMode> CBuilding::MODES =
	{
		{ "normal", CBuilding::BUILD_NORMAL },
		{ "auto", CBuilding::BUILD_AUTO },
		{ "special", CBuilding::BUILD_SPECIAL },
		{ "grail", CBuilding::BUILD_GRAIL }
};

void CBuilding::loadConstructionData(const JsonNode & source)
{
	mode = bid == BuildingID::GRAIL
		? BUILD_GRAIL
		: vstd::find_or(MODES, source["mode"].String(), BUILD_NORMAL);

	developmentPoints = mode == BUILD_NORMAL ? 1 : 0;
	const auto & authoredPoints = source["developmentPoints"];
	if(authoredPoints.getType() == JsonNode::JsonType::DATA_INTEGER
		&& authoredPoints.Integer() >= 0 && authoredPoints.Integer() <= 1000)
		developmentPoints = static_cast<int>(authoredPoints.Integer());
	else if(!authoredPoints.isNull())
		logMod->warn("Town building '%s' has invalid development points. Using the default.", getJsonKey());

	const auto & level = source["requiredTownLevel"];
	if(level.getType() == JsonNode::JsonType::DATA_INTEGER
		&& level.Integer() >= 1 && level.Integer() <= newHorizonsTowns::MAX_DEVELOPMENT_LEVEL)
		requiredTownLevel = static_cast<int>(level.Integer());
	else if(!level.isNull())
		logMod->warn("Town building '%s' has an invalid required town level. Using the default.", getJsonKey());

	resources.resolveFromJson(source["cost"]);

	// Resource Silos without authored production use their pre-1.6 yields.
	const auto & production = source["produce"];
	const bool producesResources = std::ranges::any_of(production.Struct(),
		[](const auto & resource) { return resource.second.Integer() != 0; });
	if(producesResources)
		produce.resolveFromJson(production);
	else if(bid == BuildingID::RESOURCE_SILO)
	{
		logGlobal->warn("Resource silo in town '%s' does not produce any resources!", town->faction->getJsonKey());
		switch (town->primaryRes.toEnum())
		{
			case EGameResID::GOLD:
				produce[town->primaryRes] = 500;
				break;
			case EGameResID::WOOD_AND_ORE:
				produce[EGameResID::WOOD] = 1;
				produce[EGameResID::ORE] = 1;
				break;
			default:
				produce[town->primaryRes] = 1;
				break;
		}
	}
}

BuildingTypeUniqueID CBuilding::getUniqueTypeID() const
{
	return BuildingTypeUniqueID(town->faction->getId(), bid);
}

std::string CBuilding::getJsonKey() const
{
	return modScope + ':' + identifier;
}

std::string CBuilding::getNameTranslated() const
{
	return LIBRARY->generaltexth->translate(getNameTextID());
}

std::string CBuilding::getDescriptionTranslated() const
{
	return LIBRARY->generaltexth->translate(getDescriptionTextID());
}

std::string CBuilding::getBaseTextID() const
{
	return TextIdentifier("building", modScope, town->faction->identifier, identifier).get();
}

std::string CBuilding::getNameTextID() const
{
	return TextIdentifier(getBaseTextID(), "name").get();
}

std::string CBuilding::getDescriptionTextID() const
{
	return TextIdentifier(getBaseTextID(), "description").get();
}

BuildingID CBuilding::getBase() const
{
	const CBuilding * build = this;
	while (build->upgrade != BuildingID::NONE)
	{
		build = build->town->buildings.at(build->upgrade).get();
	}

	return build->bid;
}

si32 CBuilding::getDistance(const BuildingID & buildID) const
{
	const CBuilding * build = town->buildings.at(buildID).get();
	int distance = 0;
	while (build->upgrade != BuildingID::NONE && build != this)
	{
		build = build->town->buildings.at(build->upgrade).get();
		distance++;
	}
	if (build == this)
		return distance;
	return -1;
}

void CBuilding::addNewBonus(const std::shared_ptr<Bonus> & b, BonusList & bonusList) const
{
	bonusList.push_back(b);
}
