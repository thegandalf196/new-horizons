"""Hero portrait colour grade: exact replacement wave chained after the detail pass and the repaint."""
import copy
import json
from pathlib import Path
import unittest
from tools.tests.nhart_hero_portrait_detail import detail_replacement_proof, portrait_detail_wave
from tools.tests.nhart_hero_portrait_grade import (
    CONFLUX_APPROVAL, GEM_PORTRAITS, SOLMYR_ICONS, current_specialty_native, grade_replacement_proof, is_artwork_replacement,
    is_portrait_replacement, portrait_grade_wave, portraits, validate_portrait_grade)
from tools.tests.nhart_hero_portrait_repaint import hero_portrait_replacement_proof, portrait_repaint_wave
from tools.tests.nhart_released_history import baseline_payload_proof
from tools.tests.nhart_test_resources import entries_before_wave, later_art_waves, read_resource, resource_before_wave

ROOT = Path(__file__).resolve().parents[2]
MANIFEST = ROOT / 'assets/new-horizons/runtime-art-manifest.json'
VULNAVIA_LARGE = 'DATA/newHorizons/heroes/VulnaviaLarge.png'


def manifest_entries():
    return json.loads(MANIFEST.read_text())['entries']


class HeroPortraitGradeTest(unittest.TestCase):
    def test_exact_replaced_portraits_and_conflux_approval(self):
        wave = portrait_grade_wave(later_art_waves())
        validate_portrait_grade(wave, manifest_entries(), read_resource)
        graded = [row for row in wave['replacedEntries'] if is_portrait_replacement(row)]
        self.assertEqual(len(graded), 13)
        self.assertNotIn(VULNAVIA_LARGE, portraits())
        solmyr = [row for row in wave['replacedEntries'] if row['current']['resource'] in SOLMYR_ICONS]
        self.assertEqual(len(solmyr), 2)
        self.assertEqual(len(wave['replacedEntries']) - len(graded) - len(solmyr), 115)
        conflux = [row for row in manifest_entries() if row['family'] == 'conflux-faerie-and-elemental-nexus']
        self.assertEqual(len(conflux), 115)
        self.assertTrue(all(row['approval'] == CONFLUX_APPROVAL for row in conflux))

    def test_every_earlier_selection_has_only_a_typed_proof(self):
        waves = later_art_waves()
        grade = portrait_grade_wave(waves)
        detail = {row['current']['resource']: row for row in portrait_detail_wave(waves)['replacedEntries']}
        repaint = {row['current']['resource']: row for row in portrait_repaint_wave(waves)['replacedEntries']}
        for replacement in grade['replacedEntries']:
            if not is_portrait_replacement(replacement):
                continue
            name = replacement['current']['resource']
            payload = read_resource(name)
            self.assertTrue(grade_replacement_proof(replacement['previous'], payload))
            self.assertFalse(grade_replacement_proof(replacement['current'], payload))
            chain = [replacement['previous'], repaint[name]['previous']]
            if name in detail:  # Fiur skipped the detail pass: the grade replaced his repaint row.
                self.assertEqual(detail[name]['current'], replacement['previous'])
                self.assertTrue(detail_replacement_proof(detail[name]['previous'], payload))
                chain.insert(1, detail[name]['previous'])
            else:
                self.assertEqual(repaint[name]['current'], replacement['previous'])
            self.assertTrue(hero_portrait_replacement_proof(repaint[name]['previous'], payload))
            for row in chain:
                self.assertEqual(baseline_payload_proof(row, payload), 'verified-selected-replacement')
                with self.assertRaises(ValueError):
                    baseline_payload_proof(row, payload + b'changed')

    def test_history_reaches_each_earlier_wave(self):
        waves = later_art_waves()
        indices = [waves.index(find(waves)) for find in (portrait_grade_wave, portrait_detail_wave, portrait_repaint_wave)]
        for name in list(portraits()) + [VULNAVIA_LARGE]:
            for index in indices:
                self.assertEqual(resource_before_wave(name, waves, index), read_resource(name))
            with self.assertRaises(ValueError):
                resource_before_wave(name, waves, indices[-1], lambda _: b'changed')

    def test_gem_portrait_pair_is_a_new_exact_selection(self):
        waves = later_art_waves()
        wave = portrait_grade_wave(waves)
        self.assertEqual(wave['resources'], list(GEM_PORTRAITS))
        self.assertEqual(wave['entryCount'], wave['baselineCount'] + 2)
        index = waves.index(wave)
        self.assertFalse({row['resource'] for row in entries_before_wave(manifest_entries(), waves, index)} & set(GEM_PORTRAITS))
        entries = manifest_entries()
        for row in entries:
            if row['resource'] == 'DATA/hps027dr.png':
                row['origin'] = 'Unreviewed origin'
        with self.assertRaises(ValueError):
            validate_portrait_grade(wave, entries, read_resource)
        with self.assertRaises(ValueError):
            validate_portrait_grade(wave, [row for row in manifest_entries() if row['resource'] != 'DATA/hpl027dr.png'],
                                    read_resource)

    def test_solmyr_icon_replaces_the_specialty_pngs_only(self):
        waves = later_art_waves()
        wave = portrait_grade_wave(waves)
        earlier = next(row for w in waves for row in w.get('specialties', []) if row['id'] == 'core:solmyr')
        for name, size in SOLMYR_ICONS.items():
            replacement = next(r for r in wave['replacedEntries'] if r['current']['resource'] == name)
            payload = read_resource(name)
            self.assertEqual(current_specialty_native(name, earlier['native%dSha256' % size]),
                             (wave['solmyrSpecialtyIcon']['native%dSha256' % size], wave['solmyrSpecialtyIcon']['selection']))
            self.assertTrue(grade_replacement_proof(replacement['previous'], payload))
            self.assertEqual(baseline_payload_proof(replacement['previous'], payload), 'verified-selected-replacement')
            for index in (waves.index(wave), 0):
                self.assertEqual(resource_before_wave(name, waves, index), payload)
            with self.assertRaises(ValueError):
                baseline_payload_proof(replacement['previous'], payload + b'changed')
        for descriptor in wave['solmyrSpecialtyIcon']['unchangedDescriptors']:
            self.assertNotIn(descriptor, [r['current']['resource'] for r in wave['replacedEntries']])

    def test_conflux_rows_keep_their_bytes_through_history(self):
        waves = later_art_waves()
        wave = portrait_grade_wave(waves)
        index = waves.index(wave)
        for replacement in wave['replacedEntries']:
            if is_artwork_replacement(replacement):
                continue
            previous, current = replacement['previous'], replacement['current']
            self.assertEqual({key: value for key, value in previous.items() if key != 'approval'},
                             {key: value for key, value in current.items() if key != 'approval'})
            payload = resource_before_wave(current['resource'], waves, index)
            self.assertEqual(payload, read_resource(current['resource']))
            self.assertEqual(baseline_payload_proof(previous, payload), 'verified-matching-payload')

    def test_changed_wave_record_or_provenance_is_rejected(self):
        wave = portrait_grade_wave(later_art_waves())
        for field in ('replacedEntries', 'baselineEntriesSha256', 'newArchiveSha256', 'confluxFaerieNexusApproval'):
            changed = copy.deepcopy(wave); changed[field] = []
            with self.subTest(field=field), self.assertRaises(ValueError):
                portrait_grade_wave([changed])
        for waves in ([], [wave, wave]):
            with self.assertRaises(ValueError):
                portrait_grade_wave(waves)
        with self.assertRaises(ValueError):
            validate_portrait_grade(wave, manifest_entries(), lambda _: b'changed')
        for resource, field in (('DATA/hps006pl.png', 'approval'), ('DATA/newHorizons/heroes/VulnaviaSmall.png', 'origin'),
                                ('DATA/newHorizons/heroes/SethLarge.png', 'selection')):
            entries = manifest_entries()
            for row in entries:
                if row['resource'] == resource:
                    row[field] = 'Unreviewed replacement'
            with self.subTest(resource=resource), self.assertRaises(ValueError):
                validate_portrait_grade(wave, entries, read_resource)
        entries = manifest_entries()
        conflux = next(row for row in entries if row['family'] == 'conflux-faerie-and-elemental-nexus')
        conflux['origin'] = 'Relabelled origin'
        with self.assertRaises(ValueError):
            validate_portrait_grade(wave, entries, read_resource)
        entries = manifest_entries()
        next(row for row in entries if row['resource'] in SOLMYR_ICONS)['selection'] = 'Unreviewed icon'
        with self.assertRaises(ValueError):
            validate_portrait_grade(wave, entries, read_resource)


if __name__ == '__main__':
    unittest.main()
