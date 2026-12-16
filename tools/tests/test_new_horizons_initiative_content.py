#!/usr/bin/env python3
"""Focused contract checks for New Horizons speed/initiative content patches.

The Ice Bolt content effect is retained for saved v1/v2 compatibility and is
gated off for v3 by the shared spell mechanics wrapper. Compose the core spell
with the patch here so the legacy definition and its damage effect are checked
together.
"""

import copy
import json
from pathlib import Path
import re
import unittest


ROOT = Path(__file__).resolve().parents[2]
STRING = r'"(?:\\.|[^"\\])*"'


def parse_jsonc(text):
    """Parse the repository's JSON-with-comments/trailing-comma format."""
    text = re.sub(STRING + r'|//[^\n]*|/\*[\s\S]*?\*/',
                  lambda match: match[0] if match[0].startswith('"') else '', text)
    text = re.sub(STRING + r'|,(?=\s*[}\]])',
                  lambda match: match[0] if match[0].startswith('"') else '', text)
    return json.loads(text)


def load(relative):
    return parse_jsonc((ROOT / relative).read_text(encoding="utf-8"))


def merge_objects(base, patch):
    """Apply the object-field merge used by a content patch."""
    for key, value in patch.items():
        if isinstance(value, dict) and isinstance(base.get(key), dict):
            merge_objects(base[key], value)
        else:
            base[key] = copy.deepcopy(value)


class NewHorizonsInitiativeContentTest(unittest.TestCase):


    def test_arch_mage_keeps_mage_speed_but_has_higher_initiative(self):
        patch = load("Mods/new-horizons/Content/config/creatures/tower.json")
        mage = patch["core:mage"]
        arch_mage = patch["core:archMage"]

        self.assertEqual(mage["speed"], arch_mage["speed"])
        self.assertEqual(mage["speed"], 5)
        self.assertEqual(arch_mage["initiative"], 7)
        self.assertLess(mage["initiative"], arch_mage["initiative"])
        self.assertEqual(mage["level"], arch_mage["level"], "Magi share the Elite rank")
        self.assertEqual(patch["core:genie"]["level"], 4)
        self.assertEqual(patch["core:masterGenie"]["level"], 4)

    def test_tower_mage_and_genie_prototype_stats_and_abilities(self):
        patch = load("Mods/new-horizons/Content/config/creatures/tower.json")
        expected = {
            "mage": {
                "level": 5,
                "attack": 13,
                "defense": 9,
                "damage": {"min": 11, "max": 14},
                "hitPoints": 30,
                "shots": 16,
                "growth": 3,
                "cost": {"gold": 600},
            },
            "archMage": {
                "level": 5,
                "attack": 15,
                "defense": 10,
                "damage": {"min": 13, "max": 17},
                "hitPoints": 35,
                "shots": 20,
                "growth": 3,
                "cost": {"gold": 800},
            },
            "genie": {
                "level": 4,
                "attack": 10,
                "defense": 10,
                "damage": {"min": 8, "max": 11},
                "hitPoints": 35,
                "growth": 4,
                "cost": {"gold": 450},
            },
            "masterGenie": {
                "level": 4,
                "attack": 11,
                "defense": 11,
                "damage": {"min": 9, "max": 12},
                "hitPoints": 40,
                "growth": 4,
                "cost": {"gold": 550},
            },
        }
        for creature, values in expected.items():
            with self.subTest(creature=creature):
                self.assertEqual(
                    {key: patch[f"core:{creature}"][key] for key in values},
                    values,
                )

        base = load("config/creatures/tower.json")
        mage = copy.deepcopy(base["mage"])
        merge_objects(mage, patch["core:mage"])
        arch_mage = copy.deepcopy(base["archMage"])
        merge_objects(arch_mage, patch["core:archMage"])
        genie = copy.deepcopy(base["genie"])
        merge_objects(genie, patch["core:genie"])
        master_genie = copy.deepcopy(base["masterGenie"])
        merge_objects(master_genie, patch["core:masterGenie"])

        # Beta 23 retired the shooter melee penalty and its exemption, so
        # neither the base entries nor the patch name it any more.
        for key in ("core:mage", "core:archMage"):
            self.assertNotIn("noMeleePenalty", patch[key].get("abilities", {}))
        mage_abilities = {
            name: ability for name, ability in mage["abilities"].items()
            if ability is not None
        }
        arch_mage_abilities = {
            name: ability for name, ability in arch_mage["abilities"].items()
            if ability is not None
        }

        self.assertEqual(
            {name: ability["type"] for name, ability in mage_abilities.items()},
            {
                "shooter": "SHOOTER",
                "reduceSpellCost": "CHANGES_SPELL_COST_FOR_ALLY",
                "noDistancePenalty": "NO_DISTANCE_PENALTY",
                "magicShot": "MAGIC_SHOT",
            },
        )
        self.assertNotIn("noMeleePenalty", mage_abilities)
        self.assertEqual(mage["abilities"]["reduceSpellCost"]["val"], 2)
        self.assertEqual(
            {name: ability["type"] for name, ability in arch_mage_abilities.items()},
            {
                "shooter": "SHOOTER",
                "noWallPenalty": "NO_WALL_PENALTY",
                "reduceSpellCost": "CHANGES_SPELL_COST_FOR_ALLY",
                "noDistancePenalty": "NO_DISTANCE_PENALTY",
                "magicShot": "MAGIC_SHOT",
            },
        )
        self.assertNotIn("noMeleePenalty", arch_mage_abilities)
        self.assertEqual(arch_mage["abilities"]["reduceSpellCost"]["val"], 2)
        for creature, required in {
            "genie": {"canFly", "hateEfreet", "hateEfreetSultans"},
            "masterGenie": {
                "canFly", "casts", "spellsLength", "randomSpellcaster",
                "hateEfreet", "hateEfreetSultans",
            },
        }.items():
            with self.subTest(abilities=creature):
                effective = genie if creature == "genie" else master_genie
                self.assertTrue(required <= set(effective["abilities"]))

    def test_tower_town_swaps_genies_and_magi_before_rank_presentation(self):
        patch = load("Mods/new-horizons/Content/config/factions/towerCreatureRanks.json")
        creatures = patch["core:tower"]["town"]["creatures"]
        self.assertEqual(creatures["modify@4"], ["genie", "masterGenie"])
        self.assertEqual(creatures["modify@5"], ["mage", "archMage"])

        base = load("config/factions/tower.json")
        rows = copy.deepcopy(base["tower"]["town"]["creatures"])
        for key, value in creatures.items():
            index = int(key.removeprefix("modify@")) - 1
            rows[index] = value

        self.assertEqual(rows, [
            ["gremlin", "masterGremlin"],
            ["stoneGargoyle", "obsidianGargoyle"],
            ["ironGolem", "stoneGolem"],
            ["genie", "masterGenie"],
            ["mage", "archMage"],
            ["naga", "nagaQueen"],
            ["giant", "titan"],
        ])
        self.assertEqual(len(rows), 7)
        self.assertEqual(len({tuple(row) for row in rows}), 7)
        self.assertEqual(rows[2], ["ironGolem", "stoneGolem"], "the Golem row must not be overwritten")
        self.assertEqual(rows[3], ["genie", "masterGenie"], "Genies occupy the level-4 dwelling")
        self.assertEqual(rows[4], ["mage", "archMage"], "Magi occupy the level-5 dwelling")

        structures = patch["core:tower"]["town"]["structures"]
        expected_structures = {
            "dwellingLvl4": ("TBTWDW_4.def", 613, 95, "BoTGen1.pcx", "TOTGEN1.bmp", "TZTGEN1.bmp"),
            "dwellingLvl5": ("TBTWDW_3.def", 511, 75, "BoTMag1.pcx", "TOTMAG1.bmp", "TZTMAG1.bmp"),
            "dwellingUpLvl4": ("TBTWUP_4.def", 613, 74, "BoTGen2.pcx", "TOTGEN2.bmp", "TZTGEN2.bmp"),
            "dwellingUpLvl5": ("TBTWUP_3.def", 511, 8, "BoTMag2.pcx", "TOTMAG2.bmp", "TZTMAG2.bmp"),
        }
        for name, (animation, x, y, campaign_bonus, border, area) in expected_structures.items():
            with self.subTest(structure=name):
                self.assertEqual(structures[name]["animation"], animation)
                self.assertEqual((structures[name]["x"], structures[name]["y"]), (x, y))
                self.assertEqual(structures[name]["campaignBonus"], campaign_bonus)
                self.assertEqual(structures[name]["border"], border)
                self.assertEqual(structures[name]["area"], area)
        self.assertEqual(
            patch["core:tower"]["town"]["buildings"]["special3"]["requires"],
            ["allOf", ["dwellingLvl5"], ["mageGuild4"]],
        )
        buildings = patch["core:tower"]["town"]["buildings"]
        self.assertIsNone(buildings["dwellingUpLvl4"]["requires"])
        self.assertEqual(buildings["dwellingUpLvl5"]["requires"], ["special3"])

        categories = load("config/newHorizonsCreatureCategories.json")["creatures"]
        tower_categories = [categories[f"core:{row[0]}"] for row in rows]
        self.assertEqual(tower_categories, ["core", "core", "core", "elite", "elite", "elite", "champion"])
        self.assertTrue(
            rows and all(f"core:{creature}" in categories for row in rows for creature in row),
            "the seven-row Tower roster is complete and must select the ranked fort layout",
        )


    def test_generated_module_mounts_tower_and_spell_patches(self):
        manifest = load("Mods/new-horizons/mod.json")
        self.assertEqual(manifest["version"], load("config/newHorizonsVersion.json")["version"].split("-", 1)[0])
        self.assertIn("config/creatures/tower.json", manifest["creatures"])
        self.assertIn("config/factions/towerCreatureRanks.json", manifest["factions"])
        # Beta 23 removed the Ice Bolt movement rider and its patch file.
        self.assertNotIn("config/spells/iceBolt.json", manifest["spells"])


if __name__ == "__main__":
    unittest.main()
