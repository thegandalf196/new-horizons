"""Regression checks for the Windows crash-symbol release asset."""
# SPDX-License-Identifier: GPL-2.0-or-later

import hashlib
import json
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'ci'))
import collect_windows_symbols
import package_windows_symbols as symbols

REVISION = 'ac05244ead3f' + '0' * 28


class PackageWindowsSymbolsTest(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.root = Path(self.temporary.name)
        self.artifact = self.root / 'artifact'
        self.artifact.mkdir()
        self.modules = {'new-horizons.exe': b'MZ client', 'VCMI_lib.dll': b'MZ library'}
        self.write({'new-horizons.pdb': b'pdb D:\\a\\new-horizons\\new-horizons\\client\\main.cpp',
                    'VCMI_lib.pdb': b'pdb C:\\Users\\runneradmin\\.conan2\\p\\boost\\include\\x.hpp'})
        self.player = self.root / 'New-Horizons-Windows-x64-ac05244ead3f.zip'
        with zipfile.ZipFile(self.player, 'w') as archive:
            for name, data in self.modules.items():
                archive.writestr('New-Horizons-Windows-x64-ac05244ead3f/' + name, data)

    def tearDown(self):
        self.temporary.cleanup()

    def write(self, files):
        records = []
        for (pdb, data), (module, binary) in zip(files.items(), self.modules.items()):
            (self.artifact / pdb).write_bytes(data)
            records.append({'module': module, 'moduleSha256': hashlib.sha256(binary).hexdigest(), 'symbols': pdb,
                            'symbolsSha256': hashlib.sha256(data).hexdigest()})
        (self.artifact / 'SYMBOLS.json').write_text(json.dumps({'format': 1, 'sourceRevision': REVISION, 'modules': records}))

    def test_asset_is_separate_complete_and_reproducible(self):
        target, service = symbols.package(self.artifact, self.root / 'out', self.player)
        self.assertEqual(target.name, 'New-Horizons-Windows-x64-ac05244ead3f-symbols.zip')
        self.assertIsNone(symbols.PLAYER_ARCHIVE.match(target.name))
        self.assertEqual(service, 1)
        with zipfile.ZipFile(target) as archive:
            self.assertEqual(sorted(archive.namelist()), [target.name[:-4] + '/' + name
                                                          for name in ('SYMBOLS.json', 'VCMI_lib.pdb', 'new-horizons.pdb')])
        again, _ = symbols.package(self.artifact, self.root / 'again', self.player)
        self.assertEqual(target.read_bytes(), again.read_bytes())
        with self.assertRaisesRegex(RuntimeError, 'already exists'):
            symbols.package(self.artifact, self.root / 'out', self.player)

    def test_collected_symbols_match_the_player_archive_layout(self):
        # The archive starts from the portable entry points and keeps the game under runtime/.
        build, install = self.root / 'build', self.root / 'build/install'
        shipped = {'new-horizons.exe': 'runtime/new-horizons.exe', 'VCMI_lib.dll': 'runtime/VCMI_lib.dll',
                   'bootstrap/new-horizons.exe': 'new-horizons.exe', 'bootstrap/Setup.exe': 'Setup.exe'}
        with zipfile.ZipFile(self.player, 'w') as archive:
            for installed, packed in shipped.items():
                folder = build / ('bootstrap' if installed.startswith('bootstrap/') else 'bin')
                pdb = (folder / Path(installed).name).with_suffix('.pdb').resolve()
                binary = install / installed
                for path, data in ((pdb, b'pdb ' + installed.encode()),
                                   (binary, b'MZ ' + installed.encode() + b'RSDS' + bytes(20) + str(pdb).encode() + b'\0')):
                    path.parent.mkdir(parents=True, exist_ok=True)
                    path.write_bytes(data)
                archive.write(binary, 'New-Horizons-Windows-x64-ac05244ead3f/' + packed)
        collected = self.root / 'collected'
        collect_windows_symbols.collect(build, install, collected, REVISION)
        target, _ = symbols.package(collected, self.root / 'out', self.player)
        with zipfile.ZipFile(target) as archive:
            self.assertEqual({Path(name).name for name in archive.namelist()},
                             {'SYMBOLS.json', 'Setup.pdb', 'VCMI_lib.pdb', 'bootstrap-new-horizons.pdb', 'new-horizons.pdb'})

    def test_personal_profile_paths_are_refused_in_either_encoding(self):
        for text in ('C:\\Users\\alice\\src\\x.cpp', '/home/alice/src/x.cpp', '/c/Users/alice/x'):
            for data in (text.encode(), text.encode('utf-16-le'), b'\0' + text.encode('utf-16-le')):
                self.write({'new-horizons.pdb': b'pdb ' + data + b'\0', 'VCMI_lib.pdb': b'pdb'})
                with self.assertRaisesRegex(RuntimeError, 'personal home or profile') as raised:
                    symbols.package(self.artifact, self.root / 'out', self.player)
                self.assertNotIn('alice', str(raised.exception))
        self.assertFalse((self.root / 'out').exists() and any((self.root / 'out').iterdir()))

    def test_short_name_of_the_build_account_is_not_personal(self):
        # The linker records its temporary files under the 8.3 name of the profile folder.
        temporary = 'C:\\Users\\{}\\AppData\\Local\\Temp\\lnk{{0}}.tmp'
        path = self.root / 'short.pdb'
        path.write_bytes(temporary.format('RUNNER~1').encode())
        self.assertEqual(symbols.personal_paths(path), (0, 1))
        path.write_bytes(temporary.format('ALICE~1').encode())
        self.assertEqual(symbols.personal_paths(path), (1, 0))

    def test_path_across_a_read_boundary_is_found(self):
        path = self.root / 'large.pdb'
        with open(path, 'wb') as stream:
            stream.write(b'x' * (symbols.CHUNK - 9) + b'C:\\Users\\alice\\src\\x.cpp' + b'y' * 64)
        self.assertEqual(symbols.personal_paths(path), (1, 0))

    def test_changed_extra_or_foreign_content_is_refused(self):
        (self.artifact / 'extra.txt').write_text('x')
        with self.assertRaisesRegex(RuntimeError, 'other files'):
            symbols.package(self.artifact, self.root / 'out', self.player)
        (self.artifact / 'extra.txt').unlink()
        (self.artifact / 'VCMI_lib.pdb').write_bytes(b'changed')
        with self.assertRaisesRegex(RuntimeError, 'Changed symbol file'):
            symbols.package(self.artifact, self.root / 'out', self.player)
        self.write({'new-horizons.pdb': b'pdb', 'VCMI_lib.pdb': b'pdb2'})
        with zipfile.ZipFile(self.player, 'w') as archive:
            archive.writestr('New-Horizons-Windows-x64-ac05244ead3f/new-horizons.exe', b'MZ another build')
        with self.assertRaisesRegex(RuntimeError, 'ships a different'):
            symbols.package(self.artifact, self.root / 'out', self.player)
        other = self.root / 'New-Horizons-Windows-x64-000000000000.zip'
        self.player.rename(other)
        with self.assertRaisesRegex(RuntimeError, 'not the build'):
            symbols.package(self.artifact, self.root / 'out', other)
        self.assertEqual(symbols.main(['--symbols-dir', str(self.root / 'none'), '--output-dir', str(self.root / 'out')]), 1)


if __name__ == '__main__':
    unittest.main()
