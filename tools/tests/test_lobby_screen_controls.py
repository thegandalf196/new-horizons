# SPDX-License-Identifier: GPL-2.0-or-later
"""Source guards for lobby mode, button placement and setup order."""
from pathlib import Path
import unittest


LOBBY = Path(__file__).resolve().parents[2] / 'client/lobby'
SCREEN = (LOBBY / 'CLobbyScreen.cpp').read_text(encoding='utf-8')
LAYOUT = (LOBBY / 'LobbyScreenLayout.h').read_text(encoding='utf-8')


def method(name):
    return SCREEN.split('CLobbyScreen::' + name + '(', 1)[1].split('\n}', 1)[0]


class LobbyScreenControlsTest(unittest.TestCase):
    def ordered(self, body, *events):
        offset = 0
        for event in events:
            offset = body.index(event, offset) + len(event)

    def test_chat_precedes_options_and_mask_follows_centering(self):
        self.ordered(method('CLobbyScreen'), 'OBJECT_CONSTRUCTION;', 'curTab = tabSel;',
                     'if(screenType != ESelectionScreen::campaignList && isMultiplayerNetworkLobby() && !ENGINE->isRoeData())',
                     'buttonChat = std::make_shared<CButton>(Point(619, 105)', 'card->showChat ?',
                     'createModeControls(screenType);', 'buttonStart->block(true);', 'buttonBack =',
                     'sendClientDisconnecting();', 'close();', 'if (wasInLobbyRoom)',
                     'settings["general"]["enableUiEnhancements"]', 'ESelectionScreen::loadGame) && !ENGINE->isDemoData()',
                     'lobbyScreenLayout::centerScenarioSelection(children, background);', 'if(hideScreen)',
                     'blackScreen->addBox(', 'onRemoteClientLobbyStateChanged();')
        self.ordered(LAYOUT, 'NEW_HORIZONS_OPTIONS_BUTTON(619, 510)', 'EXTRA_OPTIONS_BUTTON(619, 105)',
                     'EXTRA_OPTIONS_BUTTON_WITH_CHAT(619, 485)', 'contentOffset(19, 0)',
                     'if(!child || child == background.get())', 'continue;', 'child->moveBy(contentOffset);')

    def test_only_new_and_load_get_scenario_tabs(self):
        self.ordered(method('createScenarioTabs'), 'tabOpt =', 'if(!ENGINE->isRoeData())', 'tabTurnOptions =',
                     'tabExtraOptions =', 'tabNewHorizonsOptions =')
        new, rest = method('createModeControls').split('case ESelectionScreen::loadGame:')
        load, campaign = rest.split('case ESelectionScreen::campaignList:')
        self.ordered(new, 'case ESelectionScreen::newGame:', 'createScenarioTabs();', 'tabRand =',
                     'if(!ENGINE->isRoeData())', 'buttonRMG =', 'card->iconDifficulty->addCallback(',
                     'EShortcut::LOBBY_BEGIN_STANDARD_GAME', 'createScenarioButtons(screenType);', 'break;')
        self.ordered(load, 'createScenarioTabs();', 'EShortcut::LOBBY_LOAD_GAME',
                     'createScenarioButtons(screenType);', 'break;')
        self.assertNotIn('tabRand', load + campaign)
        self.assertNotIn('createScenario', campaign)
        self.ordered(campaign, 'tabSel->callOnSelect =', '&CLobbyScreen::start, this, true',
                     'EShortcut::LOBBY_BEGIN_CAMPAIGN', 'break;')

    def test_map_and_battle_callbacks_remain_deferred(self):
        buttons = method('createScenarioButtons')
        self.ordered(buttons, 'tabSel->callOnSelect = [this]', 'setMapInfo(mapInfo, nullptr);',
                     'if(curTab != tabBattleOnlyMode)', 'updateStartButtonState();',
                     'buttonSelect->addCallback([this]', 'toggleTab(tabSel);', 'getMapInfo()->isRandomMap',
                     'setMapInfo(tabSel->getSelectedMapInfo());', 'buttonOptions =',
                     'if(screenType == ESelectionScreen::newGame && !ENGINE->isDemoData())',
                     'buttonBattleMode =', '[this](){', 'updateAfterStateChange();', 'toggleTab(tabBattleOnlyMode);',
                     'buttonChat ? EXTRA_OPTIONS_BUTTON_WITH_CHAT : EXTRA_OPTIONS_BUTTON',
                     'NEW_HORIZONS_OPTIONS_BUTTON', '&CLobbyScreen::toggleTab, this, tabNewHorizonsOptions')
        self.assertIn('buttonNewHorizonsOptions->block(!host);', method('toggleMode'))
