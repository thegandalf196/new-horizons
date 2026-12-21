"""Handling of Hazardous Beasts artwork: exact additive wave, provenance, derived states, pixels and bindings."""
import copy
from io import BytesIO
import json
import re
import unittest

from PIL import Image

from tools.tests.nhart_hazardous_beasts_art import (ABILITIES, EXPECTED, PERKS, RANK_IMAGES, ROOT, check_ability_icon,
                                                    current_sources, hazardous_beasts_wave, selection_record,
                                                    validate_bindings, validate_hazardous_beasts_art)
from tools.tests.nhart_perk_presentations import HAZARDOUS_BEASTS_ICON_REPLACEMENTS, header_before_icon_replacements
from tools.tests.nhart_test_resources import entries_before_wave, later_art_waves, read_resource, verified_index

MANIFEST = ROOT / 'assets/new-horizons/runtime-art-manifest.json'


def png(mode='RGBA', fill=(90, 120, 40, 255), corner=False, box=(10, 10, 30, 30)):
    image = Image.new(mode, (44, 44), (0, 0, 0, 0) if mode == 'RGBA' else (0, 0, 0))
    for x in range(box[0], box[2]):
        for y in range(box[1], box[3]):
            image.putpixel((x, y), fill if mode == 'RGBA' else fill[:3])
    if corner:
        image.putpixel((0, 0), fill)
    stream = BytesIO()
    image.save(stream, 'PNG')
    return stream.getvalue()


class HazardousBeastsArtTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.waves = later_art_waves()
        cls.wave = hazardous_beasts_wave(cls.waves)
        cls.entries = json.loads(MANIFEST.read_text())['entries']

    def test_exact_selected_resources_are_additive(self):
        validate_hazardous_beasts_art(self.wave, self.entries, read_resource)
        validate_hazardous_beasts_art(self.wave, list(verified_index().values()), read_resource)
        self.assertEqual((self.wave['baselineCount'], self.wave['entryCount']), (7392, 7488))
        before = {row['resource'] for row in entries_before_wave(self.entries, self.waves, self.waves.index(self.wave))}
        self.assertFalse(before & set(self.wave['resources']))
        # The Bulwark rank art and the replaced perk icons stay packed.
        for name in ('SPRITES/NH_bulwarkOfTheMire_rankart_v2_basic_large.png', 'SPRITES/NH_perk_vanish.png',
                     'SPRITES/NH_perk_thick_hide.png'):
            self.assertIn(name, before)
            self.assertIn(name, verified_index())

    def test_incomplete_wave_or_changed_pixels_are_rejected(self):
        for field in ('resources', 'baselineEntriesSha256', 'newArchiveSha256', 'approval'):
            changed = copy.deepcopy(self.wave); changed[field] = []
            with self.subTest(field=field), self.assertRaises(ValueError):
                hazardous_beasts_wave([changed])
        for waves in ([], [self.wave, self.wave]):
            with self.assertRaises(ValueError):
                hazardous_beasts_wave(waves)
        with self.assertRaises(ValueError):
            validate_hazardous_beasts_art(self.wave, self.entries, lambda _: b'changed')
        for swapped in ({'SPRITES/NH_perk_natural_venom_pressed.png': read_resource('SPRITES/NH_perk_natural_venom_highlighted.png')},
                        {'SPRITES/NH_hazardousBeasts_rankart_v1_expert_small.png':
                         read_resource('SPRITES/NH_hazardousBeasts_rankart_v1_basic_small.png')}):
            with self.assertRaises(ValueError):
                validate_hazardous_beasts_art(self.wave, self.entries, lambda name: swapped.get(name) or read_resource(name))
        changed = copy.deepcopy(self.entries)
        next(row for row in changed if row['resource'] == 'SPRITES/NH_ability_oviposition.png')['approval'] = 'changed'
        with self.assertRaises(ValueError):
            validate_hazardous_beasts_art(self.wave, changed, read_resource)

    def test_record_keeps_distinct_fields_and_relative_private_provenance(self):
        selected = selection_record()
        text = json.dumps(selected)
        for forbidden in ('/home/', '~/', 'Downloads', '\\\\'):
            self.assertNotIn(forbidden, text)
        groups = selected['groups']
        self.assertIn('Owner-approved 2026-12-20', groups['rankArt']['approval'])
        self.assertIn('relayed by the orchestrator', groups['rankArt']['approval'])
        for group in ('perks', 'abilities'):
            self.assertIn('All is fine save for the skill itself', groups[group]['approval'])
        self.assertTrue(selected['renderedAcceptance'].startswith('Pending'))
        self.assertEqual(len({(row['selection'], row['origin']) for row in groups.values()}), 3)
        manifest = {row['resource']: row for row in self.entries}
        for name, (group, _, _) in EXPECTED.items():
            self.assertEqual({key: manifest[name][key] for key in ('selection', 'approval', 'origin')}, groups[group])
        ranks = selected['provenance']['rankArt']['masters']
        self.assertEqual(set(ranks), set(RANK_IMAGES))
        for row in selected['entries']:
            if row['group'] == 'rankArt':
                self.assertEqual(row['sourceMasterSha256'], ranks[row['rank']]['sha256'])
            self.assertRegex(row['sourceMasterSha256'], r'^[0-9a-f]{64}$')

    def test_ability_icon_check_rejects_size_mode_corner_inset_and_key_colour(self):
        check_ability_icon(png())
        for data in (png(mode='RGB'), png(corner=True), png(box=(1, 10, 30, 30)), png(fill=(255, 0, 255, 255))):
            with self.assertRaises(ValueError):
                check_ability_icon(data)

    def test_current_bindings_use_the_selected_art(self):
        selected = selection_record()
        sources = current_sources()
        validate_bindings(sources['header'], sources['skills'], sources['module'], sources['heroes'], sources['bonuses'], selected)
        header = sources['header']
        mutations = (
            dict(sources, header=header.replace('"NH_perk_permanent_shadow"', '"NH_perk_vanish"')),
            dict(sources, header=header + '{"new-horizons:bulwarkOfTheMire.domestication", "NH_perk_domestication"}'),
            dict(sources, bonuses={**sources['bonuses'], 'BEAST_ABILITY': {}}),
        )
        for changed in mutations:
            with self.assertRaises(ValueError):
                validate_bindings(changed['header'], changed['skills'], changed['module'], changed['heroes'],
                                  changed['bonuses'], selected)
        skills = copy.deepcopy(sources['skills'])
        skills['bulwarkOfTheMire']['expert']['images']['small'] = 'NH_bulwarkOfTheMire_rankart_v2_expert_small.png'
        with self.assertRaises(ValueError):
            validate_bindings(header, skills, sources['module'], sources['heroes'], sources['bonuses'], selected)
        heroes = copy.deepcopy(sources['heroes'])
        heroes['core:styg']['images']['specialtySmall'] = 'NH_bulwarkOfTheMire_rankart_v2_basic_small.png'
        with self.assertRaises(ValueError):
            validate_bindings(header, sources['skills'], sources['module'], heroes, sources['bonuses'], selected)
        bound = dict(re.findall(r'\{"(new-horizons:[^"]+)", "([^"]+)"\}', header))
        self.assertEqual({identity: bound[identity] for identity, _ in PERKS.values()},
                         {identity: stem for stem, (identity, _) in PERKS.items()})
        self.assertEqual(sources['bonuses']['BEAST_ABILITY']['graphics']['subtypeIcons'], ABILITIES)

    def test_replaced_perk_icons_are_a_finite_reversible_presentation_change(self):
        selected = selection_record()
        self.assertEqual({row['id']: (row['previousIcon44'], row['icon44']) for row in selected['perkBindings']},
                         HAZARDOUS_BEASTS_ICON_REPLACEMENTS)
        header = current_sources()['header']
        historical = header_before_icon_replacements(header)
        bound = dict(re.findall(r'\{"(new-horizons:[^"]+)", "([^"]+)"\}', historical))
        for identity, (previous, _) in HAZARDOUS_BEASTS_ICON_REPLACEMENTS.items():
            self.assertEqual(bound[identity], previous)
            self.assertIn('SPRITES/' + previous + '.json', verified_index())
        with self.assertRaises(ValueError):
            header_before_icon_replacements(historical)
        with self.assertRaises(ValueError):
            header_before_icon_replacements(header.replace('"NH_perk_natural_venom"', '"NH_perk_neutral"'))


if __name__ == '__main__':
    unittest.main()
