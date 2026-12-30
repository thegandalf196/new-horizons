"""The 32x32 icons of the Magi and the Arch Magi show the whole head."""
import hashlib
from io import BytesIO
import json
from pathlib import Path
import unittest
from PIL import Image
from tools.tests.nhart_test_resources import (
    entries_before_wave, later_art_waves, read_resource, resource_before_wave)

ROOT = Path(__file__).resolve().parents[2]
MANIFEST = ROOT / 'assets/new-horizons/runtime-art-manifest.json'
ICONS = {f'SPRITES/magi-vcmi-complete/icons/{form}-small-32.png' for form in ('magi', 'archmagi')}


class MagiSmallIconsTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.waves = later_art_waves()
        cls.index, cls.wave = next((i, wave) for i, wave in enumerate(cls.waves) if 'magiSmallIconCrop' in wave)

    def test_wave_replaces_only_the_two_icons_and_undoes_exactly(self):
        entries = json.loads(MANIFEST.read_text(encoding='utf-8'))['entries']
        self.assertEqual({row['current']['resource'] for row in self.wave['replacedEntries']}, ICONS)
        self.assertEqual(set(self.wave['magiSmallIconCrop']['resources']), ICONS)
        before = sorted(entries_before_wave(entries, self.waves, self.index), key=lambda row: row['resource'].encode())
        canonical = json.dumps(before, sort_keys=True, separators=(',', ':')).encode()
        self.assertEqual(hashlib.sha256(canonical).hexdigest(), self.wave['baselineEntriesSha256'])
        for replacement in self.wave['replacedEntries']:
            old = resource_before_wave(replacement['current']['resource'], self.waves, self.index)
            self.assertEqual(hashlib.sha256(old).hexdigest(), replacement['previous']['sha256'])

    def test_figure_is_whole_at_the_top_and_stands_on_the_lower_edge(self):
        for name in sorted(ICONS):
            with self.subTest(resource=name):
                icon = Image.open(BytesIO(read_resource(name)))
                alpha = icon.convert('RGBA').getchannel('A')
                self.assertEqual(icon.size, (32, 32))
                self.assertEqual(alpha.getbbox(), (0, 1, 32, 32))
                # The head and turban: every row from the plume down holds part of the figure.
                rows = [alpha.crop((0, y, 32, y + 1)).getbbox() for y in range(1, 32)]
                self.assertNotIn(None, rows)


if __name__ == '__main__':
    unittest.main()
