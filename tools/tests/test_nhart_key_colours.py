"""Renderer key colours in PNG artwork: synthetic encodings and the shipped pack (standard library only)."""
import importlib.util
from pathlib import Path
import struct
import unittest
import zlib

ROOT = Path(__file__).resolve().parents[2]
_spec = importlib.util.spec_from_file_location('check_nhart_key_colours', ROOT / 'tools/check_nhart_key_colours.py')
checker = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(checker)


def png(width, height, colour_type, rows, palette=None, transparency=None, filters=(0,)):
    def chunk(kind, body):
        return struct.pack('>I', len(body)) + kind + body + struct.pack('>I', zlib.crc32(kind + body))
    bpp = {2: 3, 3: 1, 6: 4}[colour_type]
    raw = bytearray()
    previous = bytes(width * bpp)
    for y, row in enumerate(rows):
        kind = filters[y % len(filters)]
        line = bytes(row)
        if kind == 1:
            encoded = bytes((line[x] - (line[x - bpp] if x >= bpp else 0)) & 255 for x in range(len(line)))
        elif kind == 2:
            encoded = bytes((a - b) & 255 for a, b in zip(line, previous))
        else:
            encoded = line
        raw += bytes([kind]) + encoded
        previous = line
    data = b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', width, height, 8, colour_type, 0, 0, 0))
    if palette:
        data += chunk(b'PLTE', b''.join(bytes(colour) for colour in palette))
    if transparency:
        data += chunk(b'tRNS', transparency)
    return data + chunk(b'IDAT', zlib.compress(bytes(raw))) + chunk(b'IEND', b'')


class KeyColourTest(unittest.TestCase):
    def test_opaque_rgb_cyan_pixel_is_rejected_under_every_filter(self):
        rows = [[10, 20, 30, 0, 255, 255], [40, 50, 60, 70, 80, 90]]
        for filters in ((0,), (1,), (2,), (1, 2)):
            with self.subTest(filters=filters):
                problems = checker.key_colour_problems(png(2, 2, 2, rows, filters=filters))
                self.assertEqual(problems, ['1 opaque pixel(s) are pure cyan (0,255,255), the RGB colour key'])

    def test_near_cyan_and_alpha_images_are_accepted(self):
        self.assertEqual(checker.key_colour_problems(png(1, 1, 2, [[0, 254, 254]])), [])
        self.assertEqual(checker.key_colour_problems(png(1, 1, 6, [[0, 255, 255, 255]])), [])

    def test_used_palette_keys_and_magenta_first_entry_are_rejected(self):
        palette = [(10, 10, 10), (255, 0, 255), (0, 255, 0)]
        self.assertEqual(checker.key_colour_problems(png(2, 1, 3, [[0, 0]], palette)), [])
        self.assertTrue(checker.key_colour_problems(png(2, 1, 3, [[0, 2]], palette)))
        magenta_first = [(255, 0, 255), (10, 10, 10)]
        self.assertTrue(checker.key_colour_problems(png(1, 1, 3, [[1]], magenta_first)))
        self.assertEqual(checker.key_colour_problems(png(1, 1, 3, [[1]], magenta_first, transparency=b'\x00')), [])

    def test_shipped_pack_has_no_unintended_key_colours(self):
        self.assertEqual(checker.check_archive(checker.ARCHIVE), {})

    def test_intentional_masks_still_use_the_key(self):
        # The allowlist must stay exact: each listed mask really is keyed.
        import sys
        sys.path.insert(0, str(ROOT / 'tools'))
        import nhart
        rows = {row['resource']: row for row in nhart.verify(checker.ARCHIVE)['entries']}
        with checker.ARCHIVE.open('rb') as stream:
            for name in sorted(checker.INTENTIONAL):
                stream.seek(rows[name]['offset'])
                with self.subTest(name=name):
                    self.assertTrue(checker.key_colour_problems(stream.read(rows[name]['size'])))


if __name__ == '__main__':
    unittest.main()
