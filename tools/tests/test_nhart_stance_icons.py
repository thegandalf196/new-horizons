"""Icons of the stances Spread Out and Volley."""
import hashlib
from io import BytesIO
import json
from pathlib import Path
import unittest
from PIL import Image
from tools.tests.nhart_test_resources import entries_before_wave, later_art_waves, read_resource

ROOT = Path(__file__).resolve().parents[2]
SELECTION = ROOT / 'assets/new-horizons/stance-order-icon-selection.json'
MANIFEST = ROOT / 'assets/new-horizons/runtime-art-manifest.json'
FAMILY = 'stance-order-icons'
FRAMES = ('normal', 'pressed', 'disabled', 'highlighted')


class StanceIconTest(unittest.TestCase):
    def test_wave_matches_its_selection_record(self):
        waves = later_art_waves()
        index, wave = next((i, wave) for i, wave in enumerate(waves) if 'stanceOrderIconArtwork' in wave)
        entries = json.loads(MANIFEST.read_text(encoding='utf-8'))['entries']
        rows = {row['resource']: row for row in entries if row['family'] == FAMILY}
        record = json.loads(SELECTION.read_text(encoding='utf-8'))
        self.assertEqual(set(rows), set(wave['resources']))
        self.assertFalse({row['resource'] for row in entries_before_wave(entries, waves, index)} & set(rows))
        self.assertEqual(wave['stanceOrderIconArtwork'], {
            'family': FAMILY, 'resources': sorted(rows),
            'selectionRecordSha256': hashlib.sha256(SELECTION.read_bytes()).hexdigest()})
        self.assertEqual({row['resource'] for row in record['entries']}, set(rows))
        for row in record['entries']:
            with self.subTest(resource=row['resource']):
                self.assertEqual(hashlib.sha256(read_resource(row['resource'])).hexdigest(), row['sha256'])

    def test_every_shown_command_has_four_icon_states(self):
        for name in ('holdTheLine', 'spreadOut', 'charge', 'volley', 'secondWind', 'focusFire', 'feint', 'brace'):
            images = json.loads(read_resource(f'SPRITES/NH_{name}_button.json'))['images']
            self.assertEqual([(image.get('group', 0), image['frame'], image['file']) for image in images],
                             [(0, frame, f'NH_{name}_{state}.png') for frame, state in enumerate(FRAMES)])
            for image in images:
                with self.subTest(file=image['file']):
                    self.assertEqual(Image.open(BytesIO(read_resource('SPRITES/' + image['file']))).size, (64, 64))


if __name__ == '__main__':
    unittest.main()
