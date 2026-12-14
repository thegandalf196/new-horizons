"""Beta 19 faction Cart icons and 6 Quartermaster perk icons: wave, pixels and runtime bindings."""
import json
import unittest
from tools.tests.nhart_beta19_support_qm_art import (
    ROOT, beta19_predecessor_digest, selection_record, validate_beta19_support_qm_art)
from tools.tests.nhart_test_resources import MANIFEST, entries_before_wave, later_art_waves, read_resource, verified_index


class Beta19SupportAndQuartermasterArtTest(unittest.TestCase):
    def test_predecessor_requires_exact_tides_append_and_provenance(self):
        waves = later_art_waves()
        index = next(i for i, wave in enumerate(waves) if 'beta19SupportAndQuartermasterArtwork' in wave)
        tide, wave = waves[index - 1:index + 1]
        baseline = entries_before_wave(json.loads(MANIFEST.read_bytes())['entries'], waves, index)
        self.assertEqual(beta19_predecessor_digest(wave, tide, baseline), wave['baselineEntriesSha256'])
        for changed_wave, changed_tide in (({**wave, 'approval': 'unknown'}, tide),
                                            (wave, {**tide, 'resources': tide['resources'][1:]})):
            with self.assertRaises(ValueError):
                beta19_predecessor_digest(changed_wave, changed_tide, baseline)
        for name in (baseline[0]['resource'], tide['resources'][0]):
            changed = [dict(row, origin='unknown') if row['resource'] == name else row for row in baseline]
            self.assertNotEqual(beta19_predecessor_digest(wave, tide, changed), wave['baselineEntriesSha256'])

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
