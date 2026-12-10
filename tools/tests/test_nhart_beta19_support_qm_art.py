"""Beta 19 faction Cart icons and 6 Quartermaster perk icons: wave, pixels and runtime bindings."""
import json
import unittest
from .nhart_beta19_support_qm_art import ROOT, selection_record, validate_beta19_support_qm_art
from .nhart_test_resources import later_art_waves, read_resource, verified_index


class Beta19SupportAndQuartermasterArtTest(unittest.TestCase):
    def test_exact_wave_pixels_and_runtime_bindings(self):
        waves = [w for w in later_art_waves() if 'beta19SupportAndQuartermasterArtwork' in w]
        self.assertEqual(len(waves), 1)
        entries = list(verified_index().values())
        validate_beta19_support_qm_art(waves[0], entries, read_resource)

        record = selection_record()
        header = (ROOT / 'client/windows/NewHorizonsPerkIcons.h').read_text()
        for row in record['perkBindings']:
            binding = '{"%s", "%s"}' % (row['id'], row['icon44'])
            self.assertEqual(header.count(binding), 1, binding)

        artifacts = json.loads((ROOT / 'Mods/new-horizons/Content/config/artifacts/factionSupportEquipment.json').read_text())
        by_fac = {a['manufacturedBy'].split(':')[1]: a['graphics']
                  for a in artifacts.values() if a.get('warMachine') == 'core:ammoCart'}
        for row in record['cartIcons']:
            g = by_fac[row['faction']]
            self.assertEqual(g.get('creatureIconSmall'), row['small'])
            self.assertEqual(g.get('creatureIconLarge'), row['large'])


if __name__ == '__main__':
    unittest.main()
