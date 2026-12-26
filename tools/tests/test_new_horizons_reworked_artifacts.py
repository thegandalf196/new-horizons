#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Limits that every artifact with a reworked effect keeps, and its text against its numbers."""
import re
import unittest

from test_new_horizons_content import ROOT, load

FOLDER = 'Mods/new-horizons/Content/'
OVERLAY = 'config/artifacts/reworkedArtifacts.json'
NEW = 'config/artifacts/newArtifacts.json'
PRICES = {'TREASURE': 1500, 'MINOR': 3000, 'MAJOR': 6000, 'RELIC': 12000}
FLAT_ATTRIBUTE_LIMIT = 20      # one hero level
OWN_ATTRIBUTE_LIMIT = 30       # percent of the hero's own attribute, from all items together
RESISTANCE_LIMIT = 1500        # basis points, from one item
IGNORED_DEFENSE_LIMIT = 50     # percent, from everything one hero can wear
PENETRATION_LIMIT = 2500       # basis points of one Resistance, from everything one hero can wear
# Original artifacts take their slot from the original table, which this test cannot read.
ORIGINAL_WEAPONS = {'core:greaterGnollsFlail'}
# The game itself limits what artifacts add together; one artifact alone stays below that.
LIMITED_BY_THE_GAME = {'SIEGE_RATING': 40, 'SUPPLY_RATING': 40, 'ELEMENTAL_SPELL_DAMAGE': 60, 'UNDEAD_RAISE_PERCENTAGE': 15}

# Bonuses that act on the hero, the map or the towns: the creature window has nothing to say.
NOT_ON_CREATURES = {
    'CHANGED_ELEMENT_DAMAGE', 'ENEMY_FIRST_SPELL_COST', 'FIRST_ORDER_LASTS', 'HOMELAND_REGALIA', 'OPENING_CATAPULT',
    'FIRST_SPELL_COST', 'LENT_PERK', 'LENT_PERK_CHOICE', 'SMALL_LOSSES_RETURN', 'SUPPLY_RATING',
    'ELEMENT_SPELL_SLOW', 'EXECUTION_DREAD', 'FALLEN_ENEMIES_RISE', 'FIRST_SPELL_POWER', 'MANA_FROM_FALLEN', 'ROUND_MENDING',
    'NO_TERRAIN_PENALTY', 'BLOODIED_ENEMY_MORALE', 'BORROWED_SPELL', 'DISGUISED', 'EMPTY_TOWN_GOLD', 'FALLEN_BECOME_SKELETONS', 'FIRST_LOSS_MORALE', 'GUARDED_TREASURE', 'KEEPS_LAST_SPELL', 'LEVEL_OFFER_SWAP', 'LOSSES_RETURN', 'MARKETPLACE_ACCESS', 'MIRRORED_SPELL', 'ROUGH_TERRAIN_DISCOUNT', 'SPELL_ECHO', 'TOWN_VISIT_GOLD', 'VISIT_MOVEMENT', 'WEEKLY_OPENING_SPELL',
    'BUILDING_COST', 'OPENING_BLOOD_PRICE', 'OPEN_PAGE_SPELL', 'RECRUITMENT_COST', 'ROUND_CLEANSE', 'SINGLE_SPELL_COST', 'SPELL_ARC', 'SINGLE_SPELL_POWER', 'ELEMENT_SPELL_COST', 'FIRST_SCHOOL_SPELL_FREE', 'JOINING_PRICE', 'ORDER_EFFICIENCY', 'QUICK_VICTORY_MOVEMENT', 'WEEKDAY_SPELL_POWER',
    'ALIGNMENT_MIX', 'BATTLE_CAN_FLEE', 'BATTLE_CAN_SURRENDER', 'BLOCK_ALL_MAGIC', 'BLOCK_MAGIC_ABOVE',
    'COMBAT_MANA_BONUS', 'CREATURE_GROWTH', 'CREATURE_GROWTH_PERCENT', 'DIPLOMACY_ARMY_STRENGTH_MULTIPLIER', 'FLYING_MOVEMENT',
    'ENEMY_SPELL_COST', 'FIRST_REPEATED_SPELL_FREE', 'FIRST_SPELL_DURATION', 'FREE_SHIP_BOARDING', 'GENERATE_RESOURCE', 'GOLD_FROM_FALLEN_ENEMIES', 'HERO_EXPERIENCE_GAIN_PERCENT', 'HERO_SPELL_POWER_PERCENTAGE', 'IMPROVED_NECROMANCY', 'LEADERSHIP', 'LEARN_BATTLE_SPELL_LEVEL_LIMIT',
    'MANA_PERCENTAGE_REGENERATION', 'MANA_REGENERATION', 'MOVEMENT', 'NEUTRAL_JOINING_THRESHOLD', 'OPENING_BATTLE_SPELL', 'ORDER_DAMAGE', 'PASSES_NEUTRAL_ARMY', 'PRIMARY_SKILL',
    'RESISTED_SPELL_DURATION', 'SCHOOL_SPELL_POWER', 'SPELL_COST_PERCENTAGE', 'SPELL_LEVEL_ONCE_PER_BATTLE', 'SIEGE_RATING', 'SIGHT_RADIUS', 'SPELL', 'SPELLS_OF_LEVEL', 'SPELLS_OF_SCHOOL', 'SPELL_DURATION',
    'SURRENDER_DISCOUNT', 'UNDEAD_RAISE_PERCENTAGE', 'WATER_WALKING', 'WHIRLPOOL_PROTECTION',
}
# Parts of the Orb of Vulnerability that its other bonuses already state.
STATED_ELSEWHERE = {('SPELL_RESISTANCE_AURA', None), ('NEGATE_ALL_NATURAL_IMMUNITIES', 'immunityEnemyHero')}


def merge(target, patch):
    for key, value in patch.items():
        if value is None:
            target.pop(key, None)
        elif isinstance(value, dict) and isinstance(target.get(key), dict):
            merge(target[key], value)
        else:
            target[key] = value
    return target


class ReworkedArtifactTest(unittest.TestCase):
    def setUp(self):
        self.overlay = load(FOLDER + OVERLAY)
        files = load('Mods/new-horizons/mod.json')['artifacts']
        self.assertEqual(files[-1], OVERLAY, 'the rework is applied last')
        artifacts = {'core:' + key: value for key, value in load('config/artifacts.json').items()}
        for path in files:
            for key, patch in load(FOLDER + path).items():
                merge(artifacts.setdefault(key, {}), patch)
        self.everything = artifacts
        self.new = load(FOLDER + NEW)
        self.artifacts = {key: artifacts[key] for key in [*self.overlay, *self.new]}

    def bonuses(self, artifact):
        return self.artifacts[artifact].get('bonuses', {}).values()

    def test_every_entry_changes_a_known_artifact_and_describes_it(self):
        base = load('config/artifacts.json')
        for artifact, entry in self.overlay.items():
            with self.subTest(artifact=artifact):
                self.assertIn(artifact.removeprefix('core:'), base)
                self.assertTrue(entry['text']['description'].startswith('While equipped, '))

    def test_every_new_artifact_is_complete(self):
        for artifact, entry in self.new.items():
            with self.subTest(artifact=artifact):
                self.assertTrue(entry['text']['description'].startswith('While equipped, '))
                self.assertEqual('alsoOccupies' in entry, entry['text']['description'].endswith(' It takes both hands.'))
                self.assertTrue(entry['text']['name'] and entry['text']['event'])
                if 'components' in entry:
                    self.assertGreaterEqual(len(entry['components']), 3)
                    self.assertGreaterEqual(entry['value'], sum(PRICES[self.new[part]['class']] for part in entry['components'] if part in self.new))
                elif not artifact.startswith('tomeOf'):
                    self.assertEqual(entry['value'], PRICES[entry['class']])
                self.assertEqual(entry['graphics'], {
                    'image': f'nh/artifacts/{artifact}-44.png', 'scenarioBonus': f'nh/artifacts/{artifact}-58x64.png',
                    'map': f'nh/artifacts/{artifact}-map.png'})
        names = [entry['text']['name'] for entry in self.everything.values() if entry.get('text', {}).get('name')]
        self.assertEqual(len(names), len(set(names)))

    def test_flat_attributes_stay_within_one_level(self):
        for artifact in self.artifacts:
            flat = sum(abs(bonus['val']) for bonus in self.bonuses(artifact)
                       if bonus['type'] == 'PRIMARY_SKILL' and bonus['valueType'] == 'BASE_NUMBER'
                       and not bonus.get('limiters'))
            self.assertLessEqual(flat, FLAT_ATTRIBUTE_LIMIT, artifact)

    def test_shares_of_an_attribute_count_only_what_the_hero_has_grown(self):
        total = {}
        for artifact in self.artifacts:
            for bonus in self.bonuses(artifact):
                if bonus['type'] != 'PRIMARY_SKILL' or bonus['valueType'] == 'BASE_NUMBER':
                    continue
                self.assertEqual(bonus['valueType'], 'PERCENT_TO_TARGET_TYPE', artifact)
                self.assertEqual(bonus['targetSourceType'], 'HERO_BASE_SKILL', artifact)
                total[bonus['subtype']] = total.get(bonus['subtype'], 0) + max(0, bonus['val'])
        for attribute, percent in total.items():
            self.assertLessEqual(percent, OWN_ATTRIBUTE_LIMIT, attribute)

    def test_resistance_of_one_item_stays_within_its_limit(self):
        for artifact in self.artifacts:
            for bonus in self.bonuses(artifact):
                if bonus['type'] == 'RESISTANCE':
                    self.assertLessEqual(bonus['val'], RESISTANCE_LIMIT, artifact)
                    self.assertEqual(bonus['valueType'], 'ADDITIVE_VALUE', artifact)

    def most_worn(self, kind):
        """The largest sum of one bonus that a hero can wear: one artifact for a named slot, all of the others."""
        best = {}
        for artifact, definition in self.everything.items():
            slot = 'RIGHT_HAND' if artifact in ORIGINAL_WEAPONS else definition.get('slot')
            slot = slot if isinstance(slot, list) else [slot]
            place = slot[0] if len(slot) == 1 and slot[0] not in (None, 'MISC', 'RING') else artifact
            for bonus in (definition.get('bonuses') or {}).values():
                if bonus and bonus.get('type') == kind and bonus.get('val', 0) > 0:
                    sums = best.setdefault(bonus.get('subtype'), {})
                    sums[place] = max(sums.get(place, 0), bonus['val'])
        return {subtype: sum(sums.values()) for subtype, sums in best.items()}

    def test_what_ignores_protection_stays_within_its_limit_together(self):
        for kind, limit in (('ENEMY_DEFENCE_REDUCTION', IGNORED_DEFENSE_LIMIT), ('RESISTANCE_PENETRATION', PENETRATION_LIMIT)):
            worn = self.most_worn(kind)
            self.assertTrue(worn, kind)
            for subtype, total in worn.items():
                self.assertLessEqual(total, limit, (kind, subtype))

    def test_one_artifact_stays_below_the_limits_of_the_game(self):
        for artifact, definition in self.everything.items():
            for bonus in (definition.get('bonuses') or {}).values():
                if bonus and bonus.get('type') in LIMITED_BY_THE_GAME:
                    self.assertLessEqual(bonus.get('val', 0), LIMITED_BY_THE_GAME[bonus['type']], artifact)

    def test_the_creature_window_can_state_every_effect_on_creatures(self):
        types = load('config/bonuses.json')
        for artifact, definition in self.everything.items():
            for group in ('bonuses', 'instanceBonuses'):
                for bonus in (definition.get(group) or {}).values():
                    if bonus['type'] in NOT_ON_CREATURES or (bonus['type'], bonus.get('subtype')) in STATED_ELSEWHERE:
                        continue
                    effect = types[bonus['type']].get('itemEffect', {})
                    subtypes = {key.split('.')[-1] for key in effect.get('subtypes', {})}
                    limited = bonus.get('valueType') == 'INDEPENDENT_MIN' and 'limit' in effect
                    self.assertTrue('text' in effect or limited or bonus.get('subtype') in subtypes, (artifact, bonus['type'], bonus.get('subtype')))

    def test_the_game_reads_the_additional_number_of_every_bonus(self):
        source = (ROOT / 'lib/json/JsonBonus.cpp').read_text(encoding='utf-8')
        known = set(re.findall(r'case BonusType::(\w+):', source))
        for key, artifact in self.everything.items():
            for name, bonus in (artifact.get('bonuses') or {}).items():
                if isinstance(bonus, dict) and 'addInfo' in bonus:
                    self.assertIn(bonus['type'], known, f'{key}.{name}: the parser drops addInfo of this type')

    def test_descriptions_state_every_number(self):
        for artifact in self.artifacts:
            text = self.artifacts[artifact]['text']['description']
            for bonus in self.bonuses(artifact):
                value = abs(bonus['val'])
                if bonus['type'].startswith('RESISTANCE') or (bonus['type'], bonus.get('subtype')) == ('COMBAT_EVENT_TRIGGER', 'vampirism'):
                    value //= 100
                elif bonus['type'] == 'SPELL':
                    self.assertIn(('Basic', 'Advanced', 'Expert')[value - 1], text, artifact)
                    continue
                elif bonus['type'] == 'DIPLOMACY_ARMY_STRENGTH_MULTIPLIER':
                    value -= 100
                if value and bonus['type'] not in ('BATTLE_CAN_FLEE', 'BATTLE_CAN_SURRENDER', 'DISGUISED', 'FIRST_ORDER_LASTS', 'FIRST_SCHOOL_SPELL_FREE', 'HOMELAND_REGALIA', 'LENT_PERK', 'LENT_PERK_CHOICE', 'LEVEL_OFFER_SWAP', 'MAGIC_MIRROR', 'OPENING_CATAPULT', 'PASSES_NEUTRAL_ARMY'):
                    self.assertRegex(text, rf'(?<!\d){value}(?!\d)', artifact)


if __name__ == '__main__':
    unittest.main()
