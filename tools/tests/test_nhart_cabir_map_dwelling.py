"""The forge house: the dwelling of the Cabirs on the adventure map."""
import hashlib
import json
from pathlib import Path
import struct
import unittest
from tools.tests.nhart_test_resources import entries_before_wave, later_art_waves, read_resource

ROOT = Path(__file__).resolve().parents[2]
SELECTION = ROOT / 'assets/new-horizons/cabir-map-dwelling-selection.json'
MANIFEST = ROOT / 'assets/new-horizons/runtime-art-manifest.json'
DWELLINGS = ROOT / 'config/objects/dwellings.json'
RESOURCE = 'SPRITES/AVGgrem0.def'
SIDE, FRAMES = 96, 8
SHADOW, OWNER_COLOUR, SPECIAL_COLOURS = {1, 4}, 5, 8


def frames(payload):
    """Palette and raw frames of the uncompressed one-group animation."""
    kind, width, height, groups = struct.unpack_from('<IIII', payload, 0)
    group, count = struct.unpack_from('<II', payload, 784)
    assert (kind, width, height, groups, group) == (0x43, SIDE, SIDE, 1, 0)
    offsets = struct.unpack_from(f'<{count}I', payload, 800 + 13 * count)
    for offset in offsets:
        assert struct.unpack_from('<IIIIIIii', payload, offset) == (SIDE * SIDE, 0, SIDE, SIDE, SIDE, SIDE, 0, 0)
    return payload[16:784], [payload[offset + 32:offset + 32 + SIDE * SIDE] for offset in offsets]


class CabirMapDwellingTest(unittest.TestCase):
    def test_wave_matches_its_selection_record(self):
        waves = later_art_waves()
        index, wave = next((i, wave) for i, wave in enumerate(waves) if 'cabirMapDwelling' in wave)
        entries = json.loads(MANIFEST.read_text(encoding='utf-8'))['entries']
        record = json.loads(SELECTION.read_text(encoding='utf-8'))
        self.assertEqual(wave['resources'], [RESOURCE])
        self.assertNotIn(RESOURCE, {row['resource'] for row in entries_before_wave(entries, waves, index)})
        self.assertEqual(wave['cabirMapDwelling'], {
            'family': 'cabir-map-dwelling', 'resources': [RESOURCE],
            'selectionRecordSha256': hashlib.sha256(SELECTION.read_bytes()).hexdigest()})
        self.assertEqual([(row['resource'], row['sha256']) for row in record['entries']],
                         [(RESOURCE, hashlib.sha256(read_resource(RESOURCE)).hexdigest())])

    def test_frames_follow_the_palette_layout_of_map_objects(self):
        palette, pictures = frames(read_resource(RESOURCE))
        self.assertEqual(len(pictures), FRAMES)
        self.assertEqual(len(set(pictures)), FRAMES)
        self.assertEqual(palette[:3], bytes((0, 255, 255)))
        flags = [{i for i, pixel in enumerate(picture) if pixel == OWNER_COLOUR} for picture in pictures]
        self.assertTrue(flags[0])
        for picture, flag in zip(pictures, flags):
            self.assertEqual(flag, flags[0])
            self.assertLessEqual({pixel for pixel in picture if pixel < SPECIAL_COLOURS}, {0, OWNER_COLOUR} | SHADOW)
            self.assertLessEqual(SHADOW, set(picture))

    def test_the_workshop_still_recruits_the_cabir(self):
        # The rules file is relaxed JSON, so the one entry is matched as text.
        self.assertRegex(DWELLINGS.read_text(encoding='utf-8'),
                         r'"workshop"\s*:\s*{\s*"index"\s*:\s*43,\s*"creatures"\s*:\s*\[\["gremlin"\]\]')


if __name__ == '__main__':
    unittest.main()
