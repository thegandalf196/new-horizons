/*
 * StartingResourcesPanel.cpp, part of VCMI / New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "StartingResourcesPanel.h"
#include "DifficultyCardLayout.h"
#include "LobbyDifficulty.h"

#include "../CServerHandler.h"
#include "../GameInstance.h"
#include "../widgets/Buttons.h"
#include "../widgets/MiscWidgets.h"
#include "../widgets/TextControls.h"
#include "../windows/InfoWindows.h"
#include "render/Colors.h"
#include "render/EFont.h"

#include "../../lib/StartInfo.h"

StartingResourcesPanel::StartingResourcesPanel(const Point & position, EResourceOwner owner, bool selectable)
	: owner(owner)
{
	using namespace difficultyCardLayout;
	OBJECT_CONSTRUCTION;
	setRedrawParent(true);
	pos += position;
	pos.w = WIDTH;
	pos.h = RESOURCES_HEIGHT;

	createLine(selectable);
	createHelp();
}

void StartingResourcesPanel::createLine(bool selectable)
{
	using namespace difficultyCardLayout;
	OBJECT_CONSTRUCTION;
	title = std::make_shared<CLabel>(TITLE_LEFT, LINE_CENTER, FONT_SMALL, ETextAlignment::CENTERLEFT, Colors::YELLOW,
		lobbyDifficulty::title(owner, GAME->translator()));
	stepName = std::make_shared<CLabel>(STEP_CENTER, LINE_CENTER, FONT_SMALL, ETextAlignment::CENTER, Colors::WHITE);
	stepName->setAutoRedraw(false);
	if(!selectable)
		return;

	previous = std::make_shared<CButton>(Point(PREVIOUS_LEFT, ARROW_TOP), AnimationPath::builtin("SCNRBLF.DEF"), CButton::tooltip(), [this]() { change(-1); });
	next = std::make_shared<CButton>(Point(NEXT_LEFT, ARROW_TOP), AnimationPath::builtin("SCNRBRT.DEF"), CButton::tooltip(), [this]() { change(1); });
}

void StartingResourcesPanel::createHelp()
{
	using namespace difficultyCardLayout;
	OBJECT_CONSTRUCTION;
	constexpr int betweenLeft = PREVIOUS_LEFT + ARROW_SIZE;
	for(const auto & area : {Rect(0, 0, PREVIOUS_LEFT, RESOURCES_HEIGHT), Rect(betweenLeft, 0, NEXT_LEFT - betweenLeft, RESOURCES_HEIGHT)})
		helpAreas.push_back(std::make_shared<LRClickableArea>(area, nullptr, [this]()
		{
			CRClickPopup::createAndPush(lobbyDifficulty::help(owner, shown, GAME->translator()));
		}));
}

void StartingResourcesPanel::change(int direction)
{
	const auto & start = *GAME->server().si;
	// The steps are numbered from the richest to the poorest.
	const int step = static_cast<int>(owner == EResourceOwner::HUMAN ? start.startingResources : start.computerStartingResources) - direction;
	if(step >= 0 && step < static_cast<int>(EStartingResources::COUNT))
		GAME->server().setStartingResources(owner, static_cast<EStartingResources>(step));
}

void StartingResourcesPanel::show(std::optional<EStartingResources> choice, const std::string & name)
{
	shown = choice;
	stepName->setText(name);
	if(previous)
	{
		const auto help = CButton::tooltip("", lobbyDifficulty::help(owner, shown, GAME->translator()));
		previous->setHelp(help);
		next->setHelp(help);
		previous->block(!choice || *choice == EStartingResources::NONE);
		next->block(!choice || *choice == EStartingResources::LAVISH);
	}
	redraw();
}

void StartingResourcesPanel::setChoice(EStartingResources choice)
{
	show(choice, lobbyDifficulty::name(choice, GAME->translator()));
}

void StartingResourcesPanel::setAsSaved()
{
	show(std::nullopt, lobbyDifficulty::asSaved(GAME->translator()));
}

void StartingResourcesPanel::clear()
{
	show(std::nullopt, "");
}
