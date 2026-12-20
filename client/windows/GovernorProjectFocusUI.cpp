/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GovernorProjectUI.h"
#include "GUIClasses.h"
#include "InfoWindows.h"
#include "../CPlayerInterface.h"
#include "../GameEngine.h"
#include "../GameInstance.h"
#include "../gui/WindowHandler.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/gameState/CGameState.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/GovernorProjects.h"
#include "../../lib/mapping/CMap.h"

namespace governorProjectUI
{
std::string projectFocusText(newHorizonsGovernors::ProjectFocus focus)
{
	using newHorizonsGovernors::ProjectFocus;
	switch(focus)
	{
		case ProjectFocus::NONE: return "Automatic";
		case ProjectFocus::MERCURY: return "Mercury";
		case ProjectFocus::SULFUR: return "Sulfur";
		case ProjectFocus::CRYSTAL: return "Crystal";
		case ProjectFocus::GEMS: return "Gems";
		case ProjectFocus::LIGHT: return "Light";
		case ProjectFocus::NATURE: return "Nature";
		case ProjectFocus::SORCERY: return "Sorcery";
		case ProjectFocus::HAVOC: return "Havoc";
		case ProjectFocus::SHADOW: return "Shadow";
		case ProjectFocus::CHAOS: return "Chaos";
	}
	return {};
}

void chooseProjectFocus(ObjectInstanceID townId, const newHorizonsGovernors::ProjectState & project,
	const std::vector<newHorizonsGovernors::ProjectFocus> & choices,
	std::function<void(const newHorizonsGovernors::ProjectState &)> confirm)
{
	using newHorizonsGovernors::ProjectType;
	const auto callback = GAME->interface()->cb;
	const auto * town = callback->getTown(townId);
	if(!town || town->getOwner() != GAME->interface()->playerID || !GAME->interface()->makingTurn)
		return;
	const auto type = project.type == ProjectType::CHANGE_POND_FOCUS ? ProjectType::MYSTIC_POND
		: project.type == ProjectType::CHANGE_LIBRARY_FOCUS ? ProjectType::LIBRARY_OBSERVATORY : project.type;
	const auto current = static_cast<const IGameInfoCallback &>(*callback).gameState()
		.getMap().governorProjectFocus(type, townId);
	std::vector<std::string> labels;
	size_t initialSelection = 0;
	for(const auto focus : choices)
	{
		if(focus == current)
			initialSelection = labels.size();
		labels.push_back(projectFocusText(focus));
	}
	if(labels.empty())
		return;
	auto select = [project, choices, confirm](int index)
	{
		if(index < 0 || static_cast<size_t>(index) >= choices.size())
			return;
		auto focused = project;
		focused.focus = choices[index];
		confirm(focused);
	};
	auto window = std::make_shared<CObjectListWindow>(labels, nullptr, "Program Focus",
		"Right-click for the chosen effect.", std::move(select), initialSelection);
	window->onPopup = [townId, project, choices](int index)
	{
		if(index < 0 || static_cast<size_t>(index) >= choices.size())
			return;
		const auto * town = GAME->interface()->cb->getTown(townId);
		if(!town || town->getOwner() != GAME->interface()->playerID)
			return;
		const auto focus = choices[index];
		const auto quote = newHorizonsGovernors::projectQuote(*town, project.type,
			project.target, project.spell, project.targetTiles, focus);
		if(quote)
			CRClickPopup::createAndPush(projectFocusText(focus) + "\n\n" + quote->effectDescription
				+ "\n\nCost " + costText(quote->cost) + ". Work " + workText(quote->requiredWork) + ".");
	};
	ENGINE->windows().pushWindow(window);
}
}
