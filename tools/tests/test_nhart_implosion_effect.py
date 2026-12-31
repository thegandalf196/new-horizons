"""The battle effect of Implosion."""
import hashlib
from io import BytesIO
import json
from pathlib import Path
import re
import unittest
from PIL import Image
from tools.tests.nhart_test_resources import entries_before_wave, later_art_waves, read_resource

ROOT = Path(__file__).resolve().parents[2]
SELECTION = ROOT / 'assets/new-horizons/implosion-effect-selection.json'
MANIFEST = ROOT / 'assets/new-horizons/runtime-art-manifest.json'
SPELLS = ROOT / 'config/spells/offensive.json'
FAMILY = 'implosion-spell-effect'
NAME = 'NH_implosionBlast'


class ImplosionEffectTest(unittest.TestCase):
    def test_wave_matches_its_selection_record(self):
        waves = later_art_waves()
        index, wave = next((i, wave) for i, wave in enumerate(waves) if 'implosionEffectArtwork' in wave)
        entries = json.loads(MANIFEST.read_text(encoding='utf-8'))['entries']
        rows = {row['resource']: row for row in entries if row['family'] == FAMILY}
        record = json.loads(SELECTION.read_text(encoding='utf-8'))
        self.assertEqual(set(rows), set(wave['resources']))
        self.assertFalse({row['resource'] for row in entries_before_wave(entries, waves, index)} & set(rows))
        self.assertEqual(wave['implosionEffectArtwork'], {
            'family': FAMILY, 'resources': sorted(rows),
            'selectionRecordSha256': hashlib.sha256(SELECTION.read_bytes()).hexdigest()})
        self.assertEqual({row['resource'] for row in record['entries']}, set(rows))
        for row in record['entries']:
            with self.subTest(resource=row['resource']):
                self.assertEqual(hashlib.sha256(read_resource(row['resource'])).hexdigest(), row['sha256'])

    def test_frames_share_one_canvas_with_hard_edges(self):
        # The engine places every frame by the size of the first one.
        descriptor = json.loads(read_resource(f'SPRITES/{NAME}.json'))
        self.assertEqual(descriptor, {'basepath': NAME + '/', 'sequences': [
            {'group': 0, 'frames': [f'{i:02d}.png' for i in range(20)]}]})
        for name in descriptor['sequences'][0]['frames']:
            with self.subTest(frame=name):
                image = Image.open(BytesIO(read_resource(f'SPRITES/{NAME}/{name}')))
                self.assertEqual((image.mode, image.size), ('RGBA', (176, 168)))
                self.assertEqual({value for _, value in image.getchannel('A').getcolors()}, {0, 255})

    def test_the_spell_shows_the_effect(self):
        # The spell file is relaxed JSON, so the one entry is matched as text.
        self.assertRegex(SPELLS.read_text(encoding='utf-8'), re.compile(
            r'"implosion"\s*:\s*{\s*"index"\s*:\s*18,\s*"targetType"\s*:\s*"CREATURE",\s*'
            r'"animation"\s*:\s*{\s*"affect"\s*:\s*\["' + NAME + r'"\]'))


if __name__ == '__main__':
    unittest.main()
