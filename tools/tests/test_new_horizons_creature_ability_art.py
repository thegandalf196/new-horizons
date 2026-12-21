"""Creature ability graphics follow authored metadata and typed identities."""
from pathlib import Path
import sys
import unittest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
from import_new_horizons_spell_art import parse_jsonc


class CreatureAbilityArtTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.bonuses = parse_jsonc((ROOT / "config/bonuses.json").read_text())


    def test_creature_only_spells_without_native_frames_have_specific_art(self):
        triggered = self.bonuses["SPELL_AFTER_ATTACK"]["graphics"]["subtypeIcons"]
        self.assertEqual(triggered["spell.acidBreath"], "NH_ability_acid_breath.png")
        self.assertEqual(triggered["spell.acidBreathDamage"], triggered["spell.acidBreath"])
        self.assertEqual(triggered["spell.dispelHelpful"], "SPELLINT.def:0:36")
        self.assertEqual(self.bonuses["SPELL_LIKE_ATTACK"]["graphics"]["subtypeIcons"]["spell.fireballAbility"],
                         "SPELLINT.def:0:22")
        self.assertEqual(self.bonuses["SPELLCASTER"]["graphics"]["subtypeIcons"]["spell.summonDemons"],
                         "NH_ability_raise_demons.png")

    def test_script_icons_do_not_create_a_generic_internal_trigger_card(self):
        trigger = self.bonuses["COMBAT_EVENT_TRIGGER"]
        self.assertTrue(trigger["hidden"])
        self.assertNotIn("icon", trigger["graphics"])
        self.assertEqual(trigger["graphics"]["subtypeIcons"], {
            "script.lifeDrain": "NH_spell_life_drain_44.png",
            "script.deathStare": "NH_ability_death_stare.png",
            "script.fireShield": "NH_ability_fire_shield.png"})

    def test_new_native_families_and_existing_jousting_immunity(self):
        for kind, stem in {"CHARGE_IMMUNITY": "jousting_immunity", "PASS_THROUGH": "pass_through",
                           "LONG_REACH": "long_reach", "ELEMENTAL_SPELL_DAMAGE_RECEIVED": "elemental_affinity",
                           "SPELL_DAMAGE_REDUCTION_BASIS_POINTS": "magical_protection",
                           "JOUSTING": "charge", "MAGIC_SHOT": "magic_shot",
                           "SPELL_GROUNDING": "spell_grounding", "MAGICAL_DAMAGE_IMMUNITY": "spell_immunity",
                           "NATIVE_RESISTANCE_REFLECTION": "magic_mirror"}.items():
            self.assertEqual(self.bonuses[kind]["graphics"]["icon"], "NH_ability_" + stem + ".png")


    def test_resistance_cards_reuse_shipping_icons(self):
        from tools.tests.nhart_test_resources import verified_index
        index = {name.casefold() for name in verified_index()}
        icons = self.bonuses["RESISTANCE"]["graphics"]["subtypeIcons"]
        self.assertEqual(icons["bonusSubtype.resistanceMagic"], "NH_status_resistance_50.png")
        self.assertEqual(icons["bonusSubtype.resistanceMelee"], icons["bonusSubtype.resistanceRanged"])
        for icon in icons.values():
            self.assertIn(("SPRITES/" + icon).casefold(), index, icon)

    def test_hazardous_beast_abilities_have_their_selected_icons(self):
        import copy
        from tools.tests.nhart_creature_ability_art import BEAST_ABILITY_ICONS, validate_beast_ability_icons
        from tools.tests.nhart_test_resources import verified_index
        index = {name.casefold() for name in verified_index()}
        validate_beast_ability_icons(self.bonuses, index)
        self.assertEqual(len(BEAST_ABILITY_ICONS), 7)
        changed = copy.deepcopy(self.bonuses)
        del changed["BEAST_ABILITY"]["graphics"]["subtypeIcons"]["bonusSubtype.oviposition"]
        with self.assertRaises(ValueError):
            validate_beast_ability_icons(changed, index)
        with self.assertRaises(ValueError):
            validate_beast_ability_icons(self.bonuses, index - {"sprites/nh_ability_parasitism.png"})

    def test_existing_reuses_are_selected_shipping_resources(self):
        from tools.tests.nhart_test_resources import verified_index
        index = {name.casefold() for name in verified_index()}
        for kind in ("JOUSTING", "REBIRTH", "MANA_CHANNELING", "MANA_DRAIN", "SPELL_DAMAGE_REDUCTION",
                     "NO_DISTANCE_PENALTY", "SPELL_RESISTANCE_AURA", "CATAPULT", "HEALER",
                     "ENEMY_DEFENCE_REDUCTION", "CHANGES_SPELL_COST_FOR_ALLY"):
            resource = "SPRITES/" + self.bonuses[kind]["graphics"]["icon"]
            self.assertIn(resource.casefold(), index, resource)
