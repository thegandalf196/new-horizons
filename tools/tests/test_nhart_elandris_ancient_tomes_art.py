"""Elandris's Connoisseur of Ancient Tomes icon: exact additive wave, provenance and native pixels."""
import copy
import json
from pathlib import Path
import unittest
from tools.tests.nhart_elandris_ancient_tomes_art import (
    EXPECTED, elandris_ancient_tomes_wave, validate_elandris_ancient_tomes)
from tools.tests.nhart_test_resources import entries_before_wave, later_art_waves, read_resource

ROOT = Path(__file__).resolve().parents[2]
MANIFEST = ROOT / 'assets/new-horizons/runtime-art-manifest.json'


def manifest_entries():
    return json.loads(MANIFEST.read_text())['entries']


class ElandrisAncientTomesArtTest(unittest.TestCase):
    def test_exact_selected_native_resources(self):
        waves = later_art_waves()
        wave = elandris_ancient_tomes_wave(waves)
        validate_elandris_ancient_tomes(wave, manifest_entries(), read_resource)
        self.assertEqual(wave['entryCount'] - wave['baselineCount'], 4)
        self.assertEqual(set(wave['resources']), EXPECTED)
        before = entries_before_wave(manifest_entries(), waves, waves.index(wave))
        self.assertFalse({row['resource'] for row in before} & EXPECTED)

    def test_incomplete_wave_or_changed_pixels_are_rejected(self):
        wave = elandris_ancient_tomes_wave(later_art_waves())
        for field in ('resources', 'baselineEntriesSha256', 'newArchiveSha256', 'replacedEntries'):
            changed = copy.deepcopy(wave); changed[field] = [{'resource': 'x'}] if field == 'replacedEntries' else []
            with self.subTest(field=field), self.assertRaises(ValueError):
                elandris_ancient_tomes_wave([changed])
        for waves in ([], [wave, wave]):
            with self.assertRaises(ValueError):
                elandris_ancient_tomes_wave(waves)
        with self.assertRaises(ValueError):
            validate_elandris_ancient_tomes(wave, manifest_entries(), lambda _: b'changed')
        entries = manifest_entries()
        for row in entries:
            if row['resource'] in EXPECTED:
                row['approval'] = 'Unreviewed'
        with self.assertRaises(ValueError):
            validate_elandris_ancient_tomes(wave, entries, read_resource)


if __name__ == '__main__':
    unittest.main()
