/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CMap.h"
#include "../GameLibrary.h"
#include "../IGameSettings.h"
#include "../mapObjects/CGTownInstance.h"
#include "../mapObjects/MiscObjects.h"
#include "../spells/CSpellHandler.h"
#include "GovernorRules.h"
#include "../gameState/CGameState.h"
#include "../mapObjects/GovernorProjectRanks.h"
#include "../mapObjects/GovernorFoundry.h"

#include "../spells/NewHorizonsMagic.h"

const newHorizonsGovernors::ProjectState & CMap::governorProject(ObjectInstanceID town) const
{
	static const newHorizonsGovernors::ProjectState none;
	const auto found = governorAdministration.projects.find(town);
	return found == governorAdministration.projects.end() ? none : found->second;
}

int CMap::governorDevelopmentLevel(ObjectInstanceID target) const
{
	const auto found = governorAdministration.developmentLevels.find(target);
	return found == governorAdministration.developmentLevels.end() ? 0 : found->second;
}

int CMap::governorProjectRank(newHorizonsGovernors::ProjectType type, ObjectInstanceID target) const
{
	const auto found = governorAdministration.trackRanks.find({type, target});
	return found == governorAdministration.trackRanks.end() ? 0 : found->second;
}

void CMap::storeGovernorProjectRank(newHorizonsGovernors::ProjectType type, ObjectInstanceID target, int rank)
{
	const newHorizonsGovernors::ProjectTrackKey key{type, target};
	if(rank == 0)
		governorAdministration.trackRanks.erase(key);
	else
		governorAdministration.trackRanks.insert_or_assign(key, rank);
}

newHorizonsGovernors::ProjectFocus CMap::governorProjectFocus(newHorizonsGovernors::ProjectType type, ObjectInstanceID target) const
{
	const auto found = governorAdministration.trackFocus.find({type, target});
	return found == governorAdministration.trackFocus.end() ? newHorizonsGovernors::ProjectFocus::NONE : found->second;
}

void CMap::storeGovernorProjectFocus(newHorizonsGovernors::ProjectType type, ObjectInstanceID target, newHorizonsGovernors::ProjectFocus focus)
{
	const newHorizonsGovernors::ProjectTrackKey key{type, target};
	if(focus == newHorizonsGovernors::ProjectFocus::NONE)
		governorAdministration.trackFocus.erase(key);
	else
		governorAdministration.trackFocus.insert_or_assign(key, focus);
}

int CMap::governorLastServiceDay(ObjectInstanceID town) const
{
	const auto found = governorAdministration.lastServiceDays.find(town);
	return found == governorAdministration.lastServiceDays.end() ? 0 : found->second;
}

void CMap::storeGovernorProject(ObjectInstanceID town, const newHorizonsGovernors::ProjectState & project)
{
	if(project.empty())
		governorAdministration.projects.erase(town);
	else
		governorAdministration.projects.insert_or_assign(town, project);
}

void CMap::storeGovernorDevelopment(ObjectInstanceID target, int level)
{
	governorAdministration.developmentLevels.insert_or_assign(target, level);
}

void CMap::storeGovernorServiceDay(ObjectInstanceID town, int day)
{
	governorAdministration.lastServiceDays.insert_or_assign(town, day);
}

int CMap::governorFoundryStoresUsed(ObjectInstanceID town, int week) const
{
	const auto found = governorAdministration.foundryWeeklyUses.find(town);
	return found != governorAdministration.foundryWeeklyUses.end() && found->second.week == week ? found->second.stores : 0;
}

void CMap::spendGovernorFoundryStores(ObjectInstanceID town, int week, int stores)
{
	const auto found = governorAdministration.foundryWeeklyUses.find(town);
	if(!town.hasValue() || week < 0 || stores < 1 || stores > 5
		|| (found != governorAdministration.foundryWeeklyUses.end() && found->second.week > week))
		throw std::runtime_error("Invalid Foundry use");
	const int total = governorFoundryStoresUsed(town, week) + stores;
	if(total > 5)
		throw std::runtime_error("Foundry weekly use exceeds the maximum rank");
	governorAdministration.foundryWeeklyUses.insert_or_assign(town, newHorizonsGovernors::FoundryWeeklyUse{week, total});
}

void CMap::removeGovernorFoundry(ObjectInstanceID town)
{
	governorAdministration.foundryWeeklyUses.erase(town);
	governorAdministration.trackRanks.erase({newHorizonsGovernors::ProjectType::FOUNDRY, town});
	// A removed town also drops its expansion ranks and weekly receipts, which name it.
	std::erase_if(governorAdministration.weeklyAllowances, [town](const auto & entry) { return entry.first.target == town; });
	std::erase_if(governorAdministration.trackRanks, [town](const auto & entry)
	{
		return entry.first.target == town && newHorizonsGovernors::requiresProjectExpansionFormat(entry.first.type);
	});
}

void CMap::cancelGovernorProjectsForLostObject(ObjectInstanceID id)
{
	governorAdministration.projects.erase(id);
	const auto * target = getObject(id);
	if(!target)
		return;
	const auto town = governorJurisdictionTown(target->visitablePos());
	const auto project = governorAdministration.projects.find(town);
	if(project != governorAdministration.projects.end() && project->second.target == id)
		governorAdministration.projects.erase(project);
}

namespace
{
using namespace newHorizonsGovernors;

bool validStoredFocus(ProjectType type, int rank, ProjectFocus focus)
{
	if(focus == ProjectFocus::NONE)
		return true;
	if(rank < 3)
		return false;
	if(type == ProjectType::MYSTIC_POND)
		return focus >= ProjectFocus::MERCURY && focus <= ProjectFocus::GEMS;
	if(type == ProjectType::LIBRARY_OBSERVATORY)
		return focus >= ProjectFocus::LIGHT && focus <= ProjectFocus::CHAOS;
	return false;
}

bool validStoredLandOrder(const CMap & map, const CGTownInstance & town, const ProjectState & project)
{
	const auto program = project.type == ProjectType::SALT_THE_EARTH
		? ProjectType::SALTING_PROGRAM : ProjectType::RECLAMATION_PROGRAM;
	return project.target == town.id && !project.targetTiles.empty()
		&& project.targetLevel == map.governorProjectRank(program, town.id)
		&& std::ranges::all_of(project.targetTiles, [&](const int3 & tile)
		{
			return map.isInTheMap(tile) && map.governorJurisdictionTown(tile) == town.id;
		});
}

bool validProjectTarget(const CMap & map, const CGTownInstance & town, const CGObjectInstance & target,
	const ProjectState & project, const JsonNode * capturedMagic)
{
	const bool townTarget = target.id == town.id;
	switch(project.type)
	{
		case ProjectType::JURISDICTION:
			return townTarget && project.targetLevel == map.governorJurisdictionExpansion(town.id) + 1
				&& map.canExpandGovernorJurisdiction(town.id);
		case ProjectType::FORTIFICATIONS:
			return townTarget && town.hasFort() && project.targetLevel <= (map.getSettings().getValue(EGameSettings::TOWNS_GOVERNOR_RULES)["projectTrackVersion"].isNull() ? 2 : 4)
				&& project.targetLevel == map.governorDevelopmentLevel(town.id) + 1;
		case ProjectType::MINE_GUARDS:
		{
			const auto * mine = dynamic_cast<const CGMine *>(&target);
			return mine && !mine->isAbandoned() && project.targetLevel == 5
				&& map.governorJurisdictionTown(target.visitablePos()) == town.id;
		}
		case ProjectType::MINE:
		case ProjectType::DWELLING:
		{
			const bool validType = project.type == ProjectType::MINE ? dynamic_cast<const CGMine *>(&target) != nullptr
				: dynamic_cast<const CGDwelling *>(&target) != nullptr && !dynamic_cast<const CGTownInstance *>(&target);
			return validType && map.governorJurisdictionTown(target.visitablePos()) == town.id
				&& project.targetLevel <= (map.getSettings().getValue(EGameSettings::TOWNS_GOVERNOR_RULES)["projectTrackVersion"].isNull() ? 2 : 4) && project.targetLevel == map.governorDevelopmentLevel(target.id) + 1;
		}
		case ProjectType::SPELL_RESEARCH:
		case ProjectType::SCRIPTORIUM:
		{
			if(!townTarget || project.targetLevel > town.mageGuildLevel() || project.targetLevel > GameConstants::SPELL_LEVELS
				|| project.spell.getNum() < 0 || static_cast<size_t>(project.spell.getNum()) >= LIBRARY->spellh->objects.size())
				return false;
			const auto * spell = LIBRARY->spellh->objects.at(project.spell.getNum()).get();
			return spell && !spell->isAdventure() && spell->isCommonHeroSpell()
				&& (!capturedMagic || newHorizonsMagic::spellLevel(*capturedMagic, project.spell) == project.targetLevel);
		}
		default:
			if(project.type == ProjectType::GUARD_PROGRAM)
				return dynamic_cast<const CGMine *>(&target) && map.governorJurisdictionTown(target.visitablePos()) == town.id
					&& project.targetLevel == map.governorProjectRank(project.type, target.id) + 1;
			if(project.type == ProjectType::CHANGE_POND_FOCUS || project.type == ProjectType::CHANGE_LIBRARY_FOCUS)
			{
				const auto base = project.type == ProjectType::CHANGE_POND_FOCUS ? ProjectType::MYSTIC_POND : ProjectType::LIBRARY_OBSERVATORY;
				return townTarget && project.targetLevel == map.governorProjectRank(base, town.id)
					&& validStoredFocus(base, project.targetLevel, project.focus);
			}
			if(project.type == ProjectType::SALT_THE_EARTH || project.type == ProjectType::LAND_RECLAMATION)
				return validStoredLandOrder(map, town, project);
			return townTarget && independentProjectTrack(project.type)
				&& project.targetLevel == map.governorProjectRank(project.type, town.id) + 1
				&& validStoredFocus(project.type, project.targetLevel, project.focus);
	}
	return false;
}
}

void CMap::validateGovernorAdministrationSerialization(bool supported, const JsonNode * capturedMagic) const
{
	if(governorAdministration.empty())
		return;
	if(getSettings().getValue(EGameSettings::TOWNS_GOVERNOR_RULES)["projectTrackVersion"].isNull()
		&& (!governorAdministration.trackRanks.empty() || !governorAdministration.trackFocus.empty() || !governorAdministration.saltedGround.empty()))
		throw std::runtime_error("Governor tracks require their captured rule policy");
	if(!supported || !getSettings().getBoolean(EGameSettings::TOWNS_GOVERNORS))
		throw std::runtime_error("Governor project state requires the Governors save format and rules");
	for(const auto & [town, project] : governorAdministration.projects)
	{
		project.validate();
		if(project.requiresProjectTracksFormat() && getSettings().getValue(EGameSettings::TOWNS_GOVERNOR_RULES)["projectTrackVersion"].isNull())
			throw std::runtime_error("Governor project requires its captured track policy");
		const auto * office = dynamic_cast<const CGTownInstance *>(getObject(town));
		const auto * target = getObject(project.target);
		if(project.empty() || !office || !target || office->getOwner() != project.owner
			|| target->getOwner() != project.owner || !validProjectTarget(*this, *office, *target, project, capturedMagic))
			throw std::runtime_error("Governor project references an invalid or unowned target");
	}
	for(const auto & [target, level] : governorAdministration.developmentLevels)
		if(target.getNum() < 0 || !getObject(target) || level < 1 || level > (getSettings().getValue(EGameSettings::TOWNS_GOVERNOR_RULES)["projectTrackVersion"].isNull() ? 2 : 4))
			throw std::runtime_error("Invalid Governor development level");
	for(const auto & [key, rank] : governorAdministration.trackRanks)
		if(!independentProjectTrack(key.type) || rank < 1 || rank > 5 || !getObject(key.target)
			|| (key.type == ProjectType::GUARD_PROGRAM ? !dynamic_cast<const CGMine *>(getObject(key.target))
				: !dynamic_cast<const CGTownInstance *>(getObject(key.target))))
			throw std::runtime_error("Invalid Governor project rank");
	for(const auto & [key, focus] : governorAdministration.trackFocus)
	{
		const auto * town = dynamic_cast<const CGTownInstance *>(getObject(key.target));
		if(!town || !validStoredFocus(key.type, governorProjectRank(key.type, key.target), focus))
			throw std::runtime_error("Invalid Governor project focus");
	}
	for(const auto & [tile, town] : governorAdministration.saltedGround)
		if(!isInTheMap(tile) || !dynamic_cast<const CGTownInstance *>(getObject(town)) || governorJurisdictionTown(tile) != town)
			throw std::runtime_error("Invalid salted Governor tile");
	for(const auto & [town, day] : governorAdministration.lastServiceDays)
		if(town.getNum() < 0 || day <= 0)
			throw std::runtime_error("Invalid Governor dawn receipt");

	// The full world supplies its captured magic after binding the map.
	if(capturedMagic && cb && (!governorAdministration.foundryWeeklyUses.empty() || !governorAdministration.weeklyAllowances.empty()))
	{
		const int currentWeek = newHorizonsGovernors::foundryWeek(cb->getCalendar());
		for(const auto & [town, receipt] : governorAdministration.foundryWeeklyUses)
			if(receipt.week > currentWeek)
				throw std::runtime_error("Foundry receipt is dated after the current week");
		for(const auto & [key, receipt] : governorAdministration.weeklyAllowances)
			if(receipt.week > currentWeek)
				throw std::runtime_error("Governor weekly allowance receipt is dated after the current week");
	}
}

void CMap::validateGovernorFoundrySerialization(bool supported) const
{
	using newHorizonsGovernors::ProjectType;
	const auto & rules = getSettings().getValue(EGameSettings::TOWNS_GOVERNOR_RULES);
	governors::validateTerrainProvisioningSerialization(rules, supported);
	const bool enabled = supported && getSettings().getBoolean(EGameSettings::TOWNS_GOVERNORS)
		&& rules["terrainProvisioningVersion"].Integer() == 1 && rules["projectTrackVersion"].Integer() == 2;
	if(!enabled && (!governorAdministration.foundryWeeklyUses.empty()
		|| std::ranges::any_of(governorAdministration.projects, [](const auto & entry) { return entry.second.type == ProjectType::FOUNDRY; })
		|| std::ranges::any_of(governorAdministration.trackRanks, [](const auto & entry) { return entry.first.type == ProjectType::FOUNDRY; })))
		throw std::runtime_error("Foundry state requires its captured terrain project prototype rules");
	for(const auto & [town, receipt] : governorAdministration.foundryWeeklyUses)
		if(!dynamic_cast<const CGTownInstance *>(getObject(town)) || receipt.week < 0 || receipt.stores < 1
			|| receipt.stores > governorProjectRank(ProjectType::FOUNDRY, town))
			throw std::runtime_error("Invalid Foundry weekly use receipt");
}

void CMap::validateGovernorProjectTracksSerialization(bool supported) const
{
	governors::validateRules(getSettings().getValue(EGameSettings::TOWNS_GOVERNOR_RULES), true, supported);
	if(!supported)
	{
		if(!governorAdministration.trackRanks.empty() || !governorAdministration.trackFocus.empty() || !governorAdministration.saltedGround.empty())
			throw std::runtime_error("Cannot discard Governor project tracks");
		for(const auto & [town, project] : governorAdministration.projects)
			if(project.requiresProjectTracksFormat()) throw std::runtime_error("Cannot discard Governor project state");
		for(const auto & [target, level] : governorAdministration.developmentLevels)
			if(level > 2) throw std::runtime_error("Cannot discard Governor development ranks");
	}
}

void CGameState::validateGovernorProjectTracksSerialization(bool supported) const
{
	if(map)
		map->validateGovernorProjectTracksSerialization(supported);
}
