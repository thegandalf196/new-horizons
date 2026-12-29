#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Guard the complete New Horizons primary/Movement artifact overlay."""
import re
import unittest

from test_new_horizons_content import load


PRIMARY_NAMES = {
    'attack': 'Attack',
    'defence': 'Defense',
    'spellpower': 'Spell Power',
    'knowledge': 'Knowledge',
}
MOVEMENT_NAMES = {
    'heroMovementLand': 'land Movement',
    'heroMovementSea': 'sea Movement',
}
OVERLAY = 'Mods/new-horizons/Content/config/artifacts/scaledAttributesAndMovement.json'
ATTRIBUTE_BONUSES = {'PRIMARY_SKILL', 'SCHOOL_SPELL_POWER', 'SINGLE_SPELL_POWER',
                     'WEEKDAY_SPELL_POWER', 'FIRST_SPELL_POWER'}
MAXIMUM_GRANT = 3


def movement_inventory(artifacts):
    """Map artifact ID -> bonus ID -> (converted value, source bonus)."""
    inventory = {}
    for artifact_id, artifact in artifacts.items():
        for bonus_id, bonus in (artifact.get('bonuses') or {}).items():
            if bonus.get('type') != 'MOVEMENT' or bonus.get('subtype') not in MOVEMENT_NAMES:
                continue
            value = bonus['val']
            if value % 10:
                raise AssertionError(
                    f'{artifact_id}.{bonus_id}: Movement value {value} is not divisible by ten')
            inventory.setdefault('core:' + artifact_id, {})[bonus_id] = (value // 10, bonus)
    return inventory


def merge(target, patch):
    for key, value in patch.items():
        if isinstance(value, dict) and isinstance(target.get(key), dict):
            merge(target[key], value)
        else:
            target[key] = value


def effective_artifacts():
    """Artifacts as the game reads them: the core table with every module file merged on top."""
    result = {'core:' + key: value for key, value in load('config/artifacts.json').items()}
    for path in load('Mods/new-horizons/mod.json')['artifacts']:
        merge(result, load('Mods/new-horizons/Content/' + path))
    return result


class NewHorizonsArtifactScaleDataTest(unittest.TestCase):
    def test_overlay_converts_every_flat_movement_bonus(self):
        overlay = load(OVERLAY)
        inventory = movement_inventory(load('config/artifacts.json'))
        self.assertEqual(set(overlay), set(inventory) | {'core:armageddonsBlade', 'core:armorOfWonder'})
        for artifact_id, records in inventory.items():
            with self.subTest(artifact=artifact_id):
                self.assertEqual(overlay[artifact_id]['bonuses'],
                                 {key: {'val': value} for key, (value, _source) in records.items()})
                self._assert_description_matches_records(records, overlay[artifact_id]['text']['description'])

    def test_one_item_gives_at_most_three_points_of_an_attribute(self):
        found = 0
        for artifact_id, artifact in effective_artifacts().items():
            for table in ('bonuses', 'instanceBonuses'):
                for bonus_id, bonus in (artifact.get(table) or {}).items():
                    if (not bonus or bonus.get('type') not in ATTRIBUTE_BONUSES
                            or any('CREATURE' in str(limit) or 'DRAGON_NATURE' in str(limit)
                                   or 'HAS_ANOTHER' in str(limit) for limit in bonus.get('limiters', []))):
                        continue
                    found += 1
                    with self.subTest(artifact=artifact_id, bonus=bonus_id):
                        self.assertNotEqual(bonus.get('valueType'), 'PERCENT_TO_TARGET_TYPE')
                        self.assertLessEqual(1, abs(bonus['val']))
                        self.assertLessEqual(abs(bonus['val']), MAXIMUM_GRANT)
        self.assertGreater(found, 40)

    def test_armor_of_wonder_gives_one_point_of_each_attribute(self):
        entry = load(OVERLAY)['core:armorOfWonder']
        self.assertEqual(entry['bonuses'], {key: {'val': 1} for key in PRIMARY_NAMES})
        self.assertIn('four Primary Attributes by 1', entry['text']['description'])

    def test_vial_keeps_its_dragon_limited_primary_bonuses_out_of_the_overlay(self):
        vial = load('config/artifacts.json')['vialOfDragonBlood']['bonuses']
        self.assertEqual(set(vial), {'attack', 'defence'})
        for bonus in vial.values():
            self.assertEqual(bonus['type'], 'PRIMARY_SKILL')
            self.assertIn('DRAGON_NATURE', bonus['limiters'])
            self.assertEqual(bonus['val'], 5)

    def _assert_description_matches_records(self, records, description):
        for value, source in records.values():
            name = MOVEMENT_NAMES[source['subtype']]
            self.assertRegex(description, rf'(?i)\bincreases\b[^.]*\b{re.escape(name)}\b[^.]*\bby {value}\b')


if __name__ == '__main__':
    unittest.main()
