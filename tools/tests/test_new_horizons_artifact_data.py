#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Artifact pool data contract; native tests cover random selection and saves."""
import re
import unittest

from jsonschema import Draft4Validator, ValidationError
from test_new_horizons_content import ROOT, load


class ArtifactPoolDataTest(unittest.TestCase):
    def test_adventure_movement_descriptions_are_registered_without_replacing_legacy_bonuses(self):
        path = 'config/artifacts/adventureMovementCasts.json'
        overlay = load('Mods/new-horizons/Content/' + path)
        self.assertIn(path, load('Mods/new-horizons/mod.json')['artifacts'])
        self.assertEqual(set(overlay), {'core:bootsOfLevitation', 'core:angelWings'})
        # The prices are constants of the game code, scaled only when the rules say so; the texts must name the result.
        magic = load('config/newHorizonsMagic.json')
        percent = magic['listedCostPercent'] if magic['listedCostAppliesToAdventureSpells'] else 100
        source = (ROOT / 'lib/mapObjects/CGHeroInstance.cpp').read_text(encoding='utf-8')
        for artifact, spell, constant in (
                ('core:bootsOfLevitation', 'Water Walk', 'bootsOfLevitationWaterWalkCost'),
                ('core:angelWings', 'Fly', 'angelWingsFlyCost')):
            written = int(re.search(r'constexpr int32_t %s = (\d+);' % constant, source)[1])
            cost = (written * percent + 99) // 100
            with self.subTest(artifact=artifact):
                self.assertEqual(set(overlay[artifact]), {'text'})
                text = overlay[artifact]['text']['description']
                self.assertIn(spell, text)
                self.assertIn(f'{cost} Spell Points', text)
                self.assertIn('one Adventure Spell for the day', text)
                self.assertIn('without learning', text)
        core = load('config/artifacts.json')
        self.assertEqual(core['bootsOfLevitation']['bonuses']['waterWalking']['type'], 'WATER_WALKING')
        self.assertEqual(core['angelWings']['bonuses']['fly']['type'], 'FLYING_MOVEMENT')

    def test_every_school_has_a_tome_in_the_random_pool(self):
        self.assertEqual(load('config/newHorizonsArtifacts.json'),
                         {'randomPoolExclusions': [], 'merchantsStockCollections': True})
        folder = 'Mods/new-horizons/Content/config/artifacts/'
        artifacts = {**load(folder + 'reworkedArtifacts.json'), **load(folder + 'newArtifacts.json')}
        schools = [entry['bonuses']['spells']['subtype'] for key, entry in artifacts.items() if key.split(':')[-1].startswith('tomeOf')]
        self.assertEqual(sorted(schools), ['new-horizons:' + school for school in
            ('chaos', 'havoc', 'light', 'nature', 'shadow', 'sorcery')])

    def test_base_mode_empty_and_module_matches_canonical(self):
        self.assertEqual(load('config/gameConfig.json')['settings']['artifacts'],
                         {'randomPoolExclusions': [], 'merchantsStockCollections': False})
        self.assertEqual(load('Mods/new-horizons/mod.json')['settings']['artifacts'],
                         load('config/newHorizonsArtifacts.json'))

    def test_schema_accepts_string_identifiers_and_rejects_wrong_shapes(self):
        schema = load('config/schemas/gameSettings.json')['properties']['artifacts']
        validator = Draft4Validator(schema)
        validator.validate({'randomPoolExclusions': []})
        validator.validate(load('config/newHorizonsArtifacts.json'))
        # The native schema validator deliberately does not implement JSON
        # Schema regex patterns. Identifier scope/existence is checked by the
        # runtime loader; this structural test only owns type, length, and
        # uniqueness.
        validator.validate({'randomPoolExclusions': ['tomeOfAirMagic']})
        for value in (None, [''], [12], ['core:tomeOfAirMagic'] * 2):
            with self.subTest(value=value), self.assertRaises(ValidationError):
                validator.validate({'randomPoolExclusions': value})


if __name__ == '__main__':
    unittest.main()
