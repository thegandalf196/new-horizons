"""Elementalist portraits: one exact, additive owner selection over the external originals."""
import copy
import json
from pathlib import Path
import unittest
from tools.tests.nhart_elementalist_portraits import (FAMILY, HEROES, elementalist_portrait_wave, portraits,
                                           validate_elementalist_portraits)
from tools.tests.nhart_test_resources import entries_before_wave, later_art_waves, read_resource, resource_before_wave

ROOT = Path(__file__).resolve().parents[2]
MANIFEST = ROOT / 'assets/new-horizons/runtime-art-manifest.json'


def manifest_entries():
    return json.loads(MANIFEST.read_text())['entries']


class ElementalistPortraitTest(unittest.TestCase):
    def test_selected_heroes_are_a_new_exact_selection(self):
        waves = later_art_waves()
        wave = elementalist_portrait_wave(waves)
        validate_elementalist_portraits(wave, manifest_entries(), read_resource)
        index = waves.index(wave)
        self.assertEqual(len(portraits()), 2 * len(HEROES))
        self.assertFalse({row['resource'] for row in entries_before_wave(manifest_entries(), waves, index)} & set(portraits()))
        self.assertEqual(sorted(row['resource'] for row in manifest_entries() if row['family'] == FAMILY), sorted(portraits()))
        for name in portraits():
            self.assertEqual(resource_before_wave(name, waves, index), read_resource(name))

    def test_changed_rows_bytes_or_wave_are_rejected(self):
        wave = elementalist_portrait_wave(later_art_waves())
        for resource, field in (('DATA/hpl000el.png', 'origin'), ('DATA/hps005el.png', 'approval'),
                                ('DATA/hpl007el.png', 'selection'), ('DATA/hps004el.png', 'source')):
            entries = manifest_entries()
            next(row for row in entries if row['resource'] == resource)[field] = 'Unreviewed'
            with self.subTest(resource=resource, field=field), self.assertRaises(ValueError):
                validate_elementalist_portraits(wave, entries, read_resource)
        with self.assertRaises(ValueError):
            validate_elementalist_portraits(
                wave, [row for row in manifest_entries() if row['resource'] != 'DATA/hpl005el.png'], read_resource)
        with self.assertRaises(ValueError):
            validate_elementalist_portraits(wave, manifest_entries(), lambda _: b'changed')
        for field in ('resources', 'replacedEntries', 'newArchiveSha256', 'elementalistPortraitArtwork'):
            changed = copy.deepcopy(wave)
            changed[field] = [{'resource': 'DATA/hpl000el.png'}] if field == 'replacedEntries' else []
            with self.subTest(field=field), self.assertRaises(ValueError):
                elementalist_portrait_wave([changed])
        for waves in ([], [wave, wave]):
            with self.assertRaises(ValueError):
                elementalist_portrait_wave(waves)


if __name__ == '__main__':
    unittest.main()
