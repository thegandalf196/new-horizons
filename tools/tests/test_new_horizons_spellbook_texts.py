"""Keep spellbook presentation references backed by canonical generated text."""
from pathlib import Path
import json
import unittest

ROOT = Path(__file__).resolve().parents[2]


class SpellbookTexts(unittest.TestCase):

    def test_school_requirement_keeps_rank_and_school_placeholders(self):
        canonical = json.loads((ROOT / "config/newHorizonsCombatTexts.json").read_text())
        self.assertEqual(canonical["new-horizons.spellbook.requirement"].count("%s"), 2)
        self.assertTrue(canonical["new-horizons.spellbook.or"].strip())


if __name__ == "__main__":
    unittest.main()
