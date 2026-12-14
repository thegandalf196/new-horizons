"""Hero portrait detail pass: exact replacement wave chained after the 2026-12-02 repaint."""
import copy
import json
from pathlib import Path
import unittest
from tools.tests.nhart_hero_portrait_detail import (
    detail_replacement_proof, portrait_detail_wave, portraits, validate_portrait_detail)
from tools.tests.nhart_hero_portrait_repaint import hero_portrait_replacement_proof, portrait_repaint_wave
from tools.tests.nhart_released_history import baseline_payload_proof
from tools.tests.nhart_test_resources import later_art_waves, read_resource, resource_before_wave

ROOT = Path(__file__).resolve().parents[2]
MANIFEST = ROOT / 'assets/new-horizons/runtime-art-manifest.json'


def manifest_entries():
    return json.loads(MANIFEST.read_text())['entries']


class HeroPortraitDetailTest(unittest.TestCase):
    def test_exact_replaced_portraits(self):
        wave = portrait_detail_wave(later_art_waves())
        validate_portrait_detail(wave, manifest_entries(), read_resource)
        self.assertEqual(len(wave['replacedEntries']), 12)
        self.assertEqual({hero for hero, _ in portraits().values()},
                         {'core:pasis', 'core:lacus', 'core:monere', 'core:kalt', 'core:nimbus',
                          'new-horizons:vulnavia'})

    def test_both_earlier_selections_have_only_a_typed_proof(self):
        detail = portrait_detail_wave(later_art_waves())
        repaint = {row['current']['resource']: row for row in portrait_repaint_wave(later_art_waves())['replacedEntries']}
        for replacement in detail['replacedEntries']:
            name = replacement['current']['resource']
            payload = read_resource(name)
            self.assertTrue(detail_replacement_proof(replacement['previous'], payload))
            self.assertFalse(detail_replacement_proof(replacement['current'], payload))
            # The 2026-12-02 row and the selection before it are proven through the chain.
            self.assertEqual(repaint[name]['current'], replacement['previous'])
            self.assertTrue(hero_portrait_replacement_proof(repaint[name]['previous'], payload))
            self.assertEqual(baseline_payload_proof(repaint[name]['previous'], payload), 'verified-selected-replacement')
            for row in (replacement['previous'], repaint[name]['previous']):
                with self.assertRaises(ValueError):
                    baseline_payload_proof(row, payload + b'changed')

    def test_history_reaches_each_earlier_wave(self):
        waves = later_art_waves()
        detail = waves.index(portrait_detail_wave(waves))
        repaint = waves.index(portrait_repaint_wave(waves))
        for name in portraits():
            for index in (detail, repaint):
                self.assertEqual(resource_before_wave(name, waves, index), read_resource(name))
            with self.assertRaises(ValueError):
                resource_before_wave(name, waves, repaint, lambda _: b'changed')

    def test_changed_wave_record_or_provenance_is_rejected(self):
        wave = portrait_detail_wave(later_art_waves())
        for field in ('replacedEntries', 'baselineEntriesSha256', 'newArchiveSha256'):
            changed = copy.deepcopy(wave); changed[field] = []
            with self.subTest(field=field), self.assertRaises(ValueError):
                portrait_detail_wave([changed])
        for waves in ([], [wave, wave]):
            with self.assertRaises(ValueError):
                portrait_detail_wave(waves)
        with self.assertRaises(ValueError):
            validate_portrait_detail(wave, manifest_entries(), lambda _: b'changed')
        entries = manifest_entries()
        for row in entries:
            if row['resource'] == 'DATA/hps007pl.png':
                row['approval'] = 'Unreviewed replacement'
        with self.assertRaises(ValueError):
            validate_portrait_detail(wave, entries, read_resource)


if __name__ == '__main__':
    unittest.main()
