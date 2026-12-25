#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Limits that every artifact with a reworked effect keeps, and its text against its numbers."""
import unittest

from test_new_horizons_content import load

FOLDER = 'Mods/new-horizons/Content/'
OVERLAY = 'config/artifacts/reworkedArtifacts.json'
FLAT_ATTRIBUTE_LIMIT = 20      # one hero level
OWN_ATTRIBUTE_LIMIT = 30       # percent of the hero's own attribute, from all items together
RESISTANCE_LIMIT = 1500        # basis points, from one item


def merge(target, patch):
    for key, value in patch.items():
        if value is None:
            target.pop(key, None)
        elif isinstance(value, dict) and isinstance(target.get(key), dict):
            merge(target[key], value)
        else:
            target[key] = value
    return target


class ReworkedArtifactTest(unittest.TestCase):
    def setUp(self):
        self.overlay = load(FOLDER + OVERLAY)
        files = load('Mods/new-horizons/mod.json')['artifacts']
        self.assertEqual(files[-1], OVERLAY, 'the rework is applied last')
        artifacts = {'core:' + key: value for key, value in load('config/artifacts.json').items()}
        for path in files:
            for key, patch in load(FOLDER + path).items():
                merge(artifacts.setdefault(key, {}), patch)
        self.artifacts = {key: artifacts[key] for key in self.overlay}

    def bonuses(self, artifact):
        return self.artifacts[artifact].get('bonuses', {}).values()

    def test_every_entry_changes_a_known_artifact_and_describes_it(self):
        base = load('config/artifacts.json')
        for artifact, entry in self.overlay.items():
            with self.subTest(artifact=artifact):
                self.assertIn(artifact.removeprefix('core:'), base)
                self.assertTrue(entry['text']['description'].startswith('While equipped, '))

    def test_flat_attributes_stay_within_one_level(self):
        for artifact in self.artifacts:
            flat = sum(abs(bonus['val']) for bonus in self.bonuses(artifact)
                       if bonus['type'] == 'PRIMARY_SKILL' and bonus['valueType'] == 'BASE_NUMBER'
                       and not bonus.get('limiters'))
            self.assertLessEqual(flat, FLAT_ATTRIBUTE_LIMIT, artifact)

    def test_shares_of_an_attribute_count_only_what_the_hero_has_grown(self):
        total = {}
        for artifact in self.artifacts:
            for bonus in self.bonuses(artifact):
                if bonus['type'] != 'PRIMARY_SKILL' or bonus['valueType'] == 'BASE_NUMBER':
                    continue
                self.assertEqual(bonus['valueType'], 'PERCENT_TO_TARGET_TYPE', artifact)
                self.assertEqual(bonus['targetSourceType'], 'HERO_BASE_SKILL', artifact)
                total[bonus['subtype']] = total.get(bonus['subtype'], 0) + max(0, bonus['val'])
        for attribute, percent in total.items():
            self.assertLessEqual(percent, OWN_ATTRIBUTE_LIMIT, attribute)

    def test_resistance_of_one_item_stays_within_its_limit(self):
        for artifact in self.artifacts:
            for bonus in self.bonuses(artifact):
                if bonus['type'] == 'RESISTANCE':
                    self.assertLessEqual(bonus['val'], RESISTANCE_LIMIT, artifact)
                    self.assertEqual(bonus['valueType'], 'ADDITIVE_VALUE', artifact)

    def test_descriptions_state_every_number(self):
        for artifact in self.artifacts:
            text = self.artifacts[artifact]['text']['description']
            for bonus in self.bonuses(artifact):
                value = abs(bonus['val'])
                if bonus['type'].startswith('RESISTANCE'):
                    value //= 100
                if value:
                    self.assertRegex(text, rf'(?<!\d){value}(?!\d)', artifact)


if __name__ == '__main__':
    unittest.main()
