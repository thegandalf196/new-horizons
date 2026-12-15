"""Current consumers remain explicit while approved historical bytes stay pinned."""
import copy
from pathlib import Path
import sys
import unittest
from unittest import mock

from tools.tests.nhart_source_transitions import source_records, historical_source, read_historical_source
from tools.tests.nhart_sorcery_config_transition import CONFIG, before_sorcery, transition_record

ROOT = Path(__file__).resolve().parents[2]


class ArtSourceTransitionTest(unittest.TestCase):


    def test_transition_records_cannot_silently_change(self):
        with mock.patch.object(Path, 'read_bytes', return_value=b'{"unreviewed":true}'):
            with self.assertRaises(ValueError):
                source_records()
            with self.assertRaises(ValueError):
                transition_record()


class SorceryArtConfigTransitionTest(unittest.TestCase):
    def setUp(self):
        sys.path.insert(0, str(ROOT / 'tools'))
        from import_new_horizons_spell_art import parse_jsonc
        self.config = parse_jsonc((ROOT / CONFIG).read_text())

    def test_restores_only_recorded_history_and_preserves_selected_status_graphics(self):
        original = copy.deepcopy(self.config)
        old = before_sorcery(self.config)
        self.assertNotIn('arcaneBreach', self.config)
        self.assertIn('arcaneBreach', old)
        self.assertNotIn('forceLance', old)
        for row in transition_record()['changes']:
            if 'before' in row:
                self.assertEqual(old[row['key']], row['before'])
        self.assertEqual(self.config, original)
        self.assertEqual(before_sorcery(old), old)

    def test_unrecorded_spell_removal_value_or_graphics_role_is_rejected(self):
        for mutation in ('unknown', 'removed', 'cost', 'role', 'retired'):
            changed = copy.deepcopy(self.config)
            if mutation == 'unknown':
                changed['unknownSpell'] = {}
            elif mutation == 'removed':
                del changed['forceLance']
            elif mutation == 'cost':
                changed['focusMagic']['levels']['basic']['cost'] += 1
            elif mutation == 'role':
                changed['lucidity']['graphics']['unknownRole'] = 'unknown.png'
            else:
                changed['arcaneBreach'] = before_sorcery(self.config)['arcaneBreach']
            with self.subTest(mutation=mutation), self.assertRaises(ValueError):
                before_sorcery(changed)
