#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Offline v2 shape checks; not VCMI loader, spell, AI or activation proof."""
import copy
import unittest

if __package__:
    from .test_new_horizons_content import legacy_rules, load
else:
    from test_new_horizons_content import legacy_rules, load


HERO_INACCESSIBLE_NONCANONICAL_CORE_SPELLS = frozenset({
    'core:airElemental', 'core:airShield', 'core:antiMagic', 'core:blind',
    'core:bloodlust', 'core:counterstrike', 'core:deathRipple',
    'core:destroyUndead', 'core:disguise', 'core:disruptingRay',
    'core:earthElemental', 'core:fireElemental', 'core:fireShield',
    'core:forceField', 'core:fortune', 'core:frenzy', 'core:haste', 'core:hypnotize',
    'core:magicMirror', 'core:mirth', 'core:prayer', 'core:precision',
    'core:protectAir', 'core:protectEarth', 'core:protectFire',
    'core:protectWater', 'core:removeObstacle', 'core:sacrifice',
    'core:scuttleBoat', 'core:shield', 'core:slayer', 'core:stoneSkin',
    'core:viewAir', 'core:viewEarth', 'core:visions', 'core:waterElemental',
})

NEW_HORIZONS_NON_ORDINARY_ACQUISITION_SPELLS = frozenset({
    'new-horizons:massBless', 'new-horizons:massCurse',
    'new-horizons:massRegeneration', 'new-horizons:massSlow',
    'new-horizons:massSorrow', 'new-horizons:masterChainLightning',
})

try:
    from jsonschema import Draft4Validator
    from referencing import Registry, Resource
except ImportError as error:
    raise unittest.SkipTest('Optional offline jsonschema dependencies unavailable; native schema gates remain required') from error


def magic_v2_rules(current):
    """Reconstruct the closed v2 profile without changing the current rules."""
    rules = copy.deepcopy(current)
    rules['rulesetVersion'] = 2
    rules.pop('pointBlankPreservesAdjacentExemption')
    rules.pop('schoolRankPowerCoefficientPercent')
    rules.pop('spellcraftEfficiencyPercent')
    # v2 knows one Spell Point a point of Knowledge and no recovery fields.
    rules['spellPoints'] = {'rulesetVersion': 1, 'intelligenceMaximumPercent': 130}
    # v2 is an earlier captured profile, not current v3 with a new version.
    for key in ('morale', 'creatureAbilities', 'protectedAdventureBarriers', 'heroLuck', 'heroMorale', 'resistance'):
        rules.pop(key, None)
    rules['adventureSpells']['core:waterWalk'].pop('requireLegalDayEnd', None)
    rules['adventureSpells']['core:fly'].pop('requireLegalDayEnd', None)
    rules['spells']['core:quicksand'].pop('selectedPlacement')
    rules['spells']['core:quicksand'].pop('rawSpellPowerPerPatch')
    rules['spells']['core:earthquake'].pop('earthquake')
    for row in rules['spells'].values():
        row.pop('structures', None)
        row.pop('selectedPlacement', None)
        row.pop('heroAccess', None)
        row.pop('restoration', None)
        for key in ('propagationLimit', 'implosion', 'ignoreInterveningBarriers',
                    'temporaryMagicalEffectsOnly', 'schoolRankDurations',
                    'burnGroundedFlyers', 'theChosen', 'focusMagic', 'slow', 'livingArmor',
                    'magicArrow', 'elementalTag', 'elementalAreaDamage'):
            row.pop(key, None)
    rules['spells'] = {key: row for key, row in rules['spells'].items()
                            if 'variant' not in row}
    return rules


class MagicV2DataTest(unittest.TestCase):
    def test_hat_description_patch_is_registered_without_changing_core_artifact(self):
        metadata = load('Mods/new-horizons/mod.json')
        path = 'config/artifacts/spellbindersHat.json'
        self.assertIn(path, metadata['artifacts'])
        patch = load('Mods/new-horizons/Content/' + path)
        description = patch['core:spellbindersHat']['text']['description']
        self.assertIn('While equipped', description)
        self.assertIn('Level 5 combat spells', description)
        self.assertIn('not spells you have learned', description)
        self.assertNotIn('bonuses', patch['core:spellbindersHat'])

    def setUp(self):
        self.v1 = load('config/schemas/newHorizonsMagic.json')
        self.v2 = load('config/schemas/newHorizonsMagicV2.json')
        self.v3 = load('config/schemas/newHorizonsMagicV3.json')
        registry = Registry().with_resources([
            ('vcmi:newHorizonsMagic', Resource.from_contents(self.v1)),
            ('vcmi:newHorizonsMagicV2', Resource.from_contents(self.v2)),
            ('vcmi:newHorizonsMagicV3', Resource.from_contents(self.v3)),
        ])
        self.registry = registry
        self.old_validator = Draft4Validator(self.v1, registry=registry)
        self.validator = Draft4Validator(self.v2, registry=registry)
        self.v3_rules = load('config/newHorizonsMagic.json')
        self.rules = magic_v2_rules(self.v3_rules)
        self.old_rules = legacy_rules(self.rules)
        self.formula_spell = 'core:magicArrow'

    def test_point_blank_precedence_marker_is_current_boolean_only(self):
        validator = Draft4Validator(self.v3, registry=self.registry)
        self.assertIs(self.v3_rules['pointBlankPreservesAdjacentExemption'], True)
        for value in (False, True):
            current = copy.deepcopy(self.v3_rules)
            current['pointBlankPreservesAdjacentExemption'] = value
            validator.validate(current)
        for invalid in (None, 0, 1, 'true', {}, []):
            current = copy.deepcopy(self.v3_rules)
            current['pointBlankPreservesAdjacentExemption'] = invalid
            self.assertFalse(validator.is_valid(current))
        for historical, older_validator in ((self.rules, self.validator),
                                             (self.old_rules, self.old_validator)):
            older_validator.validate(historical)
            with_marker = copy.deepcopy(historical)
            with_marker['pointBlankPreservesAdjacentExemption'] = True
            self.assertFalse(older_validator.is_valid(with_marker))

    def test_captured_hero_luck_morale_defaults_and_module_match(self):
        expected = {
            'luckyDayChanceScalePercent': 100, 'erraticManaChanceScalePercent': 100,
            'druidicLuckChanceScalePercent': 100, 'orderMultiplierPercent': 200,
            'damageMultiplierPercent': 200, 'manaRefundPercent': 50,
        }
        self.assertEqual(self.v3_rules['heroLuck'], expected)
        self.assertNotIn('heroMorale', self.v3_rules)
        module = load('Mods/new-horizons/mod.json')['settings']['magic']['newHorizons']
        self.assertEqual(module['heroLuck'], expected)
        self.assertNotIn('heroMorale', module)
        # Reuse established curves rather than silently creating independent dice.
        self.assertEqual(load('config/newHorizonsCombat.json')['combat']['goodLuckChance'],
                         list(range(4, 41, 4)))
        self.assertEqual(self.v3_rules['morale']['goodChance'], list(range(3, 31, 3)))
        self.assertEqual(self.v3_rules['morale']['diceSize'], 100)

    def test_hero_action_blocks_are_optional_v3_only_and_structurally_closed(self):
        # Historical optional chance metadata is absent from the current default.
        self.v3_rules['heroMorale'] = {'heroicSpiritChanceScalePercent': 100}
        validator = Draft4Validator(self.v3, registry=self.registry)
        old = copy.deepcopy(self.v3_rules)
        for block in ('heroLuck', 'heroMorale'):
            old.pop(block)
            for invalid in (None, {}, {**self.v3_rules[block], 'extra': 1}):
                changed = copy.deepcopy(self.v3_rules)
                changed[block] = invalid
                with self.subTest(block=block, invalid=invalid):
                    self.assertFalse(validator.is_valid(changed))
            for field in self.v3_rules[block]:
                changed = copy.deepcopy(self.v3_rules)
                changed[block].pop(field)
                self.assertFalse(validator.is_valid(changed))
            legacy = copy.deepcopy(self.rules)
            legacy[block] = self.v3_rules[block]
            self.assertFalse(self.validator.is_valid(legacy))
        validator.validate(old)
        self.assertNotIn('heroLuck', self.rules)
        self.assertNotIn('heroMorale', self.old_rules)

    def test_hero_action_values_have_strict_integer_bounds(self):
        # Historical optional chance metadata is absent from the current default.
        self.v3_rules['heroMorale'] = {'heroicSpiritChanceScalePercent': 100}
        validator = Draft4Validator(self.v3, registry=self.registry)
        for block in ('heroLuck', 'heroMorale'):
            for field in self.v3_rules[block]:
                maximum = 100 if field == 'manaRefundPercent' else 1000
                for value in (-1, maximum + 1, True, 0.5, '100'):
                    changed = copy.deepcopy(self.v3_rules)
                    changed[block][field] = value
                    with self.subTest(block=block, field=field, value=value):
                        self.assertFalse(validator.is_valid(changed))
                for value in (0, maximum):
                    changed = copy.deepcopy(self.v3_rules)
                    changed[block][field] = value
                    validator.validate(changed)

    def test_resurrection_marker_is_optional_and_v3_only(self):
        validator = Draft4Validator(self.v3, registry=self.registry)
        row = self.v3_rules['spells']['core:resurrection']
        self.assertEqual(row['restoration'], {'version': 1})
        self.assertEqual(row['level'], 5)
        self.assertEqual(row['costs'], [11] * 4)
        validator.validate(self.v3_rules)
        markerless = copy.deepcopy(self.v3_rules)
        markerless['spells']['core:resurrection'].pop('restoration')
        validator.validate(markerless)
        self.assertNotIn('restoration', self.rules['spells']['core:resurrection'])
        self.assertNotIn('restoration', self.old_rules['spells']['core:resurrection'])
        invalid_v2 = copy.deepcopy(self.rules)
        invalid_v2['spells']['core:resurrection']['restoration'] = {'version': 1}
        self.assertFalse(self.validator.is_valid(invalid_v2))

    def test_resurrection_marker_shape_is_strict(self):
        validator = Draft4Validator(self.v3, registry=self.registry)
        for marker in (None, {}, {'version': 2}, {'version': 1.5},
                       {'version': '1'}, {'version': True},
                       {'version': 1, 'extra': 0}):
            with self.subTest(marker=marker):
                changed = copy.deepcopy(self.v3_rules)
                changed['spells']['core:resurrection']['restoration'] = marker
                self.assertFalse(validator.is_valid(changed))

    def test_named_schemas_and_valid_v2_formula(self):
        Draft4Validator.check_schema(self.v1)
        Draft4Validator.check_schema(self.v2)
        Draft4Validator.check_schema(self.v3)
        self.validator.validate(self.rules)
        Draft4Validator(self.v3, registry=self.registry).validate(self.v3_rules)
        self.old_validator.validate(self.old_rules)
        self.assertFalse(self.old_validator.is_valid(self.rules))
        self.assertFalse(self.validator.is_valid(self.old_rules))

    def test_noncanonical_core_spells_are_hero_inaccessible_but_world_active(self):
        spells = self.v3_rules['spells']
        hero_inaccessible = {
            identity for identity, row in spells.items()
            if row.get('heroAccess') is False
        }
        # Clone is retired entirely. The other restricted spells remain world-active.
        self.assertIs(spells['core:clone']['active'], False)
        self.assertEqual(hero_inaccessible, HERO_INACCESSIBLE_NONCANONICAL_CORE_SPELLS | {'core:clone'})

        non_ordinary_acquisition = {
            identity for identity, row in spells.items()
            if row.get('ordinaryAcquisition') is False
        }
        self.assertEqual(
            non_ordinary_acquisition,
            HERO_INACCESSIBLE_NONCANONICAL_CORE_SPELLS
            | NEW_HORIZONS_NON_ORDINARY_ACQUISITION_SPELLS | {'core:clone'},
        )

        for identity in sorted(HERO_INACCESSIBLE_NONCANONICAL_CORE_SPELLS):
            with self.subTest(spell=identity):
                row = spells[identity]
                self.assertIs(row.get('active', True), True)
                self.assertIs(row.get('heroAccess'), False)
                self.assertIs(row.get('ordinaryAcquisition'), False)
                self.assertTrue(row.get('schools'))

    def test_canonical_and_current_new_horizons_spell_rows_remain_unchanged(self):
        expected = {
            'core:haste': {
                'ordinaryAcquisition': False,
                'heroAccess': False,
                'schools': ['new-horizons:sorcery'],
                'level': 1,
                'costs': [2, 2, 2, 2],
            },
            'core:cure': {
                'schools': ['new-horizons:light'],
                'level': 1,
                'costs': [2, 2, 2, 2],
                'cureAfflictions': ['core:poison', 'core:disease'],
            },
            'core:bless': {
                'schools': ['new-horizons:light'],
                'level': 1,
                'costs': [2, 2, 2, 2],
            },
            'new-horizons:holyWrath': {
                'schools': ['new-horizons:light'],
                'level': 3,
                'costs': [6, 6, 6, 6],
                'directDamage': {'base': 40, 'powerCoefficient': 40},
            },
        }
        for identity, expected_row in expected.items():
            with self.subTest(spell=identity):
                self.assertEqual(self.v3_rules['spells'][identity], expected_row)

    def test_hero_access_is_optional_boolean_in_v3_only(self):
        validator = Draft4Validator(self.v3, registry=self.registry)
        missing = copy.deepcopy(self.v3_rules)
        for row in missing['spells'].values():
            row.pop('heroAccess', None)
        validator.validate(missing)
        for invalid in (None, 'false', 0, [], {}):
            changed = copy.deepcopy(self.v3_rules)
            changed['spells']['core:stoneSkin']['heroAccess'] = invalid
            self.assertFalse(validator.is_valid(changed))
        for rules, older_validator in ((self.rules, self.validator),
                                       (self.old_rules, self.old_validator)):
            older_validator.validate(rules)
            changed = copy.deepcopy(rules)
            changed['spells']['core:stoneSkin']['heroAccess'] = False
            self.assertFalse(older_validator.is_valid(changed))

    def test_earthquake_v3_parameters_are_bounded_and_absent_from_legacy(self):
        validator = Draft4Validator(self.v3, registry=self.registry)
        row = self.v3_rules['spells']['core:earthquake']
        self.assertEqual(row['level'], 3)
        self.assertEqual(row['costs'], [12] * 4)
        self.assertEqual(row['earthquake'], {
            'radius': 2, 'duration': 3, 'movementCost': 1,
            'structuralDamage': 100, 'baseSections': 2, 'maxSections': 4,
            'powerPerSection': 80, 'baseDamage': 30,
            'powerNumerator': 4, 'powerDivisor': 5,
        })
        for field, invalid in (('radius', 3), ('duration', 0),
                               ('structuralDamage', 0), ('movementCost', 2)):
            changed = copy.deepcopy(self.v3_rules)
            changed['spells']['core:earthquake']['earthquake'][field] = invalid
            self.assertFalse(validator.is_valid(changed))
        markerless = copy.deepcopy(self.v3_rules)
        markerless['spells']['core:earthquake'].pop('earthquake')
        self.assertTrue(validator.is_valid(markerless))
        legacy = copy.deepcopy(self.rules)
        legacy['spells']['core:earthquake']['earthquake'] = row['earthquake']
        self.assertFalse(self.validator.is_valid(legacy))

    def test_havoc_structure_v3_parameters_are_bounded_and_absent_from_legacy(self):
        validator = Draft4Validator(self.v3, registry=self.registry)
        for spell, percent in (('core:meteorShower', 50), ('core:armageddon', 100)):
            parameters = self.v3_rules['spells'][spell]['structures']
            self.assertEqual(parameters, {
                'fortificationDamagePercent': percent,
                'destroyOrdinaryObstacles': True,
            })
            for field, invalid in (('fortificationDamagePercent', 0),
                                   ('destroyOrdinaryObstacles', False)):
                changed = copy.deepcopy(self.v3_rules)
                changed['spells'][spell]['structures'][field] = invalid
                self.assertFalse(validator.is_valid(changed))
            markerless = copy.deepcopy(self.v3_rules)
            markerless['spells'][spell].pop('structures')
            self.assertTrue(validator.is_valid(markerless))
            legacy = copy.deepcopy(self.rules)
            legacy['spells'][spell]['structures'] = parameters
            self.assertFalse(self.validator.is_valid(legacy))

    def test_mass_variants_preserve_base_school_level_and_triple_cost(self):
        validator = Draft4Validator(self.v3, registry=self.registry)
        for variant_id, base_id, skill_id, perk_id, active, power_percent in (
                ('new-horizons:massBless', 'core:bless',
                 'new-horizons:lightMagic', 'new-horizons:lightMagic.litany', True, 100),
                ('new-horizons:massCurse', 'core:curse',
                 'new-horizons:shadowMagic', 'new-horizons:shadowMagic.grandMalediction', True, 100),
                ('new-horizons:massSorrow', 'core:sorrow',
                 'new-horizons:shadowMagic', 'new-horizons:shadowMagic.grandMalediction', True, 100),
                ('new-horizons:massRegeneration', 'new-horizons:regeneration',
                 'new-horizons:natureMagic', 'new-horizons:natureMagic.verdantCommunion', True, 100),
                ('new-horizons:massSlow', 'core:slow',
                 'new-horizons:sorceryMagic', 'new-horizons:sorceryMagic.temporalField', True, 60)):
            with self.subTest(variant=variant_id):
                row = self.v3_rules['spells'][variant_id]
                base = self.v3_rules['spells'][base_id]
                self.assertEqual(row['schools'], base['schools'])
                self.assertEqual(row['level'], base['level'])
                self.assertEqual(row['costs'], [3 * cost for cost in base['costs']])
                self.assertIs(row.get('active', True), active)
                self.assertFalse(row['ordinaryAcquisition'])
                self.assertEqual(row['variant'], {
                    'base': base_id, 'skill': skill_id,
                    'perk': perk_id, 'powerPercent': power_percent,
                })
                for invalid in (None, 101, '100', True):
                    changed = copy.deepcopy(self.v3_rules)
                    changed['spells'][variant_id]['variant']['powerPercent'] = invalid
                    self.assertFalse(validator.is_valid(changed))
                changed = copy.deepcopy(self.v3_rules)
                if variant_id == 'new-horizons:massSlow':
                    changed['spells'][variant_id]['variant']['base'] = 'core:bless'
                else:
                    changed['spells'][variant_id]['variant']['powerPercent'] = 60
                self.assertFalse(validator.is_valid(changed))

    def test_mass_slow_reuses_base_slow_effects_with_selected_mass_icons(self):
        variants = load('Mods/new-horizons/Content/config/spells/massVariants.json')
        timed_spells = load('config/spells/timed.json')
        mass_slow = variants['massSlow']
        slow = timed_spells['slow']

        self.assertEqual(mass_slow['animation'], slow['animation'])
        self.assertEqual(mass_slow['sounds'], slow['sounds'])
        additions = load('assets/new-horizons/runtime-art-additions.json')
        selected = [record for wave in additions['waves'] for record in wave.get('spells', [])
                    if record['id'] == 'new-horizons:massSlow']
        self.assertEqual(len(selected), 1)
        self.assertEqual(mass_slow['graphics'], selected[0]['bindings'])
        self.assertEqual(mass_slow['counters'], slow['counters'])
        self.assertEqual(mass_slow['flags'], slow['flags'])
        self.assertEqual(mass_slow['targetCondition'], slow['targetCondition'])

        for rank, source_rank, cost in (
                ('none', 'base', 18), ('basic', 'base', 18),
                ('advanced', 'advanced', 18), ('expert', 'expert', 18)):
            with self.subTest(rank=rank):
                level = mass_slow['levels'][rank]
                expected_effects = copy.deepcopy(slow['levels']['base']['effects'])
                for effect_name, patch in slow['levels'][source_rank].get('effects', {}).items():
                    expected_effects[effect_name].update(patch)
                self.assertEqual(level['range'], 'X')
                self.assertEqual(level['cost'], cost)
                self.assertEqual(level['effects'], expected_effects)
                self.assertEqual(level['targetModifier'], {'smart': True})
                self.assertIn('60% of the final ordinary Slow reduction to Initiative',
                              level['description'])
                self.assertIn('after rank, caps, and specialties', level['description'])
                self.assertIn('duration is unchanged', level['description'])
                self.assertIn('Granted only by Temporal Field', level['description'])
                self.assertIn('three times Slow\'s listed Mana before Wisdom',
                              level['description'])

    def test_mass_regeneration_reuses_base_effect_and_resources(self):
        variants = load('Mods/new-horizons/Content/config/spells/massVariants.json')
        spells = load('Mods/new-horizons/Content/config/spells/newHorizons.json')
        mass_regeneration = variants['massRegeneration']
        regeneration = spells['regeneration']

        self.assertEqual(mass_regeneration['school'], regeneration['school'])
        self.assertEqual(mass_regeneration['level'], regeneration['level'])
        self.assertEqual(mass_regeneration['graphics'], regeneration['graphics'])
        self.assertEqual(mass_regeneration['animation'], regeneration['animation'])
        self.assertEqual(mass_regeneration['sounds'], regeneration['sounds'])
        self.assertTrue(mass_regeneration['flags']['positive'])
        self.assertEqual(mass_regeneration['targetCondition']['noneOf'], {
            'bonus.NON_LIVING': 'absolute',
            'bonus.MECHANICAL': 'absolute',
            'bonus.SIEGE_WEAPON': 'absolute',
            'bonus.UNDEAD': 'absolute',
        })

        for rank in ('none', 'basic', 'advanced', 'expert'):
            with self.subTest(rank=rank):
                level = mass_regeneration['levels'][rank]
                base_level = regeneration['levels'][rank]
                self.assertEqual(level['range'], 'X')
                self.assertEqual(level['cost'], 3 * base_level['cost'])
                self.assertEqual(level['battleEffects'], base_level['battleEffects'])
                self.assertEqual(level['targetModifier'], {'smart': True})
                self.assertIn('Nature Magic rank scales only the Spell Power term',
                              level['description'])
                self.assertIn('Herbalist adds 10 percentage points before the cap',
                              level['description'])
                self.assertIn('Granted only by Verdant Communion', level['description'])

    def test_v3_requires_exact_school_rank_coefficients_and_v2_rejects_them(self):
        v3_validator = Draft4Validator(self.v3, registry=self.registry)
        v3_validator.validate(self.v3_rules)
        self.assertFalse(self.validator.is_valid(self.v3_rules))
        missing = copy.deepcopy(self.v3_rules)
        missing.pop('schoolRankPowerCoefficientPercent')
        self.assertFalse(v3_validator.is_valid(missing))
        for rank, expected in enumerate((100, 115, 130, 145)):
            with self.subTest(rank=rank):
                self.assertEqual(self.v3_rules['schoolRankPowerCoefficientPercent'][rank], expected)
                changed = copy.deepcopy(self.v3_rules)
                changed['schoolRankPowerCoefficientPercent'][rank] = expected + 1
                self.assertFalse(v3_validator.is_valid(changed))
        for invalid in (None, [], [100, 115, 130], [100, 115, 130, 145, 160]):
            with self.subTest(invalid=invalid):
                changed = copy.deepcopy(self.v3_rules)
                changed['schoolRankPowerCoefficientPercent'] = invalid
                self.assertFalse(v3_validator.is_valid(changed))

    def test_v3_morale_is_optional_and_current_captured_profile_validates(self):
        validator = Draft4Validator(self.v3, registry=self.registry)
        validator.validate(self.v3_rules)
        self.assertEqual(self.v3_rules['morale']['minimum'], -10)
        self.assertEqual(self.v3_rules['morale']['maximum'], 10)
        absent = copy.deepcopy(self.v3_rules)
        absent.pop('morale')
        validator.validate(absent)
        for version, rules, older in ((1, self.old_rules, self.old_validator),
                                      (2, self.rules, self.validator)):
            with self.subTest(version=version):
                changed = copy.deepcopy(rules)
                changed['morale'] = copy.deepcopy(self.v3_rules['morale'])
                self.assertFalse(older.is_valid(changed))

    def test_v3_morale_requires_every_typed_field_and_no_extras(self):
        validator = Draft4Validator(self.v3, registry=self.registry)
        for missing in self.v3_rules['morale']:
            with self.subTest(missing=missing):
                changed = copy.deepcopy(self.v3_rules)
                changed['morale'].pop(missing)
                self.assertFalse(validator.is_valid(changed))
        for invalid in (None, False, [], 'morale', {}):
            with self.subTest(invalid=repr(invalid)):
                changed = copy.deepcopy(self.v3_rules)
                changed['morale'] = invalid
                self.assertFalse(validator.is_valid(changed))
        changed = copy.deepcopy(self.v3_rules)
        changed['morale']['unexpected'] = 1
        self.assertFalse(validator.is_valid(changed))
        for field, values in {
                'rulesetVersion': (0, 2, '1', True, None, 1.0),
                'minimum': (-11, -9, '-10', False, None, -10.0),
                'maximum': (9, 11, '10', True, None, 10.0),
                'diceSize': (0, 46341, '100', True, None, 100.0)}.items():
            for value in values:
                with self.subTest(field=field, invalid=repr(value)):
                    changed = copy.deepcopy(self.v3_rules)
                    changed['morale'][field] = value
                    self.assertFalse(validator.is_valid(changed))

    def test_v3_morale_curves_have_ten_bounded_integer_entries(self):
        validator = Draft4Validator(self.v3, registry=self.registry)
        for field in ('goodChance', 'badChance'):
            for value in (None, {}, False, [], [0] * 9, [0] * 11):
                with self.subTest(field=field, invalid=repr(value)):
                    changed = copy.deepcopy(self.v3_rules)
                    changed['morale'][field] = value
                    self.assertFalse(validator.is_valid(changed))
            for value in (-1, 46341, 0.5, 3.0, '3', True, None):
                with self.subTest(field=field, entry=repr(value)):
                    changed = copy.deepcopy(self.v3_rules)
                    changed['morale'][field][4] = value
                    self.assertFalse(validator.is_valid(changed))
            for boundary in (0, 46340):
                changed = copy.deepcopy(self.v3_rules)
                changed['morale']['diceSize'] = 46340
                changed['morale'][field] = [boundary] * 10
                validator.validate(changed)

    def test_v2_fixture_erases_only_future_spell_clause_keys(self):
        self.assertNotIn('morale', self.rules)
        for spell, key in (('core:implosion', 'implosion'),
                           ('core:teleport', 'ignoreInterveningBarriers'),
                           ('core:dispel', 'temporaryMagicalEffectsOnly'),
                           ('core:curse', 'schoolRankDurations'),
                           ('core:fireWall', 'burnGroundedFlyers')):
            with self.subTest(spell=spell):
                self.assertNotIn(key, self.rules['spells'][spell])
                self.assertEqual(self.rules['spells'][spell]['schools'],
                                 self.v3_rules['spells'][spell]['schools'])
                self.assertEqual(self.rules['spells'][spell]['costs'],
                                 self.v3_rules['spells'][spell]['costs'])

    def test_v3_water_walk_uses_existing_strict_day_end_schema(self):
        validator = Draft4Validator(self.v3, registry=self.registry)
        self.assertEqual(self.v3['properties']['adventureSpells']['properties']
                         ['core:waterWalk']['$ref'],
                         'vcmi:newHorizonsMagic#/definitions/travelAdventureSpell')
        validator.validate(self.v3_rules)
        for value in (False, True):
            changed = copy.deepcopy(self.v3_rules)
            changed['adventureSpells']['core:waterWalk']['requireLegalDayEnd'] = value
            validator.validate(changed)
        absent = copy.deepcopy(self.v3_rules)
        absent['adventureSpells']['core:waterWalk'].pop('requireLegalDayEnd')
        validator.validate(absent)
        for value in (None, 1, {}, 'true'):
            changed = copy.deepcopy(self.v3_rules)
            changed['adventureSpells']['core:waterWalk']['requireLegalDayEnd'] = value
            self.assertFalse(validator.is_valid(changed))
        changed = copy.deepcopy(self.v3_rules)
        changed['adventureSpells']['core:waterWalk']['unexpected'] = True
        self.assertFalse(validator.is_valid(changed))

    def test_historical_projections_remove_later_clauses_without_mutating_source(self):
        # Exercise the retained optional schema using an explicit historical field.
        self.v3_rules['heroMorale'] = {'heroicSpiritChanceScalePercent': 100}
        current = copy.deepcopy(self.v3_rules)
        old = legacy_rules(current)
        self.old_validator.validate(old)
        self.validator.validate(self.rules)
        self.assertEqual(current, self.v3_rules)
        for historical, validator in ((old, self.old_validator), (self.rules, self.validator)):
            for key in ('morale', 'creatureAbilities', 'protectedAdventureBarriers', 'heroLuck', 'heroMorale', 'resistance'):
                with self.subTest(version=historical['rulesetVersion'], key=key):
                    self.assertNotIn(key, historical)
                    invalid = copy.deepcopy(historical)
                    invalid[key] = current[key]
                    self.assertFalse(validator.is_valid(invalid))
            for spell, row in historical['spells'].items():
                self.assertEqual(row['schools'], current['spells'][spell]['schools'])
                self.assertEqual('costs' in row, 'costs' in current['spells'][spell])
                if 'costs' in row:
                    self.assertEqual(row['costs'], current['spells'][spell]['costs'])

    def test_fly_day_end_policy_is_optional_boolean_and_v3_only(self):
        validator = Draft4Validator(self.v3, registry=self.registry)
        self.assertEqual(self.v3['properties']['adventureSpells']['properties']
                         ['core:fly']['$ref'],
                         'vcmi:newHorizonsMagic#/definitions/travelAdventureSpell')
        self.assertTrue(self.v3_rules['adventureSpells']['core:fly']['requireLegalDayEnd'])
        for value in (False, True):
            changed = copy.deepcopy(self.v3_rules)
            changed['adventureSpells']['core:fly']['requireLegalDayEnd'] = value
            validator.validate(changed)
            for historical, old_validator in ((self.old_rules, self.old_validator),
                                              (self.rules, self.validator)):
                invalid = copy.deepcopy(historical)
                invalid['adventureSpells']['core:fly']['requireLegalDayEnd'] = value
                self.assertFalse(old_validator.is_valid(invalid))
        absent = copy.deepcopy(self.v3_rules)
        absent['adventureSpells']['core:fly'].pop('requireLegalDayEnd')
        validator.validate(absent)
        for value in (None, 0, 1, {}, [], 'true'):
            changed = copy.deepcopy(self.v3_rules)
            changed['adventureSpells']['core:fly']['requireLegalDayEnd'] = value
            self.assertFalse(validator.is_valid(changed))
        changed = copy.deepcopy(self.v3_rules)
        changed['adventureSpells']['core:fly']['unexpected'] = True
        self.assertFalse(validator.is_valid(changed))

    def test_v1_stays_strict_and_v2_is_not_an_empty_context(self):
        self.old_validator.validate({})
        self.assertFalse(self.validator.is_valid({}))
        changed = copy.deepcopy(self.old_rules)
        changed['spells'][self.formula_spell]['directDamage'] = {'base': 20, 'powerCoefficient': 20}
        self.assertFalse(self.old_validator.is_valid(changed))

    def test_formula_fields_types_and_bounds(self):
        for key in ('base', 'powerCoefficient'):
            for invalid in (-1, 1000001, 0.5, 20.0, '20', None, True):
                with self.subTest(key=key, invalid=repr(invalid)):
                    changed = copy.deepcopy(self.rules)
                    changed['spells'][self.formula_spell]['directDamage'][key] = invalid
                    self.assertFalse(self.validator.is_valid(changed))
            for valid in (0, 1000000):
                changed = copy.deepcopy(self.rules)
                changed['spells'][self.formula_spell]['directDamage'][key] = valid
                self.validator.validate(changed)

    def test_missing_extra_and_null_formula(self):
        for invalid in (None, [], {}, {'base': 20}, {'base': 20, 'powerCoefficient': 20, 'divisor': 10}):
            with self.subTest(invalid=invalid):
                changed = copy.deepcopy(self.rules)
                changed['spells'][self.formula_spell]['directDamage'] = invalid
                self.assertFalse(self.validator.is_valid(changed))
        # V2 may retain legacy-effect rows without a direct-damage override.
        del self.rules['spells'][self.formula_spell]['directDamage']
        self.validator.validate(self.rules)

    def test_active_marker_is_optional_for_old_rows_and_boolean_for_new_rows(self):
        self.validator.validate(self.rules)
        changed = copy.deepcopy(self.rules)
        del changed['spells']['core:clone']['active']
        self.validator.validate(changed)
        changed['spells']['core:clone']['active'] = False
        self.validator.validate(changed)
        for invalid in (None, 0, 1, 'false'):
            changed = copy.deepcopy(self.rules)
            changed['spells']['core:clone']['active'] = invalid
            with self.subTest(invalid=repr(invalid)):
                self.assertFalse(self.validator.is_valid(changed))

    def test_existing_school_rank_and_cost_constraints_remain(self):
        for key, value in (('schools', ['core:air']), ('level', 0), ('costs', [5] * 3), ('costs', [5, None, 5, 5])):
            with self.subTest(key=key, value=value):
                changed = copy.deepcopy(self.rules)
                changed['spells'][self.formula_spell][key] = value
                self.assertFalse(self.validator.is_valid(changed))

    def test_warcasting_is_optional_but_strictly_boolean_and_v2_only(self):
        changed = copy.deepcopy(self.rules)
        changed.pop('warcasting', None)
        self.validator.validate(changed)
        for value in (False, True):
            changed['warcasting'] = value
            self.validator.validate(changed)
            old = copy.deepcopy(self.old_rules)
            old['warcasting'] = value
            self.assertFalse(self.old_validator.is_valid(old))
        for value in (None, 0, 1, 'true', {}, []):
            with self.subTest(value=value):
                changed['warcasting'] = value
                self.assertFalse(self.validator.is_valid(changed))

    def test_spell_point_pools_are_explicit_optional_and_strict(self):
        changed = copy.deepcopy(self.rules)
        changed.pop('spellPoints')
        self.validator.validate(changed)
        for invalid in (None, {}, [], True,
                        {'rulesetVersion': 2, 'intelligenceMaximumPercent': 130},
                        {'rulesetVersion': 1, 'intelligenceMaximumPercent': 99},
                        {'rulesetVersion': 1, 'intelligenceMaximumPercent': 1001},
                        {'rulesetVersion': 1, 'intelligenceMaximumPercent': None},
                        {'rulesetVersion': 1, 'intelligenceMaximumPercent': 130, 'unknown': 1}):
            changed['spellPoints'] = invalid
            with self.subTest(invalid=invalid):
                self.assertFalse(self.validator.is_valid(changed))
        self.assertEqual(self.rules['spellPoints'],
                         {'rulesetVersion': 1, 'intelligenceMaximumPercent': 130})

    def test_current_spell_points_follow_knowledge(self):
        validator = Draft4Validator(self.v3, registry=self.registry)
        current = {'rulesetVersion': 2, 'manaPerKnowledge': 10, 'recoveryPerKnowledge': 1,
                   'mysticismRecoveryPercent': 200, 'intelligenceMaximumPercent': 130}
        self.assertEqual(self.v3_rules['spellPoints'], current)
        for field in current:
            with self.subTest(missing=field):
                changed = copy.deepcopy(self.v3_rules)
                changed['spellPoints'].pop(field)
                self.assertFalse(validator.is_valid(changed))
        for field, invalid in (('manaPerKnowledge', 0), ('recoveryPerKnowledge', -1),
                               ('mysticismRecoveryPercent', 99), ('rulesetVersion', 1)):
            with self.subTest(field=field):
                changed = copy.deepcopy(self.v3_rules)
                changed['spellPoints'][field] = invalid
                self.assertFalse(validator.is_valid(changed))

    def test_buffer_sources_do_not_multiply_normal_capacity(self):
        reservoir = load('Mods/new-horizons/Content/config/factions/uniqueBuildings.json')[
            'core:tower']['town']['buildings']['special4']['configuration']
        self.assertEqual(reservoir['visitMode'], 'once')
        self.assertEqual(reservoir['resetParameters']['weeks'], 1)
        self.assertEqual(reservoir['rewards'][0]['manaBuffer'], 25)
        self.assertNotIn('manaPercentage', reservoir['rewards'][0])
        spring = load('Mods/new-horizons/Content/config/objects/magicSpring.json')[
            'core:magicSpring']['types']['magicSpring']['rewards'][0]
        self.assertEqual(spring['manaPercentage'], 100)
        self.assertEqual(spring['manaBuffer'], 15)
        self.assertNotIn('limiter', spring)
        base_spring = load('config/objects/magicSpring.json')['magicSpring']['types']['magicSpring']
        self.assertEqual(base_spring['visitMode'], 'once')
        self.assertEqual(base_spring['resetParameters'], {'weeks': 1, 'visitors': True})
        # Preserve the base game's definition; only the curated module changes it.
        self.assertEqual(base_spring['rewards'][0]['manaPercentage'], 200)
        module = load('Mods/new-horizons/mod.json')
        self.assertIn('config/objects/magicSpring.json', module['objects'])

    def test_buffer_reward_requires_nonnegative_bounded_integer(self):
        schema = load('config/schemas/rewardable.json')
        validator = Draft4Validator(schema)
        for amount in (0, 25, 50, 2147483647):
            with self.subTest(amount=amount):
                validator.validate({'rewards': [{'manaBuffer': amount}]})
        for amount in (-1, 2147483648, 0.5, '50', None, True, [], {}):
            with self.subTest(invalid=repr(amount)):
                self.assertFalse(validator.is_valid({'rewards': [{'manaBuffer': amount}]}))
        # Buffer is an explicit reward, not a new ordinary-Mana requirement.
        validator.validate({'rewards': [{'manaPoints': 25}]})
        self.assertNotIn('manaBuffer', schema['definitions']['limiter']['properties'])


    def test_selected_placement_is_authored_only_for_quicksand_in_effective_rows(self):
        module_rules = load('Mods/new-horizons/mod.json')['settings']['magic']['newHorizons']
        # The JSON schema admits this per-row flag, but native semantic validation
        # reserves it for Quicksand. Inspect effective shipped captures as well as
        # the canonical input so unrelated location-target spells cannot acquire it.
        for label, rules in (('canonical', self.v3_rules), ('module', module_rules)):
            with self.subTest(source=label):
                owners = {identity: row['selectedPlacement']
                          for identity, row in rules['spells'].items()
                          if 'selectedPlacement' in row}
                self.assertEqual(set(owners), {'core:quicksand'})
                self.assertIs(owners['core:quicksand'], True)

    def test_quicksand_raw_step_is_optional_strict_and_confined_to_its_v3_row(self):
        validator = Draft4Validator(self.v3, registry=self.registry)
        self.assertEqual(self.v3_rules['spells']['core:quicksand']['rawSpellPowerPerPatch'], 3)
        validator.validate(self.v3_rules)
        historical = copy.deepcopy(self.v3_rules)
        historical['spells']['core:quicksand'].pop('rawSpellPowerPerPatch')
        validator.validate(historical)
        for value in (None, False, 0, -1, 0.5, 60.0, '60', 1000001):
            with self.subTest(value=value):
                invalid = copy.deepcopy(self.v3_rules)
                invalid['spells']['core:quicksand']['rawSpellPowerPerPatch'] = value
                self.assertFalse(validator.is_valid(invalid))
        tuned = copy.deepcopy(self.v3_rules)
        tuned['spells']['core:quicksand']['rawSpellPowerPerPatch'] = 90
        validator.validate(tuned)
        wrong_spell = copy.deepcopy(self.v3_rules)
        wrong_spell['spells']['core:haste']['rawSpellPowerPerPatch'] = 60
        self.assertFalse(validator.is_valid(wrong_spell))
        for old, old_validator in ((self.old_rules, self.old_validator), (self.rules, self.validator)):
            with self.subTest(version=old['rulesetVersion']):
                self.assertNotIn('rawSpellPowerPerPatch', old['spells']['core:quicksand'])
                invalid = copy.deepcopy(old)
                invalid['spells']['core:quicksand']['rawSpellPowerPerPatch'] = 60
                self.assertFalse(old_validator.is_valid(invalid))


if __name__ == '__main__':
    unittest.main()
