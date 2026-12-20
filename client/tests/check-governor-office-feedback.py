"""Check the English Governor dialog templates shipped to the client."""
import json
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]
PREFIX = "new-horizons.governors."


class GovernorFeedbackTest(unittest.TestCase):
    def test_packaged_templates_format_the_same_as_the_canonical_text(self):
        canonical = json.loads((ROOT / "config/newHorizonsEconomyTexts.json").read_text(encoding="utf-8"))
        shipped = json.loads((ROOT / "Mods/new-horizons/mod.json").read_text(encoding="utf-8"))["translations"]
        date = canonical[PREFIX + "appointment.date"] % (7, 2, 1)
        self.assertEqual(date, "day 7, week 2, month 1")
        arguments = {
            "project.completed": ("Highcastle", "Research View Air"),
            "project.idle": (),
            "appointment.date": (7, 2, 1),
            "appointment.interregnum": (date,),
            "appointment.heroReady": ("Solmyr", date),
            "appointment.bringHero": (),
        }
        for key, values in arguments.items():
            with self.subTest(key=key):
                rendered = canonical[PREFIX + key] % values
                self.assertEqual(rendered, shipped[PREFIX + key] % values)
                for value in values:
                    self.assertIn(str(value), rendered)


if __name__ == "__main__":
    unittest.main()
