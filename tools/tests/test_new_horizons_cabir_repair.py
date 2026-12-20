#!/usr/bin/env python3
"""Focused content guard for the Cabir Master repair creature ability."""

import json
from pathlib import Path
import unittest

from jsonschema import Draft4Validator, ValidationError


ROOT = Path(__file__).resolve().parents[2]
SPELL_PATH = ROOT / "Mods/new-horizons/Content/config/spells/cabirRepair.json"
SCRIPT_CONFIG_PATH = ROOT / "Mods/new-horizons/Content/config/scripts/cabirRepair.json"


class CabirRepairContentTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.spell = json.loads(SPELL_PATH.read_text(encoding="utf-8"))["cabirRepair"]
        cls.script_config = json.loads(SCRIPT_CONFIG_PATH.read_text(encoding="utf-8"))["cabirRepair"]

    def test_spell_is_creature_only_and_not_in_hero_acquisition_roster(self):
        self.assertEqual("ability", self.spell["type"])
        self.assertEqual("CREATURE", self.spell["targetType"])
        self.assertEqual({}, self.spell["school"])
        self.assertEqual({}, self.spell["gainChance"])
        self.assertEqual(0, self.spell["defaultGainChance"])
        base = self.spell["levels"]["base"]
        self.assertEqual({"smart": True}, base["targetModifier"])
        self.assertEqual(
            {"type": "new-horizons:cabirRepair"},
            base["battleEffects"]["repair"],
        )

    def test_module_script_registration_points_to_effect_implementation(self):
        self.assertEqual("spellEffect", self.script_config["implements"])
        self.assertEqual("spells/cabirRepair", self.script_config["script"])
        self.assertEqual([], self.script_config["patches"])
        self.assertFalse(self.script_config["schema"]["additionalProperties"])

    def test_effect_parameters_allow_discriminator_but_reject_unknown_fields(self):
        schema = self.script_config["schema"]
        effect_parameters = self.spell["levels"]["base"]["battleEffects"]["repair"]
        validator = Draft4Validator(schema)

        Draft4Validator.check_schema(schema)
        validator.validate(effect_parameters)

        with self.assertRaises(ValidationError):
            validator.validate({**effect_parameters, "unexpectedRepairOption": True})


if __name__ == "__main__":
    unittest.main()
