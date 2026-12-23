#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Guard the artifacts whose effect names a spell or a rule that New Horizons replaced."""
import unittest

from test_new_horizons_content import load

OVERLAY = 'Mods/new-horizons/Content/config/artifacts/repairedArtifacts.json'
NAMES = {
    'new-horizons:plague': 'Plague',
    'new-horizons:lifeDrain': 'Life Drain',
    'new-horizons:holyWrath': 'Holy Wrath',
    'new-horizons:puppetMaster': 'Puppet Master',
    'new-horizons:polymorph': 'Polymorph',
    'new-horizons:frailty': 'Frailty',
}


class NewHorizonsRepairedArtifactTest(unittest.TestCase):
    def setUp(self):
        self.overlay = load(OVERLAY)
        self.base = load('config/artifacts.json')

    def bonuses(self, artifact):
        return {key: bonus for key, bonus in self.overlay[artifact].get('bonuses', {}).items() if bonus}

    def test_every_entry_changes_a_known_artifact_and_describes_it(self):
        for artifact, entry in self.overlay.items():
            with self.subTest(artifact=artifact):
                self.assertIn(artifact.removeprefix('core:'), self.base)
                self.assertTrue(entry['text']['description'].startswith('While equipped, '))

    def test_descriptions_name_the_spells_of_the_effects(self):
        for artifact in self.overlay:
            for bonus in self.bonuses(artifact).values():
                if bonus.get('subtype') in NAMES:
                    self.assertIn(NAMES[bonus['subtype']], self.overlay[artifact]['text']['description'])

    def test_opening_spells_last_three_rounds(self):
        armor = self.overlay['core:armorOfTheDamned']
        self.assertIsNone(armor['bonuses']['weakness'])
        self.assertEqual({bonus['val'] for bonus in self.bonuses('core:armorOfTheDamned').values()}, {3})
        self.assertIn('for 3 rounds', armor['text']['description'])

    def test_quiet_eye_follows_the_attribute_scale(self):
        ring = self.overlay['core:quietEyeOfTheDragon']
        for key, base in self.base['quietEyeOfTheDragon']['instanceBonuses'].items():
            self.assertEqual(ring['instanceBonuses'][key]['val'], base['val'] * 5)

    def test_necromancy_descriptions_state_the_points(self):
        for key in ('amuletOfTheUndertaker', 'vampiresCowl', 'deadMansBoots'):
            points = self.base[key]['bonuses']['necromancy']['val']
            self.assertIn(f'raises {points} percentage points more', self.overlay['core:' + key]['text']['description'])


if __name__ == '__main__':
    unittest.main()
