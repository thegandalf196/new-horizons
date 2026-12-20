# SPDX-License-Identifier: GPL-2.0-or-later
"""Final six specialty authoring contracts; not native/runtime acceptance."""

import copy
import unittest

if __package__:
    from .schema_fixtures import hero_validator
    from .test_new_horizons_content import ROOT, load
else:
    from schema_fixtures import hero_validator
    from test_new_horizons_content import ROOT, load


EXPECTED = {
    "relentlessBarrageDamagePercent": 50, "pointBlankShotDamageBonusPercent": 100,
    "cripplingBoltSpeedReduction": 3, "cripplingBoltDuration": 3,
    "incendiaryShotPolicyVersion": 1, "ogreBloodlustPolicyVersion": 1,
    "runicReflectionPolicyVersion": 1,
}
RETIRED = (
    "closeQuartersDrill", "rangefinderFullDamageDistance", "fieldMaintenanceHealingHP",
    "gunneryProfessorInitiativeFlat", "gunneryProfessorFollowUpBonusPoints",
    "ogreBulwarkRetaliations", "runicEnduranceReductionPercent",
)


class FinalControllerDataTest(unittest.TestCase):
    def setUp(self):
        self.rules = load("config/newHorizonsHeroes.json")
        self.policy = self.rules["additionalSpecialties"]["ordinaryCreatureSpecialties"]
        self.validator = hero_validator(load)

    def test_exact_current_scalars_and_module_match_without_retired_fields(self):
        self.assertEqual({key: self.policy[key] for key in EXPECTED}, EXPECTED)
        self.validator.validate(self.rules)
        module = load("Mods/new-horizons/mod.json")
        self.assertEqual(module["settings"]["heroes"]["newHorizons"], self.rules)
        for key in RETIRED:
            self.assertNotIn(key, self.policy)
            changed = copy.deepcopy(self.rules)
            changed["additionalSpecialties"]["ordinaryCreatureSpecialties"][key] = 1
            self.assertFalse(self.validator.is_valid(changed), key)

    def test_fixed_values_and_cripple_pair_cannot_be_mispriced_or_partial(self):
        for key, expected in EXPECTED.items():
            for value in (0, expected + 1, True, None, str(expected), 0.5):
                changed = copy.deepcopy(self.rules)
                changed["additionalSpecialties"]["ordinaryCreatureSpecialties"][key] = value
                self.assertFalse(self.validator.is_valid(changed), (key, value))
        for missing in ("cripplingBoltSpeedReduction", "cripplingBoltDuration"):
            changed = copy.deepcopy(self.rules)
            changed["additionalSpecialties"]["ordinaryCreatureSpecialties"].pop(missing)
            self.assertFalse(self.validator.is_valid(changed), missing)


    def test_reflection_does_not_add_or_remove_native_resistance(self):
        creatures = load("config/creatures/rampart.json")
        # Beta 23: the Dwarves hold a certain Magic Resistance, not a chance.
        for key, basis_points in (("dwarf", 2500), ("battleDwarf", 3500)):
            resistance = [bonus for bonus in creatures[key]["abilities"].values()
                          if bonus["type"] in ("MAGIC_RESISTANCE", "RESISTANCE")]
            self.assertEqual([(bonus["type"], bonus["subtype"], bonus["val"]) for bonus in resistance],
                             [("RESISTANCE", "resistanceMagic", basis_points)])
        metadata = load("config/bonuses.json")["NATIVE_RESISTANCE_REFLECTION"]
        # Runic Endurance returns kept-out damage; no roll is described.
        self.assertIn("keeps out is returned", metadata["description"])
        self.assertNotIn("roll", metadata["description"])


if __name__ == "__main__":
    unittest.main()
