"""Focused package tests for the selected Magi, Terek and Plague graphics."""
import hashlib
import json
from pathlib import Path
import unittest

from tools.tests.nhart_reported_presentation import validate_reported_presentation
from tools.tests.nhart_test_resources import MANIFEST, entries_before_wave, later_art_waves, read_resource


class ReportedPresentationTest(unittest.TestCase):
    def test_selected_resources_and_predecessor(self):
        waves = later_art_waves()
        matches = [i for i, wave in enumerate(waves) if 'reportedPresentationFixes' in wave]
        self.assertEqual(len(matches), 1)
        index = matches[0]
        wave = waves[index]
        validate_reported_presentation(wave, read_resource)
        entries = entries_before_wave(json.loads(MANIFEST.read_bytes())['entries'], waves, index)
        self.assertEqual(len(entries), wave['baselineCount'])
        encoded = json.dumps(sorted(entries, key=lambda row: row['resource'].encode()), sort_keys=True,
                             separators=(',', ':')).encode()
        self.assertEqual(hashlib.sha256(encoded).hexdigest(), wave['baselineEntriesSha256'])
        self.assertEqual(wave['baselineArchiveSha256'], waves[index - 1]['newArchiveSha256'])

    def test_plague_uses_disease_impact(self):
        root = Path(__file__).resolve().parents[2]
        spells = json.loads((root / 'Mods/new-horizons/Content/config/spells/newHorizons.json').read_bytes())
        self.assertEqual(spells['plague']['animation']['hit'], ['SP05_'])
