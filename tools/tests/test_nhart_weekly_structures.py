"""Flags and icons of the Windmill, the Water Wheel and the Mystical Garden."""
import hashlib
from io import BytesIO
import json
from pathlib import Path
import unittest
from PIL import Image
from tools.tests.nhart_test_resources import entries_before_wave, later_art_waves, read_resource

ROOT = Path(__file__).resolve().parents[2]
SELECTION = ROOT / 'assets/new-horizons/weekly-structure-flag-selection.json'
MANIFEST = ROOT / 'assets/new-horizons/runtime-art-manifest.json'
FAMILY = 'weekly-structure-flags'
SPRITES = {f'SPRITES/{name}.def' for name in ('AVMwndd0', 'AVMwmsn0', 'AVMwwhl0', 'AVMwwsn0', 'AVTmyst0')}
OWNERS = 9  # eight players and nobody


class WeeklyStructureArtTest(unittest.TestCase):
    def test_wave_matches_its_selection_record(self):
        waves = later_art_waves()
        index, wave = next((i, wave) for i, wave in enumerate(waves) if 'weeklyStructureArtwork' in wave)
        entries = json.loads(MANIFEST.read_text(encoding='utf-8'))['entries']
        rows = {row['resource']: row for row in entries if row['family'] == FAMILY}
        record = json.loads(SELECTION.read_text(encoding='utf-8'))
        self.assertEqual(set(rows), set(wave['resources']))
        self.assertEqual(wave['replacedEntries'], [])
        self.assertFalse({row['resource'] for row in entries_before_wave(entries, waves, index)} & set(rows))
        self.assertEqual(wave['weeklyStructureArtwork'], {
            'family': FAMILY, 'resources': sorted(rows),
            'selectionRecordSha256': hashlib.sha256(SELECTION.read_bytes()).hexdigest()})
        self.assertEqual({row['resource'] for row in record['entries']}, set(rows))
        self.assertTrue(SPRITES < set(rows))
        for row in record['entries']:
            with self.subTest(resource=row['resource']):
                digest = hashlib.sha256(read_resource(row['resource'])).hexdigest()
                self.assertEqual(digest, row['sha256'])
                self.assertEqual(rows[row['resource']]['sha256'], digest)

    def test_every_owner_has_a_symbol_of_each_structure(self):
        for name, count, size in (('NH_weeklyWorldView', 3 * OWNERS, (32, 32)), ('NH_weeklyOverview', 3, (50, 50))):
            images = json.loads(read_resource(f'SPRITES/{name}.json'))['images']
            self.assertEqual([image['frame'] for image in images], list(range(count)))
            for image in images:
                with self.subTest(file=image['file']):
                    picture = Image.open(BytesIO(read_resource('SPRITES/nh/weekly/' + image['file'])))
                    self.assertEqual(picture.size, size)


if __name__ == '__main__':
    unittest.main()
