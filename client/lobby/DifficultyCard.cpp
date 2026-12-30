/*
 * DifficultyCard.cpp, part of VCMI / New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "DifficultyCard.h"
#include "DifficultyCardLayout.h"
#include "LobbyDifficulty.h"
#include "StartingResourcesPanel.h"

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

#include "../../lib/GameLibrary.h"
#include "../../lib/StartInfo.h"
#include "../../lib/mapping/MapDifficulty.h"
#include "../../lib/texts/CGeneralTextHandler.h"

DifficultyCard::DifficultyCard(const Point & position, Mode mode)
	: mode(mode)
{
	using namespace difficultyCardLayout;
	OBJECT_CONSTRUCTION;
	pos += position;
	pos.w = WIDTH;
	pos.h = HEIGHT;

	background = std::make_shared<CPicture>(ImagePath::builtin("newHorizonsDifficultyCard.png"), 0, 0);
	createLabels();
	createPieces();
	humanResources = std::make_shared<StartingResourcesPanel>(Point(0, HUMAN_RESOURCES_TOP), EResourceOwner::HUMAN, mode == Mode::CHOOSE);
	computerResources = std::make_shared<StartingResourcesPanel>(Point(0, COMPUTER_RESOURCES_TOP), EResourceOwner::COMPUTER, mode == Mode::CHOOSE);
}

void DifficultyCard::createLabels()
{
	using namespace difficultyCardLayout;
	OBJECT_CONSTRUCTION;
	const auto & texts = *LIBRARY->generaltexth;
	mapDifficultyTitle = std::make_shared<CLabel>(MAP_DIFFICULTY_LEFT, HEADING_TOP, FONT_SMALL, ETextAlignment::TOPLEFT, Colors::YELLOW, texts.allTexts[494]);
	playTitle = std::make_shared<CLabel>(PLAY_CENTER, HEADING_TOP, FONT_SMALL, ETextAlignment::TOPCENTER, Colors::YELLOW, texts.translate("vcmi.lobby.computerPlay.title"));
	playHelp = std::make_shared<LRClickableArea>(Rect(PIECE_LEFT, 0, 5 * PIECE_PITCH, PIECE_TOP), nullptr,
		[]() { CRClickPopup::createAndPush(lobbyDifficulty::playHelp(GAME->translator())); });
	ratingTitle = std::make_shared<CLabel>(RATING_LEFT, HEADING_TOP, FONT_SMALL, ETextAlignment::TOPLEFT, Colors::YELLOW, texts.allTexts[218] + ":");
	mapDifficulty = std::make_shared<CLabel>(MAP_DIFFICULTY_CENTER, VALUE_CENTER, FONT_SMALL, ETextAlignment::CENTER, Colors::WHITE);
	rating = std::make_shared<CLabel>(RATING_CENTER, VALUE_CENTER, FONT_SMALL, ETextAlignment::CENTER, Colors::WHITE);
	mapDifficulty->setAutoRedraw(false);
	rating->setAutoRedraw(false);
}

void DifficultyCard::createPieces()
{
	using namespace difficultyCardLayout;
	OBJECT_CONSTRUCTION;
	constexpr std::array images = {"GSPBUT3.DEF", "GSPBUT4.DEF", "GSPBUT5.DEF", "GSPBUT6.DEF", "GSPBUT7.DEF"};
	static_assert(images.size() == static_cast<size_t>(EComputerPlay::COUNT));

	pieces = std::make_shared<CToggleGroup>(0);
	for(int index = 0; index < static_cast<int>(images.size()); ++index)
	{
		const auto piece = static_cast<EComputerPlay>(index);
		auto button = std::make_shared<CToggleButton>(Point(PIECE_LEFT + PIECE_PITCH * index, PIECE_TOP), AnimationPath::builtin(images[index]),
			CButton::tooltip(lobbyDifficulty::name(piece, GAME->translator()), lobbyDifficulty::help(piece, GAME->translator())));
		pieces->addToggle(index, button);
		if(mode != Mode::CHOOSE)
			button->block(true);
	}
	if(mode == Mode::CHOOSE)
		pieces->addCallback([](int piece)
		{
			if(GAME->server().si->difficulty != piece)
				GAME->server().setDifficulty(piece);
		});
}

void DifficultyCard::show(const StartInfo & start, EMapDifficulty ofMap)
{
	mapDifficulty->setText(GAME->translator().translate("core.arraytxt", 142 + vstd::to_underlying(ofMap)));
	rating->setText(std::to_string(difficultyChoices::ratingPercent(start.getDifficultyChoices())) + "%");
	// The piece that was chosen: the rating belongs to it, also in a match from before the split.
	const int piece = start.difficulty;
	if(mode == Mode::ONLY_CHOSEN)
		pieces->setSelectedOnly(piece);
	else
		pieces->setSelected(piece);
	humanResources->setChoice(start.startingResources);
	if(start.savedBeforeChoices)
		computerResources->setAsSaved();
	else
		computerResources->setChoice(start.computerStartingResources);
	redraw();
}

void DifficultyCard::clear()
{
	mapDifficulty->setText("");
	rating->setText("");
	pieces->deactivate();
	humanResources->clear();
	computerResources->clear();
}
