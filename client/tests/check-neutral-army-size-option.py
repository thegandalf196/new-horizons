#!/usr/bin/env python3
"""Source contract for the scenario-only neutral-size and Leadership rows of the NH Options tab.

These checks do not construct widgets or establish rendered acceptance.
"""
from pathlib import Path
import json
import re
import unittest

ROOT = Path(__file__).resolve().parents[2]


def body(source, signature):
    match = re.search(re.escape(signature) + r"\s*\{", source)
    if match is None:
        raise AssertionError("Missing callback: " + signature)
    start = match.end()
    depth = 1
    index = start
    while depth:
        depth += (source[index] == "{") - (source[index] == "}")
        index += 1
    return source[start:index - 1]


class NewHorizonsOptionsRowsTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tab = (ROOT / "client/lobby/NewHorizonsOptionsTab.cpp").read_text()
        cls.rows = (ROOT / "client/lobby/NewHorizonsOptionsRows.cpp").read_text()
        cls.text = json.loads((ROOT / "Mods/vcmi/Content/config/translations/english.json").read_text())

    def test_neutral_row_covers_every_admitted_percentage(self):
        row = body(self.tab, "void NewHorizonsOptionsTab::addNeutralArmyRow()")
        self.assertIn("row.positions = 100;", row)
        self.assertIn("info.neutralArmySizePercent = position + 1;", row)
        self.assertIn("info.validateNeutralArmySize();", row)
        self.assertIn("position < 0 || position >= 100", row)
        self.assertIn('"vcmi.optionsTab.neutralArmySize.saved"', row)
        self.assertIn("EStartMode::LOAD_GAME", row)

    def test_only_a_fresh_host_new_game_can_submit(self):
        gate = body(self.rows, "bool NewHorizonsOptionsRow::canChangeStartOptions()")
        for text in ["ESelectionScreen::newGame", "EStartMode::NEW_GAME", "isHost()", "!GAME->server().battleMode"]:
            self.assertIn(text, gate)
        submit = body(self.rows, "void NewHorizonsOptionsRow::submit(const std::function<void(ExtraOptionsInfo &)> & change)")
        self.assertLess(submit.index("canChangeStartOptions()"), submit.index("setExtraOptionsInfo(info)"))

    def test_refresh_is_silent_and_read_only_events_are_disabled(self):
        refresh = body(self.rows, "void NewHorizonsSliderRow::refresh(const StartInfo & start, bool editable)")
        self.assertIn("slider->scrollTo(position, false);", refresh)
        self.assertIn("slider->block(!editable);", refresh)
        self.assertIn("slider->setInputEnabled(editable);", refresh)
        self.assertNotIn("setExtraOptionsInfo", refresh)

    def test_slider_offers_off_soft_and_hard_without_a_developer_flag(self):
        modes = body(self.tab, "std::vector<LeadershipMode> NewHorizonsOptionsTab::selectableModes()")
        self.assertIn("{LeadershipMode::NO, LeadershipMode::SOFT, LeadershipMode::HARD}", modes)
        self.assertNotIn("NH_DEV_LEADERSHIP_HARD", self.tab)

    def test_texts_exist(self):
        for key in ["vcmi.optionsTab.neutralArmySize.title", "vcmi.optionsTab.neutralArmySize.default",
                    "vcmi.optionsTab.neutralArmySize.saved", "vcmi.optionsTab.leadershipMode.title",
                    "vcmi.optionsTab.leadershipMode.no", "vcmi.optionsTab.leadershipMode.soft",
                    "vcmi.optionsTab.leadershipMode.hard", "vcmi.optionsTab.newHorizonsOptions.hover",
                    "vcmi.optionsTab.newHorizonsOptions.help"]:
            self.assertIn(key, self.text)
        for wording in ["maps may override", "round up", "existing saves"]:
            self.assertIn(wording, self.text["vcmi.optionsTab.neutralArmySize.help"])


if __name__ == "__main__":
    unittest.main()
