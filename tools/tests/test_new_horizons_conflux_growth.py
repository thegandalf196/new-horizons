#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Conflux content/asset wiring guards; native tests establish actual growth."""
import json
import unittest

from jsonschema import Draft4Validator, RefResolver
if __package__:
    from .test_new_horizons_content import ROOT, load
    from .nhart_test_resources import ArtPath
else:
    from test_new_horizons_content import ROOT, load
    from nhart_test_resources import ArtPath


class ConfluxGrowthDataTest(unittest.TestCase):
    def setUp(self):
        self.town = load('Mods/new-horizons/Content/config/factions/confluxCreatureRanks.json')['core:conflux']['town']

    def test_restored_core_roster_and_dwellings_are_registered(self):
        self.assertEqual(self.town['creatures'], {
            'modify@1': ['pixie', 'sprite', 'new-horizons:faerie'],
            'modify@6': ['new-horizons:wisp', 'new-horizons:wispUpgrade']})
        overrides = load('Mods/new-horizons/Content/config/creatures/conflux.json')
        self.assertEqual(overrides['core:pixie'], {'upgrades': ['core:sprite']})
        self.assertEqual(overrides['core:sprite'], {'upgrades': ['new-horizons:faerie']})
        for name in ('core:psychicElemental', 'core:magicElemental'):
            self.assertEqual(overrides[name], {'abilities': {'assimilation': {'type': 'ASSIMILATION'}}})
            self.assertNotIn(name, self.town['creatures']['modify@6'])
        module = load('Mods/new-horizons/mod.json')
        self.assertIn('config/factions/confluxCreatureRanks.json', module['factions'])
        self.assertIn('config/creatures/conflux.json', module['creatures'])
        self.assertIsNone(self.town['buildings']['horde1Upgr'])
        self.assertNotIn('dwellingLvl8', self.town['structures'])
        self.assertNotIn('dwellingLvl8', self.town['buildings'])
        self.assertNotIn('dwellingUpLvl1', self.town['structures'])
        self.assertNotIn('dwellingUpLvl1', self.town['buildings'])
        originalTown = load('config/factions/conflux.json')['conflux']['town']
        self.assertEqual(
            originalTown['hallSlots'][3][0], ['dwellingLvl1', 'dwellingUpLvl1'])
        self.assertEqual(originalTown['buildings']['dwellingUpLvl1']['upgrades'], 'dwellingLvl1')
        roster = list(originalTown['creatures'])
        for row, members in self.town['creatures'].items():
            roster[int(row.removeprefix('modify@')) - 1] = members
        categories = load('config/newHorizonsCreatureCategories.json')['creatures']
        bands = [categories[creature if ':' in creature else f'core:{creature}']
                 for members in roster for creature in members]
        self.assertEqual(bands.count('core'), 5, 'Pixie/Sprite/Faerie and Wisp Core lines')
        self.assertEqual(bands.count('elite'), 8, 'Four Elemental Elite base/upgrade lines')
        self.assertEqual(bands.count('champion'), 2)
        self.assertNotIn('psychicElemental', [creature for members in roster for creature in members])
        self.assertNotIn('magicElemental', [creature for members in roster for creature in members])

    def test_retired_garden_keeps_legacy_growth_for_the_whole_pixie_line(self):
        garden = self.town['buildings']['horde1']
        self.assertEqual(garden['mode'], 'special', 'New matches cannot construct the Garden of Life')
        self.assertIn('no longer be constructed', garden['description'])
        self.assertNotIn('bonuses', garden, 'The old row-8 Sprite bonus is no longer reachable')
        rules = load('config/newHorizonsCreatureCategories.json')['growthLines']
        self.assertEqual(rules['core:pixie']['hordeGrowthOverride'], 4)
        self.assertEqual(rules['core:pixie']['weeklyBaseGrowth'], 14)
        self.assertEqual(rules['core:pixie']['members'], ['core:pixie', 'core:sprite', 'new-horizons:faerie'])
        self.assertNotIn('core:sprite', rules)
        self.assertEqual(rules['new-horizons:wisp'], {
            'weeklyBaseGrowth': 8,
            'members': ['new-horizons:wisp', 'new-horizons:wispUpgrade']})

    def test_hall_offers_one_pixie_chain_and_the_nexus_instead_of_the_garden(self):
        slots = self.town['hallSlots']
        self.assertEqual(slots['modify@4'], [
            ['dwellingLvl1', 'dwellingUpLvl1', 'dwellingUp2Lvl1'], ['dwellingLvl6', 'dwellingUpLvl6'],
            ['dwellingLvl2', 'dwellingUpLvl2'], ['dwellingLvl3', 'dwellingUpLvl3']])
        self.assertEqual(slots['modify@5'], [
            ['dwellingLvl4', 'dwellingUpLvl4'], ['dwellingLvl5', 'dwellingUpLvl5'],
            ['dwellingLvl7', 'dwellingUpLvl7']])
        self.assertEqual(slots['modify@3'], {'modify@3': ['special3']})
        self.assertNotIn('horde1', json.dumps(slots))
        original = load('config/factions/conflux.json')['conflux']['town']
        self.assertEqual(
            original['hallSlots'][3][0], ['dwellingLvl1', 'dwellingUpLvl1'])
        self.assertNotIn('dwellingLvl8', original['buildings'])

    def test_wisp_dwelling_has_core_access_and_preserves_champion_progression(self):
        buildings = self.town['buildings']
        base = buildings['dwellingLvl6']
        upgrade = buildings['dwellingUpLvl6']
        self.assertEqual(base['name'], 'Altar of Magic')
        self.assertIn('Wisps', base['description'])
        self.assertEqual(base['requires#override'], ['fort'])
        self.assertEqual(base['cost#override'], {
            'gold': 1500, 'wood': 5, 'ore': 5, 'mercury': 0,
            'sulfur': 0, 'crystal': 0, 'gems': 0})
        self.assertEqual(upgrade['upgrades'], 'dwellingLvl6')
        self.assertIn('Greater Wisps', upgrade['description'])
        self.assertEqual(upgrade['requires#override'], ['allOf'])
        self.assertEqual(upgrade['cost#override'], {
            'gold': 1000, 'wood': 0, 'ore': 5, 'mercury': 0,
            'sulfur': 0, 'crystal': 0, 'gems': 0})
        self.assertEqual(buildings['dwellingLvl7']['requires#override'], [
            'allOf', ['dwellingLvl4'], ['dwellingLvl5']])
        # Keep the reused dwelling IDs and original Altar of Magic artwork.
        original = load('config/factions/conflux.json')['conflux']['town']
        self.assertEqual(buildings['dwellingLvl7']['requires#override'],
                         original['buildings']['dwellingLvl6']['requires'])
        self.assertEqual(original['buildings']['dwellingLvl7']['requires'], ['dwellingLvl6'])
        self.assertEqual(original['structures']['dwellingUpLvl6']['animation'], 'TBELUP_5.def')
        self.assertNotIn('dwellingLvl6', self.town['structures'])
        self.assertNotIn('dwellingUpLvl6', self.town['structures'])

    def test_wisp_creatures_use_provisional_stats_and_authored_assets(self):
        creatures = load('Mods/new-horizons/Content/config/creatures/conflux.json')
        categories = load('config/newHorizonsCreatureCategories.json')
        leadership = load('config/newHorizonsCapabilities.json')['leadership']['creatureRequirements']
        expected = {
            'wisp': {
                'name': 'Wisp', 'attack': 7, 'defense': 4, 'minDamage': 2,
                'maxDamage': 3, 'hitPoints': 12, 'speed': 5, 'initiative': 6,
                'growth': 8, 'gold': 160, 'leadership': 140,
                'fightValue': 240, 'aiValue': 260, 'animation': 'Wisp',
                'map': 'WispMap', 'iconLarge': 'Wisp/icons/wisp-icon-58x64.png',
                'iconSmall': 'Wisp/icons/wisp-icon-32.png',
            },
            'wispUpgrade': {
                'name': 'Greater Wisp', 'attack': 9, 'defense': 6, 'minDamage': 3,
                'maxDamage': 4, 'hitPoints': 16, 'speed': 6, 'initiative': 7,
                'growth': 8, 'gold': 240, 'leadership': 140,
                'fightValue': 360, 'aiValue': 400, 'animation': 'WispUpgrade',
                'map': 'WispUpgradeMap', 'iconLarge': 'WispUpgrade/icons/icon-58x64.png',
                'iconSmall': 'WispUpgrade/icons/icon-32x32.png',
            },
        }
        for key, values in expected.items():
            with self.subTest(creature=key):
                creature = creatures[key]
                creature_id = f'new-horizons:{key}'
                self.assertEqual(creature['name']['singular'], values['name'])
                self.assertEqual(creature['faction'], 'core:conflux')
                self.assertEqual(creature['level'], 6)
                self.assertEqual(creature['speed'], values['speed'])
                self.assertEqual(creature['initiative'], values['initiative'])
                self.assertEqual(creature['hitPoints'], values['hitPoints'])
                self.assertEqual(creature['attack'], values['attack'])
                self.assertEqual(creature['defense'], values['defense'])
                self.assertEqual(creature['damage'], {
                    'min': values['minDamage'], 'max': values['maxDamage']})
                self.assertEqual(creature['growth'], values['growth'])
                self.assertEqual(creature['cost'], {'gold': values['gold']})
                self.assertEqual(creature['fightValue'], values['fightValue'])
                self.assertEqual(creature['aiValue'], values['aiValue'])
                self.assertEqual(creature['advMapAmount'], {'min': 8, 'max': 16})
                self.assertFalse(creature['doubleWide'])
                self.assertEqual(categories['creatures'][creature_id], 'core')
                self.assertEqual(leadership[creature_id], values['leadership'])

                abilities = creature['abilities']
                self.assertEqual(abilities['passThrough']['type'], 'PASS_THROUGH')
                self.assertEqual(abilities['shooter'], {'type': 'SHOOTER'})
                self.assertEqual(abilities['shootingRange'], {'type': 'LIMITED_SHOOTING_RANGE', 'val': 6})
                # Beta 23: Body of Light, Magic Resistance 50 and Spell Grounding 2 or 3.
                magic = abilities['magicProtection']
                self.assertEqual((magic['type'], magic['subtype'], magic['val']), ('RESISTANCE', 'resistanceMagic', 5000))
                self.assertEqual(abilities['spellGrounding']['type'], 'SPELL_GROUNDING')
                self.assertEqual(abilities['spellGrounding']['val'], 2 if key == 'wisp' else 3)
                self.assertEqual(abilities['noRetaliation']['type'], 'BLOCKS_RETALIATION')
                self.assertNotIn('longReach', abilities)
                self.assertNotIn('canFly', abilities)
                self.assertEqual(creature['shots'], 12 if key == 'wisp' else 16)
                self.assertIn('missile', creature['graphics'])

                graphics = creature['graphics']
                self.assertEqual(graphics['animation'], values['animation'])
                self.assertEqual(graphics['map'], values['map'])
                self.assertEqual(graphics['mapAttackFromLeft'], f"{values['map']}.def:0:0")
                self.assertEqual(graphics['mapAttackFromRight'], f"{values['map']}.def:0:0")
                self.assertEqual(graphics['iconLarge'], values['iconLarge'])
                self.assertEqual(graphics['iconSmall'], values['iconSmall'])
                sprites = ArtPath()
                images = ArtPath()
                self.assertTrue((sprites / f"{values['animation']}.json").is_file())
                self.assertTrue((sprites / f"{values['map']}.json").is_file())
                self.assertTrue((images / values['iconLarge']).is_file())
                self.assertTrue((images / values['iconSmall']).is_file())
                self.assertEqual(creature['sound'], {
                    'attack': 'MAGICBLT.wav', 'move': 'AELMMOVE.wav', 'wince': 'AELMWNCE.wav'})

        self.assertEqual(creatures['wisp']['upgrades'], ['new-horizons:wispUpgrade'])
        self.assertEqual(creatures['wispUpgrade']['upgrades'], [])

        # Provisional fight/AI values use the same transparent stat proxy for both:
        # twice HP-weighted attack/defense/damage plus a speed/initiative term,
        # rounded to tens, then a modest 10% AI premium. The 2x factor is a
        # provisional allowance for the supplied pass-through/reach/MDR package.
        for key, creature in creatures.items():
            if key not in expected:
                continue
            averageDamage = (creature['damage']['min'] + creature['damage']['max']) / 2
            statProxy = creature['hitPoints'] * (
                averageDamage + 0.25 * (creature['attack'] + creature['defense']))
            statProxy += 5 * (creature['speed'] + creature['initiative'])
            expectedFight = round(2 * statProxy / 10) * 10
            expectedAI = round(1.1 * expectedFight / 10) * 10
            self.assertEqual(creature['fightValue'], expectedFight)
            self.assertEqual(creature['aiValue'], expectedAI)

    def test_wisp_definitions_match_the_creature_schema(self):
        schema = load('config/schemas/creature.json')
        bonusSchema = load('config/schemas/bonusInstance.json')
        resolver = RefResolver.from_schema(schema, store={'bonusInstance.json': bonusSchema})
        validator = Draft4Validator(schema, resolver=resolver)
        creatures = load('Mods/new-horizons/Content/config/creatures/conflux.json')
        for key in ('wisp', 'wispUpgrade'):
            with self.subTest(creature=key):
                validator.validate(creatures[key])

    def test_conflux_has_no_second_horde_building_or_fire_growth_producer(self):
        original = load('config/factions/conflux.json')['conflux']['town']
        self.assertEqual(original['horde'], [0, -1])
        self.assertNotIn('horde', self.town, 'Keep the original disabled second Horde mapping')
        self.assertIsNone(original['buildings']['horde2'])
        self.assertIsNone(self.town['buildings']['horde2'])
        self.assertIsNone(original['buildings']['horde2Upgr'])
        self.assertNotIn('horde2Upgr', self.town['buildings'])
        self.assertNotIn('horde2', original['structures'])
        self.assertNotIn('horde2', self.town['structures'])
        self.assertNotIn('horde2', json.dumps(original['hallSlots']))
        self.assertNotIn('horde2', json.dumps(self.town['hallSlots']))
        self.assertNotIn('Vault of Ashes', json.dumps(self.town))
        line = load('config/newHorizonsCreatureCategories.json')['growthLines']['core:fireElemental']
        self.assertEqual(line['weeklyBaseGrowth'], 4)
        self.assertNotIn('hordeGrowthOverride', line)
        self.assertEqual(line['members'], ['core:fireElemental', 'core:energyElemental'])

    def test_original_building_icons_are_referenced_not_replaced_or_extracted(self):
        images = json.loads((ArtPath() / 'NH_conflux_buildings.json').read_text())['images']
        self.assertEqual(len(images), 45)
        frames = {image['frame']: image for image in images}
        self.assertEqual(set(frames), set(range(44)) | {150})
        for frame, image in frames.items():
            self.assertEqual(image, {
                'group': 0, 'frame': frame, 'defFile': 'HALLELEM.DEF',
                'defGroup': 0, 'defFrame': {150: 37, 24: 33}.get(frame, frame)})


if __name__ == '__main__':
    unittest.main()


class ConfluxFaerieAndNexusDataTest(unittest.TestCase):
    def setUp(self):
        self.town = load('Mods/new-horizons/Content/config/factions/confluxCreatureRanks.json')['core:conflux']['town']

    def test_faerie_stats_costs_and_faerie_dust(self):
        faerie = load('Mods/new-horizons/Content/config/creatures/conflux.json')['faerie']
        self.assertEqual(faerie['name'], {'singular': 'Faerie', 'plural': 'Faeries'})
        self.assertEqual((faerie['attack'], faerie['defense'], faerie['hitPoints'], faerie['speed']), (3, 3, 4, 10))
        self.assertEqual(faerie['damage'], {'min': 2, 'max': 3})
        self.assertEqual(faerie['cost'], {'gold': 60})
        self.assertEqual((faerie['level'], faerie['growth'], faerie['upgrades']), (1, 14, []))
        self.assertNotIn('initiative', faerie, 'Initiative is copied from Speed, like the Pixie and Sprite')
        abilities = faerie['abilities']
        self.assertEqual(abilities['canFly'], {'type': 'FLYING'})
        self.assertEqual(abilities['noRetaliation'], {'type': 'BLOCKS_RETALIATION'})
        self.assertEqual(abilities['faerieDust'], {
            'type': 'SPELL_AFTER_ATTACK', 'subtype': 'core:blind', 'val': 20, 'addInfo': [3, 0],
            'description': '{Faerie Dust}\nEach attack has a ${val}% chance to Blind the target for 1 round.'})
        self.assertEqual(abilities['faerieDustDuration'], {'type': 'CREATURE_ENCHANT_POWER', 'val': 1})
        self.assertEqual(load('config/newHorizonsCreatureCategories.json')['creatures']['new-horizons:faerie'], 'core')
        self.assertEqual(load('config/newHorizonsCapabilities.json')['leadership']['creatureRequirements']['new-horizons:faerie'], 45)
        graphics = faerie['graphics']
        for role in ('animation', 'map'):
            self.assertTrue((ArtPath() / graphics[role]).is_file())
        for role in ('iconLarge', 'iconSmall', 'mapAttackFromLeft', 'mapAttackFromRight'):
            self.assertTrue((ArtPath() / graphics[role]).is_file())
        self.assertEqual((ArtPath() / graphics['iconLarge']).open_image().size, (58, 64))
        self.assertEqual((ArtPath() / graphics['iconSmall']).open_image().size, (32, 32))

    def test_faerie_definition_matches_the_creature_schema(self):
        schema = load('config/schemas/creature.json')
        bonusSchema = load('config/schemas/bonusInstance.json')
        resolver = RefResolver.from_schema(schema, store={'bonusInstance.json': bonusSchema})
        Draft4Validator(schema, resolver=resolver).validate(
            load('Mods/new-horizons/Content/config/creatures/conflux.json')['faerie'])

    def test_faerie_garden_uses_the_stock_upgraded_garden_presentation(self):
        garden = self.town['buildings']['dwellingUp2Lvl1']
        self.assertEqual(garden['upgrades'], 'dwellingUpLvl1')
        self.assertEqual(garden['requires'], ['mageGuild2'])
        self.assertEqual(garden['cost'], {'gold': 2000, 'mercury': 5})
        self.assertEqual(self.town['structures']['dwellingUp2Lvl1'], {
            'animation': 'TBELHRD2.def', 'x': 689, 'y': 250, 'z': 9,
            'border': 'TOELHRD2.bmp', 'area': 'TZELHRD2.bmp'})

    def test_elemental_nexus_building_structure_and_art(self):
        nexus = self.town['buildings']['special3']
        self.assertEqual(nexus['name'], 'Elemental Nexus')
        self.assertEqual(nexus['requires'], ['mageGuild2'])
        self.assertEqual(nexus['cost'], {'gold': 3000, 'mercury': 5, 'crystal': 5})
        structure = self.town['structures']['special3']
        self.assertEqual((structure['x'], structure['y'], structure['currentFrameOnly']), (405, 71, True))
        frames = json.loads((ArtPath() / (structure['animation'] + '.json')).read_text())['images']
        self.assertEqual([image['frame'] for image in frames], list(range(100)))
        for image in frames:
            picture = (ArtPath() / image['file']).open_image()
            self.assertEqual((picture.mode, picture.size), ('RGBA', (64, 124)))
        for mask in ('area', 'border'):
            self.assertEqual((ArtPath() / structure[mask]).open_image().size, (64, 124))
        for mode in ('rainbow', 'air', 'water', 'fire', 'earth'):
            self.assertEqual((ArtPath() / f'NH_conflux/nexus/icons/{mode}.png').open_image().size, (150, 70))

    def test_building_icons_add_the_nexus_and_faerie_garden(self):
        self.assertEqual(self.town['buildingsIcons'], 'NH_conflux_buildings_nexus')
        frames = {image['frame']: image for image in
                  json.loads((ArtPath() / 'NH_conflux_buildings_nexus.json').read_text())['images']}
        self.assertEqual(frames[22], {'group': 0, 'frame': 22, 'file': 'NH_conflux/nexus/icons/rainbow.png'})
        self.assertEqual(frames[44], {'group': 0, 'frame': 44, 'defFile': 'HALLELEM.DEF', 'defGroup': 0, 'defFrame': 19})
