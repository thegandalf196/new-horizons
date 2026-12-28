"""Pictures of the Classic, Tournament and Battle entries of the New Game menu."""
import hashlib
from io import BytesIO
import json
from pathlib import Path
import re
import unittest
from PIL import Image
from tools.tests.nhart_test_resources import entries_before_wave, later_art_waves, read_resource

ROOT = Path(__file__).resolve().parents[2]
SELECTION = ROOT / 'assets/new-horizons/game-mode-menu-selection.json'
MANIFEST = ROOT / 'assets/new-horizons/runtime-art-manifest.json'
FAMILY = 'game-mode-menu-pictures'
SIZES = {'classic': (209, 129), 'tournament': (267, 139), 'battle': (172, 140)}
FRAMES = ('normal', 'pressed', 'highlighted', 'highlighted')  # normal, pressed, disabled, under the pointer
MENU_SIZE = (800, 600)


def new_game_buttons():
    text = (ROOT / 'config/mainmenu.json').read_text(encoding='utf-8')
    section = text[text.index('"name" : "new"'):text.index('"name" : "load"')]
    rows = [json.loads(line.strip().rstrip(',')) for line in section.splitlines() if '"command"' in line]
    return {row['command']: row for row in rows}, [row['command'] for row in rows]


class GameModeMenuArtTest(unittest.TestCase):
    def test_wave_matches_its_selection_record(self):
        waves = later_art_waves()
        index, wave = next((i, wave) for i, wave in enumerate(waves) if 'gameModeMenuArtwork' in wave)
        entries = json.loads(MANIFEST.read_text(encoding='utf-8'))['entries']
        rows = {row['resource']: row for row in entries if row['family'] == FAMILY}
        record = json.loads(SELECTION.read_text(encoding='utf-8'))
        self.assertEqual(set(rows), set(wave['resources']))
        self.assertEqual(wave['replacedEntries'], [])
        self.assertFalse({row['resource'] for row in entries_before_wave(entries, waves, index)} & set(rows))
        self.assertEqual(wave['gameModeMenuArtwork'], {
            'family': FAMILY, 'resources': sorted(rows),
            'selectionRecordSha256': hashlib.sha256(SELECTION.read_bytes()).hexdigest()})
        self.assertEqual({row['resource'] for row in record['entries']}, set(rows))
        for row in record['entries']:
            with self.subTest(resource=row['resource']):
                digest = hashlib.sha256(read_resource(row['resource'])).hexdigest()
                self.assertEqual(digest, row['sha256'])
                self.assertEqual(rows[row['resource']]['sha256'], digest)

    def test_each_entry_has_four_frames_of_one_size(self):
        for mode, size in SIZES.items():
            images = json.loads(read_resource(f'SPRITES/NH_menu_mode_{mode}.json'))['images']
            self.assertEqual([(image['group'], image['frame'], image['file']) for image in images],
                             [(0, frame, f'NH_menu_mode_{mode}_{state}.png') for frame, state in enumerate(FRAMES)])
            for image in images:
                with self.subTest(file=image['file']):
                    self.assertEqual(Image.open(BytesIO(read_resource('SPRITES/' + image['file']))).size, size)

    def test_new_game_menu_shows_the_modes_inside_the_picture(self):
        buttons, order = new_game_buttons()
        self.assertEqual(order, ['start single', 'start tournament', 'start battle', 'to campaign', 'to main'])
        english = (ROOT / 'Mods/vcmi/Content/config/translations/english.json').read_text(encoding='utf-8')
        for command, mode in (('start single', 'classic'), ('start tournament', 'tournament'), ('start battle', 'battle')):
            with self.subTest(mode=mode):
                button = buttons[command]
                self.assertEqual(button['name'], f'NH_menu_mode_{mode}')
                self.assertRegex(english, re.escape(f'"{button["help"]}": "'))
                for centre, extent, limit in zip((button['x'], button['y']), SIZES[mode], MENU_SIZE):
                    self.assertGreaterEqual(centre - extent // 2, 0)
                    self.assertLessEqual(centre - extent // 2 + extent, limit)


if __name__ == '__main__':
    unittest.main()
