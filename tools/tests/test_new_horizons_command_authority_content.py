#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Content admission and identity checks; no native or gameplay acceptance."""
import copy
import json
from pathlib import Path
import re
import unittest

from jsonschema import Draft4Validator, Draft7Validator, RefResolver
if __package__:
    from .nh_estates_captures import legacy_estates_perks
else:
    from nh_estates_captures import legacy_estates_perks
if __package__:
    from .test_new_horizons_skill_entities import parse_jsonc
else:
    from test_new_horizons_skill_entities import parse_jsonc


ROOT = Path(__file__).resolve().parents[2]
AUTHORITY = "new-horizons:authority"
WARFARE = "new-horizons:command"


def load(relative):
    return json.loads((ROOT / relative).read_text(encoding="utf-8"))


def validator(name):
    schema = load("config/schemas/" + name + ".json")
    # The native Orders validator uses numeric exclusiveMinimum bounds.
    if name == "newHorizonsCombatV4":
        Draft7Validator.check_schema(schema)
        return Draft7Validator(schema)
    Draft4Validator.check_schema(schema)
    bonus_path = ROOT / "config/schemas/bonusInstance.json"
    store = {bonus_path.as_uri(): parse_jsonc(bonus_path.read_text(encoding="utf-8"))} if name == "skill" else {}
    return Draft4Validator(schema, resolver=RefResolver(
        base_uri=(ROOT / "config/schemas").as_uri() + "/", referrer=schema, store=store))


class CommandAuthorityContentTest(unittest.TestCase):
    def setUp(self):
        self.perks = load("config/newHorizonsPerks.json")
        self.heroes = load("config/newHorizonsHeroes.json")
        self.skills = load("config/newHorizonsSkills.json")
        self.perk_validator = validator("newHorizonsPerks")
        self.hero_validator = validator("newHorizonsHeroes")

    def test_current_registries_and_entity_registration(self):
        self.perk_validator.validate(self.perks)
        self.hero_validator.validate(self.heroes)
        self.assertEqual(len(self.perks["skills"]), 34)
        self.assertEqual(set(self.perks["skills"]), {"new-horizons:" + key for key in self.skills})
        entity_validator = validator("skill")
        for entity in self.skills.values():
            entity_validator.validate(entity)
        for row in self.heroes["skillOfferWeights"].values():
            self.assertEqual(set(row), set(self.perks["skills"]))
        self.assertEqual(self.skills["command"]["name"], "Warfare")
        self.assertEqual(self.skills["discipline"]["name"], "Discipline")
        self.assertEqual(self.perks["skills"][WARFARE]["availability"], "Might-exclusive")

    def test_marker_is_strict_and_cannot_reinterpret_a_31_skill_capture(self):
        for invalid in (None, {}, [], True, {"version": True}, {"version": 0},
                        {"version": 2}, {"version": "1"}, {"version": 1, "extra": 0}):
            for document, check in ((self.perks, self.perk_validator), (self.heroes, self.hero_validator)):
                with self.subTest(invalid=invalid, document="skills" in document):
                    candidate = copy.deepcopy(document)
                    candidate["commandAuthorityPolicy"] = invalid
                    self.assertFalse(check.is_valid(candidate))
        historical = legacy_estates_perks(self.perks)
        historical.pop("quartermasterPolicy")
        historical["skills"].pop("new-horizons:quartermaster")
        historical.pop("warcastPolicy")
        historical["skills"].pop("new-horizons:warcast")
        self.perk_validator.validate(historical)  # 0.94.0-beta.1: 32 Skills, no Warcasting marker
        historical.pop("commandAuthorityPolicy")
        historical.pop("warfarePolicyVersion")
        historical["commandPolicyVersion"] = 1
        historical["skills"].pop(AUTHORITY)
        historical.pop("necromancyPolicy")
        historical.pop("unifiedSkillProgressionVersion")
        self.perk_validator.validate(historical)
        historical["commandAuthorityPolicy"] = {"version": 1}
        self.assertFalse(self.perk_validator.is_valid(historical))
        historical_heroes = copy.deepcopy(self.heroes)
        historical_heroes.pop("quartermasterPolicy")
        historical_heroes.pop("warcastPolicy")
        for row in historical_heroes["skillOfferWeights"].values():
            row.pop("new-horizons:quartermaster")
            row.pop("new-horizons:warcast")
        self.hero_validator.validate(historical_heroes)
        historical_heroes.pop("commandAuthorityPolicy")
        for row in historical_heroes["skillOfferWeights"].values():
            row.pop(AUTHORITY)
        self.hero_validator.validate(historical_heroes)
        historical_heroes["commandAuthorityPolicy"] = {"version": 1}
        self.assertFalse(self.hero_validator.is_valid(historical_heroes))

    def test_current_marker_requires_complete_tables_and_no_finite_policy(self):
        candidate = copy.deepcopy(self.perks)
        candidate["commandPolicyVersion"] = 1
        self.assertFalse(self.perk_validator.is_valid(candidate))
        for change in ("missingTable", "missingAuthority", "extraSkill", "missingMarker"):
            candidate = copy.deepcopy(self.heroes)
            if change == "missingTable":
                candidate.pop("skillOfferWeights")
            elif change == "missingMarker":
                candidate.pop("commandAuthorityPolicy")
            else:
                row = candidate["skillOfferWeights"]["core:knight"]
                if change == "missingAuthority":
                    row.pop(AUTHORITY)
                else:
                    row["new-horizons:unknown"] = 1
            with self.subTest(change=change):
                self.assertFalse(self.hero_validator.is_valid(candidate))

    def test_player_texts_use_one_word_for_leadership(self):
        """The hero has Leadership and a stack fights at some strength; neither has a second name."""
        retired = re.compile(r"effective leadership|effective fighting|full-efficiency|leadership efficiency", re.IGNORECASE)
        for path in ("config/newHorizonsSkills.json", "config/newHorizonsPerks.json",
                     "config/newHorizonsCombatTexts.json", "Mods/new-horizons/mod.json"):
            with self.subTest(path=path):
                self.assertEqual(retired.findall((ROOT / path).read_text(encoding="utf-8")), [])

    def test_authority_values_raise_leadership_without_slot_bonuses(self):
        skill = self.perks["skills"][AUTHORITY]
        self.assertEqual(skill["availability"], "All heroes")
        self.assertEqual([skill["ranks"][rank]["effect"]["parameters"] for rank in
                          ("basic", "advanced", "expert")], [{"leadershipPercent": value} for value in (15, 30, 45)])
        expected = [
            ("massedRanks", "basic", {"coreLeadershipPercent": 25}),
            ("veteranCadre", "basic", {"eliteChampionLeadershipPercent": 25}),
            ("familiarStandards", "basic", {"nativeFactionLeadershipPercent": 20}),
            ("foreignLegion", "basic", {"foreignFactionLeadershipPercent": 30}),
            ("officerCorps", "advanced", {"meleeLeadershipPercent": 25}),
            ("missileCommand", "advanced", {"rangedLeadershipPercent": 25}),
            ("regimentalOrganization", "advanced", {"regimentalLeadershipPercent": 25}),
            ("combinedArms", "advanced", {"combinedArmsLeadershipPercent": 35}),
            ("grandMarshal", "expert", {"allStacksLeadershipPercent": 25}),
            ("masterOfLegions", "expert", {"coreLeadershipPercent": 50}),
        ]
        actual = [(row["id"], row["requires"], row["effect"]["parameters"]) for row in skill["perks"]]
        self.assertEqual(actual, [(AUTHORITY + "." + key, tier, values)
                                  for key, tier, values in expected])
        self.assertTrue(all(row["effect"]["status"] == "active" for row in skill["perks"]))
        self.assertTrue(all(row["effect"]["status"] == "active" for row in skill["ranks"].values()))

    def test_current_four_offer_policy_is_strict_and_separate_from_legacy(self):
        self.assertEqual(self.perks['fourOfferProgressionVersion'], 1)
        self.assertNotIn('unifiedSkillProgressionVersion', self.perks)
        for invalid in (None, True, False, 0, 2, '1'):
            candidate = copy.deepcopy(self.perks)
            candidate['fourOfferProgressionVersion'] = invalid
            self.assertFalse(self.perk_validator.is_valid(candidate), invalid)
        candidate = copy.deepcopy(self.perks)
        candidate['unifiedSkillProgressionVersion'] = 1
        self.assertFalse(self.perk_validator.is_valid(candidate))

    def test_unified_progression_requires_its_distinct_captured_dependencies(self):
        captured = legacy_estates_perks(self.perks)
        self.assertEqual(captured['unifiedSkillProgressionVersion'], 1)
        self.perk_validator.validate(captured)
        self.assertEqual(self.perks['maxPerkChoices'], 2)  # Historical sampler only.
        for bad in (None, True, 0, 2, '1'):
            candidate = copy.deepcopy(captured)
            candidate['unifiedSkillProgressionVersion'] = bad
            self.assertFalse(self.perk_validator.is_valid(candidate), bad)
        for key in ('perkProgressionPolicyVersion', 'offerWeightPolicyVersion', 'necromancyPolicy'):
            candidate = copy.deepcopy(captured)
            candidate.pop(key)
            self.assertFalse(self.perk_validator.is_valid(candidate), key)
        for skill in self.perks['skills'].values():
            self.assertEqual([sum(row['requires'] == tier for row in skill['perks'])
                              for tier in ('basic', 'advanced', 'expert')], [4, 4, 2])
        capability = load('config/newHorizonsCapabilities.json')['leadership']['efficiencyPolicy']
        authority = self.perks['skills'][AUTHORITY]
        self.assertEqual([0] + [authority['ranks'][tier]['effect']['parameters']['leadershipPercent']
                               for tier in ('basic', 'advanced', 'expert')],
                         capability['authorityRankBonusPercent'])
        for row in authority['perks']:
            key = row['id'].split('.', 1)[1]
            self.assertEqual(next(iter(row['effect']['parameters'].values())),
                             capability['authorityPerkBonusPercent'][key])

    def test_authority_offers_follow_physical_growth_and_bind_all_twelve_packed_roles(self):
        self.assertEqual(self.skills["authority"]["gainChance"], {"might": 1, "magic": 1})
        self.assertNotIn("offerWeightsUnresolved", self.skills["authority"]["tags"])
        expected = dict(zip(self.heroes["classProfiles"], (8, 3, 8, 2, 6, 1, 8, 3, 7, 3, 8, 2, 10, 6, 10, 2, 6, 1)))
        self.assertEqual({key: row[AUTHORITY] for key, row in self.heroes["skillOfferWeights"].items()}, expected)
        resources = {row["resource"] for row in load("assets/new-horizons/runtime-art-manifest.json")["entries"]}
        for rank in ("basic", "advanced", "expert"):
            for role in ("small", "medium", "large", "scenarioBonus"):
                name = f"NH_authority_rankart_v2_{rank}_{role}.png"
                self.assertEqual(self.skills["authority"][rank]["images"][role], name)
                self.assertIn("SPRITES/" + name, resources)
            self.assertEqual(self.skills["authority"][rank]["effects"], {})
        candidate = copy.deepcopy(self.heroes)
        candidate["skillOfferWeights"]["core:wizard"][AUTHORITY] = 0
        self.assertFalse(self.hero_validator.is_valid(candidate))

    def test_released_passive_ids_and_grand_marshal_migration_are_distinct(self):
        rows = {row["id"]: row for row in self.perks["skills"][WARFARE]["perks"]}
        self.assertEqual(len(rows), 10)
        self.assertEqual(rows[WARFARE + ".crisisCommand"]["name"], "Unbroken Ranks")
        self.assertEqual(rows[WARFARE + ".doubleCommand"]["name"], "Master Commander")
        self.assertNotIn(WARFARE + ".seizeInitiative", rows)
        decisive = rows[WARFARE + ".decisiveOrders"]
        self.assertEqual(decisive["legacyIdentity"], {"id": WARFARE + ".seizeInitiative", "commandPolicyVersion": 1})
        candidate = copy.deepcopy(self.perks)
        candidate["skills"][AUTHORITY]["perks"][-1]["legacyIdentity"] = decisive["legacyIdentity"]
        self.assertFalse(self.perk_validator.is_valid(candidate))
        for invalid in (0, True, None):
            candidate = copy.deepcopy(self.perks)
            candidate["skills"][WARFARE]["perks"][-1]["legacyIdentity"]["commandPolicyVersion"] = invalid
            self.assertFalse(self.perk_validator.is_valid(candidate))

    def test_effect_metadata_rejects_unknown_keys_bad_slots_and_invalid_values(self):
        for invalid in ({}, {"slotGrades": ["core", "core"]}, {"slotGrades": ["conflux"]},
                        {"creatureAttack": -1}, {"creatureAttack": "2"}, {"creatureAttack": True},
                        {"extraChoice": 1}, {"requiresActiveOrder": False}):
            candidate = copy.deepcopy(self.perks)
            candidate["skills"][AUTHORITY]["perks"][0]["effect"]["parameters"] = invalid
            with self.subTest(invalid=invalid):
                self.assertFalse(self.perk_validator.is_valid(candidate))

    def test_order_resource_profiles_are_mutually_exclusive(self):
        rules = load("config/newHorizonsCombat.json")["combat"]["heroCommands"]
        check = validator("newHorizonsCombatV4")
        check.validate(rules)
        self.assertEqual(rules["warfarePolicyVersion"], 1)
        candidate = copy.deepcopy(rules)
        candidate["commandResourcePolicyVersion"] = 1
        self.assertFalse(check.is_valid(candidate))
        candidate.pop("warfarePolicyVersion")
        candidate.pop("formationRating")
        candidate["commands"]["feint"]["effects"]["retaliationDamageReductionPercent"] = {"base": 15, "leadership": .015, "cap": 60}
        candidate["commands"]["vanguard"]["duration"] = {"leadershipPerRound": 750, "minimum": 1, "maximum": 3}
        candidate["commands"]["secondWind"]["effects"]["additionalActivationDamagePercent"] = {"base": 50, "attack": 0, "defense": 0}
        check.validate(candidate)
        candidate.pop("commandResourcePolicyVersion")
        self.assertFalse(check.is_valid(candidate))

    def test_formation_policy_is_complete_strict_and_cannot_relabel_legacy_formulas(self):
        rules = load("config/newHorizonsCombat.json")["combat"]["heroCommands"]
        check = validator("newHorizonsCombatV4")
        self.assertEqual(rules["formationRating"], {"version": 1, "attributeDivisor": 2, "commandMultiplier": 0})
        self.assertEqual(rules["commands"]["secondWind"]["effects"]["additionalActivationDamagePercent"],
                         {"base": 50, "formationRating": .10, "cap": 100})
        self.assertEqual(rules["commands"]["feint"]["effects"]["retaliationDamageReductionPercent"],
                         {"base": 15, "formationRating": .10, "cap": 60})
        self.assertEqual(rules["commands"]["vanguard"]["duration"],
                         {"formationRatingPerRound": 150, "minimum": 1, "maximum": 3})
        for invalid in (None, {}, {"version": True, "attributeDivisor": 2, "commandMultiplier": 0},
                        {"version": 1, "attributeDivisor": 0, "commandMultiplier": 0},
                        {"version": 1, "attributeDivisor": 2, "commandMultiplier": -1},
                        {"version": 1, "attributeDivisor": 2, "commandMultiplier": 0, "unknown": 1}):
            candidate = copy.deepcopy(rules)
            candidate["formationRating"] = invalid
            self.assertFalse(check.is_valid(candidate), invalid)
        candidate = copy.deepcopy(rules)
        candidate["commands"]["feint"]["effects"]["retaliationDamageReductionPercent"]["leadership"] = .015
        self.assertFalse(check.is_valid(candidate))
        candidate = copy.deepcopy(rules)
        candidate["commands"]["vanguard"]["duration"]["leadershipPerRound"] = 750
        self.assertFalse(check.is_valid(candidate))

    def test_formation_rating_bounds_match_native_validation(self):
        rules = load("config/newHorizonsCombat.json")["combat"]["heroCommands"]
        check = validator("newHorizonsCombatV4")
        paths = (
            ("formationRating", "attributeDivisor"),
            ("formationRating", "commandMultiplier"),
            ("commands", "feint", "effects", "retaliationDamageReductionPercent", "formationRating"),
            ("commands", "secondWind", "effects", "additionalActivationDamagePercent", "formationRating"),
            ("commands", "vanguard", "duration", "formationRatingPerRound"),
        )
        for path in paths:
            for value, accepted in ((1000, True), (1001, False)):
                with self.subTest(path=path, value=value):
                    candidate = copy.deepcopy(rules)
                    parent = candidate
                    for field in path[:-1]:
                        parent = parent[field]
                    parent[path[-1]] = value
                    self.assertEqual(check.is_valid(candidate), accepted)

    def test_vanguard_rate_and_step_have_strictly_positive_lower_bounds(self):
        check = validator("newHorizonsCombatV4")
        for field in ("formationRatingPerRound", "ratingStep"):
            rules = load("config/newHorizonsCombat.json")["combat"]["heroCommands"]
            vanguard = rules["commands"]["vanguard"]
            owner = vanguard["duration"] if field == "formationRatingPerRound" else vanguard["effects"]["primaryAndMorale"]
            with self.subTest(field=field):
                owner[field] = 0
                self.assertFalse(check.is_valid(rules))
                owner[field] = 1
                check.validate(rules)

    def test_formation_replacement_preserves_other_attribute_components(self):
        commands = load("config/newHorizonsCombat.json")["combat"]["heroCommands"]["commands"]
        expected = {
            "charge": {"meleeDamagePercent": {"base": 10, "attack": .20, "defense": 0}},
            "holdTheLine": {"damageReductionPercent": {"base": 10, "attack": 0, "defense": .20}},
            "focusFire": {"rangedDamagePercent": {"base": 5, "attack": .15, "defense": 0}},
            "riposte": {"meleeDamageReductionPercent": {"base": 5, "attack": 0, "defense": .10},
                        "retaliationDamagePercent": {"base": 5, "attack": .15, "defense": 0}},
            "brace": {"preemptiveDamagePercent": {"base": 50, "attack": 0, "defense": .25}},
            "vanguard": {"primaryAndMorale": {"base": 1, "ratingStep": 75, "cap": 3},
                         "initiativePercent": {"base": 5, "minimumRating": .05, "cap": 18}},
        }
        for order, effects in expected.items():
            with self.subTest(order=order):
                self.assertEqual(commands[order]["effects"], effects)

    def test_necromancy_discount_and_phoenix_tide_are_captured(self):
        necromancy = self.perks["skills"]["new-horizons:necromancy"]
        lord = necromancy["perks"][-1]
        self.assertEqual(lord["effect"]["parameters"], {"skeletonRequirementDiscountPercent": 90})
        policy = self.perks["necromancyPolicy"]
        self.assertEqual(policy["version"], 4)
        self.assertEqual(policy["lordOfTheDeadLeadershipReductionPercent"], 90)
        self.assertEqual(policy["skeletonLeadershipReductionPercent"], [0, 50, 60, 70])
        perks = self.perks["skills"]["new-horizons:elementalRebirth"]["perks"]
        self.assertEqual(self.perks["elementalAttunementPolicy"], {"version": 2})
        self.assertNotIn("new-horizons:elementalRebirth.phoenixSpark", [p["id"] for p in perks])
        phoenix, = [row for row in perks if row["name"] == "Phoenix Tide"]
        self.assertEqual(phoenix["id"], "new-horizons:elementalRebirth.phoenixTide")
        self.assertEqual(phoenix["requires"], "expert")
        self.assertEqual(phoenix["effect"], {"status": "active",
                                           "description": "Firebirds and Phoenixes ride every tide."})


if __name__ == "__main__":
    unittest.main()
