#!/usr/bin/env python3
"""Source binding guards; native policy cases and rendered continuation remain separate."""
from pathlib import Path
import json
import unittest

ROOT = Path(__file__).resolve().parents[2]


class ContinuationUIBinding(unittest.TestCase):


    def test_skip_charge_copy_preserves_native_pursuit_tail(self):
        texts = json.loads((ROOT / 'config/newHorizonsCombatTexts.json').read_text())
        shipped = json.loads((ROOT / 'Mods/new-horizons/mod.json').read_text())['translations']
        for suffix in ('skip', 'skip.help', 'preview'):
            key = 'new-horizons.combat.dreadCavalry.' + suffix
            self.assertEqual(texts[key], shipped[key])
        self.assertEqual(texts['new-horizons.combat.dreadCavalry.skip'], 'Skip charge')
        self.assertIn('Any existing Pursuit movement remains', texts['new-horizons.combat.dreadCavalry.skip.help'])
        self.assertIn('no movement left', texts['new-horizons.combat.dreadCavalry.preview'])
        self.assertIn('%d% damage', texts['new-horizons.combat.dreadCavalry.preview'])
        self.assertNotIn('%d%%', texts['new-horizons.combat.dreadCavalry.preview'])


if __name__ == '__main__':
    unittest.main()
