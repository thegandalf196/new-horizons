#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Faction equipment declarations/captured shop schema; native behavior is separate."""
import copy
import hashlib
import json
from pathlib import Path
import unittest
from jsonschema import Draft4Validator

ROOT = Path(__file__).resolve().parents[2]
ART_PATH = 'config/artifacts/factionSupportEquipment.json'
FACTIONS = ('castle', 'rampart', 'tower', 'inferno', 'necropolis', 'dungeon',
            'stronghold', 'fortress', 'conflux')


def load(path):
    return json.loads((ROOT / path).read_text())


class FactionEquipmentDataTest(unittest.TestCase):
    def test_exact_local_family_offers_and_18_registered_human_items(self):
        artifacts = load('Mods/new-horizons/Content/' + ART_PATH)
        module = load('Mods/new-horizons/mod.json')
        rules = load('config/newHorizonsCapabilities.json')
        self.assertIn(ART_PATH, module['artifacts'])
        self.assertEqual(len(artifacts), 18)
        self.assertEqual(module['settings']['heroes']['newHorizonsCapabilities'], rules)
        table = rules['warMachineShop']['inventoryByFaction']
        self.assertEqual(set(table), {'core:' + faction for faction in FACTIONS})
        seen = set()
        for faction in FACTIONS:
            row = table['core:' + faction]
            self.assertEqual(row[0], 'core:ballista')
            for i, (machine, slot, price) in enumerate((('ammoCart', 'MACH2', 3000),
                                                       ('firstAidTent', 'MACH3', 750)), 1):
                key = row[i].removeprefix('new-horizons:')
                seen.add(key)
                item = artifacts[key]
                self.assertEqual(item['warMachine'], 'core:' + machine)
                self.assertEqual(item['manufacturedBy'], 'core:' + faction)
                self.assertEqual(item['slot'], [slot])
                self.assertEqual(item['value'], price)
                self.assertEqual(item['class'], 'SPECIAL')
                self.assertTrue(item['text']['name'])
                self.assertGreater(len(item['text']['description']), 60)
                self.assertNotIn('/home/', json.dumps(item))
        self.assertEqual(seen, set(artifacts))

    def test_selected_v4_tent_binding_is_item_specific_and_portable(self):
        metadata = load('assets/new-horizons/faction-tent-equipment-selection.json')['items']
        artifacts = load('Mods/new-horizons/Content/' + ART_PATH)
        self.assertEqual(len(metadata), 9)
        for key, row in metadata.items():
            faction = row['faction'].removeprefix('core:')
            prefix = 'nh/support-review/faction-tents/' + faction
            self.assertEqual(artifacts[key]['graphics']['battleAnimation'], prefix)
            self.assertEqual(artifacts[key]['graphics']['image'], prefix + '/icons/inventory-44.png')
            self.assertEqual(row['battleAnimation'], prefix)
        for item in artifacts.values():
            if item['warMachine'] == 'core:ammoCart':
                faction = item['manufacturedBy'].removeprefix('core:')
                prefix = 'nh/support-review/faction-carts/' + faction
                self.assertEqual(item['graphics']['image'], prefix + '/inventory-44.png')
                self.assertEqual(item['graphics']['scenarioBonus'], prefix + '/inventory-44.png')
                self.assertEqual(item['graphics']['battleAnimation'], prefix)

    def test_runtime_tent_approval_binds_the_shipped_recipe(self):
        # The owner approved the load-time look on 2026-12-02 for exactly this recipe; a recipe
        # change needs a new approval record.
        record = load('assets/new-horizons/faction-tent-equipment-selection.json')['runtimeApproval']
        self.assertEqual(record['date'], '2026-12-02')
        recipe = ROOT / record['recipe']
        self.assertEqual(hashlib.sha256(recipe.read_bytes()).hexdigest(), record['recipeSha256'])
        data = json.loads(recipe.read_text())
        for faction in FACTIONS:
            row = data['factions'][faction]
            self.assertNotIn('emblem', row)  # plain banners: no symbol anywhere
            self.assertIn(faction, data['icons']['portraitBackdropFraming'])

    def test_schema_accepts_historical_absence_and_rejects_bad_local_rows(self):
        schema = load('config/schemas/newHorizonsCapabilities.json')
        validator = Draft4Validator(schema)
        rules = load('config/newHorizonsCapabilities.json')
        validator.validate(rules)
        old = copy.deepcopy(rules)
        del old['warMachineShop']['inventoryByFaction']
        validator.validate(old)
        bads = []
        for mutate in (lambda t: t.pop('core:castle'),
                       lambda t: t.update({'core:neutral': t['core:castle']}),
                       lambda t: t.__setitem__('core:castle', t['core:inferno']),
                       lambda t: t['core:castle'].__setitem__(0, 'core:catapult'),
                       lambda t: t['core:castle'].reverse()):
            bad = copy.deepcopy(rules)
            mutate(bad['warMachineShop']['inventoryByFaction'])
            bads.append(bad)
        for bad in bads:
            self.assertTrue(list(validator.iter_errors(bad)))

    def test_artifact_schema_accepts_all_declarations(self):
        schema = load('config/schemas/artifact.json')
        validator = Draft4Validator(schema)
        for key, item in load('Mods/new-horizons/Content/' + ART_PATH).items():
            with self.subTest(artifact=key):
                validator.validate(item)


if __name__ == '__main__':
    unittest.main()
