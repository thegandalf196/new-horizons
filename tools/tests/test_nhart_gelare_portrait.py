"""Gelare portrait: an exact, additive owner selection over the external originals."""
import copy
import json
from pathlib import Path
import unittest
from tools.tests.nhart_gelare_portrait import FAMILY, PORTRAITS, gelare_portrait_wave, validate_gelare_portrait
from tools.tests.nhart_test_resources import entries_before_wave, later_art_waves, read_resource, resource_before_wave

ROOT = Path(__file__).resolve().parents[2]
MANIFEST = ROOT / 'assets/new-horizons/runtime-art-manifest.json'


def manifest_entries():
    return json.loads(MANIFEST.read_text())['entries']


class GelarePortraitTest(unittest.TestCase):
    def test_pair_is_a_new_exact_selection(self):
        waves = later_art_waves()
        wave = gelare_portrait_wave(waves)
        validate_gelare_portrait(wave, manifest_entries(), read_resource)
        index = waves.index(wave)
        self.assertFalse({row['resource'] for row in entries_before_wave(manifest_entries(), waves, index)} & set(PORTRAITS))
        self.assertEqual(sorted(row['resource'] for row in manifest_entries() if row['family'] == FAMILY), sorted(PORTRAITS))
        for name in PORTRAITS:
            self.assertEqual(resource_before_wave(name, waves, index), read_resource(name))

    def test_changed_rows_bytes_or_wave_are_rejected(self):
        wave = gelare_portrait_wave(later_art_waves())
        for resource, field in (('DATA/hpl006el.png', 'origin'), ('DATA/hps006el.png', 'approval'),
                                ('DATA/hps006el.png', 'source')):
            entries = manifest_entries()
            next(row for row in entries if row['resource'] == resource)[field] = 'Unreviewed'
            with self.subTest(resource=resource, field=field), self.assertRaises(ValueError):
                validate_gelare_portrait(wave, entries, read_resource)
        with self.assertRaises(ValueError):
            validate_gelare_portrait(wave, [row for row in manifest_entries() if row['resource'] != 'DATA/hpl006el.png'],
                                     read_resource)
        with self.assertRaises(ValueError):
            validate_gelare_portrait(wave, manifest_entries(), lambda _: b'changed')
        for field in ('resources', 'replacedEntries', 'newArchiveSha256', 'gelarePortraitArtwork'):
            changed = copy.deepcopy(wave)
            changed[field] = [{'resource': 'DATA/hpl006el.png'}] if field == 'replacedEntries' else []
            with self.subTest(field=field), self.assertRaises(ValueError):
                gelare_portrait_wave([changed])
        for waves in ([], [wave, wave]):
            with self.assertRaises(ValueError):
                gelare_portrait_wave(waves)


if __name__ == '__main__':
    unittest.main()
