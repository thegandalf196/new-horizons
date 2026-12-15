#!/usr/bin/env python3
"""Static binding guard; not compiled or rendered Freezing Touch acceptance."""
from pathlib import Path
import json
import unittest

ROOT = Path(__file__).resolve().parents[2]
TEXTS = json.loads((ROOT / "config/newHorizonsCombatTexts.json").read_text())


class SoulHarvestHelpBindingTest(unittest.TestCase):


    def test_truthful_help_and_shipped_translation_mirror(self):
        translations = json.loads((ROOT / "Mods/new-horizons/mod.json").read_text())['translations']
        for suffix in ('compact', 'help'):
            key = 'new-horizons.creature.soulHarvest.' + suffix
            self.assertIn('%count%', TEXTS[key])
            self.assertEqual(translations[key], TEXTS[key])
            self.assertNotIn('per stack destroyed', TEXTS[key])
        for phrase in ('innate', 'enemy creature killed', 'physical attack or retaliation',
                       'Partial casualties count', 'only for this battle',
                       'Clones and summoned', 'Suppressed creature abilities',
                       'temporary battle forms', 'resurrected', 'never join the army'):
            self.assertIn(phrase, TEXTS['new-horizons.creature.soulHarvest.help'])


if __name__ == '__main__':
    unittest.main()
