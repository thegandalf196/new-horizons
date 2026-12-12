"""Regression cases for the Faction-Skill-first starting profile check."""

from pathlib import Path
import json
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "CI"))

from check_faction_skill_first import check, class_issues, profile_issues


def row(skill):
    return {"skill": skill, "rank": 1}


RULES = {
    "skillOfferWeights": {"core:deathknight": {"nh:necromancy": 10, "nh:estates": 4}},
    "startingSkills": {
        "factionSkills": {"core:necropolis": "nh:necromancy"},
        "startingDevelopmentProfiles": {
            "core:nagash": {"skills": [row("nh:necromancy"), row("nh:estates")]},
            "core:straker": {"skills": [row("nh:warcasting"), row("nh:estates")]},
        },
    },
}
CLASSES = {"deathknight": {"faction": "necropolis"}}
FACTIONS = {"core:nagash": "core:necropolis", "core:straker": "core:necropolis"}


class FactionSkillFirstTest(unittest.TestCase):
    def rules(self):
        return json.loads(json.dumps(RULES))

    def test_faction_skill_first_and_profiles_without_it_pass(self):
        self.assertEqual(profile_issues(self.rules(), FACTIONS), [])
        self.assertEqual(class_issues(self.rules(), CLASSES), [])

    def test_faction_skill_second_is_rejected(self):
        rules = self.rules()
        rules["startingSkills"]["startingDevelopmentProfiles"]["core:nagash"]["skills"].reverse()
        issues = profile_issues(rules, FACTIONS)
        self.assertEqual(len(issues), 1)
        self.assertIn("core:nagash", issues[0])

    def test_hero_without_a_class_faction_is_rejected(self):
        self.assertIn("core:straker: no hero class with a faction",
                      profile_issues(self.rules(), {"core:nagash": "core:necropolis"}))

    def test_faction_skill_must_have_weight_ten(self):
        rules = self.rules()
        rules["skillOfferWeights"]["core:deathknight"]["nh:estates"] = 10
        self.assertEqual(class_issues(rules, CLASSES), [])
        rules["skillOfferWeights"]["core:deathknight"]["nh:necromancy"] = 9
        self.assertEqual(len(class_issues(rules, CLASSES)), 1)

    def test_missing_faction_mapping_fails_for_the_class_and_its_heroes(self):
        rules = self.rules()
        del rules["startingSkills"]["factionSkills"]["core:necropolis"]
        self.assertEqual(len(class_issues(rules, CLASSES)), 1)
        self.assertEqual(len(profile_issues(rules, FACTIONS)), 2)

    def test_class_without_weights_is_rejected(self):
        rules = self.rules()
        del rules["skillOfferWeights"]["core:deathknight"]
        self.assertEqual(len(class_issues(rules, CLASSES)), 1)

    def test_repository_data_and_module_copy_pass(self):
        self.assertEqual(check(Path(__file__).resolve().parents[2]), [])

    def test_commented_rosters_are_read(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / "config/heroes").mkdir(parents=True)
            (root / "Mods/new-horizons").mkdir(parents=True)
            (root / "config/heroClasses.json").write_text(json.dumps(CLASSES))
            (root / "config/heroes/necropolis.json").write_text(
                '{\n// campaign note\n"nagash": {"class": "deathknight",},\n"straker": {"class": "deathknight"}\n}')
            (root / "Mods/new-horizons/Content/config/heroes").mkdir(parents=True)
            (root / "Mods/new-horizons/Content/config/heroes/vulnavia.json").write_text(
                '{"vulnavia": {"class": "core:deathknight"}}')
            rules = self.rules()
            rules["startingSkills"]["startingDevelopmentProfiles"]["new-horizons:vulnavia"] = {
                "skills": [row("nh:estates"), row("nh:necromancy")]}
            (root / "config/newHorizonsHeroes.json").write_text(json.dumps(rules))
            module = {"settings": {"heroes": {"newHorizons": rules}}}
            (root / "Mods/new-horizons/mod.json").write_text(json.dumps(module))
            # A New Horizons hero's "core:"-scoped class resolves its faction in both copies.
            self.assertEqual([issue.split(": ")[1] for issue in check(root)], ["new-horizons:vulnavia"] * 2)
            rules["startingSkills"]["startingDevelopmentProfiles"]["new-horizons:vulnavia"]["skills"].reverse()
            (root / "config/newHorizonsHeroes.json").write_text(json.dumps(rules))
            rules["startingSkills"]["startingDevelopmentProfiles"]["core:nagash"]["skills"].reverse()
            module = {"settings": {"heroes": {"newHorizons": rules}}}
            (root / "Mods/new-horizons/mod.json").write_text(json.dumps(module))
            issues = check(root)
            self.assertEqual(len(issues), 1)
            self.assertTrue(issues[0].startswith("Mods/new-horizons/mod.json: core:nagash"))


if __name__ == "__main__":
    unittest.main()
