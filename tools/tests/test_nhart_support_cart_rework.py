"""Support Cart rework: exact wave, handoff frames, registration-only descriptors, typed proof."""
import copy
from io import BytesIO
import json
from pathlib import Path
import unittest
from PIL import Image
from tools.tests.nhart_support_cart_rework import (
    FACTIONS, REGISTRATION, cart_rework_replacement_proof, cart_rework_wave, handoff_descriptor_bytes,
    validate_support_cart_rework)
from tools.tests.nhart_support_equipment import validate_support_equipment
from tools.tests.nhart_test_resources import later_art_waves, read_resource

ROOT = Path(__file__).resolve().parents[2]
MANIFEST = ROOT / 'assets/new-horizons/runtime-art-manifest.json'


def manifest_entries():
    return json.loads(MANIFEST.read_text())['entries']


class SupportCartReworkTest(unittest.TestCase):
    def test_exact_rework_wave_and_counts(self):
        wave = cart_rework_wave(later_art_waves())
        validate_support_cart_rework(wave, manifest_entries(), read_resource)
        self.assertEqual((len(wave['resources']), len(wave['replacedEntries'])), (180, 18))
        self.assertEqual(wave['entryCount'], wave['baselineCount'] + 180)

    def test_earlier_prop_selection_is_proven_through_the_rework(self):
        waves = later_art_waves()
        earlier = [wave for wave in waves if 'supportEquipmentArtwork' in wave]
        self.assertEqual(len(earlier), 1)
        validate_support_equipment(earlier[0], manifest_entries(), read_resource)

    def test_replaced_rows_have_only_a_typed_proof(self):
        wave = cart_rework_wave(later_art_waves())
        for replacement in wave['replacedEntries']:
            payload = read_resource(replacement['current']['resource'])
            self.assertTrue(cart_rework_replacement_proof(replacement['previous'], payload))
            self.assertFalse(cart_rework_replacement_proof(replacement['current'], payload))
            with self.assertRaises(ValueError):
                cart_rework_replacement_proof(replacement['previous'], payload + b'changed')

    def test_descriptors_add_only_the_shared_registration(self):
        for faction in FACTIONS:
            name = 'SPRITES/nh/support-review/faction-carts/' + faction + '.json'
            descriptor = json.loads(read_resource(name))
            self.assertEqual({key: descriptor[key] for key in REGISTRATION}, REGISTRATION)
            self.assertEqual({group['group'] for group in descriptor['sequences']}, {0, 2, 3, 4, 5})
            changed = copy.deepcopy(descriptor)
            changed['margins']['top'] += 1
            with self.assertRaises(ValueError):
                handoff_descriptor_bytes(json.dumps(changed).encode())
            extra = dict(descriptor, verticalFlip=True)
            with self.assertRaises(ValueError):
                handoff_descriptor_bytes(json.dumps(extra).encode())

    def test_registered_idle_frame_stands_on_the_stock_cart_ground(self):
        # Stock SMCART idle: body columns 174-218 and ground row 265 on a 450x400 canvas.
        for faction in FACTIONS:
            image = Image.open(BytesIO(read_resource(
                'SPRITES/nh/support-review/faction-carts/' + faction + '/prop.png')))
            left, top, right, bottom = image.getchannel('A').getbbox()
            ground = REGISTRATION['margins']['top'] + bottom - 1
            centre = REGISTRATION['margins']['left'] + (left + right - 1) / 2
            self.assertEqual(ground, 265)
            self.assertLessEqual(abs(centre - 196), 1)

    def test_changed_wave_record_or_provenance_is_rejected(self):
        wave = cart_rework_wave(later_art_waves())
        for field in ('replacedEntries', 'resources', 'newArchiveSha256'):
            changed = copy.deepcopy(wave); changed[field] = []
            with self.subTest(field=field), self.assertRaises(ValueError):
                cart_rework_wave([changed])
        for waves in ([], [wave, wave]):
            with self.assertRaises(ValueError):
                cart_rework_wave(waves)
        with self.assertRaises(ValueError):
            validate_support_cart_rework(wave, manifest_entries(), lambda _: b'changed')
        entries = manifest_entries()
        for row in entries:
            if row['resource'] == 'SPRITES/nh/support-review/faction-carts/castle/death-10.png':
                row['origin'] = 'Unreviewed replacement'
        with self.assertRaises(ValueError):
            validate_support_cart_rework(wave, entries, read_resource)


if __name__ == '__main__':
    unittest.main()
