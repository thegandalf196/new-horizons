/*
 * CLobbyScreen.h, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "CSelectionBase.h"

class CBonusSelection;
class GraphicalPrimitiveCanvas;
class LobbyDefaultsKeeper;

class CLobbyScreen final : public CSelectionBase
{
public:
	CLobbyScreen(ESelectionScreen type, bool hideScreen = false);
	~CLobbyScreen();
	void toggleTab(std::shared_ptr<CIntObject> tab) final;
	CButton & mainButton() final;
	void start(bool campaign);
	void startCampaign();
	void startScenario(bool allowOnlyAI = false);
	void toggleMode(bool host);
	void toggleChat();

	void updateAfterStateChange();
	void onRemoteClientLobbyStateChanged();

	const CMapInfo * getMapInfo() final;
	const StartInfo * getStartInfo() final;

	std::shared_ptr<CBonusSelection> bonusSel;

private:
	std::shared_ptr<CButton> buttonChat;
	std::shared_ptr<CButton> buttonNext;
	std::shared_ptr<CButton> buttonPlayers;
	std::shared_ptr<CButton> buttonTournament;
	std::shared_ptr<CButton> buttonLobbyOptions;
	std::unique_ptr<LobbyDefaultsKeeper> defaults;
	/// Where BACK returns to from the players of a new game.
	std::shared_ptr<CIntObject> lastMapTab;
	std::shared_ptr<GraphicalPrimitiveCanvas> blackScreen;

	bool waitingForPlayersMessageShown = false;
	bool compatibilityFilterInitialized = false;
	size_t lastRequiredHumanPlayers = 0;
	std::string lastCompatibilityNotice;

	void createModeControls(ESelectionScreen screenType);
	void createMapButtons();
	void createMatchButtons();

	/// A new game first chooses its map, and then its players and options. Every other lobby has one step.
	bool hasTwoSteps() const;
	bool isMapStep() const;
	void showStep();
	void back();
	void selectMap(const std::shared_ptr<CMapInfo> & map);

	bool isBattleSetup() const;
	bool isMultiplayerNetworkLobby() const;
	bool isMultiplayerHost() const;
	bool canStartLobbyGame() const;
	bool isLanOrOnlineMultiplayerHost() const;
	void updateCompatibilityNotice(size_t requiredHumanPlayers);
	void updateHostLobbyChatState();
	void updateStartButtonState();
};
