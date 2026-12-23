"""Test programs refuse to touch a real user profile."""
# SPDX-License-Identifier: GPL-2.0-or-later

import os
from pathlib import Path
import re
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
VARIABLE = 'NH_ISOLATED_PROFILE_ROOT'
BINARY = os.environ.get('NH_NATIVE_TEST_BINARY')
WINDOWS = os.name == 'nt'


class ProfileGuardSourceTest(unittest.TestCase):
    def test_every_ctest_entry_built_from_the_shared_main_has_a_profile(self):
        text = '\n'.join(path.read_text(encoding='utf-8') for path in
                         [ROOT / 'test/CMakeLists.txt', *sorted((ROOT / 'test').glob('*Tests.cmake'))])
        built = {match[1] for match in re.finditer(r'add_executable\((\w+)([^)]*)\)', text)
                 if re.search(r'(?<![\w/])main\.cpp', match[2])}
        registered = built & set(re.findall(r'add_test\(NAME (\w+)', text))
        listed = set(re.search(r'foreach\(profile_test IN ITEMS([^)]*)\)', text)[1].split())
        self.assertIn('nhCaravanTest', registered)
        self.assertEqual(registered, listed)

    def test_programs_with_their_own_main_check_before_they_load_the_library(self):
        for name in ('SaveParityMain.cpp', 'BattleActionExportMain.cpp'):
            text = (ROOT / 'tools/native' / name).read_text(encoding='utf-8')
            self.assertLess(text.index('profileIsolation::refusal()'), text.index('make_unique<GameLibrary>'), name)


@unittest.skipUnless(BINARY, 'NH_NATIVE_TEST_BINARY names no built test program')
class ProfileGuardBinaryTest(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory(prefix='nh-profile-guard-')
        self.addCleanup(directory.cleanup)
        self.root = Path(directory.name).resolve()
        self.home = self.root / 'home'
        self.home.mkdir()

    def run_binary(self, *arguments, **variables):
        environment = {key: value for key, value in os.environ.items()
                       if not key.startswith(('XDG_', 'NH_', 'GTEST_'))}
        environment.update(HOME=str(self.home), SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy')
        environment.update(variables)
        return subprocess.run([BINARY, *arguments], cwd=Path(BINARY).parent, env=environment,
                              capture_output=True, text=True, errors='replace', timeout=300)

    def assert_nothing_written(self):
        self.assertEqual(sorted(path for path in self.root.rglob('*') if path != self.home), [])

    def assert_refused(self, result):
        self.assertEqual(result.returncode, 2, result.stdout[-500:] + result.stderr[-500:])
        self.assertIn(VARIABLE, result.stderr)
        self.assertNotIn('[ RUN', result.stdout)

    def test_a_plain_run_is_refused_and_writes_nothing(self):
        for arguments in ((), ('--gtest_filter=HeroOrderLifetimeRule.*',), ('--unknown',)):
            with self.subTest(arguments=arguments):
                self.assert_refused(self.run_binary(*arguments))
                self.assert_nothing_written()

    def test_unusable_roots_are_refused(self):
        for value in ('', 'relative', str(self.root / 'missing'), str(Path(self.root.anchor))):
            with self.subTest(value=value):
                self.assert_refused(self.run_binary(**{VARIABLE: value}))
                self.assert_nothing_written()

    @unittest.skipIf(WINDOWS, 'Windows has no XDG directories')
    def test_directories_that_lead_outside_the_root_are_refused(self):
        profile = self.root / 'profile'
        (profile / '.config').mkdir(parents=True)
        outside = self.root / 'outside'
        outside.mkdir()
        self.assert_refused(self.run_binary(**{VARIABLE: str(profile), 'XDG_CONFIG_HOME': str(outside)}))
        (profile / '.config' / 'vcmi').symlink_to(outside)
        self.assert_refused(self.run_binary(**{VARIABLE: str(profile)}))
        self.assertEqual(list(outside.iterdir()), [])
        self.assertEqual(list(self.home.iterdir()), [])

    def test_information_requests_need_no_profile_and_write_nothing(self):
        for argument in ('--version', '--help', '--gtest_list_tests'):
            with self.subTest(argument=argument):
                result = self.run_binary(argument)
                self.assertEqual(result.returncode, 0, result.stderr[-500:])
                self.assertTrue(result.stdout.strip())
                self.assertNotIn('[ RUN', result.stdout)
                self.assert_nothing_written()

    def test_an_isolated_run_writes_only_below_its_root(self):
        profile = self.root / 'profile'
        profile.mkdir()
        result = self.run_binary('--gtest_filter=HeroOrderLifetimeRule.*', **{VARIABLE: str(profile)})
        self.assertEqual(result.returncode, 0, result.stdout[-500:] + result.stderr[-500:])
        self.assertIn('[  PASSED  ] 1 test', result.stdout)
        self.assertTrue(any(profile.iterdir()))
        self.assertEqual(list(self.home.iterdir()), [])


if __name__ == '__main__':
    unittest.main()
