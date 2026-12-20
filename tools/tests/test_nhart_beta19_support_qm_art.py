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


if __name__ == '__main__':
    unittest.main()
