# SPDX-License-Identifier: GPL-2.0-or-later
"""Source guards for shared Hero Action availability in the Orders UI."""
from pathlib import Path
import unittest
from tools.tests.test_new_horizons_perfect_moment_client import function

BATTLE = Path(__file__).resolve().parents[2] / 'client/battle'

class SharedHeroActionClientTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.interface=(BATTLE/'BattleInterface.cpp').read_text()
        cls.panel=(BATTLE/'BattleHeroActionWindow.cpp').read_text()
        cls.availability=(BATTLE/'BattleHeroActionAvailability.cpp').read_text()
        cls.controller=(BATTLE/'BattleActionsController.cpp').read_text()
        cls.window=(BATTLE/'BattleWindow.cpp').read_text()

    def test_current_ui_has_no_retired_mandatory_order_choice(self):
        for source in (self.interface,self.panel,self.availability,self.controller,self.window):
            for retired in ('battleHasPendingDoubleCommand','presentPendingHeroOrderChoice',
                            'Double Command: choose a different Order now'):
                self.assertNotIn(retired,source)

    def test_display_names_the_shared_action_without_refilling_a_command_pool(self):
        body=function(self.availability,'void BattleHeroActionWindow::refresh()')
        self.assertIn('refreshCommandButtons(owner, hero)',body)
        self.assertIn('commandUnavailableReason(*owner)',body)
        self.assertIn('Uses the shared Hero Action; no Mana or Command is spent.',self.availability)
        self.assertEqual(self.panel.count('Orders use the shared Hero Action; no Mana or Command is spent.'),2)
        for token in ('getCommandResources(', 'resources.remaining', 'resources.maximum',
                      'newHorizonsCommand::available(', 'Each Order costs 1 Command'):
            self.assertNotIn(token,self.availability)
            self.assertNotIn(token,self.panel)
        self.assertNotIn('initialize',body)
        self.assertNotIn('remaining =',body)

    def test_shared_action_exhaustion_precedes_target_enumeration(self):
        reason=function(self.availability,'std::string commandUnavailableReason(')
        self.assertIn('if(callback->battleHeroActionAllowanceCounts(side).heroActions == 0)\n'
                      '\t\treturn "The shared Hero Action has already been spent this round.";',reason)
        body=function(self.availability,'bool BattleHeroActionWindow::refreshCommandButtons')
        self.assertLess(body.index('const auto commonReason = commandUnavailableReason(*owner)'),
                        body.index('const bool commonAvailable = commonReason.empty()'))
        self.assertLess(body.index('commonReason.empty()'),body.index('battleGetHeroCommandTargets'))
        self.assertIn('const bool targetReady = commonAvailable && supported && targeted\n'
                      '\t\t\t&& callback->battleCanBeginHeroCommand(side, entry.first)',body)
        self.assertIn('const bool hasTargets = commonAvailable && supported && targeted\n'
                      '\t\t\t&& !callback->battleGetHeroCommandTargets(side, entry.first).empty()',body)

    def test_spell_availability_is_checked_separately_from_orders(self):
        body=function(self.availability,'void BattleHeroActionWindow::refresh()')
        self.assertIn('callback->battleCanCastSpell(hero, spells::Mode::HERO)',body)
        self.assertIn('spellButton->block(!canAct || !canSpell)',body)
        self.assertNotIn('spellButton->block(!anyCommand',body)

    def test_dialog_cancel_is_enabled_and_spends_nothing(self):
        body=function(self.panel,'void BattleHeroActionWindow::cancelSelection()')
        self.assertIn('close();',body)
        for mutation in ('sendCommand','giveCommand','battleMake','consume','spend'):
            self.assertNotIn(mutation+'(',body)
        refresh=function(self.availability,'void BattleHeroActionWindow::refresh()')
        self.assertIn('cancel->block(false)',refresh)

    def test_right_click_and_escape_cancel_targeting_without_reopening(self):
        body=function(self.controller,'void BattleActionsController::onHexRightClicked')
        begin=body.index('if(heroOrderTargetingModeActive())')
        cancel=body[begin:body.index('if(repeatedPlacementModeActive())',begin)]
        self.assertIn('cancelHeroOrderTargeting();',cancel)
        self.assertIn('return;',cancel)
        self.assertNotIn('sendCommand',cancel)
        self.assertNotIn('giveCommand',cancel)
        begin=self.window.index('addShortcut(EShortcut::GLOBAL_CANCEL')
        shortcut=self.window[begin:self.window.index('setShortcutBlocked',begin)]
        self.assertIn('endCastingSpell();',shortcut)
        ending=function(self.controller,'void BattleActionsController::endCastingSpell()')
        self.assertIn('cancelHeroOrderTargeting();',ending)

if __name__=='__main__':unittest.main()
