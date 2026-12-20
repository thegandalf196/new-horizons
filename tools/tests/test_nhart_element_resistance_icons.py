"""Elemental Resistances icons: an exact, additive selection the creature window loads."""
from io import BytesIO
import json
from pathlib import Path
import unittest

from PIL import Image

from tools.tests.nhart_element_resistance_icons import (check_icon, element_resistance_wave, resources,
                                                        validate_element_resistance_icons)
from tools.tests.nhart_test_resources import entries_before_wave, later_art_waves, read_resource

MANIFEST = Path(__file__).resolve().parents[2] / 'assets/new-horizons/runtime-art-manifest.json'


def png(scale=1, mode='RGBA', fill=(204, 192, 105, 255)):
    image = Image.new(mode, (17 * scale, 19 * scale), (0, 0, 0, 0) if mode == 'RGBA' else (0, 0, 0))
    for x in range(4 * scale, 12 * scale):
        for y in range(4 * scale, 14 * scale):
            image.putpixel((x, y), fill if mode == 'RGBA' else fill[:3])
    stream = BytesIO()
    image.save(stream, 'PNG')
    return stream.getvalue()


class ElementResistanceIconTest(unittest.TestCase):
    def test_wave_adds_sixteen_exact_selections_the_panel_loads(self):
        entries = json.loads(MANIFEST.read_text())['entries']
        waves = later_art_waves()
        wave = element_resistance_wave(waves)
        validate_element_resistance_icons(wave, entries, read_resource)
        self.assertEqual(len(resources()), 16)
        before = {row['resource'] for row in entries_before_wave(entries, waves, waves.index(wave))}
        self.assertFalse(before & set(wave['resources']))
        with self.assertRaises(ValueError):
            validate_element_resistance_icons(wave, entries, lambda _: b'changed')
        with self.assertRaises(ValueError):
            validate_element_resistance_icons(wave, entries, read_resource, panel_text='')

    def test_accepts_each_scale_of_the_stat_icon_size(self):
        for scale in (1, 2, 3, 4):
            check_icon(png(scale), scale)

    def test_rejects_wrong_size_mode_empty_and_key_colour(self):
        for data, scale in ((png(2), 1), (png(mode='RGB'), 1), (png(fill=(0, 0, 0, 0)), 1),
                            (png(fill=(255, 0, 255, 255)), 1)):
            with self.assertRaises(ValueError):
                check_icon(data, scale)


if __name__ == '__main__':
    unittest.main()
