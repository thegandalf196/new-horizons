"""Exact thirteen-record append, independent from earlier specialty cohorts."""
import copy
import json
from pathlib import Path
import re
import unittest
from tools.tests.nhart_legacy_art_lineage import _digest
from tools.tests.nhart_specialty_lineage import (CURRENT_ORIGINAL_COHORT, CURRENT_THIRTEEN_COHORT,
                                      CURRENT_THIRTEEN_SPECIALTIES, specialty_family)

ROOT = Path(__file__).resolve().parents[2]


def registry_artwork(table):
    """Bind the declared artwork slot, before the optional short summary."""
    string = r'"(?:\\.|[^"\\])*"'
    # Hero is captured separately; creature/name/coefficient precede the enums
    # and precise description. Only artwork may precede the optional summary.
    fields = (rf'\s*(?:{string}\s*,\s*){{3}}BonusType::\w+\s*,\s*'
              rf'BonusValueType::\w+\s*,\s*{string}'
              rf'(?:\s*,\s*(?P<art>{string}|std::nullopt)(?:\s*,\s*{string})?)?\s*')
    bindings = {}
    for hero, body in re.findall(r'\{\s*"(core:[^"\n]+)",([^{}]*)\}', table):
        if hero in bindings:
            raise ValueError('Duplicate ordinary specialty identity')
        row = re.fullmatch(fields, body)
        artwork = re.fullmatch(r'"(newHorizons/heroSpecialties/[^"\n]+)"',
                               row.group('art') or '') if row else None
        bindings[hero] = artwork.group(1) if artwork else None
    return bindings


class ThirteenSpecialtyLineageTest(unittest.TestCase):
    def setUp(self):
        self.waves = json.loads((ROOT / 'assets/new-horizons/runtime-art-additions.json').read_text())['waves']
        self.wave = self.waves[32]
        self.rows = self.wave['specialties']
        self.manifest = {row['resource']: row for row in json.loads(
            (ROOT / 'assets/new-horizons/runtime-art-manifest.json').read_text())['entries']}

    def test_exact_separate_cohort_and_append_preserve_previous_waves(self):
        self.assertEqual(len(self.rows), 13)
        self.assertEqual({row['id'] for row in self.rows}, set(CURRENT_THIRTEEN_SPECIALTIES))
        self.assertEqual(_digest(self.waves[:32]), 'fce0feef49032c1cc6eddaf4761843334f7a3b72894c94175946bfe99573b9a8')
        self.assertEqual(_digest(self.wave), 'fe69317db0b1eae6174d017d832d8121169fac617702051531ec1e6a65beb1df')
        self.assertEqual((self.wave['baselineCount'], self.wave['entryCount']), (5535, 5587))
        resources = [name for row in self.rows for name in row['resources']]
        self.assertEqual(len(resources), 52)
        self.assertEqual(len(set(resources)), 52)
        self.assertEqual(set(resources), set(self.wave['resources']))
        for row in self.rows:
            self.assertEqual(row['provenanceCohort'], CURRENT_THIRTEEN_COHORT)
            self.assertEqual(specialty_family(row, self.manifest), 'hero-specialty-icons')
            for cohort in (CURRENT_ORIGINAL_COHORT, 'unknown'):
                changed = copy.deepcopy(row)
                changed['provenanceCohort'] = cohort
                with self.assertRaises(ValueError):
                    specialty_family(changed, self.manifest)


    def test_artwork_slot_accepts_optional_summary_without_reading_description(self):
        prefix = ('{"core:fixture", "core:creature", "Specialty", "coefficient", '
                  'BonusType::NONE, BonusValueType::BASE_NUMBER, '
                  '"Description, with an escaped \\"quote\\"", ')
        art = 'newHorizons/heroSpecialties/Fixture'
        for suffix in ('"' + art + '"', '"' + art + '", "Short summary, with punctuation"'):
            self.assertEqual(registry_artwork(prefix + suffix + '}'), {'core:fixture': art})
        for suffix in ('std::nullopt, "' + art + '"',
                       '"WrongSlot", "' + art + '"',
                       '"' + art + '", "summary", "extra"'):
            self.assertIsNone(registry_artwork(prefix + suffix + '}')['core:fixture'])

