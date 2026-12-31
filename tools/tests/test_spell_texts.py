"""Regression cases for the spell damage text check."""

from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "CI"))

from check_spell_texts import coverage_issues, main, text_issues

RULES = {"spells": {"nh:lance": {"directDamage": {"base": 100, "powerCoefficient": 20}},
                    "core:bolt": {"directDamage": {"base": 20, "powerCoefficient": 15}},
                    "nh:shield": {}}}


def spell(text):
    return {"levels": {"none": {"description": text}, "basic": {}}}


class SpellTextsTest(unittest.TestCase):
    def test_shipped_texts_pass(self):
        self.assertEqual(main([]), 0)

    def test_a_coefficient_written_in_tenths_is_rejected(self):
        issues = text_issues(RULES, {"nh:lance": spell("Deal 100 + 20 x scaled Spell Power magical damage.")}, 10)
        self.assertEqual(len(issues), 1)
        self.assertIn("100 + 2 x", issues[0])

    def test_matching_texts_and_other_spells_pass(self):
        self.assertEqual(text_issues(RULES, {"nh:lance": spell("Deal 100 + 2 x scaled Spell Power magical damage."),
                                             "core:bolt": spell("20 + 1.5 x Spell Power"),
                                             "nh:shield": spell("Give 50 + 9 x Spell Power protective HP.")}, 10), [])

    def test_the_text_follows_the_divisor_of_the_hero_rules(self):
        texts = {"nh:lance": spell("Deal 100 + 20 x scaled Spell Power magical damage.")}
        self.assertEqual(text_issues(RULES, texts, 1), [])

    def test_a_wrong_base_is_rejected(self):
        self.assertEqual(len(text_issues(RULES, {"core:bolt": spell("25 + 1.5 x Spell Power")}, 10)), 1)

    def test_every_original_damage_spell_needs_a_generated_text(self):
        self.assertEqual(coverage_issues(RULES, '{"core:bolt", "Deals %DAMAGE%"}'), [])
        self.assertEqual(len(coverage_issues(RULES, "")), 1)
        self.assertEqual(len(coverage_issues(RULES, '{"core:bolt", "x"}, {"core:arrow", "x"}')), 1)


if __name__ == "__main__":
    unittest.main()
