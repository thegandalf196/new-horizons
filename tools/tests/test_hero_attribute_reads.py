"""Regression cases for the guard of rules that depend on the scale of hero attributes."""

from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "CI"))

from check_hero_attribute_reads import direct_reads, file_issues, main

DIRECT = "const int damage = 12 * hero->getPrimSkillLevel(PrimarySkill::SPELL_POWER) / 10;\n"
RATED = "const int damage = 12 * heroAttributes::rating(*hero, PrimarySkill::SPELL_POWER) / 10;\n"
WHY = "a reviewed reason"


class HeroAttributeReadTest(unittest.TestCase):
    def test_a_rule_that_reads_the_attribute_itself_fails(self):
        found = file_issues("lib/Example.cpp", "\n" + DIRECT, None)
        self.assertEqual(len(found), 1)
        self.assertIn("[2]", found[0])
        self.assertIn("heroAttributes::rating", found[0])

    def test_a_rated_read_passes(self):
        self.assertEqual(direct_reads(RATED), [])
        self.assertEqual(direct_reads(
            "return heroAttributes::rating(hero, crescendoSpellPower(hero, battle)\n"
            "\t+ (open ? reliquarySpellPower(battle, hero) : 0));\n"), [])

    def test_a_read_beside_a_rated_one_fails(self):
        self.assertEqual(direct_reads(
            "return heroAttributes::rating(hero, points) + hero.getPrimSkillLevel(PrimarySkill::ATTACK);\n"), [1])
        self.assertEqual(direct_reads("return showRating(hero.getPrimSkillLevel(PrimarySkill::ATTACK));\n"), [1])

    def test_every_way_to_an_attribute_is_found(self):
        for source in (
                "x = hero.getBasePrimarySkillValue(which);",
                "x = hero.getProjectedPrimSkillLevel(which, bonuses);",
                "x = primarySkills.getSkills();",
                "x = primarySkillPolicy::projectedValue(which, bonuses, rules);",
                "x = details->primskills[0];",
                "x = hero->valOfBonuses(BonusType::PRIMARY_SKILL, BonusSubtypeID(which));",
                "x = valOfBonuses(Selector::typeSubtype(BonusType::PRIMARY_SKILL,\n\tBonusSubtypeID(which)));",
                "x = newHorizonsMagic::brimstoneSpellPowerBonus(hero, battle);"):
            self.assertEqual(direct_reads(source), [1], source)

    def test_comments_literals_and_declarations_are_no_reads(self):
        self.assertEqual(direct_reads(
            "// getPrimSkillLevel(x)\n/* getPrimSkillLevel(x) */\nlog(\"getPrimSkillLevel(x)\");\n"
            "int getPrimSkillLevel(PrimarySkill id) const;\n"
            "int CGHeroInstance::getPrimSkillLevel(PrimarySkill id) const\n{\n}\n"), [])

    def test_a_listed_file_needs_its_exact_count_and_a_reason(self):
        self.assertEqual(file_issues("lib/Example.cpp", DIRECT, (1, WHY)), [])
        self.assertTrue(file_issues("lib/Example.cpp", DIRECT * 2, (1, WHY)))
        self.assertTrue(file_issues("lib/Example.cpp", RATED, (1, WHY)))
        self.assertTrue(file_issues("lib/Example.cpp", DIRECT, (1, "")))

    def test_the_repository_passes(self):
        self.assertEqual(main(), 0)


if __name__ == "__main__":
    unittest.main()
