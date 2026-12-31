/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GovernorFactionProjects.h"
#include "CGTownInstance.h"
#include "TownBuildingInstance.h"
#include "HouseOfWisdomStock.h"
#include "GovernorFactionFocus.h"
#include "GovernorFactionPrograms.h"
#include "../callback/IGameInfoCallback.h"

#include <array>

namespace newHorizonsGovernors
{
namespace
{
struct BuildingProject
{
	ProjectType type;
	FactionID faction;
	BuildingID building;
};

const std::array buildingProjects = {
	BuildingProject{ProjectType::LIBRARY_OBSERVATORY, FactionID::TOWER, BuildingID::SPECIAL_3},
	BuildingProject{ProjectType::ARCANE_RESERVOIR, FactionID::TOWER, BuildingID::SPECIAL_4},
	BuildingProject{ProjectType::MYSTIC_POND, FactionID::RAMPART, BuildingID::SPECIAL_1},
	BuildingProject{ProjectType::DEEP_PORTAL, FactionID::DUNGEON, BuildingID::SPECIAL_3},
	BuildingProject{ProjectType::STORMCLOUDS, FactionID::INFERNO, BuildingID::SPECIAL_2},
	BuildingProject{ProjectType::VISITING_FELLOWS, FactionID::CONFLUX, BuildingID::SPECIAL_2},
	BuildingProject{ProjectType::MESS_HALL, FactionID::STRONGHOLD, BuildingID::HORDE_1},
	BuildingProject{ProjectType::CAPTAINS_QUARTERS, FactionID::FORTRESS, BuildingID::HORDE_1}
};

int activeRank(const CGTownInstance & town, ProjectType type)
{
	return factionProjectBuildingPresent(town, type) && canWorkOnProject(town)
		? std::clamp(currentLevel(town, type), 0, 5) : 0;
}

int reservoirBuffer(int rank)
{
	return 25 + 5 * rank;
}

/// Siege Spell Power that the project adds to the building's own.
int stormcloudsSpellPower(int rank)
{
	return rank >= 3 ? 1 : 0;
}
}

bool factionProjectType(ProjectType type)
{
	return type == ProjectType::CHANGE_POND_FOCUS || type == ProjectType::CHANGE_LIBRARY_FOCUS
		|| std::ranges::any_of(buildingProjects, [type](const auto & project) { return project.type == type; });
}

bool factionProjectBuildingPresent(const CGTownInstance & town, ProjectType type)
{
	if(type == ProjectType::CHANGE_POND_FOCUS)
		type = ProjectType::MYSTIC_POND;
	if(type == ProjectType::CHANGE_LIBRARY_FOCUS)
		type = ProjectType::LIBRARY_OBSERVATORY;
	return std::ranges::any_of(buildingProjects, [&town, type](const auto & project)
	{
		return project.type == type && town.getFactionID() == project.faction && town.hasBuilt(project.building);
	});
}

std::optional<ProjectQuote> factionProjectQuote(const CGTownInstance & town, ProjectType type, ProjectFocus focus)
{
	if(!factionProjectBuildingPresent(town, type))
		return std::nullopt;
	const bool retune = type == ProjectType::CHANGE_POND_FOCUS || type == ProjectType::CHANGE_LIBRARY_FOCUS;
	const auto rankType = type == ProjectType::CHANGE_POND_FOCUS ? ProjectType::MYSTIC_POND
		: type == ProjectType::CHANGE_LIBRARY_FOCUS ? ProjectType::LIBRARY_OBSERVATORY : type;
	const int rank = currentLevel(town, rankType) + (retune ? 0 : 1);
	if(rank < (retune ? 3 : 1) || rank > 5 || !validFactionProjectFocus(town, type, rank, focus))
		return std::nullopt;
	if(retune)
	{
		ProjectQuote quote;
		quote.targetLevel = rank;
		quote.requiredWork = 200 * WORK_SCALE;
		quote.cost[GameResID::GOLD] = 500;
		quote.focusChoices = factionProjectFocusChoices(town, type, rank);
		quote.effectDescription = "Change the program focus while retaining the completed rank."
			+ factionProjectFocusDescription(type, focus);
		return quote;
	}
	if(type == ProjectType::VISITING_FELLOWS)
	{
		const auto candidates = newHorizonsHouseOfWisdom::candidates(town.cb->getMagicRules(), *town.cb);
		if(std::ranges::none_of(candidates, [&town](SpellID spell)
		{
			return !vstd::contains(town.getHouseOfWisdomScrolls(), spell);
		}))
			return std::nullopt;
	}
	ProjectQuote quote;
	quote.targetLevel = rank;
	quote.focusChoices = factionProjectFocusChoices(town, type, rank);
	quote.requiredWork = WORK_SCALE * (400 + 200 * rank);
	quote.cost[GameResID::GOLD] = 1500 * rank;
	quote.cost[GameResID::WOOD] = 3 * rank;
	quote.cost[GameResID::ORE] = 3 * rank;
	if(type == ProjectType::ARCANE_RESERVOIR || type == ProjectType::LIBRARY_OBSERVATORY
		|| type == ProjectType::VISITING_FELLOWS || type == ProjectType::DEEP_PORTAL)
		quote.cost[GameResID::GEMS] = rank;
	if(type == ProjectType::STORMCLOUDS)
	{
		quote.dailyIncomeIncrease[GameResID::SULFUR] = 1;
		quote.effectDescription = "Brimstone Stormclouds: +" + std::to_string(stormcloudsSpellPower(rank))
			+ " siege Spell Power and +" + std::to_string(rank) + " Sulfur per day from this project.";
	}
	if(type == ProjectType::LIBRARY_OBSERVATORY)
		quote.effectDescription = "Library Observatory: research work bonus " + std::to_string(10 * (rank - 1))
			+ "% -> " + std::to_string(10 * rank) + "%.";
	if(type == ProjectType::MYSTIC_POND)
		quote.effectDescription = "Mystic Pond: weekly precious-resource draws " + std::to_string(1 + rank)
			+ " -> " + std::to_string(2 + rank) + ". Each draw adds one resource.";
	if(type == ProjectType::DEEP_PORTAL)
		quote.effectDescription = "Portal source selections per week " + std::to_string(rank)
			+ " -> " + std::to_string(rank + 1) + ". All recruitment uses the external dwelling's shared stock.";
	if(type == ProjectType::ARCANE_RESERVOIR)
		quote.effectDescription = "Weekly Reservoir grant " + std::to_string(reservoirBuffer(rank - 1))
			+ " -> " + std::to_string(reservoirBuffer(rank)) + " Buffer Spell Points for one visiting hero.";
	if(type == ProjectType::VISITING_FELLOWS)
		quote.effectDescription = "Commission one additional eligible scroll offer for this House of Wisdom. "
			"The scroll stays on offer until it is bought or the next monthly restock replaces the stock.";
	if(type == ProjectType::MESS_HALL)
		quote.weeklyGrowthIncrease.emplace_back(CreatureID(CreatureID::decode("core:goblin")), 1);
	if(type == ProjectType::CAPTAINS_QUARTERS)
		quote.weeklyGrowthIncrease.emplace_back(CreatureID(CreatureID::decode("core:gnoll")), 2);
	if((type == ProjectType::MYSTIC_POND || type == ProjectType::LIBRARY_OBSERVATORY) && rank >= 3)
		quote.effectDescription += factionProjectFocusDescription(type, focus);
	return quote;
}

int factionResearchWorkBonusPercent(const CGTownInstance & town, SpellID spell)
{
	return 10 * activeRank(town, ProjectType::LIBRARY_OBSERVATORY) + factionFocusedResearchWorkBonusPercent(town, spell);
}

int factionMysticPondPicks(const CGTownInstance & town)
{
	return 2 + activeRank(town, ProjectType::MYSTIC_POND);
}

int factionPortalWeeklyChoices(const CGTownInstance & town)
{
	return 1 + activeRank(town, ProjectType::DEEP_PORTAL);
}

bool canSelectFactionPortalSource(const CGTownInstance & town, int week)
{
	return week >= 0 && (town.portalLastSelectionWeek < week
		|| std::max(1, town.portalSelectionsThisWeek) < factionPortalWeeklyChoices(town));
}

int factionReservoirBuffer(const CGTownInstance & town)
{
	return reservoirBuffer(activeRank(town, ProjectType::ARCANE_RESERVOIR));
}

int factionBufferReward(const IObjectInterface * object, int ordinary)
{
	const auto * building = dynamic_cast<const TownBuildingInstance *>(object);
	if(ordinary <= 0 || !building || !building->town || building->getBuildingType() != BuildingID::SPECIAL_4
		|| building->town->getFactionID() != FactionID::TOWER)
		return ordinary;
	return factionReservoirBuffer(*building->town);
}

int factionBrimstoneSpellPowerBonus(const CGTownInstance & town)
{
	return stormcloudsSpellPower(activeRank(town, ProjectType::STORMCLOUDS));
}

int factionBrimstoneDailySulfurBonus(const CGTownInstance & town)
{
	return activeRank(town, ProjectType::STORMCLOUDS);
}

int factionCreatureGrowthBonus(const CGTownInstance & town, CreatureID creature)
{
	if(town.getFactionID() == FactionID::CONFLUX)
		return phoenixRookeryGrowth(town, creature);
	if(town.getFactionID() == FactionID::STRONGHOLD
		&& (creature == CreatureID(CreatureID::decode("core:goblin"))
			|| creature == CreatureID(CreatureID::decode("core:hobgoblin"))))
		return activeRank(town, ProjectType::MESS_HALL);
	if(town.getFactionID() == FactionID::FORTRESS
		&& (creature == CreatureID(CreatureID::decode("core:gnoll"))
			|| creature == CreatureID(CreatureID::decode("core:gnollMarauder"))))
		return 2 * activeRank(town, ProjectType::CAPTAINS_QUARTERS);
	return 0;
}
}
