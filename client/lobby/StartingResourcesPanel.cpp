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

#include "../GameEngine.h"
#include "../GameInstance.h"
#include "../widgets/Buttons.h"
#include "../widgets/Images.h"
#include "../widgets/TextControls.h"
#include "render/Colors.h"
#include "render/EFont.h"
#include "render/IFont.h"
#include "render/IRenderHandler.h"

#include "../../lib/texts/MetaString.h"

using namespace difficultyCardLayout;

StartingResourcesPanel::StartingResourcesPanel(const Point & position, bool selectable)
{
	OBJECT_CONSTRUCTION;
	setRedrawParent(true);
	pos += position;
	pos.w = WIDTH;
	pos.h = RESOURCES_HEIGHT;

	for(size_t step = 0; step < allowances.size(); ++step)
		allowances[step] = difficultyChoices::allowance(static_cast<EStartingResources>(step));

	title = std::make_shared<CLabel>(WIDTH / 2, HEADING_TOP, FONT_SMALL, ETextAlignment::TOPCENTER, Colors::YELLOW,
		MetaString::createFromTextID("vcmi.lobby.startingResources.title").toString(&GAME->translator()));
	createSteps(selectable);
	createAmounts();
}

void StartingResourcesPanel::createSteps(bool selectable)
{
	OBJECT_CONSTRUCTION;
	steps = std::make_shared<CToggleGroup>(0);
	for(size_t step = 0; step < allowances.size(); ++step)
	{
		const auto choice = static_cast<EStartingResources>(step);
		const std::string name = lobbyDifficulty::name(choice, GAME->translator());
		auto button = std::make_shared<CToggleButton>(Point(STEP_LEFT + STEP_PITCH * static_cast<int>(step), STEP_TOP),
			AnimationPath::builtin("NH_startingResourcesStep"),
			CButton::tooltip(name, lobbyDifficulty::help(choice, allowances[step], GAME->translator())));
		button->setTextOverlay(name, FONT_SMALL, Colors::WHITE);
		steps->addToggle(static_cast<int>(step), button);
		if(!selectable)
			button->block(true);
	}
}

void StartingResourcesPanel::createAmounts()
{
	OBJECT_CONSTRUCTION;
	const auto font = ENGINE->renderHandler().loadFont(FONT_SMALL);

	// Every amount keeps the place of the widest one, so the row does not shift between steps.
	std::array<int, AMOUNTS> widths{};
	int total = 0;
	for(size_t index = 0; index < AMOUNTS; ++index)
	{
		for(const auto & allowance : allowances)
			widths[index] = std::max(widths[index], static_cast<int>(font->getStringWidth(
				std::to_string(allowance.human[GameResID(static_cast<int>(index))]))));
		widths[index] += AMOUNT_TEXT_GAP;
		total += widths[index];
	}

	const int spare = AMOUNTS_RIGHT - AMOUNTS_LEFT - total;
	int used = 0;
	for(size_t index = 0; index < AMOUNTS; ++index)
	{
		const int left = AMOUNTS_LEFT + used + spare * static_cast<int>(index) / static_cast<int>(AMOUNTS - 1);
		icons[index] = std::make_shared<CAnimImage>(AnimationPath::builtin("SMALRES"), index, 0, left, AMOUNTS_TOP);
		amounts[index] = std::make_shared<CLabel>(left + AMOUNT_TEXT_GAP, AMOUNTS_TOP + 2, FONT_SMALL,
			ETextAlignment::TOPLEFT, Colors::WHITE);
		amounts[index]->setAutoRedraw(false);
		used += widths[index];
	}
}

void StartingResourcesPanel::addCallback(const std::function<void(EStartingResources)> & onChosen)
{
	steps->addCallback([onChosen](int step) { onChosen(static_cast<EStartingResources>(step)); });
}

void StartingResourcesPanel::setChoice(EStartingResources choice, bool only)
{
	const auto & allowance = allowances.at(static_cast<size_t>(choice));
	for(size_t index = 0; index < AMOUNTS; ++index)
		amounts[index]->setText(std::to_string(allowance.human[GameResID(static_cast<int>(index))]));

	if(only)
		steps->setSelectedOnly(static_cast<int>(choice));
	else
		steps->setSelected(static_cast<int>(choice));
	redraw();
}

void StartingResourcesPanel::clear()
{
	steps->deactivate();
	for(auto & amount : amounts)
		amount->setText("");
}
