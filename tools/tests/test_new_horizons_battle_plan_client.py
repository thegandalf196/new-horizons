# SPDX-License-Identifier: GPL-2.0-or-later
"""Guard ordinary Order access and cancellation after the opening chooser retired."""

from pathlib import Path
import unittest

from tools.tests.test_new_horizons_perfect_moment_client import function


BATTLE = Path(__file__).resolve().parents[2] / "client/battle"


class BattlePlanClientTest(unittest.TestCase):
    def test_ordinary_order_panel_replaces_the_automatic_opening_choice(self):
        source = (BATTLE / "BattleWindow.cpp").read_text()
        body = function(source, "void BattleWindow::bOrdersf()")
        for token in ("CPlayerInterface::battleInt.get() != &owner", "owner.curInt->isAutoFightOn",
                      "!owner.getBattle()->battleUsesHeroCommands()", "heroSpellcastingModeActive()",
                      "!owner.makingTurn()", "owner.isDeploymentPhase()", "!owner.currentHero()"):
            self.assertLess(body.index(token), body.index("cancelHeroOrderTargeting();"))
        self.assertLess(body.index("cancelHeroOrderTargeting();"),
                        body.index("createAndPushWindow<BattleHeroActionWindow>(CPlayerInterface::battleInt, true)"))
        self.assertNotIn("hasActivePerk", body)
        self.assertNotIn("battleMake", body)

    def test_no_opening_or_crisis_declaration_can_block_cancel(self):
        for name in ("BattleInterface", "BattleHeroActionWindow", "BattleHeroActionAvailability",
                     "BattleActionsController", "BattleWindow"):
            source = (BATTLE / (name + ".cpp")).read_text()
            for token in ("battleHasPendingPreCombatOrder", "pendingPreCombatOrder", "pendingCrisis",
                          "getCrisisCommandState", "Battle Plan: choose a free opening Order now"):
                self.assertNotIn(token, source, name)
        availability = (BATTLE / "BattleHeroActionAvailability.cpp").read_text()
        refresh = function(availability, "void BattleHeroActionWindow::refresh()")
        self.assertEqual(refresh.count("cancel->block("), 1)
        self.assertIn("cancel->block(false)", refresh)

    def test_panel_cancel_closes_without_dispatching_a_crisis_decline(self):
        source = (BATTLE / "BattleHeroActionWindow.cpp").read_text()
        cancel = function(source, "void BattleHeroActionWindow::cancelSelection()")
        self.assertEqual(cancel.split("//", 1)[0].strip(), "close();")
        for token in ("makeNoAction", "battleMake", "sendCommand", "giveCommand", "if("):
            self.assertNotIn(token, cancel)

    def test_right_click_cancels_an_ordinary_target_without_reopening(self):
        source = (BATTLE / "BattleActionsController.cpp").read_text()
        body = function(source, "void BattleActionsController::onHexRightClicked")
        cancel = function(body, "if(heroOrderTargetingModeActive())")
        self.assertIn("cancelHeroOrderTargeting();", cancel)
        self.assertTrue(cancel.rstrip().endswith("return;"))
        for token in ("battleMake", "sendCommand", "createAndPushWindow<BattleHeroActionWindow>"):
            self.assertNotIn(token, cancel)

    def test_escape_clears_the_ordinary_target_and_preserves_the_separate_prayer_path(self):
        source = (BATTLE / "BattleWindow.cpp").read_text()
        shortcut = function(source, "addShortcut(EShortcut::GLOBAL_CANCEL")
        self.assertEqual(shortcut.strip(), "this->owner.actionsController->endCastingSpell();")
        controller = (BATTLE / "BattleActionsController.cpp").read_text()
        ending = function(controller, "void BattleActionsController::endCastingSpell()")
        self.assertIn("cancelHeroOrderTargeting();", ending)
        targeting = (BATTLE / "BattleHeroOrderTargeting.cpp").read_text()
        cancel = function(targeting, "void BattleActionsController::cancelHeroOrderTargeting()")
        # A previously chosen Order can still be issued when only its optional prayer is declined.
        self.assertIn("std::exchange(prayerRecipientTargeting, nullptr)", cancel)
        self.assertIn("if(prayer)\n\t\tprayer->deliver(prayer->conclude());", cancel)
        for token in ("selectedHeroOrderCommand.reset()", "heroOrderTargetingFirst.reset()"):
            self.assertLess(cancel.index(token), cancel.index("prayer->deliver("))
        for token in ("battleMake", "sendCommand", "giveCommand", "presentPendingHeroOrderChoice"):
            self.assertNotIn(token, ending)
            self.assertNotIn(token, cancel)


if __name__ == "__main__":
    unittest.main()
