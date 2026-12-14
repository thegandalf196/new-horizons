"""Elemental Tides orb motion sheets: one exact, additive, provisional selection bound by the widget config."""
import copy
import json
from pathlib import Path
import unittest
from tools.tests.nhart_elemental_tide_orb_motion import (CONFIG, FAMILY, TIDES, orb_motion_wave, sheet, still, validate_binding,
                                              validate_orb_motion)
from tools.tests.nhart_test_resources import entries_before_wave, later_art_waves, read_resource

ROOT = Path(__file__).resolve().parents[2]
MANIFEST = ROOT / 'assets/new-horizons/runtime-art-manifest.json'


def manifest_entries():
    return json.loads(MANIFEST.read_text())['entries']


class ElementalTideOrbMotionTest(unittest.TestCase):
    def test_motion_sheets_are_a_new_exact_selection(self):
        waves = later_art_waves()
        wave = orb_motion_wave(waves)
        validate_orb_motion(wave, manifest_entries(), read_resource)
        names = {sheet(tide) for tide in TIDES}
        before = {row['resource'] for row in entries_before_wave(manifest_entries(), waves, waves.index(wave))}
        self.assertFalse(before & names)
        self.assertTrue({still(tide) for tide in TIDES} <= before)
        self.assertEqual({row['resource'] for row in manifest_entries() if row['family'] == FAMILY}, names)

    def test_widget_config_plays_the_packed_layout(self):
        swirl = validate_binding()
        self.assertLessEqual(swirl['delayMs'] + swirl['enterMs'], 1500)
        config = json.loads((ROOT / CONFIG).read_text())
        for change in (lambda c: c['swirl'].update(idleFrames=12), lambda c: c['swirl'].update(enterFrames=4),
                       lambda c: c.update(orbSize=48), lambda c: c['swirl'].update(frameMs=0),
                       lambda c: c['tides']['air'].update(swirl='NH_battle_elemental_tide_orb_fire_swirl')):
            changed = copy.deepcopy(config)
            change(changed)
            with self.assertRaises(ValueError):
                validate_binding(json.dumps(changed))

    def test_changed_rows_bytes_or_wave_are_rejected(self):
        wave = orb_motion_wave(later_art_waves())
        for tide, field in (('fire', 'origin'), ('air', 'approval'), ('water', 'selection'), ('earth', 'source'),
                            ('fire', 'family')):
            entries = manifest_entries()
            next(row for row in entries if row['resource'] == sheet(tide))[field] = 'Unreviewed'
            with self.subTest(tide=tide, field=field), self.assertRaises(ValueError):
                validate_orb_motion(wave, entries, read_resource)
        with self.assertRaises(ValueError):
            validate_orb_motion(wave, [row for row in manifest_entries() if row['resource'] != sheet('air')], read_resource)
        with self.assertRaises(ValueError):
            validate_orb_motion(wave, manifest_entries(), lambda _: b'changed')
        # A sheet of another tide has the right canvas but the wrong silhouette and hash.
        with self.assertRaises(ValueError):
            validate_orb_motion(wave, manifest_entries(),
                                lambda name: read_resource(sheet('water') if name == sheet('fire') else name))
        for field in ('resources', 'newArchiveSha256', 'elementalTideOrbMotion'):
            changed = copy.deepcopy(wave)
            changed[field] = []
            with self.subTest(field=field), self.assertRaises(ValueError):
                orb_motion_wave([changed])
        for waves in ([], [wave, wave]):
            with self.assertRaises(ValueError):
                orb_motion_wave(waves)


if __name__ == '__main__':
    unittest.main()
