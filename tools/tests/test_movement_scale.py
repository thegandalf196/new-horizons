"""Regression cases for the flat Movement scale check."""

from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "CI"))

from check_movement_scale import EXEMPT, ROOT, flat_amounts, issues_of, merge, merged_content


def reward(points):
    return {"types": {"well": {"rewards": [{"movePoints": points}]}}}


class MovementScaleTest(unittest.TestCase):
    def test_shipped_content_passes_and_objects_give_a_tenth_of_the_original(self):
        content = merged_content(ROOT)
        self.assertEqual(issues_of(content), [])
        expected = {"oasis": [80], "fountainOfYouth": [40], "rallyFlag": [40], "wateringHole": [40],
                    "stables": [40, 40, 40, 40], "lighthouse": [50]}
        for name, amounts in expected.items():
            with self.subTest(name=name):
                self.assertEqual([amount for _, amount in flat_amounts(content[f"objects/core:{name}"], "")], amounts)

    def test_the_rest_of_the_patched_rewards_survives(self):
        content = merged_content(ROOT)
        first, second = content["objects/core:stables"]["types"]["stables"]["rewards"]
        self.assertEqual(first["changeCreatures"], {"cavalier": "champion"})
        self.assertEqual((first["message"], second["message"]), (138, 137))
        self.assertEqual(second["bonuses"][0]["duration"], "ONE_WEEK")
        oasis = content["objects/core:oasis"]["types"]["oasis"]["rewards"][0]
        self.assertEqual((oasis["message"], oasis["bonuses"][0]["type"]), (95, "MORALE"))

    def test_original_amounts_are_rejected_in_every_form(self):
        for node in (reward(400), reward(-400), reward({"min": 50, "max": 400}), reward([400]),
                     {"b": {"type": "MOVEMENT", "val": 500}},
                     {"b": {"type": "MOVEMENT", "val": 500, "valueType": "ADDITIVE_VALUE"}},
                     {"b": {"type": "QUICK_VICTORY_MOVEMENT", "val": 300}},
                     {"b": {"type": "MOVEMENT", "updater": {"valPer20": 1500}}}):
            with self.subTest(node=node):
                self.assertEqual(len(issues_of({"objects/core:well": node}, {})), 1)

    def test_new_amounts_and_percentages_pass(self):
        for node in (reward(80), {"r": {"movePercentage": 0}},
                     {"b": {"type": "MOVEMENT", "val": 120, "valueType": "PERCENT_TO_BASE"}},
                     {"b": {"type": "MORALE", "val": 500}}):
            with self.subTest(node=node):
                self.assertEqual(issues_of({"objects/core:well": node}, {}), [])

    def test_an_exemption_covers_only_its_path_and_must_still_match(self):
        path = "objects/core:well/types/well"
        self.assertEqual(issues_of({"objects/core:well": reward(400)}, {path: "reason"}), [])
        self.assertEqual(len(issues_of({"objects/core:wellspring": reward(400)}, {"objects/core:well": "reason"})), 2)
        self.assertTrue(all(EXEMPT.values()))

    def test_lists_are_patched_from_entry_one_as_in_the_game(self):
        self.assertEqual(merge([{"a": 1, "b": 2}, 3], {"modify@1": {"a": 5}}), [{"a": 5, "b": 2}, 3])
        for key in ("modify@0", "modify@3"):
            with self.subTest(key=key), self.assertRaises(ValueError):
                merge([1, 2], {key: 5})
        self.assertEqual(merge({"cost": {"gold": 1}}, {"cost#override": {"wood": 2}}), {"cost": {"wood": 2}})


if __name__ == "__main__":
    unittest.main()
