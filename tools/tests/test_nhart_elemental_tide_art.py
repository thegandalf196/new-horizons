"""Elemental Tides indicator art: one exact, additive, provisional selection."""
import copy
import json
import re
from pathlib import Path
import unittest
from tools.tests.nhart_elemental_tide_art import (
    FAMILY, PERKS, PREFIX, RETIRED_ATTUNEMENT_IDS, TIDE_REUSE, TIDES, elemental_tide_wave,
    perk_art, tide_art, validate_bindings, validate_elemental_tide_art)
from tools.tests.nhart_test_resources import entries_before_wave, later_art_waves, read_resource, verified_index

ROOT = Path(__file__).resolve().parents[2]
MANIFEST = ROOT / 'assets/new-horizons/runtime-art-manifest.json'


def manifest_entries():
    return json.loads(MANIFEST.read_text())['entries']


class ElementalTideArtTest(unittest.TestCase):
    def test_tide_art_is_a_new_exact_selection(self):
        waves = later_art_waves()
        wave = elemental_tide_wave(waves)
        validate_elemental_tide_art(wave, manifest_entries(), read_resource)
        index = waves.index(wave)
        self.assertEqual(len(tide_art()), 2 * len(TIDES))
        self.assertFalse({row['resource'] for row in entries_before_wave(manifest_entries(), waves, index)} & set(tide_art()))
        self.assertEqual(sorted(row['resource'] for row in manifest_entries() if row['family'] == FAMILY), sorted(tide_art()))
        self.assertEqual(len(perk_art()), 7 * len(PERKS))
        self.assertFalse({row['resource'] for row in entries_before_wave(manifest_entries(), waves, index)} & set(perk_art()))

    def test_perk_bindings_once_the_header_binds_them(self):
        header = (ROOT / 'client/windows/NewHorizonsPerkIcons.h').read_text()
        if not any('"' + perk + '"' in header for perk in PERKS.values()):
            self.skipTest('Elemental Tides perk bindings not present yet')
        validate_bindings(header)
        with self.assertRaises(ValueError):
            validate_bindings(header.replace('NH_perk_elemental_tides_bedrock"}', 'NH_perk_neutral"}'))

    def test_seven_tide_perks_reuse_the_exact_retired_attunement_icons(self):
        header = (ROOT / 'client/windows/NewHorizonsPerkIcons.h').read_text()
        bindings = dict(re.findall(r'\{"(new-horizons:[^"]+)", "([^"]+)"\}', header))
        skills = json.loads((ROOT / 'config/newHorizonsPerks.json').read_text())['skills']
        active = {perk['id'] for perk in skills[PREFIX.rstrip('.')]['perks']}
        self.assertEqual(len(active), 10)
        self.assertEqual(active, set(PERKS.values()) | TIDE_REUSE.keys())
        self.assertTrue(active.isdisjoint(RETIRED_ATTUNEMENT_IDS))
        self.assertEqual({key for key in bindings if key.startswith(PREFIX)}, active | RETIRED_ATTUNEMENT_IDS)
        for current, retired in TIDE_REUSE.items():
            self.assertEqual(bindings[current], bindings[retired])
            self.assertIn('SPRITES/' + bindings[current] + '.png', verified_index())

    def test_changed_rows_bytes_or_wave_are_rejected(self):
        wave = elemental_tide_wave(later_art_waves())
        for resource, field in (('SPRITES/NH_battle_elemental_tide_orb_fire.png', 'origin'),
                                ('SPRITES/NH_status_elemental_tide_air_16.png', 'approval'),
                                ('SPRITES/NH_battle_elemental_tide_orb_water.png', 'selection'),
                                ('SPRITES/NH_status_elemental_tide_earth_16.png', 'source'),
                                ('SPRITES/NH_perk_elemental_tides_bedrock.png', 'origin'),
                                ('SPRITES/NH_perk_elemental_tides_gale_strike_pressed.png', 'approval'),
                                ('SPRITES/NH_perk_elemental_tides_spirit_current.json', 'selection')):
            entries = manifest_entries()
            next(row for row in entries if row['resource'] == resource)[field] = 'Unreviewed'
            with self.subTest(resource=resource, field=field), self.assertRaises(ValueError):
                validate_elemental_tide_art(wave, entries, read_resource)
        with self.assertRaises(ValueError):
            validate_elemental_tide_art(
                wave, [row for row in manifest_entries() if row['resource'] != 'SPRITES/NH_battle_elemental_tide_orb_air.png'],
                read_resource)
        with self.assertRaises(ValueError):
            validate_elemental_tide_art(wave, manifest_entries(), lambda _: b'changed')
        for field in ('resources', 'replacedEntries', 'newArchiveSha256', 'elementalTideArtwork',
                      'elementalTidePerkArtwork'):
            changed = copy.deepcopy(wave)
            changed[field] = [{'resource': 'SPRITES/NH_battle_elemental_tide_orb_fire.png'}] if field == 'replacedEntries' else []
            with self.subTest(field=field), self.assertRaises(ValueError):
                elemental_tide_wave([changed])
        for waves in ([], [wave, wave]):
            with self.assertRaises(ValueError):
                elemental_tide_wave(waves)


if __name__ == '__main__':
    unittest.main()
