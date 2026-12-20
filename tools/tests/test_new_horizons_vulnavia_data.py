#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Vulnavia declaration/starting defaults; native/map/save execution is separate."""
import copy
import json
from pathlib import Path
import unittest
from jsonschema import Draft4Validator
from referencing import Registry, Resource
from referencing.jsonschema import DRAFT4
from tools.tests.nhart_test_resources import open_image

ROOT = Path(__file__).resolve().parents[2]
BIOGRAPHY = "The wife of a respected Erathian physician, Vulnavia learned the art of embalming while assisting her husband in his practice. Her curiosity soon led her beyond the preservation of the dead and into the forbidden study of their reanimation. When her husband discovered the true nature of her experiments, he became the unwilling subject of her greatest accomplishment. Vulnavia has since taken her medical expertise to Deyja, where the distinction between a physician and a necromancer is considerably less pronounced."


def load(path):
    return json.loads((ROOT / path).read_text())


class VulnaviaDataTest(unittest.TestCase):
    def test_identity_and_exact_owner_biography(self):
        path = 'config/heroes/vulnavia.json'
        hero = load('Mods/new-horizons/Content/' + path)['vulnavia']
        self.assertIn(path, load('Mods/new-horizons/mod.json')['heroes'])
        self.assertEqual(hero['texts']['name'], 'Vulnavia')
        self.assertEqual(hero['texts']['biography'], BIOGRAPHY)
        self.assertEqual(hero['class'], 'core:necromancer')
        self.assertTrue(hero['female'])
        self.assertFalse(hero['special'])
        self.assertNotIn('index', hero)
        self.assertNotIn('compatibilityIdentifiers', hero)
        Draft4Validator(load('config/schemas/hero.json')).validate(hero)

    def test_exact_fresh_profile_and_swift_orderlies_parent(self):
        rules = load('config/newHorizonsHeroes.json')
        self.assertEqual(load('Mods/new-horizons/mod.json')['settings']['heroes']['newHorizons'], rules)
        starts = rules['startingSkills']
        self.assertEqual(starts['startingDevelopmentProfiles']['new-horizons:vulnavia'], {
            'skills': [{'skill': 'new-horizons:necromancy', 'rank': 1},
                       {'skill': 'new-horizons:quartermaster', 'rank': 1}]})
        # Owner choice 2026-12-08: Basic Necromancy, Basic Quartermaster and Swift Orderlies.
        self.assertEqual(starts['startingPerkProfiles']['new-horizons:vulnavia'], [
            {'skill': 'new-horizons:quartermaster', 'perk': 'new-horizons:quartermaster.swiftOrderlies'}])
        perks = load('config/newHorizonsPerks.json')['skills']['new-horizons:quartermaster']['perks']
        orderlies = next(p for p in perks if p['id'] == 'new-horizons:quartermaster.swiftOrderlies')
        self.assertEqual(orderlies['name'], 'Swift Orderlies')
        self.assertEqual(orderlies['requires'], 'basic')
        self.assertEqual(orderlies['effect']['status'], 'active')

    def test_septienna_prototype_and_historical_profile_are_retained(self):
        septienna = load('config/heroes/necropolis.json')['septienna']
        hero = load('Mods/new-horizons/Content/config/heroes/vulnavia.json')['vulnavia']
        self.assertEqual(septienna['index'], 72)
        self.assertEqual(septienna['spellbook'], ['deathRipple'])
        # Septienna's specialty projects Death Ripple to Plague under the active rules.
        self.assertEqual(hero['spellbook'], ['new-horizons:plague'])
        self.assertEqual(hero['army'], [
            {'creature': 'core:skeleton', 'min': 20, 'max': 30},
            {'creature': 'core:walkingDead', 'min': 4, 'max': 6},
            {'creature': 'core:wight', 'min': 4, 'max': 6}])
        self.assertEqual(load('config/newHorizonsHeroes.json')['startingSkills']['startingDevelopmentProfiles']['core:septienna'], {
            'skills': [{'skill': 'new-horizons:necromancy', 'rank': 1},
                       {'skill': 'new-horizons:spellcraft', 'rank': 1}]})

    def test_captured_replacement_is_optional_and_exact(self):
        schema = load('config/schemas/newHorizonsHeroes.json')
        rules = load('config/newHorizonsHeroes.json')
        registry = Registry()
        for path in (ROOT / 'config/schemas').glob('*.json'):
            try:
                resource = Resource.from_contents(json.loads(path.read_text()), default_specification=DRAFT4)
                registry = registry.with_resource(path.as_uri(), resource)
            except json.JSONDecodeError:
                continue  # Existing VCMI schemas may contain comments, irrelevant here.
        resource = Resource.from_contents(schema, default_specification=DRAFT4)
        validator = Draft4Validator({'$ref': (ROOT / 'config/schemas/newHorizonsHeroes.json').as_uri()},
                                    registry=registry.with_resource((ROOT / 'config/schemas/newHorizonsHeroes.json').as_uri(), resource))
        self.assertFalse(list(validator.iter_errors(rules)))
        table = rules['revisedSpecialties']['defaultHeroRosterReplacements']
        self.assertEqual(table, {'core:septienna': 'new-horizons:vulnavia'})
        old = copy.deepcopy(rules)
        del old['revisedSpecialties']['defaultHeroRosterReplacements']
        del old['revisedSpecialties']['embalmer']
        self.assertFalse(list(validator.iter_errors(old)))
        for invalid in ({}, {'core:septienna': 'core:nagash'}, {'core:nagash': 'new-horizons:vulnavia'}):
            bad = copy.deepcopy(rules)
            bad['revisedSpecialties']['defaultHeroRosterReplacements'] = invalid
            self.assertTrue(list(validator.iter_errors(bad)))

    def test_selected_native_portrait_bindings_are_distinct_from_historical(self):
        hero = load('Mods/new-horizons/Content/config/heroes/vulnavia.json')['vulnavia']
        self.assertEqual(hero['images']['large'], 'newHorizons/heroes/VulnaviaLarge.png')
        self.assertEqual(hero['images']['small'], 'newHorizons/heroes/VulnaviaSmall.png')
        self.assertNotIn('/home/', json.dumps(hero))

    def test_embalmer_specialty_uses_its_own_approved_icon_pair(self):
        hero = load('Mods/new-horizons/Content/config/heroes/vulnavia.json')['vulnavia']
        for field, size in (('specialtyLarge', 44), ('specialtySmall', 32)):
            path = 'newHorizons/heroSpecialties/VulnaviaEmbalmer/icon-%d.png' % size
            self.assertEqual(hero['images'][field], path)
            image = open_image('SPRITES/' + path)
            self.assertEqual(image.size, (size, size))
            self.assertEqual(image.mode, 'RGBA')


if __name__ == '__main__':
    unittest.main()
