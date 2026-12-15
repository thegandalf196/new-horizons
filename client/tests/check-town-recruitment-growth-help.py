#!/usr/bin/env python3
"""Source contracts for authoritative growth help, not native/rendered proof."""
from pathlib import Path
import json
import unittest

ROOT = Path(__file__).resolve().parents[2]


class RecruitmentGrowthHelpContract(unittest.TestCase):


    def test_english_canonical_and_shipped_mirror_agree(self):
        canonical = json.loads((ROOT / 'config/newHorizonsEconomyTexts.json').read_text())
        shipped = json.loads((ROOT / 'Mods/new-horizons/mod.json').read_text())['translations']
        key = 'new-horizons.growth.recruitmentModifier'
        subtotal = 'new-horizons.growth.recruitmentSubtotal'
        self.assertEqual(canonical[key], shipped[key])
        self.assertEqual(canonical[subtotal], shipped[subtotal])
        self.assertEqual(canonical[subtotal], 'Before recruitment modifier: %d')
        self.assertEqual(canonical[key].count('%d'), 2)
        self.assertIn('rounded up', canonical[key])
        self.assertNotIn('Before recruitment modifier', canonical[key])
        self.assertIn('Final weekly growth', canonical[key])
        self.assertNotIn('50%', canonical[key])


if __name__ == '__main__':
    unittest.main()
