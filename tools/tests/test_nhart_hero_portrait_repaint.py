"""Hero portrait repaint: exact replacement wave, opaque native portraits without key colours, typed proof."""
import copy
from io import BytesIO
import json
from pathlib import Path
import unittest
from PIL import Image
from tools.tests.nhart_hero_portrait_repaint import (
    PORTRAITS, hero_portrait_replacement_proof, portrait_repaint_wave, validate_portrait_repaint)
from tools.tests.nhart_test_resources import later_art_waves, read_resource

ROOT = Path(__file__).resolve().parents[2]
MANIFEST = ROOT / 'assets/new-horizons/runtime-art-manifest.json'


def manifest_entries():
    return json.loads(MANIFEST.read_text())['entries']


class HeroPortraitRepaintTest(unittest.TestCase):
    def test_exact_replaced_portraits(self):
        wave = portrait_repaint_wave(later_art_waves())
        validate_portrait_repaint(wave, manifest_entries(), read_resource)
        self.assertEqual((wave['entryCount'], len(wave['replacedEntries'])), (wave['baselineCount'], len(PORTRAITS)))

    def test_replaced_portraits_have_only_a_typed_proof(self):
        wave = portrait_repaint_wave(later_art_waves())
        for replacement in wave['replacedEntries']:
            payload = read_resource(replacement['current']['resource'])
            self.assertTrue(hero_portrait_replacement_proof(replacement['previous'], payload))
            self.assertFalse(hero_portrait_replacement_proof(replacement['current'], payload))
            with self.assertRaises(ValueError):
                hero_portrait_replacement_proof(replacement['previous'], payload + b'changed')

    def test_changed_wave_record_or_provenance_is_rejected(self):
        wave = portrait_repaint_wave(later_art_waves())
        for field in ('replacedEntries', 'baselineEntriesSha256', 'newArchiveSha256'):
            changed = copy.deepcopy(wave); changed[field] = []
            with self.subTest(field=field), self.assertRaises(ValueError):
                portrait_repaint_wave([changed])
        for waves in ([], [wave, wave]):
            with self.assertRaises(ValueError):
                portrait_repaint_wave(waves)
        with self.assertRaises(ValueError):
            validate_portrait_repaint(wave, manifest_entries(), lambda _: b'changed')
        entries = manifest_entries()
        for row in entries:
            if row['resource'] == 'DATA/hpl000pl.png':
                row['origin'] = 'Unreviewed replacement'
        with self.assertRaises(ValueError):
            validate_portrait_repaint(wave, entries, read_resource)

    def test_a_key_colour_pixel_is_rejected(self):
        wave = portrait_repaint_wave(later_art_waves())
        name = 'DATA/hps000pl.png'
        image = Image.open(BytesIO(read_resource(name))).convert('RGB')
        image.putpixel((16, 4), (0, 255, 255))
        stream = BytesIO(); image.save(stream, 'PNG')
        changed = stream.getvalue()
        from tools.tests import nhart_hero_portrait_repaint as module
        with self.assertRaisesRegex(ValueError, 'key colour'):
            module._check_portrait(changed, PORTRAITS[name][1])


if __name__ == '__main__':
    unittest.main()
