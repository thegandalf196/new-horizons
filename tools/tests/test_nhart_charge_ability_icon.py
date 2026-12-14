"""Charge ability icon: an exact, additive selection bound to JOUSTING."""
import copy
import json
from pathlib import Path
import unittest
from tools.tests.nhart_charge_ability_icon import (FAMILY, RESOURCE, charge_ability_wave, jousting_icon,
                                        validate_charge_ability_icon)
from tools.tests.nhart_test_resources import entries_before_wave, later_art_waves, read_resource, resource_before_wave

ROOT = Path(__file__).resolve().parents[2]
MANIFEST = ROOT / 'assets/new-horizons/runtime-art-manifest.json'


def manifest_entries():
    return json.loads(MANIFEST.read_text())['entries']


class ChargeAbilityIconTest(unittest.TestCase):
    def test_icon_is_a_new_exact_selection_bound_to_jousting(self):
        waves = later_art_waves()
        wave = charge_ability_wave(waves)
        validate_charge_ability_icon(wave, manifest_entries(), read_resource)
        index = waves.index(wave)
        self.assertNotIn(RESOURCE, {row['resource'] for row in entries_before_wave(manifest_entries(), waves, index)})
        self.assertEqual(resource_before_wave(RESOURCE, waves, index), read_resource(RESOURCE))
        self.assertEqual(jousting_icon(), 'NH_ability_charge.png')
        # The Charge! Order keeps its own art; the ability card no longer borrows it.
        self.assertNotEqual(read_resource(RESOURCE), read_resource('SPRITES/NH_charge_normal.png'))

    def test_changed_rows_bytes_binding_or_wave_are_rejected(self):
        wave = charge_ability_wave(later_art_waves())
        for field in ('origin', 'approval', 'source', 'family'):
            entries = manifest_entries()
            next(row for row in entries if row['resource'] == RESOURCE)[field] = 'Unreviewed'
            with self.subTest(field=field), self.assertRaises(ValueError):
                validate_charge_ability_icon(wave, entries, read_resource)
        with self.assertRaises(ValueError):
            validate_charge_ability_icon(wave, [row for row in manifest_entries() if row['resource'] != RESOURCE],
                                         read_resource)
        with self.assertRaises(ValueError):
            validate_charge_ability_icon(wave, manifest_entries(), lambda _: b'changed')
        with self.assertRaises(ValueError):
            validate_charge_ability_icon(wave, manifest_entries(), read_resource, binding='NH_charge_icon.png')
        for field in ('resources', 'replacedEntries', 'newArchiveSha256', 'chargeAbilityArtwork'):
            changed = copy.deepcopy(wave)
            changed[field] = [{'resource': RESOURCE}] if field == 'replacedEntries' else []
            with self.subTest(field=field), self.assertRaises(ValueError):
                charge_ability_wave([changed])
        for waves in ([], [wave, wave]):
            with self.assertRaises(ValueError):
                charge_ability_wave(waves)
        self.assertEqual(sum(row['family'] == FAMILY and row['resource'] == RESOURCE
                             for row in manifest_entries()), 1)


if __name__ == '__main__':
    unittest.main()
