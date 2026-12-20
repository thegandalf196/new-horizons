"""Plasma palette delivery preserves shared Water/Ice frames and original sources."""
import copy
import hashlib
import json
import unittest
from io import BytesIO
from PIL import Image

from tools.tests.nhart_test_resources import (
    entries_before_wave, later_art_waves, read_resource, resource_before_wave)


class PlasmaPaletteImportTest(unittest.TestCase):
    def test_exact_additions_and_shared_frame_preservation(self):
        waves = later_art_waves()
        positions = [i for i, wave in enumerate(waves) if 'plasmaPaletteImport' in wave]
        self.assertEqual(len(positions), 1)
        index = positions[0]
        wave = waves[index]
        self.assertEqual(set(wave['resources']), {'SPRITES/cnrg.json', 'SPRITES/avwnrg.json',
            'SPRITES/elementals/shared/twcrport-131.png'})
        self.assertEqual((wave['baselineCount'], wave['entryCount']), (7389, 7392))
        from tools.tests.nhart_test_resources import MANIFEST
        entries = json.loads(MANIFEST.read_text())['entries']
        before = entries_before_wave(entries, waves, index)
        canonical = json.dumps(sorted(before, key=lambda row: row['resource'].encode()),
                               sort_keys=True, separators=(',', ':')).encode()
        self.assertEqual(hashlib.sha256(canonical).hexdigest(), wave['baselineEntriesSha256'])
        self.assertEqual({r['current']['resource'] for r in wave['replacedEntries']},
                         {'SPRITES/avwattak.json', 'SPRITES/cprsmall.json', 'SPRITES/twcrport.json'})
        self.assertEqual(len(wave['replacedEntries']), 3)
        for replacement in wave['replacedEntries']:
            name = replacement['current']['resource']
            old = resource_before_wave(name, waves, index)
            self.assertEqual(old, replacement['previousJson'].encode())
            previous, current = json.loads(old), json.loads(read_resource(name))
            self.assertEqual(previous['images'], current['images'][:len(previous['images'])])
            self.assertEqual(set(previous), set(current))
            expected = {'SPRITES/avwattak.json': {258, 259}, 'SPRITES/cprsmall.json': {131},
                        'SPRITES/twcrport.json': {131}}[name]
            added = current['images'][len(previous['images']):]
            self.assertEqual({(r['group'], r['frame']) for r in added}, {(0, f) for f in expected})
            self.assertEqual(len(added), len(expected))

    def test_complete_exact_frame_sets_and_selected_color_maps(self):
        groups = {0: 7, 1: 6, 2: 7, 3: 6, 4: 11, 5: 9, 7: 2, 8: 2, 9: 2,
                  10: 2, 11: 8, 12: 8, 13: 8, 17: 10, 18: 10, 19: 10, 20: 3, 21: 9}
        pins = {'cnrg.json': 'defb3ab850efe843c4ea314c273aeadb9de7156080c9cad019135a26a8a13d53',
                'avwnrg.json': 'd03c7cdd502d5cd8e97976ff6984cd36e5c58c21c5b4290e22797c3baeeb0d9b'}
        for name, expected_groups in [('cnrg.json', groups), ('avwnrg.json', {0: 19})]:
            descriptor = json.loads(read_resource('SPRITES/' + name))
            expected = {(g, f) for g, count in expected_groups.items() for f in range(count)}
            rows = descriptor['images']
            self.assertEqual({(r['group'], r['frame']) for r in rows}, expected)
            self.assertEqual(len(rows), len(expected))
            colors = descriptor['paletteRemap']
            self.assertEqual(set(colors), {str(i) for i in range(8, 256)})
            self.assertEqual(hashlib.sha256(json.dumps(colors, sort_keys=True,
                             separators=(',', ':')).encode()).hexdigest(), pins[name])
        for name, frame, count, pin in [
                ('avwattak', 258, 35, '1192a6d4e1e5a10053a6ad22919cb9f2759ade3220aa3205c2cb9f5297b656aa'),
                ('avwattak', 259, 34, '40600027aa634e975153dae1b1ac82c4b95fb2f29283669a1bfdc0d5ec30cf45'),
                ('cprsmall', 131, 40, '6c6525466e99cd564a043e8178455d9be768605697db5ae32f4b10bc40b531ec')]:
            rows = json.loads(read_resource('SPRITES/' + name + '.json'))['images']
            row = next(r for r in rows if r['frame'] == frame)
            colors = row['paletteRemap']
            self.assertEqual(len(colors), count)
            self.assertEqual(hashlib.sha256(json.dumps(colors, sort_keys=True,
                             separators=(',', ':')).encode()).hexdigest(), pin)

    def test_selected_large_portrait_binding_and_decoded_pixels(self):
        rows = json.loads(read_resource('SPRITES/twcrport.json'))['images']
        self.assertEqual([r for r in rows if r['frame'] == 131],
                         [{'group': 0, 'frame': 131, 'file': 'elementals/shared/twcrport-131.png'}])
        with Image.open(BytesIO(read_resource('SPRITES/elementals/shared/twcrport-131.png'))) as image:
            self.assertEqual((image.size, image.mode), ((58, 64), 'RGBA'))
            self.assertEqual(hashlib.sha256(image.tobytes()).hexdigest(),
                             '9df33c6917721104d2e7b43c838dc625ad90e1bb19f2dc4e65deadc3ee12696c')

    def test_frame_aliases_use_external_originals_and_preserve_special_indices(self):
        expected = {'cnrg.json': 'CNRG.DEF', 'avwnrg.json': 'AVWnrg.DEF',
                    'avwattak.json': 'AvWattak.DEF', 'cprsmall.json': 'CPRSMALL.DEF'}
        for stem, source in expected.items():
            descriptor = json.loads(read_resource('SPRITES/' + stem))
            rows = descriptor['images']
            if stem in {'avwattak.json', 'cprsmall.json'}:
                rows = [row for row in rows if row['frame'] in ({258, 259} if stem == 'avwattak.json' else {131})]
            self.assertTrue(rows)
            for row in rows:
                self.assertEqual(row['defFile'].casefold(), source.casefold())
                self.assertEqual(row['defFrame'], row['frame'])
                self.assertEqual(row['defGroup'], row.get('group', 0))
                remap = row.get('paletteRemap', descriptor.get('paletteRemap'))
                self.assertTrue(remap)
                for key, rgb in remap.items():
                    self.assertEqual(str(int(key)), key)
                    self.assertIn(int(key), range(8, 256))
                    self.assertEqual(len(rgb), 3)
                    self.assertTrue(all(type(c) is int and 0 <= c <= 255 for c in rgb))

    def test_history_rejects_changed_previous_text_and_current_payload(self):
        waves = later_art_waves()
        index = next(i for i, wave in enumerate(waves) if 'plasmaPaletteImport' in wave)
        changed = copy.deepcopy(waves)
        replacement = changed[index]['replacedEntries'][0]
        name = replacement['current']['resource']
        replacement['previousJson'] += ' '
        with self.assertRaises(ValueError):
            resource_before_wave(name, changed, index)
        with self.assertRaises(ValueError):
            resource_before_wave(name, waves, index, lambda _: b'changed')


if __name__ == '__main__':
    unittest.main()
