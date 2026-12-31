"""The standing loop of the Cabir and the Cabir Master."""
import copy
import hashlib
from io import BytesIO
import json
from pathlib import Path
import unittest
from PIL import Image
from tools.tests.nhart_cabir_breathing import ANIMATIONS, BREATHING, HOLDING, historical_payload
from tools.tests.nhart_test_resources import (
    entries_before_wave, later_art_waves, read_resource, resource_before_wave)

ROOT = Path(__file__).resolve().parents[2]
SELECTION = ROOT / 'assets/new-horizons/cabir-breathing-selection.json'
MANIFEST = ROOT / 'assets/new-horizons/runtime-art-manifest.json'
FEET = 261  # first row that no frame may move


class CabirBreathingTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.waves = later_art_waves()
        cls.index, cls.wave = next((i, wave) for i, wave in enumerate(cls.waves) if 'cabirBreathingArtwork' in wave)

    def test_wave_matches_its_selection_record_and_undoes_exactly(self):
        entries = json.loads(MANIFEST.read_text(encoding='utf-8'))['entries']
        rows = {row['resource']: row for row in entries}
        record = json.loads(SELECTION.read_text(encoding='utf-8'))
        names = {row['resource'] for row in record['entries']}
        self.assertEqual(names, set(self.wave['resources']) | ANIMATIONS)
        self.assertEqual(self.wave['cabirBreathingArtwork'], {
            'family': 'cabir-and-master', 'resources': sorted(names),
            'selectionRecordSha256': hashlib.sha256(SELECTION.read_bytes()).hexdigest()})
        for row in record['entries']:
            with self.subTest(resource=row['resource']):
                self.assertEqual(hashlib.sha256(read_resource(row['resource'])).hexdigest(), row['sha256'])
                self.assertEqual(rows[row['resource']]['sha256'], row['sha256'])
        before = sorted(entries_before_wave(entries, self.waves, self.index), key=lambda row: row['resource'].encode())
        canonical = json.dumps(before, sort_keys=True, separators=(',', ':')).encode()
        self.assertEqual(hashlib.sha256(canonical).hexdigest(), self.wave['baselineEntriesSha256'])
        self.assertEqual({row['current']['resource'] for row in self.wave['replacedEntries']}, ANIMATIONS)
        for replacement in self.wave['replacedEntries']:
            name = replacement['current']['resource']
            old = resource_before_wave(name, self.waves, self.index)
            self.assertEqual(hashlib.sha256(old).hexdigest(), replacement['previous']['sha256'])
            changed = copy.deepcopy(replacement)
            changed['previous']['sha256'] = '0' * 64
            with self.assertRaises(ValueError):
                historical_payload(changed, read_resource(name))

    def test_loop_starts_from_the_selected_frame_and_keeps_the_feet_still(self):
        for name in sorted(ANIMATIONS):
            descriptor = json.loads(read_resource(name))
            holding = next(row for row in descriptor['sequences'] if row['group'] == HOLDING)
            self.assertEqual(holding['frames'], BREATHING)
            self.assertEqual(holding['generateOverlay'], 1)
            frames = [Image.open(BytesIO(read_resource('SPRITES/' + descriptor['basepath'] + frame)))
                      for frame in holding['frames']]
            for number, frame in enumerate(frames):
                with self.subTest(animation=name, frame=number):
                    self.assertEqual((frame.size, frame.mode), ((450, 400), 'RGBA'))
                    feet = (0, FEET, 450, 400)
                    self.assertEqual(frame.crop(feet).tobytes(), frames[0].crop(feet).tobytes())
                    if number:
                        self.assertNotEqual(frame.tobytes(), frames[0].tobytes())


if __name__ == '__main__':
    unittest.main()
