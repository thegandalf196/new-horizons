/*
 * CLobbyScreen.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "CLobbyScreen.h"
#include "LobbyScreenLayout.h"

#include "CBonusSelection.h"
#include "LobbyDefaultsKeeper.h"
#include "LobbyOptionsWindow.h"
#include "NewGameMode.h"
#include "OptionsTab.h"
#include "RandomMapTab.h"
#include "SelectionTab.h"
#include "BattleOnlyModeTab.h"
#include "TournamentOptions.h"

#include "../CServerHandler.h"
#include "../GameEngine.h"
#include "../GameChatHandler.h"
#include "../GameInstance.h"
#include "../gui/Shortcut.h"
#include "../gui/WindowHandler.h"
#include "../widgets/Buttons.h"
#include "../widgets/GraphicalPrimitiveCanvas.h"
#include "../widgets/Images.h"
#include "../windows/InfoWindows.h"
#include "render/Colors.h"
#include "../globalLobby/GlobalLobbyClient.h"

#include "../../lib/CConfigHandler.h"
#include "../../lib/texts/CGeneralTextHandler.h"
#include "../../lib/campaign/CampaignHandler.h"
#include "../../lib/mapping/CMapInfo.h"
#include "../../lib/networkPacks/PacksForLobby.h"
#include "../../lib/rmg/CMapGenOptions.h"
#include "../../lib/GameLibrary.h"

CLobbyScreen::CLobbyScreen(ESelectionScreen screenType, bool hideScreen)
	: CSelectionBase(screenType), bonusSel(nullptr)
{
	OBJECT_CONSTRUCTION;
	tabSel = std::make_shared<SelectionTab>(screenType);
	curTab = tabSel;

	if(screenType != ESelectionScreen::campaignList && isMultiplayerNetworkLobby() && !ENGINE->isRoeData())
	{
		buttonChat = std::make_shared<CButton>(isBattleSetup() ? lobbyScreenLayout::LOWER_LEFT : lobbyScreenLayout::UPPER_RIGHT, AnimationPath::builtin("GSPBUT2.DEF"), LIBRARY->generaltexth->zelp[48], std::bind(&CLobbyScreen::toggleChat, this), EShortcut::LOBBY_TOGGLE_CHAT);
		buttonChat->setTextOverlay(card->showChat ? LIBRARY->generaltexth->allTexts[531] : LIBRARY->generaltexth->allTexts[532], FONT_SMALL, Colors::WHITE);
	}

	createModeControls(screenType);

	buttonStart->block(true); // to be unblocked after map list is ready

	buttonBack = std::make_shared<CButton>(lobbyScreenLayout::BACK_BUTTON, AnimationPath::builtin("SCNRBACK.DEF"), LIBRARY->generaltexth->zelp[105], [this]() { back(); }, EShortcut::GLOBAL_CANCEL);

	// Make sure scenario selection is centered
	if(settings["general"]["enableUiEnhancements"].Bool())
	{
		if((screenType == ESelectionScreen::newGame || screenType == ESelectionScreen::loadGame) && !ENGINE->isDemoData())
		{
			lobbyScreenLayout::centerScenarioSelection(children, background);
		}
	}

	showStep();

	if(hideScreen) // workaround to avoid confusing players by custom campaign list displaying for a few ms -> instead of this draw a black screen while "loading"
	{
		blackScreen = std::make_shared<GraphicalPrimitiveCanvas>(Rect(Point(0, 0), pos.dimensions()));
		blackScreen->addBox(Point(0, 0), pos.dimensions(), Colors::BLACK);
	}

	onRemoteClientLobbyStateChanged();
}

void CLobbyScreen::createMapButtons()
{
	using namespace lobbyScreenLayout;
	tabSel->callOnSelect = [this](std::shared_ptr<CMapInfo> mapInfo) { selectMap(mapInfo); };

	buttonSelect = std::make_shared<CButton>(UPPER_LEFT, AnimationPath::builtin("GSPBUTT.DEF"), LIBRARY->generaltexth->zelp[45], [this]()
	{
		if(curTab == tabSel && tabSel->showRandom)
		{
			// from the list of random maps back to all scenarios
			tabSel->showRandom = false;
			tabSel->setCurrentFolder("");
			tabSel->filter(0, true);
		}
		toggleTab(tabSel);
		if(getMapInfo() && getMapInfo()->isRandomMap)
			GAME->server().setMapInfo(tabSel->getSelectedMapInfo());
	}, EShortcut::LOBBY_SELECT_SCENARIO);

	if(screenType != ESelectionScreen::newGame)
		return;
	tabRand = std::make_shared<RandomMapTab>();
	tabRand->mapInfoChanged += std::bind(&IServerAPI::setMapInfo, &GAME->server(), _1, _2);
	if(ENGINE->isRoeData())
		return;
	buttonRMG = std::make_shared<CButton>(UPPER_RIGHT, AnimationPath::builtin("GSPButton2Arrow"), LIBRARY->generaltexth->zelp[47], [this]()
	{
		toggleTab(tabRand);
		if(getMapInfo() && !getMapInfo()->isRandomMap)
			tabRand->updateMapInfoByHost();
	}, EShortcut::LOBBY_RANDOM_MAP);
}

void CLobbyScreen::createMatchButtons()
{
	using namespace lobbyScreenLayout;
	tabOpt = std::make_shared<OptionsTab>();
	const auto openOptions = []() { ENGINE->windows().createAndPushWindow<LobbyOptionsWindow>(); };
	const bool tournamentMode = screenType == ESelectionScreen::newGame && GAME->server().newGameMode == NewGameMode::TOURNAMENT;
	const bool alone = hasTwoSteps() && !tournamentMode;
	buttonLobbyOptions = std::make_shared<CButton>(alone ? LOWER_LEFT : LOWER_RIGHT, AnimationPath::builtin(alone ? "NH_lobbyFullWidth" : "GSPButton2Arrow"),
		CButton::tooltip("", LIBRARY->generaltexth->translate("vcmi.lobby.options.help")), openOptions, EShortcut::LOBBY_EXTRA_OPTIONS);

	if(tournamentMode)
		buttonTournament = std::make_shared<CButton>(LOWER_LEFT, AnimationPath::builtin("GSPBUTT.DEF"),
			CButton::tooltip("", LIBRARY->generaltexth->translate("vcmi.tournament.lobby.schedule.help")), []() { TournamentScheduleWindow::openForLobby(); }, EShortcut::LOBBY_TOURNAMENT);
	if(screenType == ESelectionScreen::loadGame)
		buttonPlayers = std::make_shared<CButton>(LOWER_LEFT, AnimationPath::builtin("GSPBUTT.DEF"),
			CButton::tooltip("", LIBRARY->generaltexth->translate("vcmi.lobby.players.show.help")), [this]() { toggleTab(tabOpt); }, EShortcut::LOBBY_ADDITIONAL_OPTIONS);
	if(hasTwoSteps())
		buttonNext = std::make_shared<CButton>(MAIN_BUTTON, AnimationPath::builtin("SCNRNEX.DEF"),
			CButton::tooltip("", LIBRARY->generaltexth->translate("vcmi.lobby.next.help")), [this]() { toggleTab(tabOpt); }, EShortcut::LOBBY_ADDITIONAL_OPTIONS);
	if(buttonNext)
		buttonNext->setImageOrder(0, 1, 0, 0); // it has no picture of its own for a blocked button
}

void CLobbyScreen::createModeControls(ESelectionScreen screenType)
{
	using lobbyScreenLayout::MAIN_BUTTON;
	switch(screenType)
	{
	case ESelectionScreen::newGame:
		defaults = std::make_unique<LobbyDefaultsKeeper>(openingTournament(GAME->server().newGameMode));
		createMapButtons();
		createMatchButtons();
		buttonStart = std::make_shared<CButton>(MAIN_BUTTON, AnimationPath::builtin("SCNRBEG.DEF"), LIBRARY->generaltexth->zelp[103], std::bind(&CLobbyScreen::start, this, false), EShortcut::LOBBY_BEGIN_STANDARD_GAME);
		break;
	case ESelectionScreen::loadGame:
		createMapButtons();
		createMatchButtons();
		buttonStart = std::make_shared<CButton>(MAIN_BUTTON, AnimationPath::builtin("SCNRLOD.DEF"), LIBRARY->generaltexth->zelp[103], std::bind(&CLobbyScreen::start, this, false), EShortcut::LOBBY_LOAD_GAME);
		break;
	case ESelectionScreen::campaignList:
		tabSel->callOnSelect = std::bind(&IServerAPI::setMapInfo, &GAME->server(), _1, nullptr);
		buttonStart = std::make_shared<CButton>(MAIN_BUTTON, AnimationPath::builtin("SCNRLOD.DEF"), CButton::tooltip(), std::bind(&CLobbyScreen::start, this, true), EShortcut::LOBBY_BEGIN_CAMPAIGN);
		break;
	}
}

CLobbyScreen::~CLobbyScreen()
{
	// TODO: For now we always destroy whole lobby when leaving bonus selection screen
	if(GAME->server().getState() == EClientState::LOBBY_CAMPAIGN)
		GAME->server().sendClientDisconnecting();
}

bool CLobbyScreen::isBattleSetup() const
{
	return screenType == ESelectionScreen::newGame && GAME->server().newGameMode == NewGameMode::BATTLE;
}

bool CLobbyScreen::hasTwoSteps() const
{
	return screenType == ESelectionScreen::newGame && !isBattleSetup();
}

bool CLobbyScreen::isMapStep() const
{
	return hasTwoSteps() && curTab != tabOpt;
}

CButton & CLobbyScreen::mainButton()
{
	return isMapStep() ? *buttonNext : *buttonStart;
}

void CLobbyScreen::showStep()
{
	if(screenType == ESelectionScreen::campaignList)
		return;
	const bool mapStep = isMapStep();
	if(hasTwoSteps())
	{
		buttonSelect->setEnabled(mapStep);
		if(buttonRMG)
			buttonRMG->setEnabled(mapStep);
		buttonNext->setEnabled(mapStep);
		buttonStart->setEnabled(!mapStep);
		buttonLobbyOptions->setEnabled(!mapStep);
		if(buttonTournament)
			buttonTournament->setEnabled(!mapStep);
		if(buttonChat)
		{
			// All parts of the screen may have been centred; BACK shows by how much.
			const Point origin = buttonBack->pos.topLeft() - lobbyScreenLayout::BACK_BUTTON;
			buttonChat->moveTo(origin + (mapStep ? lobbyScreenLayout::CHAT_ON_MAP_STEP : lobbyScreenLayout::UPPER_RIGHT));
		}
	}
	card->showMapStep(mapStep);
	if(isBattleSetup())
		card->clearSelection();
}

void CLobbyScreen::back()
{
	if(hasTwoSteps() && !isMapStep() && GAME->server().isHost())
	{
		toggleTab(lastMapTab ? lastMapTab : tabSel);
		return;
	}
	const bool wasInLobbyRoom = GAME->server().inLobbyRoom();
	GAME->server().sendClientDisconnecting();
	close();

	if(wasInLobbyRoom)
		GAME->server().getGlobalLobby().activateInterface();
}

void CLobbyScreen::selectMap(const std::shared_ptr<CMapInfo> & map)
{
	// The host clears every seat when it receives a map, so the same scenario is not sent again.
	const auto * current = getMapInfo();
	const bool same = hasTwoSteps() && map && current && !current->isRandomMap && current->fileURI == map->fileURI;
	if(!same)
		GAME->server().setMapInfo(map, nullptr);
	updateStartButtonState();
}

bool CLobbyScreen::isMultiplayerNetworkLobby() const
{
	return GAME->server().loadMode == ELoadMode::MULTI && !GAME->server().hotseatMode;
}

bool CLobbyScreen::isMultiplayerHost() const
{
	return isMultiplayerNetworkLobby() && GAME->server().isHost();
}

bool CLobbyScreen::canStartLobbyGame() const
{
	if(GAME->server().isGuest() || GAME->server().mi == nullptr)
		return false;

	if(isMultiplayerHost() && !GAME->server().hasRemoteClientInLobby())
		return false;

	return true;
}

bool CLobbyScreen::isLanOrOnlineMultiplayerHost() const
{
	return buttonChat && isMultiplayerHost() && (GAME->server().serverMode == EServerMode::LOCAL || GAME->server().serverMode == EServerMode::LOBBY_HOST);
}

void CLobbyScreen::updateCompatibilityNotice(size_t requiredHumanPlayers)
{
	const size_t hiddenIncompatibleMaps = tabSel->getHiddenIncompatibleMapsCount();
	if(hiddenIncompatibleMaps && screenType == ESelectionScreen::newGame && GAME->server().loadMode == ELoadMode::MULTI)
	{
		MetaString warningText;
		warningText.appendTextID("vcmi.lobby.system.hidingIncompatibleMaps");
		warningText.replaceNumber(requiredHumanPlayers);
		const std::string warningTextFormatted = warningText.toString(&GAME->translator());

		if(lastCompatibilityNotice != warningTextFormatted)
		{
			logGlobal->info("%s", warningTextFormatted);
			if(!GAME->server().hotseatMode)
				GAME->server().getGameChat().onNewLobbyMessageReceived("System", warningTextFormatted);
			lastCompatibilityNotice = warningTextFormatted;
		}
	}
	else
	{
		lastCompatibilityNotice.clear();
	}
}

void CLobbyScreen::updateHostLobbyChatState()
{
	if(!isLanOrOnlineMultiplayerHost())
		return;

	buttonChat->setTextOverlay(card->showChat ? LIBRARY->generaltexth->allTexts[531] : LIBRARY->generaltexth->allTexts[532], FONT_SMALL, Colors::WHITE);

}

void CLobbyScreen::updateStartButtonState()
{
	if(buttonNext)
		buttonNext->block(GAME->server().isGuest() || GAME->server().mi == nullptr);
	if(!isBattleSetup())
		buttonStart->block(!canStartLobbyGame());
	else if(tabBattleOnlyMode)
		tabBattleOnlyMode->setStartButtonEnabled();
}

void CLobbyScreen::onRemoteClientLobbyStateChanged()
{
	if(!isLanOrOnlineMultiplayerHost())
	{
		updateHostLobbyChatState();
		return;
	}

	const bool hasRemoteClient = GAME->server().hasRemoteClientInLobby();

	if(hasRemoteClient)
	{
		waitingForPlayersMessageShown = false;
	}
	else if(!waitingForPlayersMessageShown)
	{
		// Show this message exactly once per "everyone disconnected" event,
		// regardless of how many state refreshes the lobby screen performs.
		GAME->server().getGameChat().onNewLobbyMessageReceived("System", LIBRARY->generaltexth->translate("vcmi.lobby.system.waitingForPlayers"));
		waitingForPlayersMessageShown = true;
	}

	updateHostLobbyChatState();
}

void CLobbyScreen::toggleTab(std::shared_ptr<CIntObject> tab)
{
	if(!tab || tab == curTab)
		return;

	if(tab == tabOpt)
		GAME->server().sendGuiAction(LobbyGuiAction::OPEN_OPTIONS);
	else if(tab == tabSel)
		GAME->server().sendGuiAction(LobbyGuiAction::OPEN_SCENARIO_LIST);
	else if(tab == tabRand)
		GAME->server().sendGuiAction(LobbyGuiAction::OPEN_RANDOM_MAP_OPTIONS);
	else if(tab == tabBattleOnlyMode)
		GAME->server().sendGuiAction(LobbyGuiAction::BATTLE_MODE);

	if(tab == tabSel || tab == tabRand)
		lastMapTab = tab;
	CSelectionBase::toggleTab(tab);
	showStep();
	// Not in showStep(): a lobby being opened still knows the map of the one before, without its texts.
	if(screenType != ESelectionScreen::campaignList && !isBattleSetup())
		card->changeSelection();
	updateStartButtonState();
}

void CLobbyScreen::start(bool campaign)
{
	if(isBattleSetup())
		tabBattleOnlyMode->startBattle();
	else if(campaign)
		startCampaign();
	else
		startScenario(false);
}

void CLobbyScreen::startCampaign()
{
	if(!GAME->server().mi)
		return;

	try {
		auto ourCampaign = CampaignHandler::getCampaign(GAME->server().mi->fileURI);
		GAME->server().setCampaignState(ourCampaign);
	}
	catch (const std::runtime_error &e)
	{
		// handle possible exception on map loading. For example campaign that contains map in unsupported format
		// for example, wog campaigns or hota campaigns without hota map support mod
		MetaString message;
		message.appendTextID("vcmi.client.errors.invalidMap");
		message.replaceRawString(e.what());

		CInfoWindow::showInfoDialog(message.toString(&GAME->translator()), {});
	}
}

void CLobbyScreen::startScenario(bool allowOnlyAI)
{
	if (tabRand && GAME->server().si->mapGenOptions)
	{
		// Save RMG settings at game start
		tabRand->saveOptions(*GAME->server().si->mapGenOptions);
	}

	// Save the difficulty choices; a loaded game is not a choice
	if(screenType == ESelectionScreen::newGame)
	{
		Settings lastComputerPlay = settings.write["general"]["lastComputerPlay"];
		lastComputerPlay->Integer() = getCurrentDifficulty();
		Settings lastStartingResources = settings.write["general"]["lastStartingResources"];
		lastStartingResources->Integer() = static_cast<int>(getStartInfo()->startingResources);
		Settings lastComputerStartingResources = settings.write["general"]["lastComputerStartingResources"];
		lastComputerStartingResources->Integer() = static_cast<int>(getStartInfo()->computerStartingResources);
	}

	if (GAME->server().validateGameStart(allowOnlyAI))
	{
		GAME->server().sendStartGame(allowOnlyAI);
		buttonStart->block(true);
	}
}

void CLobbyScreen::toggleMode(bool host)
{
	tabSel->toggleMode();
	if(screenType == ESelectionScreen::campaignList)
	{
		buttonStart->block(!host);
		return;
	}

	const bool hostsScenario = host && !isBattleSetup(); // a battle has no map to choose or set up
	auto buttonColor = host ? Colors::WHITE : Colors::ORANGE;
	buttonSelect->setTextOverlay("  " + LIBRARY->generaltexth->allTexts[500], FONT_SMALL, buttonColor);
	buttonSelect->block(!hostsScenario);
	if(buttonRMG)
	{
		buttonRMG->setTextOverlay(LIBRARY->generaltexth->allTexts[740], FONT_SMALL, buttonColor);
		buttonRMG->block(!hostsScenario);
	}

	buttonLobbyOptions->setTextOverlay(LIBRARY->generaltexth->translate(isBattleSetup() ? "vcmi.optionsTab.extraOptions.hover" : "vcmi.lobby.options.title"), FONT_SMALL, buttonColor);
	buttonLobbyOptions->block(!host);
	if(buttonTournament)
	{
		buttonTournament->setTextOverlay(LIBRARY->generaltexth->translate("vcmi.optionsTab.tournament.title"), FONT_SMALL, buttonColor);
		buttonTournament->block(!host);
	}
	if(buttonPlayers)
	{
		buttonPlayers->setTextOverlay(LIBRARY->generaltexth->translate("vcmi.lobby.players.title"), FONT_SMALL, buttonColor);
		buttonPlayers->block(!host);
	}

	if(GAME->server().mi)
		tabOpt->recreate();

	updateStartButtonState();
}

void CLobbyScreen::toggleChat()
{
	if(!buttonChat)
		return;

	card->toggleChat();
	if(card->showChat)
		buttonChat->setTextOverlay(LIBRARY->generaltexth->allTexts[531], FONT_SMALL, Colors::WHITE);
	else
		buttonChat->setTextOverlay(LIBRARY->generaltexth->allTexts[532], FONT_SMALL, Colors::WHITE);
}

void CLobbyScreen::updateAfterStateChange()
{
	OBJECT_CONSTRUCTION;
	onRemoteClientLobbyStateChanged();
	const bool shouldFilterByPlayerCount = screenType == ESelectionScreen::newGame && GAME->server().loadMode == ELoadMode::MULTI;
	const size_t requiredHumanPlayers = shouldFilterByPlayerCount ? std::max<size_t>(2, GAME->server().playerNames.size()) : 0;
	if(!compatibilityFilterInitialized || (shouldFilterByPlayerCount && requiredHumanPlayers != lastRequiredHumanPlayers))
	{
		tabSel->rememberCurrentSelection();
		tabSel->filter(-1, requiredHumanPlayers);
		tabSel->restoreLastSelection();
		updateCompatibilityNotice(requiredHumanPlayers);
		compatibilityFilterInitialized = true;
		lastRequiredHumanPlayers = requiredHumanPlayers;
	}

	if(isBattleSetup() && !tabBattleOnlyMode)
	{
		tabBattleOnlyMode = std::make_shared<BattleOnlyModeTab>();
		tabBattleOnlyMode->setEnabled(false);

		// Make sure scenario selection is centered
		if(settings["general"]["enableUiEnhancements"].Bool())
		{
			if((screenType == ESelectionScreen::newGame || screenType == ESelectionScreen::loadGame) && !ENGINE->isDemoData())
				tabBattleOnlyMode->moveBy(Point(19, 0));
		}

		toggleTab(tabBattleOnlyMode);
	}

	if(defaults && GAME->server().isHost())
		defaults->update(*GAME->server().si);

	if(GAME->server().mi && tabOpt)
		tabOpt->recreate();
	LobbyOptionsWindow::refreshOpened();

	updateStartButtonState();
	if(!isBattleSetup())
		card->changeSelection();

	if(curTab && curTab == tabRand && GAME->server().si->mapGenOptions)
		tabRand->setMapGenOptions(GAME->server().si->mapGenOptions);
}

const StartInfo * CLobbyScreen::getStartInfo()
{
	return GAME->server().si.get();
}

const CMapInfo * CLobbyScreen::getMapInfo()
{
	return GAME->server().mi.get();
}
