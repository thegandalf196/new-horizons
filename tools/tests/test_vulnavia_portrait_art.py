"""Exact selected Vulnavia crops and rejection of altered distribution bytes."""
import copy
import json
from pathlib import Path
import unittest

from tools.tests.nhart_test_resources import read_resource
from tools.tests.nhart_vulnavia_portrait import EXPECTED, validate_vulnavia_portrait

ROOT = Path(__file__).resolve().parents[2]


class VulnaviaPortraitArtTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.entries = json.loads((ROOT / 'assets/new-horizons/runtime-art-manifest.json').read_bytes())['entries']
        waves = json.loads((ROOT / 'assets/new-horizons/runtime-art-additions.json').read_bytes())['waves']
        cls.wave = next(wave for wave in waves if 'heroPortraitArtwork' in wave)

    def test_selected_native_pair_and_provenance(self):
        validate_vulnavia_portrait(self.wave, self.entries, read_resource)

    def test_changed_payload_is_rejected(self):
        name = next(iter(EXPECTED))

        def changed_reader(resource):
            data = read_resource(resource)
            return data + b'changed' if resource == name else data

        with self.assertRaisesRegex(ValueError, 'bytes or provenance'):
            validate_vulnavia_portrait(self.wave, self.entries, changed_reader)

    def test_changed_selection_metadata_is_rejected(self):
        entries = copy.deepcopy(self.entries)
        row = next(row for row in entries if row['resource'] in EXPECTED)
        row['origin'] = 'Unreviewed replacement'
        with self.assertRaisesRegex(ValueError, 'bytes or provenance'):
            validate_vulnavia_portrait(self.wave, entries, read_resource)

    def test_changed_wave_or_resource_set_is_rejected(self):
        wave = copy.deepcopy(self.wave)
        wave['resources'].append('DATA/unreviewed.png')
        with self.assertRaisesRegex(ValueError, 'selection changed'):
            validate_vulnavia_portrait(wave, self.entries, read_resource)
