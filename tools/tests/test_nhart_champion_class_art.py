"""Icons of the champion classes and glyphs of the enchanted attack buttons."""
import hashlib
from io import BytesIO
import json
from pathlib import Path
import unittest
from PIL import Image
from tools.tests.nhart_test_resources import entries_before_wave, later_art_waves, read_resource

ROOT = Path(__file__).resolve().parents[2]
SELECTION = ROOT / 'assets/new-horizons/champion-class-art-selection.json'
MANIFEST = ROOT / 'assets/new-horizons/runtime-art-manifest.json'
RULES = ROOT / 'config/newHorizonsHeroes.json'
FAMILY = 'champion-class-artwork'
GLYPHS = {f'{folder}/battle/NH_actionEnchanted{action}.png': size
          for folder, size in (('SPRITES', (40, 32)), ('SPRITES2X', (80, 64))) for action in ('Attack', 'Shoot')}


def class_icons():
    """The icon stem of every champion class, as the rules name it."""
    pairs = json.loads(RULES.read_text(encoding='utf-8'))['championClasses']['classes'].values()
    return [champion['icon'] for pair in pairs for champion in pair]


class ChampionClassArtTest(unittest.TestCase):
    def test_wave_matches_its_selection_record(self):
        waves = later_art_waves()
        index, wave = next((i, wave) for i, wave in enumerate(waves) if 'championClassArtwork' in wave)
        entries = json.loads(MANIFEST.read_text(encoding='utf-8'))['entries']
        rows = {row['resource']: row for row in entries if row['family'] == FAMILY}
        record = json.loads(SELECTION.read_text(encoding='utf-8'))
        self.assertEqual(set(rows), set(wave['resources']))
        self.assertFalse({row['resource'] for row in entries_before_wave(entries, waves, index)} & set(rows))
        self.assertEqual(wave['championClassArtwork'], {
            'family': FAMILY, 'resources': sorted(rows),
            'selectionRecordSha256': hashlib.sha256(SELECTION.read_bytes()).hexdigest()})
        self.assertEqual({row['resource'] for row in record['entries']}, set(rows))
        for row in record['entries']:
            with self.subTest(resource=row['resource']):
                self.assertEqual(hashlib.sha256(read_resource(row['resource'])).hexdigest(), row['sha256'])

    def test_every_champion_class_has_its_own_icon_in_both_sizes(self):
        stems = class_icons()
        self.assertEqual((len(stems), len(set(stems))), (36, 36))
        icons = {f'SPRITES/{stem}_{side}.png': (side, side) for stem in stems for side in (32, 44)}
        record = json.loads(SELECTION.read_text(encoding='utf-8'))
        self.assertEqual({row['resource'] for row in record['entries']}, set(icons) | set(GLYPHS))
        self.assertEqual(len({row['sha256'] for row in record['entries']}), len(record['entries']))
        for resource, size in (icons | GLYPHS).items():
            with self.subTest(resource=resource):
                self.assertEqual(Image.open(BytesIO(read_resource(resource))).size, size)


if __name__ == '__main__':
    unittest.main()
