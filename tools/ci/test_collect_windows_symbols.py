"""Regression checks for the Windows crash-symbol artifact."""
# SPDX-License-Identifier: GPL-2.0-or-later

import json
import sys
import tempfile
import unittest
from pathlib import Path, PurePath
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent))
import collect_windows_symbols


class CollectWindowsSymbolsTest(unittest.TestCase):
    MODULES = ['AI/HorizonsAI.dll', 'VCMI_lib.dll', 'bootstrap/Setup.exe', 'bootstrap/new-horizons.exe', 'new-horizons.exe']

    def module(self, name, pdb=None):
        """A stand-in module; with `pdb`, one that names its symbol file as a linker does."""
        data = b'MZ module ' + name.encode()
        if pdb is not None:
            data += b'RSDS' + bytes(range(16)) + (3).to_bytes(4, 'little') + str(pdb).encode() + b'\0tail'
        (self.install / name).write_bytes(data)

    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.root = Path(self.temporary.name).resolve() / 'build'
        self.install = self.root / 'install'
        (self.root / 'bin').mkdir(parents=True)
        (self.install / 'AI').mkdir(parents=True)
        (self.install / 'bootstrap').mkdir()
        for name in ('bin/new-horizons.pdb', 'bin/VCMI_lib.pdb', 'bin/AI/HorizonsAI.pdb', 'bin/nhSomeTest.pdb',
                     'bootstrap/new-horizons.pdb', 'bootstrap/Setup.pdb'):
            path = self.root / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(b'symbols ' + name.encode())
        # The portable entry point has the client's file name; each names its own PDB.
        self.module('bootstrap/new-horizons.exe', self.root / 'bootstrap' / 'new-horizons.pdb')
        self.module('bootstrap/Setup.exe', self.root / 'bootstrap' / 'Setup.pdb')
        self.module('new-horizons.exe', self.root / 'bin' / 'new-horizons.pdb')
        self.module('VCMI_lib.dll', self.root / 'bin' / 'VCMI_lib.pdb')
        self.module('AI/HorizonsAI.dll', Path('C:/elsewhere/HorizonsAI.pdb'))
        self.module('SDL3.dll')
        # A copy inside the installed tree must never be taken for the linker's output.
        (self.install / 'SDL3.pdb').write_bytes(b'installed copy')

    def tearDown(self):
        self.temporary.cleanup()

    def test_collects_symbols_of_shipped_modules_only(self):
        output = self.root / 'symbols'
        manifest = collect_windows_symbols.collect(self.root, self.install, output, 'abc123')
        self.assertEqual(sorted(path.name for path in output.iterdir()),
                         ['HorizonsAI.pdb', 'SYMBOLS.json', 'Setup.pdb', 'VCMI_lib.pdb',
                          'bootstrap-new-horizons.pdb', 'new-horizons.pdb'])
        self.assertEqual(manifest, json.loads((output / 'SYMBOLS.json').read_text(encoding='utf-8')))
        self.assertEqual(manifest['sourceRevision'], 'abc123')
        self.assertEqual([entry['module'] for entry in manifest['modules']], self.MODULES)
        self.assertEqual(manifest['modulesWithoutSymbols'], ['SDL3.dll'])
        self.assertTrue(all(len(entry['moduleSha256']) == 64 for entry in manifest['modules']))
        self.assertEqual(manifest['modules'][-1]['symbolIdentity'], '000102030405060708090A0B0C0D0E0F3')
        self.assertEqual((output / 'new-horizons.pdb').read_bytes(), b'symbols bin/new-horizons.pdb')
        self.assertEqual((output / 'bootstrap-new-horizons.pdb').read_bytes(), b'symbols bootstrap/new-horizons.pdb')
        entry = next(entry for entry in manifest['modules'] if entry['module'] == 'bootstrap/new-horizons.exe')
        self.assertEqual((entry['symbols'], entry['linkedAs']), ('bootstrap-new-horizons.pdb', 'new-horizons.pdb'))

    def test_manifest_order_does_not_depend_on_how_the_platform_compares_paths(self):
        # Windows compares paths without regard to case; other platforms do not.
        orders = {'windows': lambda path, other: str(path).lower() < str(other).lower(),
                  'posix': lambda path, other: str(path) < str(other)}
        for name, less in orders.items():
            with self.subTest(order=name), mock.patch.object(PurePath, '__lt__', less):
                manifest = collect_windows_symbols.collect(self.root, self.install, self.root.parent / name, 'abc123')
                self.assertEqual([entry['module'] for entry in manifest['modules']], self.MODULES)

    def test_module_names_its_own_symbols_among_same_named_files(self):
        self.module('new-horizons.exe', self.root / 'bootstrap' / 'new-horizons.pdb')
        output = self.root / 'symbols'
        collect_windows_symbols.collect(self.root, self.install, output, 'abc123')
        self.assertEqual((output / 'new-horizons.pdb').read_bytes(), b'symbols bootstrap/new-horizons.pdb')
        # The installed tree is read, never changed.
        self.assertEqual(sorted(path.name for path in self.install.iterdir()),
                         ['AI', 'SDL3.dll', 'SDL3.pdb', 'VCMI_lib.dll', 'bootstrap', 'new-horizons.exe'])

    def test_missing_client_symbols_fail(self):
        (self.root / 'bin' / 'new-horizons.pdb').unlink()
        (self.root / 'bootstrap' / 'new-horizons.pdb').unlink()
        with self.assertRaisesRegex(RuntimeError, 'new-horizons.exe'):
            collect_windows_symbols.collect(self.root, self.install, self.root / 'symbols', 'abc123')
        self.assertEqual(collect_windows_symbols.main(['--build-root', str(self.root), '--install-dir', str(self.install),
                                                       '--output-dir', str(self.root / 'again'), '--source-revision', 'x']), 1)

    def test_entry_point_does_not_stand_in_for_the_client(self):
        (self.install / 'new-horizons.exe').unlink()
        with self.assertRaisesRegex(RuntimeError, 'new-horizons.exe'):
            collect_windows_symbols.collect(self.root, self.install, self.root / 'symbols', 'abc123')

    def test_refuses_to_mix_with_existing_output(self):
        output = self.root / 'symbols'
        output.mkdir()
        (output / 'old.pdb').write_bytes(b'old')
        with self.assertRaisesRegex(RuntimeError, 'new or empty'):
            collect_windows_symbols.collect(self.root, self.install, output, 'abc123')


if __name__ == '__main__':
    unittest.main()
