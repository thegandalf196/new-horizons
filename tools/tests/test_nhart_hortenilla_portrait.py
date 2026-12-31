"""Lady Hortenilla's portrait (core:sirMullich): the owner-selected painting over the external originals."""
import hashlib
import json
from pathlib import Path
import unittest
from tools.tests.nhart_hero_portrait_repaint import _check_portrait
from tools.tests.nhart_test_resources import entries_before_wave, later_art_waves, read_resource

ROOT = Path(__file__).resolve().parents[2]
SELECTION = ROOT / 'assets/new-horizons/hortenilla-portrait-selection.json'
MANIFEST = ROOT / 'assets/new-horizons/runtime-art-manifest.json'
FAMILY = 'hortenilla-portrait-runtime'
PORTRAITS = {'DATA/hpl130kn.png': (58, 64), 'DATA/hps130kn.png': (48, 32)}


class HortenillaPortraitTest(unittest.TestCase):
    def test_pair_matches_its_selection_record(self):
        waves = later_art_waves()
        index, wave = next((i, wave) for i, wave in enumerate(waves) if 'hortenillaPortraitArtwork' in wave)
        record = json.loads(SELECTION.read_text(encoding='utf-8'))
        entries = json.loads(MANIFEST.read_text(encoding='utf-8'))['entries']
        rows = {row['resource']: row for row in entries if row['family'] == FAMILY}
        self.assertEqual(set(rows), set(PORTRAITS))
        self.assertEqual(wave['resources'], sorted(PORTRAITS))
        self.assertEqual(wave['replacedEntries'], [])
        self.assertFalse({row['resource'] for row in entries_before_wave(entries, waves, index)} & set(PORTRAITS))
        self.assertEqual(wave['hortenillaPortraitArtwork'], [{
            'id': 'core:sirMullich', 'resources': sorted(PORTRAITS), 'family': FAMILY,
            'selectionRecordSha256': hashlib.sha256(SELECTION.read_bytes()).hexdigest()}])
        self.assertEqual([row['resource'] for row in record['entries']], list(PORTRAITS))
        for row in record['entries']:
            with self.subTest(resource=row['resource']):
                data = read_resource(row['resource'])
                self.assertEqual(hashlib.sha256(data).hexdigest(), row['sha256'])
                self.assertEqual(rows[row['resource']]['sha256'], row['sha256'])
                _check_portrait(data, PORTRAITS[row['resource']])


if __name__ == '__main__':
    unittest.main()
