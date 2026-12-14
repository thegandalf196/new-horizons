"""Quartermaster, Supply and Ballista perk artwork: exact wave, provenance, derived states, pixels and bindings."""
import copy
import json
import unittest
from tools.tests.nhart_quartermaster_art import (EXPECTED, PERKS, RANK_IMAGES, ROOT, SUPPLY, bindings_present, quartermaster_wave,
                                      selection_record, validate_bindings, validate_quartermaster_art)
from tools.tests.nhart_test_resources import later_art_waves, read_resource, verified_index


def load_consumers():
    header = (ROOT / 'client/windows/NewHorizonsPerkIcons.h').read_text()
    # Beta 19 reworked Quartermaster's Forager/Triage into Ordnance Supplies/Recovery Teams
    # with their own approved icons; reverse only those two rebindings for the 2026-11-30 check.
    for current, historical in (
        ('{"new-horizons:quartermaster.forager", "NH_perk_ordnance_supplies"}',
         '{"new-horizons:quartermaster.forager", "NH_perk_forager"}'),
        ('{"new-horizons:quartermaster.triage", "NH_perk_recovery_teams"}',
         '{"new-horizons:quartermaster.triage", "NH_perk_triage"}'),
    ):
        header = header.replace(current, historical, 1)
    skills = json.loads((ROOT / 'config/newHorizonsSkills.json').read_text())
    module = json.loads((ROOT / 'Mods/new-horizons/mod.json').read_text())['skills']
    layout = (ROOT / 'client/windows/CHeroWindowLayout.cpp').read_text()
    return header, skills, module, layout


class QuartermasterArtTest(unittest.TestCase):
    def setUp(self):
        self.wave = quartermaster_wave(later_art_waves())
        self.entries = list(verified_index().values())

    def test_exact_selected_native_resources(self):
        validate_quartermaster_art(self.wave, self.entries, read_resource)
        self.assertEqual((self.wave['baselineCount'], self.wave['entryCount']), (6808, 6904))
        self.assertEqual(sorted(self.wave['resources']), sorted(EXPECTED))
        self.assertNotIn('SPRITES/' + SUPPLY + '.png', EXPECTED)  # mirrors Siege: no bare 44 px native
        self.assertNotIn('SPRITES/NH_perk_quartermaster.png', EXPECTED)  # Ready Reserves keeps its icon

    def test_incomplete_wave_or_changed_pixels_are_rejected(self):
        for field in ('resources', 'baselineEntriesSha256', 'newArchiveSha256'):
            changed = copy.deepcopy(self.wave); changed[field] = []
            with self.subTest(field=field), self.assertRaises(ValueError):
                quartermaster_wave([changed])
        for waves in ([], [self.wave, self.wave]):
            with self.assertRaises(ValueError):
                quartermaster_wave(waves)
        with self.assertRaises(ValueError):
            validate_quartermaster_art(self.wave, self.entries, lambda _: b'changed')
        for swapped in ({'SPRITES/NH_perk_triage_pressed.png': read_resource('SPRITES/NH_perk_triage_highlighted.png')},
                        {'SPRITES/NH_capability_supply_disabled.png': read_resource('SPRITES/NH_capability_supply_normal.png')}):
            with self.assertRaises(ValueError):
                validate_quartermaster_art(self.wave, self.entries, lambda name: swapped.get(name) or read_resource(name))

    def test_record_keeps_relative_private_provenance(self):
        selected = selection_record()
        text = json.dumps(selected)
        self.assertNotIn('/home/', text)
        self.assertNotIn('~/', text)
        self.assertEqual({row['icon'] for row in selected['provenance']['icons']['perks']}, set(PERKS))
        ranks = selected['provenance']['rankArt']['ranks']
        self.assertEqual(set(ranks), set(RANK_IMAGES))
        for rank, row in ranks.items():
            last = row['lineage'][-1]['sha256']
            self.assertTrue(all(entry['sourceMasterSha256'] == last for entry in selected['entries']
                                if entry.get('rank') == rank))

    @unittest.skipUnless(bindings_present(*load_consumers()[:2]), 'new-horizons:quartermaster is not bound yet')
    def test_rank_perk_and_supply_icons_are_bound(self):
        header, skills, module, layout = load_consumers()
        selected = selection_record()
        validate_bindings(header, skills, module, layout, selected)
        for stem in PERKS:
            with self.subTest(icon=stem), self.assertRaises(ValueError):
                validate_bindings(header.replace(stem + '"}', 'NH_perk_neutral"}', 1), skills, module, layout, selected)
        with self.assertRaises(ValueError):
            validate_bindings(header, skills, module, layout.replace(SUPPLY + '_32', 'NH_neutral'), selected)

    def test_binding_check_rejects_missing_consumers(self):
        selected = selection_record()
        with self.assertRaises(ValueError):
            validate_bindings('', {}, {}, '', selected)
        bound = {'quartermaster': {rank: {'images': images} for rank, images in RANK_IMAGES.items()}}
        rows = ''.join('{"%s", "%s"},\n' % (identity, stem) for stem, perks in PERKS.items() for identity, _ in perks)
        layout = 'capabilityCell(SUPPLY, "%s_32", "Supply");' % SUPPLY
        validate_bindings(rows, bound, bound, layout, selected)
        with self.assertRaises(ValueError):
            validate_bindings(rows + rows, bound, bound, layout, selected)
        with self.assertRaises(ValueError):
            validate_bindings(rows, bound, bound, '', selected)
        changed = copy.deepcopy(bound); changed['quartermaster']['expert']['images']['small'] = 'NH_neutral.png'
        with self.assertRaises(ValueError):
            validate_bindings(rows, changed, bound, layout, selected)
        self.assertTrue(bindings_present(rows, {}))
        self.assertTrue(bindings_present('', bound))
        self.assertFalse(bindings_present('{"new-horizons:warMachines.quartermaster", "NH_perk_quartermaster"}', {}))


if __name__ == '__main__':
    unittest.main()
