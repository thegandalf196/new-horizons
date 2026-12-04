/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GovernorFactionFocus.h"
#include "GovernorFactionProjects.h"
#include "GovernorResearch.h"
#include "CGTownInstance.h"
#include "../callback/IGameInfoCallback.h"
#include "../gameState/CGameState.h"
#include "../mapping/CMap.h"
#include "../spells/NewHorizonsMagic.h"

namespace newHorizonsGovernors
{
namespace
{
std::optional<SpellSchool> focusedSchool(ProjectFocus focus)
{
	switch(focus)
	{
		case ProjectFocus::LIGHT: return SpellSchool(SpellSchool::decode("new-horizons:light"));
		case ProjectFocus::NATURE: return SpellSchool(SpellSchool::decode("new-horizons:nature"));
		case ProjectFocus::SORCERY: return SpellSchool(SpellSchool::decode("new-horizons:sorcery"));
		case ProjectFocus::HAVOC: return SpellSchool(SpellSchool::decode("new-horizons:havoc"));
		case ProjectFocus::SHADOW: return SpellSchool(SpellSchool::decode("new-horizons:shadow"));
		case ProjectFocus::CHAOS: return SpellSchool(SpellSchool::decode("new-horizons:chaos"));
		default: return std::nullopt;
	}
}
}

std::vector<ProjectFocus> factionProjectFocusChoices(const CGTownInstance & town, ProjectType type, int rank)
{
	if(rank < 3)
		return {ProjectFocus::NONE};
	if(type == ProjectType::MYSTIC_POND || type == ProjectType::CHANGE_POND_FOCUS)
		return {ProjectFocus::NONE, ProjectFocus::MERCURY, ProjectFocus::SULFUR, ProjectFocus::CRYSTAL, ProjectFocus::GEMS};
	if(type == ProjectType::LIBRARY_OBSERVATORY || type == ProjectType::CHANGE_LIBRARY_FOCUS)
	{
		std::vector<ProjectFocus> result{ProjectFocus::NONE};
		const auto eligible = candidates(town);
		const auto saved = town.cb->gameState().getMap().governorProjectFocus(ProjectType::LIBRARY_OBSERVATORY, town.id);
		for(const auto focus : {ProjectFocus::LIGHT, ProjectFocus::NATURE, ProjectFocus::SORCERY,
			ProjectFocus::HAVOC, ProjectFocus::SHADOW, ProjectFocus::CHAOS})
		{
			const auto school = focusedSchool(focus);
			if(focus == saved || std::ranges::any_of(eligible, [&town, school](SpellID spell)
			{
				return school && vstd::contains(newHorizonsMagic::spellSchools(town.cb->getMagicRules(), spell), *school);
			}))
				result.push_back(focus);
		}
		return result;
	}
	return {ProjectFocus::NONE};
}

bool validFactionProjectFocus(const CGTownInstance & town, ProjectType type, int rank, ProjectFocus focus)
{
	return vstd::contains(factionProjectFocusChoices(town, type, rank), focus);
}

GameResID factionMysticPondDirectedResource(const CGTownInstance & town)
{
	if(!factionProjectBuildingPresent(town, ProjectType::MYSTIC_POND) || !canWorkOnProject(town)
		|| currentLevel(town, ProjectType::MYSTIC_POND) < 3)
		return GameResID::NONE;
	const auto focus = town.cb->gameState().getMap().governorProjectFocus(ProjectType::MYSTIC_POND, town.id);
	switch(focus)
	{
		case ProjectFocus::MERCURY: return GameResID::MERCURY;
		case ProjectFocus::SULFUR: return GameResID::SULFUR;
		case ProjectFocus::CRYSTAL: return GameResID::CRYSTAL;
		case ProjectFocus::GEMS: return GameResID::GEMS;
		default: return GameResID::NONE;
	}
}

int factionFocusedResearchWorkBonusPercent(const CGTownInstance & town, SpellID spell)
{
	if(!spell.hasValue() || !factionProjectBuildingPresent(town, ProjectType::LIBRARY_OBSERVATORY)
		|| !canWorkOnProject(town) || currentLevel(town, ProjectType::LIBRARY_OBSERVATORY) < 3)
		return 0;
	const auto focus = town.cb->gameState().getMap().governorProjectFocus(ProjectType::LIBRARY_OBSERVATORY, town.id);
	const auto school = focusedSchool(focus);
	return school && vstd::contains(newHorizonsMagic::spellSchools(town.cb->getMagicRules(), spell), *school) ? 10 : 0;
}

std::string factionProjectFocusDescription(ProjectType type, ProjectFocus focus)
{
	const bool pond = type == ProjectType::MYSTIC_POND || type == ProjectType::CHANGE_POND_FOCUS;
	if(focus == ProjectFocus::NONE)
		return pond ? " All weekly draws remain random." : " Research supports every eligible school at the ordinary program rate.";
	std::string name;
	switch(focus)
	{
		case ProjectFocus::MERCURY: name = "Mercury"; break;
		case ProjectFocus::SULFUR: name = "Sulfur"; break;
		case ProjectFocus::CRYSTAL: name = "Crystal"; break;
		case ProjectFocus::GEMS: name = "Gems"; break;
		case ProjectFocus::LIGHT: name = "Light"; break;
		case ProjectFocus::NATURE: name = "Nature"; break;
		case ProjectFocus::SORCERY: name = "Sorcery"; break;
		case ProjectFocus::HAVOC: name = "Havoc"; break;
		case ProjectFocus::SHADOW: name = "Shadow"; break;
		case ProjectFocus::CHAOS: name = "Chaos"; break;
		case ProjectFocus::NONE: break;
	}
	return pond ? " The first weekly draw always yields 1 " + name + ". Remaining draws stay random."
		: " Researching a " + name + " spell gains another 10% of baseline work per eligible dawn.";
}
}
