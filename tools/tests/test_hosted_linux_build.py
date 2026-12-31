#!/usr/bin/env python3
"""Hosted Linux builds: packing, download checks and the workflow's contract."""
import io
import json
import os
from pathlib import Path
import sys
import tarfile
import tempfile
import unittest
from unittest import mock
import zipfile

import yaml

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools/ci'))
import fetch_hosted_linux_build as fetch
import pack_hosted_linux_build as pack
import windows_test_cache

COMMIT = 'a' * 40
OTHER = 'b' * 40


def fake_build(root):
    """A build tree whose config and Mods are links, as CMake makes them."""
    build, sdl3, source = root / 'build', root / 'sdl3', root / 'source'
    for directory in (build / 'bin/test/testdata', sdl3, source / 'config', source / 'Mods/new-horizons'):
        directory.mkdir(parents=True)
    for name in (*pack.PROGRAMS, pack.CLIENT_FEATURES):
        (build / 'bin' / name).write_bytes(b'program ' + name.encode() + b' ' + COMMIT.encode())
        (build / 'bin' / name).chmod(0o755 if name in pack.PROGRAMS else 0o644)
    for name in pack.SDL3_LIBRARIES:
        (sdl3 / name).write_bytes(name.encode())
    (build / 'bin/test/testdata/mod.json').write_text('{}')
    (source / 'config/filesystem.json').write_text('{}')
    (source / 'Mods/new-horizons/art.nhart').write_bytes(b'art' * 1000)
    os.link(source / 'Mods/new-horizons/art.nhart', source / 'Mods/new-horizons/linked.nhart')
    for name in ('config', 'Mods'):
        (build / 'bin' / name).symlink_to(source / name)
    return build, sdl3


def make_manifest(files, commit=COMMIT):
    return {'format': pack.FORMAT, 'commit': commit, 'files': {
        name: {'sha256': pack.digest(path), 'bytes': path.stat().st_size, 'executable': os.access(path, os.X_OK)}
        for name, path in files.items()}}


@unittest.skipIf(os.name == 'nt', 'Linux builds are packed and fetched on Linux')
class HostedLinuxBuildTest(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)

    def package(self, commit=COMMIT, change=None):
        """The artifact as GitHub serves it: a zip around the archive."""
        build, sdl3 = fake_build(self.root)
        files = pack.payload(build, sdl3)
        manifest = make_manifest(files, commit)
        if change:
            change(manifest, files)
        archive = pack.write_archive(self.root, manifest, files)
        package = self.root / 'artifact.zip'
        with zipfile.ZipFile(package, 'x') as outer:
            outer.write(archive, pack.archive_name(COMMIT))
        return package, manifest

    def unpack(self, package):
        target = self.root / 'unpacked'
        target.mkdir()
        return fetch.unpack(package, COMMIT, target), target

    def test_round_trip_gives_whole_independent_files(self):
        package, manifest = self.package()
        self.assertEqual(self.unpack(package)[0], manifest)
        target = self.root / 'unpacked/bin'
        for name in ('art.nhart', 'linked.nhart'):
            path = target / 'Mods/new-horizons' / name
            self.assertEqual(path.read_bytes(), b'art' * 1000)
            self.assertEqual(path.stat().st_nlink, 1)
        self.assertFalse((target / 'config').is_symlink())
        self.assertTrue(os.access(target / 'new-horizons', os.X_OK))
        self.assertFalse(os.access(target / 'config/filesystem.json', os.X_OK))
        self.assertTrue(set(pack.SDL3_LIBRARIES) <= {path.name for path in target.iterdir()})
        fetch.verify_directory(self.root / 'unpacked', COMMIT)

    def test_incomplete_build_is_not_packed(self):
        build, sdl3 = fake_build(self.root)
        (build / 'bin/vcmitest').unlink()
        with self.assertRaisesRegex(RuntimeError, 'incomplete: bin/vcmitest'):
            pack.payload(build, sdl3)

    def test_wrong_commit_is_refused(self):
        package, _ = self.package(commit=OTHER)
        with self.assertRaisesRegex(RuntimeError, 'built from ' + OTHER):
            self.unpack(package)

    def test_damaged_missing_and_unlisted_files_are_refused(self):
        def damaged(manifest, files):
            manifest['files']['bin/libvcmi.so']['sha256'] = '0' * 64

        def missing(manifest, files):
            manifest['files']['bin/extra'] = {'sha256': '0' * 64, 'bytes': 0, 'executable': False}

        for change, message in ((damaged, 'Damaged file: bin/libvcmi.so'), (missing, 'lacks files')):
            with self.subTest(message=message), tempfile.TemporaryDirectory() as directory:
                self.root = Path(directory)
                package, _ = self.package(change=change)
                with self.assertRaisesRegex(RuntimeError, message):
                    self.unpack(package)

    def test_archive_members_outside_bin_or_not_regular_are_refused(self):
        for name, kind in (('../escape', tarfile.REGTYPE), ('/bin/escape', tarfile.REGTYPE),
                           ('bin/link', tarfile.SYMTYPE), ('bin/hard', tarfile.LNKTYPE), ('other', tarfile.REGTYPE)):
            with self.subTest(name=name), tempfile.TemporaryDirectory() as directory:
                root = Path(directory)
                data = json.dumps({'format': pack.FORMAT, 'commit': COMMIT, 'files': {
                    name: {'sha256': '0' * 64, 'bytes': 0, 'executable': False}}}).encode()
                with tarfile.open(root / 'archive', 'w:gz') as tar:
                    info = tarfile.TarInfo(pack.MANIFEST)
                    info.size = len(data)
                    tar.addfile(info, io.BytesIO(data))
                    member = tarfile.TarInfo(name)
                    member.type, member.linkname = kind, 'bin/target'
                    tar.addfile(member)
                with zipfile.ZipFile(root / 'zip', 'x') as outer:
                    outer.write(root / 'archive', pack.archive_name(COMMIT))
                (root / 'out').mkdir()
                with self.assertRaisesRegex(RuntimeError, 'Unexpected archive member'):
                    fetch.unpack(root / 'zip', COMMIT, root / 'out')
                self.assertEqual([path.name for path in (root / 'out').iterdir()], [pack.MANIFEST])

    def test_later_change_to_a_fetched_build_is_noticed(self):
        package, _ = self.package()
        _, target = self.unpack(package)
        (target / 'bin/config/filesystem.json').write_text('[]')
        with self.assertRaisesRegex(RuntimeError, 'has changed'):
            fetch.verify_directory(target, COMMIT)
        (target / 'bin/config/added.json').write_text('{}')
        with self.assertRaisesRegex(RuntimeError, 'missing or added'):
            fetch.verify_directory(target, COMMIT)

    def test_only_a_successful_run_of_this_commit_and_repository_counts(self):
        def run(number, conclusion, sha=COMMIT, repository=fetch.REPOSITORY):
            return {'id': number, 'conclusion': conclusion, 'status': 'completed', 'head_sha': sha,
                    'created_at': f'2026-01-0{number}', 'head_repository': {'full_name': repository}}
        runs = [run(1, 'success'), run(2, 'success'), run(3, 'failure'), run(4, 'success', OTHER),
                run(5, 'success', repository='someone/fork')]
        with mock.patch.object(fetch, 'gh_json', return_value={'workflow_runs': runs}):
            self.assertEqual(fetch.successful_run(fetch.REPOSITORY, COMMIT)['id'], 2)
        with mock.patch.object(fetch, 'gh_json', return_value={'workflow_runs': runs[2:]}), \
                self.assertRaisesRegex(RuntimeError, r'No successful hosted build .*\(3 failure\)'):
            fetch.successful_run(fetch.REPOSITORY, COMMIT)

    def test_branch_names_resolve_and_odd_ones_are_refused(self):
        with mock.patch.object(fetch, 'gh_json', return_value={'sha': COMMIT}) as request:
            self.assertEqual(fetch.resolve_commit('o/r', 'ci/my-change'), COMMIT)
            request.assert_called_once_with('repos/o/r/commits/ci/my-change')
            self.assertEqual(fetch.resolve_commit('o/r', OTHER), OTHER)
            for name in ('../x', '-x', 'a b', 'a?b'):
                with self.assertRaises(RuntimeError):
                    fetch.resolve_commit('o/r', name)

    def test_output_inside_a_checkout_is_refused(self):
        (self.root / 'checkout/.git').mkdir(parents=True)
        with self.assertRaisesRegex(RuntimeError, 'inside the checkout'):
            fetch.outside_checkouts(self.root / 'checkout/builds')
        self.assertEqual(fetch.outside_checkouts(self.root / 'builds'), self.root / 'builds')

    def test_unresolved_libraries_are_named(self):
        result = mock.Mock(returncode=0, stderr='', stdout='libc.so.6 => /lib/libc.so.6\nlibtbb.so.12 => not found\n')
        with mock.patch.object(fetch.subprocess, 'run', return_value=result), \
                self.assertRaisesRegex(RuntimeError, 'new-horizons: libtbb.so.12 => not found'):
            fetch.require_libraries(self.root)

    def test_fetch_leaves_a_complete_directory_or_none(self):
        package, _ = self.package()
        output = self.root / 'builds'

        def download(repository, artifact, target):
            target.write_bytes(package.read_bytes())

        def freeze(binaries, store):
            (store / 'snapshot-c').mkdir(mode=0o555)
            return 'c' * 64

        with mock.patch.multiple(fetch, successful_run=mock.Mock(return_value={'id': 1}),
                                 build_artifact=mock.Mock(return_value={'id': 2}), download=download,
                                 require_libraries=mock.DEFAULT, freeze=freeze) as patched:
            patched['require_libraries'].side_effect = RuntimeError('cannot load')
            with self.assertRaisesRegex(RuntimeError, 'cannot load'):
                fetch.fetch('o/r', COMMIT, output)
            self.assertEqual(list(output.iterdir()), [])
            patched['require_libraries'].side_effect = None
            directory = fetch.fetch('o/r', COMMIT, output)
            self.assertEqual(directory, output / COMMIT)
            self.assertEqual((directory / 'candidate').read_text(), 'c' * 64 + ' ' + COMMIT + '\n')
            self.assertFalse((directory / 'artifact.zip').exists())
            # A second call checks the same directory instead of downloading.
            fetch.successful_run.reset_mock()
            self.assertEqual(fetch.fetch('o/r', COMMIT, output), directory)
            fetch.successful_run.assert_not_called()


class LinuxBuildWorkflowTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.source = (ROOT / '.github/workflows/new-horizons-linux-build.yml').read_text()
        cls.workflow = yaml.safe_load(cls.source)
        cls.job = cls.workflow['jobs']['build']

    def test_standard_runner_pinned_inputs_and_least_permissions(self):
        self.assertEqual(self.job['runs-on'], 'ubuntu-24.04')
        self.assertRegex(self.job['container']['image'], r'^ubuntu@sha256:[0-9a-f]{64}$')
        self.assertEqual(self.workflow['permissions'], {'contents': 'read', 'actions': 'read'})
        self.assertNotIn('secrets.', self.source)
        actions = [step['uses'] for step in self.job['steps'] if 'uses' in step]
        self.assertTrue(actions)
        for action in actions:
            self.assertRegex(action, r'^actions/[a-z-]+@[0-9a-f]{40}$')

    def test_runs_for_beta_and_check_branches_only(self):
        # YAML reads the key "on" as true.
        self.assertEqual(self.workflow[True], {'workflow_dispatch': None, 'push': {'branches': ['beta', 'ci/**']}})

    def test_container_steps_avoid_host_path_expressions(self):
        code = '\n'.join(line for line in self.source.splitlines() if not line.lstrip().startswith('#'))
        self.assertNotRegex(code, r'\$\{\{\s*(runner\.temp|github\.workspace)')


class CompilerCacheChoiceTest(unittest.TestCase):
    def test_branch_first_prefers_the_branch_over_beta(self):
        def artifact(run, branch, sha=OTHER):
            return {'created_at': f'2026-01-0{run}', 'workflow_run': {'id': run, 'head_branch': branch, 'head_sha': sha}}
        found = [artifact(1, 'ci/mine'), artifact(2, 'beta'), artifact(3, 'ci/other')]
        choose = windows_test_cache.choose
        self.assertEqual(choose(found, COMMIT, 'ci/mine', 9, True), [1])
        self.assertEqual(choose(found, COMMIT, 'ci/new', 9, True), [2])
        self.assertEqual(choose(found, COMMIT, 'ci/mine', 9), [2])
        self.assertEqual(choose(found[2:], COMMIT, 'ci/new', 9, True), [3])
        self.assertEqual(choose(found + [artifact(4, 'ci/x', COMMIT)], COMMIT, 'ci/mine', 9, True), [4])


if __name__ == '__main__':
    unittest.main()
