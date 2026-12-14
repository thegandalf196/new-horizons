"""Unactivated capability data checks, not native or GUI acceptance."""
import json
from pathlib import Path
import unittest
import subprocess
import sys
import tempfile
import re
import copy
from jsonschema import Draft4Validator

ROOT = Path(__file__).resolve().parents[2]

CANONICAL_CLASS_PROFILES = {
    'core:knight': {'base': 1025, 'perLevel': 55},
    'core:cleric': {'base': 725, 'perLevel': 35},
    'core:ranger': {'base': 950, 'perLevel': 50},
    'core:druid': {'base': 650, 'perLevel': 30},
    'core:alchemist': {'base': 875, 'perLevel': 45},
    'core:wizard': {'base': 650, 'perLevel': 30},
    'core:demoniac': {'base': 1025, 'perLevel': 55},
    'core:heretic': {'base': 725, 'perLevel': 35},
    'core:deathknight': {'base': 950, 'perLevel': 50},
    'core:necromancer': {'base': 725, 'perLevel': 35},
    'core:overlord': {'base': 1025, 'perLevel': 55},
    'core:warlock': {'base': 725, 'perLevel': 35},
    'core:barbarian': {'base': 1100, 'perLevel': 60},
    'core:battlemage': {'base': 875, 'perLevel': 45},
    'core:beastmaster': {'base': 1100, 'perLevel': 60},
    'core:witch': {'base': 725, 'perLevel': 35},
    'core:planeswalker': {'base': 875, 'perLevel': 45},
    'core:elementalist': {'base': 650, 'perLevel': 30},
}

CANONICAL_LEADERSHIP_REQUIREMENTS = {
    'core:pikeman': 60,
    'core:archer': 90,
    'core:swordsman': 150,
    'core:griffin': 220,
    'core:monk': 320,
    'core:cavalier': 450,
    'core:angel': 650,
    'core:centaur': 60,
    'core:dwarf': 90,
    'core:woodElf': 140,
    'core:pegasus': 210,
    'core:dendroidGuard': 280,
    'core:unicorn': 420,
    'core:greenDragon': 650,
    'core:gremlin': 50,
    'core:stoneGargoyle': 80,
    'core:ironGolem': 140,
    'core:mage': 300,
    'core:genie': 240,
    'core:naga': 450,
    'core:giant': 650,
    'core:imp': 50,
    'core:gog': 90,
    'core:hellHound': 150,
    'core:demon': 220,
    'core:pitFiend': 320,
    'core:efreet': 430,
    'core:devil': 650,
    'core:skeleton': 45,
    'core:walkingDead': 80,
    'core:wight': 130,
    'core:vampire': 230,
    'core:lich': 330,
    'core:blackKnight': 470,
    'core:boneDragon': 650,
    'core:troglodyte': 55,
    'core:harpy': 90,
    'core:beholder': 140,
    'core:medusa': 230,
    'core:minotaur': 330,
    'core:manticore': 430,
    'core:redDragon': 650,
    'core:goblin': 50,
    'core:goblinWolfRider': 90,
    'core:orc': 140,
    'core:ogre': 250,
    'core:roc': 300,
    'core:cyclop': 450,
    'core:behemoth': 650,
    'core:gnoll': 55,
    'core:lizardman': 90,
    'core:serpentFly': 140,
    'core:basilisk': 230,
    'core:gorgon': 340,
    'core:wyvern': 430,
    'core:hydra': 650,
    'core:pixie': 45,
    'core:sprite': 45,
    'core:airElemental': 250,
    'core:waterElemental': 250,
    'core:fireElemental': 250,
    'core:earthElemental': 250,
    'core:psychicElemental': 320,
    'core:magicElemental': 320,
    'core:firebird': 650,
    'core:phoenix': 650,
    'core:rogue': 90,
    'core:enchanter': 380,
    'core:sharpshooter': 170,
    'new-horizons:wisp': 140,
    'new-horizons:wispUpgrade': 140,
    'new-horizons:ghost': 130,
}


REWORK_CLASS_PROFILES = {
    'core:knight': {'base': 1625, 'perLevel': 95},
    'core:cleric': {'base': 875, 'perLevel': 45},
    'core:ranger': {'base': 1550, 'perLevel': 90},
    'core:druid': {'base': 725, 'perLevel': 35},
    'core:alchemist': {'base': 1250, 'perLevel': 70},
    'core:wizard': {'base': 650, 'perLevel': 30},
    'core:demoniac': {'base': 1625, 'perLevel': 95},
    'core:heretic': {'base': 875, 'perLevel': 45},
    'core:deathknight': {'base': 1475, 'perLevel': 85},
    'core:necromancer': {'base': 875, 'perLevel': 45},
    'core:overlord': {'base': 1625, 'perLevel': 95},
    'core:warlock': {'base': 800, 'perLevel': 40},
    'core:barbarian': {'base': 1850, 'perLevel': 110},
    'core:battlemage': {'base': 1250, 'perLevel': 70},
    'core:beastmaster': {'base': 1850, 'perLevel': 110},
    'core:witch': {'base': 800, 'perLevel': 40},
    'core:planeswalker': {'base': 1325, 'perLevel': 75},
    'core:elementalist': {'base': 650, 'perLevel': 30},
}


class CapabilityDataTest(unittest.TestCase):
    def setUp(self):
        self.rules = json.loads((ROOT / 'config/newHorizonsCapabilities.json').read_text())

    def test_current_ruleset_restores_leadership_and_retires_command(self):
        self.assertEqual(self.rules['schemaVersion'], 1)
        self.assertEqual(self.rules['rulesetVersion'], 7)
        self.assertNotIn('armyCommand', self.rules)
        self.assertEqual(self.rules['classProfiles'], REWORK_CLASS_PROFILES)
        self.assertEqual(self.rules['leadership']['globalScalePercent'], 100)
        self.assertEqual(self.rules['leadership']['creatureRequirements'],
                         CANONICAL_LEADERSHIP_REQUIREMENTS | {'core:mummy': 50, 'new-horizons:faerie': 45})

    def test_efficiency_policy_is_complete_configurable_and_version_bound(self):
        schema = json.loads((ROOT / 'config/schemas/newHorizonsCapabilities.json').read_text())
        validator = Draft4Validator(schema)
        policy = self.rules['leadership']['efficiencyPolicy']
        self.assertEqual(policy['authorityRankBonusPercent'], [0, 15, 30, 45])
        self.assertEqual(policy['authorityPerkBonusPercent'], {
            'massedRanks': 25, 'veteranCadre': 25, 'familiarStandards': 20,
            'foreignLegion': 30, 'officerCorps': 25, 'missileCommand': 25,
            'regimentalOrganization': 25, 'combinedArms': 35,
            'grandMarshal': 25, 'masterOfLegions': 50,
        })
        for key in policy:
            candidate = copy.deepcopy(self.rules)
            del candidate['leadership']['efficiencyPolicy'][key]
            self.assertFalse(validator.is_valid(candidate), key)
        for bad in (None, True, -1, '25'):
            candidate = copy.deepcopy(self.rules)
            candidate['leadership']['efficiencyPolicy']['authorityPerkBonusPercent']['massedRanks'] = bad
            self.assertFalse(validator.is_valid(candidate), bad)
        changed = copy.deepcopy(self.rules)
        changed['leadership']['efficiencyPolicy']['authorityRankBonusPercent'][1] = 16
        changed['leadership']['efficiencyPolicy']['authorityPerkBonusPercent']['massedRanks'] = 26
        validator.validate(changed)
        historical = copy.deepcopy(self.rules)
        historical['rulesetVersion'] = 6
        historical.pop('defaultStartingArmyVersion')
        self.assertFalse(validator.is_valid(historical))
        historical['leadership'].pop('efficiencyPolicy')
        validator.validate(historical)

    def test_castle_package_has_independent_captured_policy(self):
        self.assertEqual(self.rules['defaultStartingArmyVersion'], 1)
        validator = Draft4Validator(json.loads((ROOT / 'config/schemas/newHorizonsCapabilities.json').read_text()))
        for bad in (None, True, 0, 2, '1'):
            candidate = copy.deepcopy(self.rules)
            candidate['defaultStartingArmyVersion'] = bad
            self.assertFalse(validator.is_valid(candidate), bad)
        self.assertEqual(self.rules['leadership']['upgradeMultiplierPercent'], 100)
        self.assertEqual(self.rules['leadership']['upgradeRounding'], 1)

    def test_historical_v4_fixture_preserves_retired_tables(self):
        fixture = (ROOT / 'test/hero/HistoricalCapabilityRules.h').read_text()
        captured = json.loads(re.search(r'R"\((.*?)\)"', fixture, re.S).group(1))
        self.assertEqual(captured['classProfiles'], CANONICAL_CLASS_PROFILES)
        leadership = captured['leadership']
        self.assertEqual(leadership['globalScalePercent'], 100)
        self.assertEqual(leadership['creatureRequirements'], CANONICAL_LEADERSHIP_REQUIREMENTS)
        self.assertEqual(captured['siege'], self.rules['siege'])
        current_shop = copy.deepcopy(self.rules['warMachineShop'])
        current_shop.pop('inventoryByFaction', None)
        self.assertEqual(captured['warMachineShop'], current_shop)
        self.assertNotIn('inventoryByFaction', captured['warMachineShop'])

    def test_v7_schema_validates_current_rules_and_excludes_command(self):
        schema = json.loads((ROOT / 'config/schemas/newHorizonsCapabilities.json').read_text())
        Draft4Validator.check_schema(schema)
        validator = Draft4Validator(schema)
        validator.validate(self.rules)
        invalid = copy.deepcopy(self.rules)
        invalid['armyCommand'] = {'version': 1}
        self.assertFalse(validator.is_valid(invalid))

    def test_schema_retains_historical_v1_through_v4(self):
        schema = json.loads((ROOT / 'config/schemas/newHorizonsCapabilities.json').read_text())
        validator = Draft4Validator(schema)
        fixture = (ROOT / 'test/hero/HistoricalCapabilityRules.h').read_text()
        historical = json.loads(re.search(r'R"\((.*?)\)"', fixture, re.S).group(1))
        for version in range(1, 5):
            saved = copy.deepcopy(historical)
            saved['rulesetVersion'] = version
            if version < 4:
                del saved['warMachineShop']
            if version < 3:
                saved['siege'] = {'ballistaDamageMultiplier': [1, 2, 3, 4]}
            if version == 1:
                saved['leadership'] = {'skillBonusPercent': [0, 10, 20, 30],
                                       'minimumMovementPercent': 50}
            with self.subTest(version=version):
                validator.validate(saved)

    def test_module_description_identifies_current_command_policy(self):
        module = json.loads((ROOT / 'Mods/new-horizons/mod.json').read_text())
        self.assertIn('Leadership', module['description'])
        self.assertIn('Authority raises effective Leadership', module['description'])
        self.assertIn('configured starting Skills and perks', module['description'])
        self.assertIn('four fixed weighted offers', module['description'])
        self.assertIn('one Skill or perk advancement', module['description'])
        self.assertIn('Supported existing saves retain their captured rules', module['description'])
        self.assertIn('Revised Estates', module['description'])
        self.assertNotIn('Every acquired Skill rank immediately grants', module['description'])
        self.assertNotIn('upgraded creatures require 120%', module['description'])

    def test_siege_rank_table_remains_canonical(self):
        self.assertEqual(self.rules['siege'], {
            'ballistaDamageMultiplier': [1, 2, 3, 4],
            'siegeRating': [0, 20, 40, 60],
            'outputs': {
                'ballistaDamage': {'base': 50, 'siegeCoefficientHalf': 4},
                'catapultStructuralDamage': {'base': 100, 'siegeCoefficientHalf': 6},
                'firstAidHealing': {'base': 75, 'siegeCoefficientHalf': 6},
                'defensiveTowerDamage': {'base': 60, 'siegeCoefficientHalf': 3},
            },
            'directControlChance': [0, 100, 100, 100],
        })

    def test_private_capability_generation_preserves_live_module(self):
        live = ROOT / 'Mods/new-horizons/mod.json'
        before = live.read_bytes()
        script = ROOT / 'tools/update-new-horizons-module.py'
        (ROOT / 'build').mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(dir=ROOT / 'build') as temporary:
            output = Path(temporary) / 'mod.json'
            command = [sys.executable, str(script), '--capability-preview-output', str(output)]
            subprocess.run(command, check=True, capture_output=True)
            metadata = json.loads(output.read_text())
            self.assertEqual(metadata['version'], '0.4.0')
            self.assertEqual(metadata['settings']['heroes']['newHorizonsCapabilities'], self.rules)
            subprocess.run(command + ['--check'], check=True, capture_output=True)
            self.assertNotEqual(subprocess.run(command, capture_output=True).returncode, 0)
        self.assertEqual(live.read_bytes(), before)
        self.assertNotEqual(subprocess.run([sys.executable, str(script), '--capability-preview-output', str(live)], capture_output=True).returncode, 0)

    def test_capability_only_control_is_separate_and_non_overwriting(self):
        script = ROOT / 'tools/update-new-horizons-module.py'
        live = ROOT / 'Mods/new-horizons/mod.json'
        before = live.read_bytes()
        (ROOT / 'build').mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(dir=ROOT / 'build') as temporary:
            output = Path(temporary) / 'control.json'
            command = [sys.executable, str(script), '--capability-only-control-output', str(output)]
            subprocess.run(command, check=True, capture_output=True)
            metadata = json.loads(output.read_text())
            self.assertEqual(metadata['settings']['heroes']['newHorizons'], {})
            self.assertEqual(metadata['settings']['heroes']['newHorizonsCapabilities'], self.rules)
            self.assertIn('diagnostic', metadata['name'])
            subprocess.run(command + ['--check'], check=True, capture_output=True)
            self.assertNotEqual(subprocess.run(command, capture_output=True).returncode, 0)
            self.assertNotEqual(subprocess.run(command + ['--capability-preview-output', str(output)], capture_output=True).returncode, 0)
        self.assertEqual(live.read_bytes(), before)
        self.assertNotEqual(subprocess.run([sys.executable, str(script), '--capability-only-control-output', str(live)], capture_output=True).returncode, 0)

    def test_schema_registered_and_default_module_matches_capabilities(self):
        schema = json.loads((ROOT / 'config/schemas/gameSettings.json').read_text())
        self.assertEqual(schema['properties']['heroes']['properties']['newHorizonsCapabilities']['$ref'], 'newHorizonsCapabilities.json')
        module = json.loads((ROOT / 'Mods/new-horizons/mod.json').read_text())
        productVersion = json.loads((ROOT / 'config/newHorizonsVersion.json').read_text())['version'].split('-', 1)[0]
        self.assertEqual(module['version'], productVersion)
        self.assertEqual(module['settings']['heroes']['newHorizonsCapabilities'], self.rules)


if __name__ == '__main__':
    unittest.main()
