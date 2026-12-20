#!/usr/bin/env python3
"""Source/data bindings only; actual pixels and integrated damage need native acceptance."""
from pathlib import Path
import json
import re
import unittest

ROOT = Path(__file__).resolve().parents[2]


def jsonc(path):
    text = (ROOT / path).read_text()
    text = re.sub(r'"(?:\\.|[^"\\])*"|//[^\n]*|/\*[\s\S]*?\*/',
                  lambda m: m[0] if m[0].startswith('"') else '', text)
    text = re.sub(r'"(?:\\.|[^"\\])*"|,(?=\s*[}\]])',
                  lambda m: m[0] if m[0].startswith('"') else '', text)
    return json.loads(text)


class LivingArmorPresentationContract(unittest.TestCase):

    def test_mechanical_values_unchanged_and_icons_are_creature_local(self):
        row = jsonc('Mods/new-horizons/Content/config/creatures/livingArmor.json')['livingArmor']
        self.assertEqual(row['abilities']['physicalResistance']['val'], 7500)
        self.assertEqual(row['abilities']['magicalVulnerability']['val'], 100)
        self.assertEqual(row['abilities']['construct']['type'], 'NON_LIVING')
        self.assertEqual(row['graphics']['animation'], 'CWSKEL.DEF')
        for key, path in [('physicalResistance', 'NH_spell_holy_armor_44.png'),
                          ('magicalVulnerability', 'NH_spell_disintegrate-44.png'),
                          ('construct', 'newHorizons/heroSpecialties/JosephineGolemLine/icon-44.png')]:
            self.assertEqual(row['abilities'][key]['icon'], path)


if __name__ == '__main__':
    unittest.main()
