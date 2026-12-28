/*
 * LobbyOptionsWindow.cpp, part of VCMI / New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "LobbyOptionsWindow.h"
#include "CSelectionBase.h"
#include "LobbyDefaultsKeeper.h"
#include "LobbyOptionsLayout.h"
#include "NewHorizonsOptionsLayout.h"
#include "NewHorizonsOptionsRules.h"
#include "OptionsTabBase.h"
#include "TournamentOptions.h"

#include "../CServerHandler.h"
#include "../GameEngine.h"
#include "../GameInstance.h"
#include "../gui/Shortcut.h"
#include "../gui/WindowHandler.h"
#include "../render/Colors.h"
#include "../widgets/Buttons.h"
#include "../widgets/GraphicalPrimitiveCanvas.h"
#include "../widgets/Images.h"
#include "../widgets/TextControls.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/StartInfo.h"
#include "../../lib/texts/CGeneralTextHandler.h"

namespace optionsWindow = lobbyOptionsLayout;

namespace
{
std::string optionsWindowText(const std::string & textId)
{
	return LIBRARY->generaltexth->translate(textId);
}

bool isBattle()
{
	return SEL->screenType == ESelectionScreen::newGame && GAME->server().newGameMode == NewGameMode::BATTLE;
}

/// Extra Options can also be changed for a saved game, unlike the match rules.
NewHorizonsToggleRow::Definition extraOption(const std::string & name, bool ExtraOptionsInfo::* option)
{
	NewHorizonsToggleRow::Definition row;
	row.titleTextId = "vcmi.optionsTab." + name + ".hover";
	row.helpTextId = "vcmi.lobby.options." + name;
	row.helpHeight = newHorizonsOptionsLayout::TOGGLE_HELP;
	row.width = optionsWindow::EXTRA_WIDTH;
	row.enabled = [option](const StartInfo & start) { return start.extraOptionsInfo.*option; };
	row.toggled = [option](bool on)
	{
		auto info = SEL->getStartInfo()->extraOptionsInfo;
		info.*option = on;
		GAME->server().setExtraOptionsInfo(info);
	};
	return row;
}
}

template<typename Row, typename... Definition>
void LobbyOptionsRowsPage::add(const Point & position, Definition... definition)
{
	OBJECT_CONSTRUCTION;
	rows.push_back(std::make_shared<Row>(position, std::move(definition)...));
}

void LobbyOptionsRowsPage::refresh(const StartInfo & start, bool editable)
{
	for(const auto & row : rows)
		row->refresh(start, editable);
}

LobbyOptionsWindow::LobbyOptionsWindow()
	: CWindowObject(BORDERED)
{
	OBJECT_CONSTRUCTION;
	pos.w = optionsWindow::WIDTH;
	pos.h = optionsWindow::HEIGHT;
	updateShadow();
	center();
	backgroundTexture = std::make_shared<FilledTexturePlayerColored>(Rect(0, 0, optionsWindow::WIDTH, optionsWindow::HEIGHT));
	backgroundTexture->setPlayerColor(PlayerColor(1));
	panel = std::make_shared<TransparentFilledRectangle>(Rect(optionsWindow::PANEL_LEFT, optionsWindow::PANEL_TOP, optionsWindow::PANEL_WIDTH, optionsWindow::PANEL_HEIGHT),
		ColorRGBA(0, 0, 0, 75), ColorRGBA(255, 255, 255, 64));
	title = std::make_shared<CLabel>(optionsWindow::WIDTH / 2, optionsWindow::TITLE_Y, FONT_BIG, ETextAlignment::CENTER, Colors::YELLOW,
		optionsWindowText(isBattle() ? "vcmi.optionsTab.extraOptions.hover" : "vcmi.lobby.options.title"));

	createExtraPage();
	if(!isBattle())
	{
		createNewHorizonsPage();
		turnsPage = std::make_shared<OptionsTabBase>(JsonPath::builtin("config/widgets/lobbyTurnOptions.json"));
		if(optionsWindow::OFFER_SIMULTANEOUS_TURNS)
			simultaneousTurns = std::make_shared<OptionsTabBase>(JsonPath::builtin("config/widgets/lobbySimultaneousTurns.json"));
		createTabs();
		createFooter();
	}
	buttonOk = std::make_shared<CButton>(Point((optionsWindow::WIDTH - optionsWindow::OK_WIDTH) / 2, optionsWindow::FOOTER_TOP), AnimationPath::builtin("MuBchck"), CButton::tooltip(),
		[this]() { close(); }, EShortcut::GLOBAL_RETURN);
	refresh();
	showPage(isBattle() ? Page::EXTRA : Page::NEW_HORIZONS);
}

std::string LobbyOptionsWindow::pageName(Page page)
{
	switch(page)
	{
	case Page::NEW_HORIZONS:
		return optionsWindowText("vcmi.optionsTab.newHorizonsOptions.hover");
	case Page::EXTRA:
		return optionsWindowText("vcmi.optionsTab.extraOptions.hover");
	default:
		return optionsWindowText("vcmi.lobby.options.turns");
	}
}

void LobbyOptionsWindow::createTabs()
{
	OBJECT_CONSTRUCTION;
	tabs = std::make_shared<CToggleGroup>(nullptr);
	for(const auto page : {Page::NEW_HORIZONS, Page::EXTRA, Page::TURNS})
	{
		const int index = static_cast<int>(page);
		tabButtons[page] = std::make_shared<CToggleButton>(Point(optionsWindow::TAB_LEFT + index * optionsWindow::TAB_PITCH, optionsWindow::TAB_TOP),
			AnimationPath::builtin("NH_lobbyOptionsTab"), CButton::tooltip(pageName(page)));
		tabs->addToggle(index, tabButtons[page]);
	}
	tabs->setSelected(static_cast<int>(Page::NEW_HORIZONS));
	tabs->addCallback([this](int index) { showPage(static_cast<Page>(index)); });
}

void LobbyOptionsWindow::createNewHorizonsPage()
{
	OBJECT_CONSTRUCTION;
	using namespace newHorizonsOptionsRules;
	newHorizonsPage = std::make_shared<LobbyOptionsRowsPage>();
	const auto slider = [this](int row, NewHorizonsSliderRow::Definition definition)
	{
		newHorizonsPage->add<NewHorizonsSliderRow>(Point(optionsWindow::LEFT_COLUMN, optionsWindow::ROWS_TOP + row * optionsWindow::SLIDER_PITCH), std::move(definition));
	};
	const auto toggle = [this](int row, NewHorizonsToggleRow::Definition definition)
	{
		newHorizonsPage->add<NewHorizonsToggleRow>(Point(optionsWindow::RIGHT_COLUMN, optionsWindow::ROWS_TOP + row * optionsWindow::TOGGLE_PITCH), std::move(definition));
	};
	slider(0, leadership());
	slider(1, neutralArmies());
	slider(2, recruitmentGrowth());
	toggle(0, townDevelopment());
	toggle(1, march());
	toggle(2, newHorizonsOptionsRules::caravans());
	toggle(3, fogOfWar());
	// A new game chooses its tournament in the main menu; a saved one only shows it.
	if(SEL->screenType != ESelectionScreen::newGame)
		newHorizonsPage->add<TournamentOptionsRow>(Point(optionsWindow::RIGHT_COLUMN, optionsWindow::ROWS_TOP + 4 * optionsWindow::TOGGLE_PITCH));
}

void LobbyOptionsWindow::createExtraPage()
{
	OBJECT_CONSTRUCTION;
	extraPage = std::make_shared<LobbyOptionsRowsPage>();
	auto recording = extraOption("recordGame", &ExtraOptionsInfo::recordGame);
	// Changing this for a saved game would discard its recording or falsely extend it.
	recording.locked = [](const StartInfo & start) { return start.mode == EStartMode::LOAD_GAME; };
	extraPage->add<NewHorizonsToggleRow>(Point(optionsWindow::LEFT_COLUMN, optionsWindow::ROWS_TOP), extraOption("cheatAllowed", &ExtraOptionsInfo::cheatsAllowed));
	extraPage->add<NewHorizonsToggleRow>(Point(optionsWindow::LEFT_COLUMN, optionsWindow::ROWS_TOP + optionsWindow::EXTRA_PITCH), extraOption("unlimitedReplay", &ExtraOptionsInfo::unlimitedReplay));
	extraPage->add<NewHorizonsToggleRow>(Point(optionsWindow::LEFT_COLUMN, optionsWindow::ROWS_TOP + 2 * optionsWindow::EXTRA_PITCH), std::move(recording));
}

void LobbyOptionsWindow::createFooter()
{
	// Saved games keep their rules, so there is nothing to store or to restore.
	if(!NewHorizonsOptionsRow::canChangeStartOptions())
		return;
	OBJECT_CONSTRUCTION;
	NewHorizonsToggleRow::Definition row;
	row.titleTextId = "vcmi.optionsTab.newHorizonsDefaults.title";
	row.helpTextId = "vcmi.optionsTab.newHorizonsDefaults.help";
	row.helpHeight = newHorizonsOptionsLayout::FOOTER_HELP;
	row.boxY = newHorizonsOptionsLayout::FOOTER_BOX_Y;
	row.width = (optionsWindow::WIDTH - optionsWindow::OK_WIDTH) / 2 - optionsWindow::DEFAULTS_LEFT;
	row.enabled = [](const StartInfo &) { return LobbyDefaultsKeeper::isKept(); };
	row.toggled = [](bool on) { LobbyDefaultsKeeper::keep(on, *SEL->getStartInfo()); };
	defaultsRow = std::make_shared<NewHorizonsToggleRow>(Point(optionsWindow::DEFAULTS_LEFT, optionsWindow::FOOTER_TOP), std::move(row));

	buttonRestore = std::make_shared<CButton>(Point(optionsWindow::RESTORE_LEFT, optionsWindow::FOOTER_TOP + 4), AnimationPath::builtin("nhOptionsRestore"),
		CButton::tooltipLocalized("vcmi.optionsTab.newHorizonsRestore"), []() { LobbyDefaultsKeeper::restoreBuiltIn(*SEL->getStartInfo()); });
	buttonRestore->setTextOverlay(optionsWindowText("vcmi.optionsTab.newHorizonsRestore.hover"), FONT_SMALL, Colors::YELLOW);
}

void LobbyOptionsWindow::redrawAll()
{
	// Drawn alone, the window would lay its half-transparent shadow over the same place each time.
	if(isActive())
		ENGINE->windows().totalRedraw();
}

void LobbyOptionsWindow::showPage(Page page)
{
	extraPage->setEnabled(page == Page::EXTRA);
	if(newHorizonsPage)
		newHorizonsPage->setEnabled(page == Page::NEW_HORIZONS);
	if(turnsPage)
		turnsPage->setEnabled(page == Page::TURNS);
	if(simultaneousTurns)
		simultaneousTurns->setEnabled(page == Page::TURNS);
	for(const auto & [tab, button] : tabButtons)
		button->setTextOverlay(pageName(tab), FONT_SMALL, tab == page ? Colors::YELLOW : Colors::WHITE);
	redrawAll();
}

void LobbyOptionsWindow::refresh()
{
	const auto & start = *SEL->getStartInfo();
	const bool editable = NewHorizonsOptionsRow::canChangeStartOptions();
	extraPage->refresh(start, GAME->server().isHost());
	if(newHorizonsPage)
		newHorizonsPage->refresh(start, editable);
	if(turnsPage)
		turnsPage->recreate();
	if(simultaneousTurns)
		simultaneousTurns->recreate();
	if(defaultsRow)
		defaultsRow->refresh(start, editable);
	if(buttonRestore)
		buttonRestore->block(LobbyDefaultsKeeper::isBuiltIn(start));
	redrawAll();
}

void LobbyOptionsWindow::refreshOpened()
{
	for(const auto & window : ENGINE->windows().findWindows<LobbyOptionsWindow>())
		window->refresh();
}
