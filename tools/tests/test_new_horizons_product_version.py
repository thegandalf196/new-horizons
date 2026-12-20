#!/usr/bin/env python3
"""Offline checks for the authoritative New Horizons product version and menu label."""
import importlib.util
import json
from pathlib import Path
from types import SimpleNamespace
import unittest


ROOT = Path(__file__).resolve().parents[2]
GENERATOR_PATH = ROOT / 'tools' / 'update-new-horizons-module.py'

spec = importlib.util.spec_from_file_location('new_horizons_module_generator', GENERATOR_PATH)
generator = importlib.util.module_from_spec(spec)
spec.loader.exec_module(generator)


class ProductVersionTests(unittest.TestCase):
    def test_live_module_and_generator_share_the_root_version(self):
        version_config = json.loads((ROOT / 'config' / 'newHorizonsVersion.json').read_text(encoding='utf-8'))
        self.assertRegex(version_config['version'], r'^\d+\.\d+\.\d+(-(beta|rc)\.[1-9]\d*)?$')
        self.assertEqual(generator.load_product_version(ROOT), version_config['version'])
        module_version = version_config['version'].split('-', 1)[0]
        self.assertEqual(generator.resolve_module_version(version_config['version']), module_version)

        live_module = json.loads((ROOT / 'Mods' / 'new-horizons' / 'mod.json').read_text(encoding='utf-8'))
        self.assertEqual(live_module['version'], module_version)

    def test_prerelease_product_versions_keep_a_numeric_module_version(self):
        # VCMI mod versions are X.Y.Z, so mod.json keeps a prerelease's MAJOR.MINOR.PATCH.
        for product, module in (('0.94.0-beta.1', '0.94.0'), ('0.94.0-rc.2', '0.94.0'), ('0.94.0', '0.94.0'),
                                ('0.94.0-beta.10', '0.94.0')):
            self.assertEqual(generator.resolve_module_version(product), module)
        for invalid in ('0.94.0-alpha.1', '0.94.0-beta.0', '0.94', '0.94.0-rc', 'v0.94.0'):
            with self.subTest(version=invalid), self.assertRaises(ValueError):
                generator.module_version_of(invalid)

    def test_historical_diagnostic_module_versions_remain_isolated(self):
        product_version = generator.load_product_version(ROOT)
        cases = (
            ('hero-preview', 'hero_preview_output', '0.3.0'),
            ('capability-preview', 'capability_preview_output', '0.4.0'),
            ('mastery-preview', 'mastery_preview_output', '0.5.0'),
        )
        for kind, selected_option, diagnostic_version in cases:
            with self.subTest(kind=kind):
                options = {
                    'hero_preview_output': None,
                    'capability_preview_output': None,
                    'capability_only_control_output': None,
                    'mastery_preview_output': None,
                }
                options[selected_option] = object()
                args = SimpleNamespace(**options)
                self.assertEqual(generator.get_diagnostic_kind(args), kind)
                self.assertEqual(generator.resolve_module_version(product_version, kind), diagnostic_version)

        self.assertEqual(generator.get_diagnostic_kind(SimpleNamespace(
            hero_preview_output=None,
            capability_preview_output=None,
            capability_only_control_output=object(),
            mastery_preview_output=None,
        )), 'capability-preview')


if __name__ == '__main__':
    unittest.main()
