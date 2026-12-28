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
#include "../GameEngine.h"
#include "../GameInstance.h"
#include "../widgets/Buttons.h"
#include "../widgets/Images.h"
#include "../widgets/MiscWidgets.h"
#include "../widgets/TextControls.h"
#include "../windows/InfoWindows.h"
#include "render/Colors.h"
#include "render/EFont.h"
#include "render/IFont.h"
#include "render/IRenderHandler.h"

#include "../../lib/StartInfo.h"

using namespace difficultyCardLayout;

StartingResourcesPanel::StartingResourcesPanel(const Point & position, EResourceOwner owner, bool selectable)
	: owner(owner)
{
	OBJECT_CONSTRUCTION;
	setRedrawParent(true);
	pos += position;
	pos.w = WIDTH;
	pos.h = RESOURCES_HEIGHT;

	for(size_t step = 0; step < given.size(); ++step)
		given[step] = difficultyChoices::startingAmounts(static_cast<EStartingResources>(step));

	createLine(selectable);
	createAmounts();
	createHelp();
}

void StartingResourcesPanel::createLine(bool selectable)
{
	OBJECT_CONSTRUCTION;
	title = std::make_shared<CLabel>(TITLE_LEFT, LINE_CENTER, FONT_SMALL, ETextAlignment::CENTERLEFT, Colors::YELLOW,
		lobbyDifficulty::title(owner, GAME->translator()));
	stepName = std::make_shared<CLabel>(STEP_CENTER, LINE_CENTER, FONT_SMALL, ETextAlignment::CENTER, Colors::WHITE);
	stepName->setAutoRedraw(false);
	if(!selectable)
		return;

	const auto help = CButton::tooltip("", lobbyDifficulty::help(owner, GAME->translator()));
	previous = std::make_shared<CButton>(Point(PREVIOUS_LEFT, ARROW_TOP), AnimationPath::builtin("SCNRBLF.DEF"), help, [this]() { change(-1); });
	next = std::make_shared<CButton>(Point(NEXT_LEFT, ARROW_TOP), AnimationPath::builtin("SCNRBRT.DEF"), help, [this]() { change(1); });
}

void StartingResourcesPanel::createHelp()
{
	OBJECT_CONSTRUCTION;
	const std::string help = lobbyDifficulty::help(owner, GAME->translator());
	constexpr int lineHeight = ARROW_TOP + ARROW_SIZE;
	constexpr int betweenLeft = PREVIOUS_LEFT + ARROW_SIZE;
	for(const auto & area : {Rect(0, 0, PREVIOUS_LEFT, lineHeight), Rect(betweenLeft, 0, NEXT_LEFT - betweenLeft, lineHeight),
		Rect(0, lineHeight, WIDTH, RESOURCES_HEIGHT - lineHeight)})
		helpAreas.push_back(std::make_shared<LRClickableArea>(area, nullptr, [help]() { CRClickPopup::createAndPush(help); }));
}

void StartingResourcesPanel::change(int direction)
{
	const auto & start = *GAME->server().si;
	const int step = direction + static_cast<int>(owner == EResourceOwner::HUMAN ? start.startingResources : start.computerStartingResources);
	if(step >= 0 && step < static_cast<int>(EStartingResources::COUNT))
		GAME->server().setStartingResources(owner, static_cast<EStartingResources>(step));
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
		for(const auto & amount : given)
			widths[index] = std::max(widths[index], static_cast<int>(font->getStringWidth(
				std::to_string(amount[GameResID(static_cast<int>(index))]))));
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

void StartingResourcesPanel::setChoice(EStartingResources choice)
{
	const auto step = static_cast<size_t>(choice);
	const auto & amount = given.at(step);
	for(size_t index = 0; index < AMOUNTS; ++index)
		amounts[index]->setText(std::to_string(amount[GameResID(static_cast<int>(index))]));

	stepName->setText(lobbyDifficulty::name(choice, GAME->translator()));
	if(previous)
	{
		previous->block(step == 0);
		next->block(step + 1 == given.size());
	}
	redraw();
}

void StartingResourcesPanel::setAsSaved()
{
	clear();
	stepName->setText(lobbyDifficulty::asSaved(GAME->translator()));
	for(auto & amount : amounts)
		amount->setText("-");
	redraw();
}

void StartingResourcesPanel::clear()
{
	stepName->setText("");
	for(auto & amount : amounts)
		amount->setText("");
	if(previous)
	{
		previous->block(true);
		next->block(true);
	}
}
