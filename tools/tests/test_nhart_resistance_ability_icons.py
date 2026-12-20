"""Magic Shot and Spell Grounding icons: an exact, additive selection bound to their bonus types."""
from io import BytesIO
import unittest

from PIL import Image

import json
from pathlib import Path

from tools.tests.nhart_resistance_ability_icons import (ICONS, bound_icons, check_icon, resistance_ability_wave,
                                                        validate_resistance_ability_icons)
from tools.tests.nhart_test_resources import entries_before_wave, later_art_waves, read_resource

MANIFEST = Path(__file__).resolve().parents[2] / 'assets/new-horizons/runtime-art-manifest.json'


def png(size=(44, 44), mode='RGBA', fill=(90, 40, 120, 255), corner=False):
    image = Image.new(mode, size, (0, 0, 0, 0) if mode == 'RGBA' else (0, 0, 0))
    for x in range(10, 30):
        for y in range(10, 30):
            image.putpixel((x, y), fill if mode == 'RGBA' else fill[:3])
    if corner:
        image.putpixel((0, 0), fill)
    stream = BytesIO()
    image.save(stream, 'PNG')
    return stream.getvalue()


class ResistanceAbilityIconTest(unittest.TestCase):
    def test_wave_adds_two_exact_selections_bound_to_their_bonus_types(self):
        entries = json.loads(MANIFEST.read_text())['entries']
        waves = later_art_waves()
        wave = resistance_ability_wave(waves)
        validate_resistance_ability_icons(wave, entries, read_resource)
        before = {row['resource'] for row in entries_before_wave(entries, waves, waves.index(wave))}
        self.assertFalse(before & set(wave['resources']))
        with self.assertRaises(ValueError):
            validate_resistance_ability_icons(wave, entries, lambda _: b'changed')
        with self.assertRaises(ValueError):
            validate_resistance_ability_icons(wave, entries, read_resource, binding={})

    def test_accepts_a_transparent_44_pixel_emblem(self):
        check_icon(png())

    def test_rejects_wrong_size_mode_corner_and_key_colour(self):
        for data in (png(size=(50, 50)), png(mode='RGB'), png(corner=True), png(fill=(255, 0, 255, 255))):
            with self.assertRaises(ValueError):
                check_icon(data)

    def test_binding_reads_both_bonus_types(self):
        text = '{"MAGIC_SHOT": {"graphics": {"icon": "NH_ability_magic_shot.png"}},' \
               ' "SPELL_GROUNDING": {"graphics": {"icon": "NH_ability_spell_grounding.png"}}}'
        self.assertEqual(bound_icons(text), ICONS)


if __name__ == '__main__':
    unittest.main()
