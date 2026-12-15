"""Retired custom Spells/Cancel buttons: absent from pack and code, exact in history."""
import copy
import json
from pathlib import Path
import unittest
from tools.tests.nhart_retired_custom_buttons import (RESOURCES, custom_button_retirement_wave,
    validate_custom_button_retirement)
from tools.tests.nhart_test_resources import entries_before_wave, later_art_waves, verified_index

MANIFEST = Path(__file__).resolve().parents[2] / 'assets/new-horizons/runtime-art-manifest.json'


class RetiredCustomButtonsTest(unittest.TestCase):
    def setUp(self):
        self.waves = later_art_waves()
        self.wave = custom_button_retirement_wave(self.waves)
        self.entries = json.loads(MANIFEST.read_text())['entries']


    def test_reshipped_or_changed_retirement_is_rejected(self):
        changed = copy.deepcopy(self.wave); changed['retiredEntries'] = changed['retiredEntries'][1:]
        with self.assertRaises(ValueError):
            custom_button_retirement_wave([changed])
        with self.assertRaises(ValueError):
            validate_custom_button_retirement(self.wave, self.entries + [self.wave['retiredEntries'][0]], verified_index())
