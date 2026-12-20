"""Sylvan Ambush artwork: exact wave, provenance, bindings, derived states and native pixels."""
import copy
import unittest
from tools.tests.nhart_sylvan_ambush_art import (EXPECTED, PERKS, ROOT, SELECTION, sylvan_ambush_wave,
                                      validate_bindings, validate_sylvan_ambush_art)
from tools.tests.nhart_test_resources import later_art_waves, read_resource, verified_index


class SylvanAmbushArtTest(unittest.TestCase):
    def setUp(self):
        self.wave = sylvan_ambush_wave(later_art_waves())
        self.entries = list(verified_index().values())


    def test_incomplete_wave_or_changed_pixels_are_rejected(self):
        for field in ('resources', 'baselineEntriesSha256', 'newArchiveSha256'):
            changed = copy.deepcopy(self.wave); changed[field] = []
            with self.subTest(field=field), self.assertRaises(ValueError):
                sylvan_ambush_wave([changed])
        for waves in ([], [self.wave, self.wave]):
            with self.assertRaises(ValueError):
                sylvan_ambush_wave(waves)
        with self.assertRaises(ValueError):
            validate_sylvan_ambush_art(self.wave, self.entries, lambda _: b'changed')
        swapped = {'SPRITES/NH_perk_sylvan_tactics_startle_pressed.png':
                   read_resource('SPRITES/NH_perk_sylvan_tactics_startle_highlighted.png')}
        with self.assertRaises(ValueError):
            validate_sylvan_ambush_art(self.wave, self.entries, lambda name: swapped.get(name) or read_resource(name))


if __name__ == '__main__':
    unittest.main()
