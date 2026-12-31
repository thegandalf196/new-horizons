#!/usr/bin/env python3
"""Source contract for the scenario-only neutral-size and Leadership rows of the NH Options tab.

These checks do not construct widgets or establish rendered acceptance.
"""
from pathlib import Path
import json
import unittest

ROOT = Path(__file__).resolve().parents[2]


class NewHorizonsOptionsRowsTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.text = json.loads((ROOT / "Mods/vcmi/Content/config/translations/english.json").read_text())


    def test_texts_exist(self):
        for key in ["vcmi.optionsTab.neutralArmySize.title", "vcmi.optionsTab.neutralArmySize.default",
                    "vcmi.optionsTab.neutralArmySize.saved", "vcmi.optionsTab.leadershipMode.title",
                    "vcmi.optionsTab.leadershipMode.no", "vcmi.optionsTab.leadershipMode.soft",
                    "vcmi.optionsTab.leadershipMode.hard", "vcmi.optionsTab.newHorizonsOptions.hover",
                    "vcmi.optionsTab.newHorizonsOptions.help"]:
            self.assertIn(key, self.text)
        for wording in ["%d%", "a map can set its own", "rounded up", "Right-click"]:
            self.assertIn(wording, self.text["vcmi.optionsTab.neutralArmySize.help"])
        for wording in ["No guard is added or removed", "saved game keeps", "{Monster strength}"]:
            self.assertIn(wording, self.text["vcmi.optionsTab.neutralArmySize.details"])

    def test_leadership_modes_show_their_player_names(self):
        # Owner decision 2026-12-24: the keys stay no/soft/hard, players read these names.
        self.assertEqual(self.text["vcmi.optionsTab.leadershipMode.no"], "Off")
        self.assertEqual(self.text["vcmi.optionsTab.leadershipMode.soft"], "Soft")
        self.assertEqual(self.text["vcmi.optionsTab.leadershipMode.hard"], "Hard")
        self.assertTrue(self.text["vcmi.optionsTab.leadershipMode.hard.help"].startswith("The default."))


if __name__ == "__main__":
    unittest.main()
