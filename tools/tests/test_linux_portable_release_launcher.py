"""Offline launcher activation fixtures for portable Linux packages."""
# SPDX-License-Identifier: GPL-2.0-or-later

import contextlib
import io
import json
import os
from pathlib import Path
import shutil
import tempfile
import subprocess
import threading
import unittest
from unittest.mock import patch
import sys
from types import SimpleNamespace

if __package__:
    from .linux_launcher_window import launcher_window
else:
    from linux_launcher_window import launcher_window

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools/linux'))

import PortableLauncherLog as launcher_log
import PortableReleaseLauncher as launcher
from PortableLauncherProcess import StartupCancellation, run_process
from PortableReleaseUpdate import PLAYER_EXECUTABLES, PLAYER_FILES


class LinuxPortableReleaseLauncherTest(unittest.TestCase):
    SHA256 = 'c' * 64

    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name).resolve()
        # The session log of a window started by a test stays in the fixture.
        state = patch.dict('os.environ', {'XDG_STATE_HOME': str(self.root / 'state')})
        state.start()
        self.addCleanup(state.stop)
        self.addCleanup(setattr, launcher_log._session, 'path', None)
        self.addCleanup(setattr, launcher_log._session, 'report_phases', False)
        self.original = self.root / launcher.INSTALL_NAME
        self.store = self.original / launcher.STORE_NAME
        self.request = self.store / 'request.json'
        self.selection = self.store / 'current.json'
        self.updated = self.store / 'releases' / self.SHA256 / launcher.INSTALL_NAME
        self.make_package(self.original, '0.92.3')

    def make_package(self, package, version, exit_code=0):
        for name in PLAYER_FILES:
            path = package / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text('NHART fixture' if path.suffix == '.nhart' else 'Fixture')
        (package / 'config/newHorizonsVersion.json').write_text(json.dumps({'version': version}))
        for name in PLAYER_EXECUTABLES:
            executable = package / name
            executable.write_text(f'#!/bin/sh\nexit {exit_code}\n')
            executable.chmod(0o700)

    def accept(self, version='0.92.4'):
        self.store.mkdir(mode=0o700, exist_ok=True)
        self.original.joinpath('PortableReleaseUpdate.py').write_text(
            f'print({json.dumps(json.dumps({"version": version, "sha256": self.SHA256}))})\n')
        return {'version': version, 'sha256': self.SHA256}

    def test_successful_probe_selects_update_for_future_launches(self):
        offer = self.accept()
        self.make_package(self.updated, '0.92.4')
        self.assertEqual(launcher.install_release(self.original, offer), self.updated)
        self.assertEqual(launcher.choose_runtime(self.original), self.updated)
        self.assertEqual(launcher.choose_runtime(self.original), self.updated)
        self.assertFalse(self.request.exists())
        self.assertEqual(list(self.store.glob('.accepted-update-*.json')), [])
        self.assertEqual(launcher.version_text(self.original), '0.92.3')

    def test_failed_probe_leaves_current_version_and_cleans_ephemeral_request(self):
        offer = self.accept()
        self.make_package(self.updated, '0.92.4', exit_code=37)
        with self.assertRaises(subprocess.CalledProcessError):
            launcher.install_release(self.original, offer)
        self.assertFalse(self.selection.exists())
        self.assertEqual(list(self.store.glob('.accepted-update-*.json')), [])
        self.assertEqual(launcher.choose_runtime(self.original), self.original)

    def test_missing_runtime_file_prevents_activation_even_if_client_probe_succeeds(self):
        offer = self.accept()
        self.make_package(self.updated, '0.92.4')
        (self.updated / 'config/filesystem.json').unlink()
        with self.assertRaises((ValueError, OSError)):
            launcher.install_release(self.original, offer)
        self.assertFalse(self.selection.exists())

    def test_worker_timeout_gives_the_worker_a_chance_to_clean_up(self):
        marker = self.root / 'cleanup'
        worker = self.root / 'worker.py'
        worker.write_text('import signal\nfrom pathlib import Path\n'
                          'def stop(*args):\n'
                          f'    Path({str(marker)!r}).touch()\n'
                          '    raise SystemExit(1)\n'
                          'signal.signal(signal.SIGTERM, stop)\nsignal.pause()\n')
        with self.assertRaises(InterruptedError):
            launcher.run_worker(worker, self.store, self.request, timeout=1)
        self.assertTrue(marker.exists())

    def test_invalid_selector_cannot_redirect_outside_owned_versions(self):
        self.store.mkdir(mode=0o700)
        self.selection.write_text(json.dumps({'format': 1, 'version': '0.92.4', 'sha256': '../escape'}))
        with contextlib.redirect_stderr(io.StringIO()):
            self.assertEqual(launcher.choose_runtime(self.original), self.original)

    def test_linked_store_is_not_used(self):
        other = self.root / 'other'
        other.mkdir(mode=0o700)
        self.store.symlink_to(other, target_is_directory=True)
        self.assertEqual(launcher.choose_runtime(self.original), self.original)
        self.assertEqual(list(other.iterdir()), [])

    def test_next_version_uses_same_profile_and_launch_arguments(self):
        offer = self.accept()
        self.make_package(self.updated, '0.92.4')
        launcher.install_release(self.original, offer)
        with patch.dict('os.environ', {'XDG_DATA_HOME': str(self.root / 'players')}):
            with patch.object(launcher.os, 'execve') as execute:
                launcher.main(['--package', str(self.original), '--', '--launcher-argument', 'value with space'])
        _, arguments, environment = execute.call_args.args
        self.assertEqual(arguments[1], str(self.updated / 'linux_assets_setup.py'))
        self.assertEqual(arguments[-4:], ['--profile', str(self.root / 'players/new-horizons-play'),
                                          '--launcher-argument', 'value with space'])
        self.assertNotIn('NH_PORTABLE_UPDATE_REQUEST', environment)

    def test_verify_only_does_not_create_update_state(self):
        with patch.object(launcher.os, 'execve') as execute:
            launcher.main(['--package', str(self.original), '--', '--verify-only'])
        self.assertFalse(self.store.exists())
        self.assertNotIn('NH_PORTABLE_UPDATE_REQUEST', execute.call_args.args[2])

    def test_no_arguments_opens_desktop_window_without_activating_pending_requests(self):
        self.accept()
        self.request.write_text('legacy request ignored')
        desktop = unittest.mock.Mock()
        desktop.run_window.return_value = 0
        with patch.dict(sys.modules, {'PortableLauncherWindow': desktop}), patch.object(launcher.os, 'execve') as execute:
            self.assertEqual(launcher.main(['--package', str(self.original)]), 0)
        desktop.run_window.assert_called_once_with(self.original, self.original)
        execute.assert_not_called()
        self.assertEqual(self.request.read_text(), 'legacy request ignored')
        self.assertFalse(self.selection.exists())

    def test_profile_setting_disables_automatic_check_without_disabling_manual_checks(self):
        profile = self.root / 'profile'
        settings = profile / 'config/vcmi/settings.json'
        settings.parent.mkdir(parents=True)
        settings.write_text(json.dumps({'general': {'updateChecks': False}, 'other': 'x' * 10000}))
        with patch.object(launcher, 'profile_path', return_value=profile):
            self.assertFalse(launcher.automatic_checks())

    def test_owned_child_drains_stdout_and_stderr_and_handles_readiness_lines(self):
        output, errors = [], []
        code = ('import sys\nprint("NH_LAUNCHER_PREPARING_ART_V1", flush=True)\n'
                'sys.stderr.write("error stream\\n" * 10000)\n'
                'print("NH_LAUNCHER_READY_V1", flush=True)\n')
        result = run_process([sys.executable, '-B', '-c', code], on_stdout=output.append, on_stderr=errors.append)
        self.assertEqual(result.returncode, 0)
        self.assertEqual(output, ['NH_LAUNCHER_PREPARING_ART_V1', 'NH_LAUNCHER_READY_V1'])
        self.assertEqual(len(errors), 10000)
        self.assertLess(len(result.stderr), 2000)

    def test_cancelled_child_is_terminated_and_reaped(self):
        cancel = threading.Event()
        code = 'import time\nprint("waiting", flush=True)\ntime.sleep(30)\n'
        with self.assertRaises(InterruptedError):
            run_process([sys.executable, '-B', '-c', code], on_stdout=lambda line: cancel.set(), cancel=cancel)

    def test_startup_cancel_cannot_terminate_a_game_after_readiness(self):
        cancellation = StartupCancellation()
        code = 'import time\nprint("ready", flush=True)\ntime.sleep(0.15)\nprint("finished", flush=True)\n'
        def output(line):
            if line == 'ready':
                cancellation.mark_ready()
                cancellation.set()
        result = run_process([sys.executable, '-B', '-c', code], on_stdout=output, cancel=cancellation)
        self.assertEqual(result.returncode, 0)
        self.assertIn('finished', result.stdout)
        cancellation = StartupCancellation()
        cancellation.set()
        cancellation.mark_ready()
        process = unittest.mock.Mock()
        self.assertFalse(cancellation.terminate_if_set(process))
        process.terminate.assert_not_called()

    def test_closing_launcher_after_readiness_leaves_the_game_drain_active(self):
        desktop = launcher_window()
        cancellation = StartupCancellation()
        cancellation.mark_ready()
        state = SimpleNamespace(busy=True, kind='game', ready=cancellation.ready, game_cancel=cancellation,
                                cancel_clicked=unittest.mock.Mock(), set_visible=unittest.mock.Mock())
        self.assertTrue(desktop.LauncherWindow.close_requested(state, None))
        self.assertTrue(state.closed)
        state.set_visible.assert_called_once_with(False)
        state.cancel_clicked.assert_not_called()

    def test_closing_launcher_during_preparation_accepts_startup_cancellation(self):
        desktop = launcher_window()
        cancellation = StartupCancellation()
        state = SimpleNamespace(busy=True, closed=False, kind='game', ready=cancellation.ready,
                                game_cancel=cancellation, set_visible=unittest.mock.Mock())
        state.cancel_clicked = lambda button: desktop.LauncherWindow.cancel_clicked(state, button)
        self.assertTrue(desktop.LauncherWindow.close_requested(state, None))
        self.assertTrue(state.closed)
        self.assertTrue(cancellation.requested.is_set())
        state.set_visible.assert_called_once_with(False)

    def test_check_is_bounded_and_returns_only_an_authenticated_unambiguous_offer(self):
        name = 'New-Horizons-Linux-x64-abcdef123456.tar.gz'
        release = {'draft': False, 'prerelease': False, 'tag_name': 'v0.92.4',
                   'html_url': 'https://github.com/thegandalf196/new-horizons/releases/tag/v0.92.4',
                   'published_at': '2026-11-21T12:00:00Z', 'assets': [{
                       'name': name, 'state': 'uploaded', 'size': 1000, 'digest': 'sha256:' + self.SHA256,
                       'browser_download_url': 'https://github.com/thegandalf196/new-horizons/releases/download/v0.92.4/' + name}]}
        with patch.object(launcher, 'latest_release', return_value=release) as latest:
            offer = launcher.check_release(self.original)
        self.assertEqual(latest.call_args.kwargs['timeout'], launcher.REQUEST_TIMEOUT)
        self.assertEqual(offer['sha256'], self.SHA256)
        self.assertEqual(offer['version'], '0.92.4')
        self.assertFalse(self.store.exists())
        release['assets'] *= 2
        with patch.object(launcher, 'latest_release', return_value=release), self.assertRaises(ValueError):
            launcher.check_release(self.original)

    def test_desktop_check_has_overall_owned_process_deadline_and_cancel(self):
        import threading
        cancel = threading.Event()
        result = subprocess.CompletedProcess([], 0, 'null', '')
        with patch.object(launcher, 'run_process', return_value=result) as owned:
            self.assertIsNone(launcher.check_release_bounded(self.original, cancel))
        self.assertEqual(owned.call_args.kwargs['timeout'], launcher.CHECK_DEADLINE)
        self.assertIs(owned.call_args.kwargs['cancel'], cancel)
        self.assertIn('--check-release', owned.call_args.args[0])
        # The deadline names the step still running; the player's own cancel stays a cancel.
        with patch.object(launcher, 'run_process', side_effect=InterruptedError('timed out')):
            with self.assertRaisesRegex(TimeoutError, 'while starting the update check after 45 s'):
                launcher.check_release_bounded(self.original, cancel)
        cancel.set()
        with patch.object(launcher, 'run_process', side_effect=InterruptedError('cancelled')):
            with self.assertRaises(InterruptedError):
                launcher.check_release_bounded(self.original, cancel)

    def test_check_worker_does_not_open_ui_or_select_a_runtime(self):
        with patch.object(launcher, 'check_release', return_value=None), \
             patch.object(launcher, 'choose_runtime') as select, patch('builtins.print') as output:
            self.assertEqual(launcher.main(['--package', str(self.original), '--check-release']), 0)
        select.assert_not_called()
        output.assert_called_once_with('null')

    def test_cancelled_activation_retains_original_selection_and_removes_request(self):
        offer = self.accept()
        self.make_package(self.updated, '0.92.4')
        cancel = threading.Event()
        cancel.set()
        with patch.object(launcher, 'run_worker', return_value=offer), self.assertRaises(InterruptedError):
            launcher.install_release(self.original, offer, cancel=cancel)
        self.assertFalse(self.selection.exists())
        self.assertEqual(list(self.store.glob('.accepted-update-*.json')), [])

    def test_desktop_game_status_waits_for_stdout_marker_and_sets_owned_environment(self):
        desktop = launcher_window()
        statuses, environment = [], {}
        state = SimpleNamespace(package=self.original, channel='stable', ready=threading.Event(), cancel=threading.Event(), busy=False,
                                cancel_button=unittest.mock.Mock(),
                                status=unittest.mock.Mock(), status_changed=statuses.append)
        state.begin = lambda kind, operation, finished: finished(operation())
        def process(command, env, on_stdout, cancel):
            environment.update(env)
            self.assertFalse(state.ready.is_set())
            on_stdout('NH_LAUNCHER_PREPARING_ART_V1')
            self.assertFalse(state.ready.is_set())
            on_stdout('unrelated startup text')
            self.assertFalse(state.ready.is_set())
            on_stdout('NH_LAUNCHER_READY_V1')
            self.assertTrue(state.ready.is_set())
            return subprocess.CompletedProcess(command, 0, '', '')
        with patch.object(desktop, 'run_process', side_effect=process):
            desktop.LauncherWindow.play_clicked(state, None)
        self.assertEqual(statuses, ['Preparing artwork and starting the game…', 'Game running.'])
        self.assertEqual(environment['NH_LAUNCHER_STATUS'], '1')
        self.assertEqual(environment['NH_LAUNCHER_MANAGES_UPDATES'], '1')
        self.assertNotIn('NH_PORTABLE_UPDATE_REQUEST', environment)
        state.status.set_text.assert_called_with('Game closed.')

    def release(self, version, prerelease=False, draft=False):
        name = 'New-Horizons-Linux-x64-abcdef123456.tar.gz'
        root = 'https://github.com/thegandalf196/new-horizons/releases/'
        return {'draft': draft, 'prerelease': prerelease, 'tag_name': 'v' + version,
                'html_url': root + 'tag/v' + version, 'published_at': '2026-11-21T12:00:00Z',
                'assets': [{'name': name, 'state': 'uploaded', 'size': 1000, 'digest': 'sha256:' + self.SHA256,
                            'browser_download_url': root + 'download/v' + version + '/' + name}]}

    def test_beta_check_offers_only_the_newest_published_prerelease(self):
        # A beta needs both a -beta.N version and the prerelease flag; either alone is ignored.
        releases = [self.release('0.94.0'), self.release('0.94.0-beta.3'), self.release('0.94.0-beta.2', draft=True, prerelease=True),
                    self.release('0.94.0-beta.1', prerelease=True), self.release('0.93.9', prerelease=True),
                    {'tag_name': 'nonsense'}, 'not a release']
        with patch.object(launcher, 'recent_releases', return_value=releases) as listed:
            offer = launcher.check_release(self.original, channel='beta')
        self.assertEqual(listed.call_args.kwargs['timeout'], launcher.REQUEST_TIMEOUT)
        self.assertEqual((offer['version'], offer['channel'], offer['format']), ('0.94.0-beta.1', 'beta', 2))
        missing = dict(self.release('0.94.0-beta.4'))
        del missing['prerelease']
        self.assertEqual(launcher.release_version(launcher.newest_beta([*releases, missing])), '0.94.0-beta.1')
        self.assertIsNone(launcher.newest_beta([self.release('0.94.0')]))
        with self.assertRaisesRegex(ValueError, 'Expected a published beta'):
            launcher.release_offer(self.original, self.release('0.94.0'), 'beta')
        with self.assertRaisesRegex(ValueError, 'Invalid official release version'):
            launcher.release_offer(self.original, self.release('0.93.9', prerelease=True), 'beta')
        with self.assertRaisesRegex(ValueError, 'Invalid official release version'):
            launcher.release_offer(self.original, self.release('0.94.0-beta.1'), 'stable')

    def test_beta_precedence_sorts_betas_before_their_release(self):
        releases = [self.release(version, prerelease=True)
                    for version in ('0.94.0-beta.9', '0.94.0-beta.10', '0.94.0-beta.2', '0.93.2-beta.11')]
        self.assertEqual(launcher.release_version(launcher.newest_beta(releases)), '0.94.0-beta.10')

    def test_beta_track_offers_a_release_candidate_and_stable_never_does(self):
        releases = [self.release('0.94.0-rc.2'), self.release('0.94.0-rc.1', prerelease=True),
                    self.release('0.94.0-beta.10', prerelease=True)]
        with patch.object(launcher, 'recent_releases', return_value=releases):
            self.assertEqual(launcher.check_release(self.original, channel='beta')['version'], '0.94.0-rc.1')
        with patch.object(launcher, 'latest_release', return_value=self.release('0.94.0-rc.1', prerelease=True)):
            with self.assertRaises(ValueError):
                launcher.check_release(self.original)
        # A release candidate without the prerelease flag is a flag mismatch, never a stable offer.
        with patch.object(launcher, 'latest_release', return_value=self.release('0.94.0-rc.2')):
            with self.assertRaisesRegex(ValueError, 'Invalid official release version'):
                launcher.check_release(self.original)
        desktop = launcher_window()
        status = unittest.mock.Mock()
        state = SimpleNamespace(channel='beta', offer=None, fetched={'beta': None}, install=unittest.mock.Mock(),
                                status=status, package=self.original, fetch_banner=unittest.mock.Mock())
        desktop.LauncherWindow.checked(state, 'beta', {'version': '0.94.0-rc.1'}, {})
        status.set_text.assert_called_with('0.94.0 Release Candidate 1 is available.')
        desktop.LauncherWindow.checked(state, 'beta', {'version': '0.93.1'}, {})
        status.set_text.assert_called_with('Beta 0.93.1 is available.')

    def test_promoted_stable_is_never_offered_to_a_beta_player(self):
        # 0.94.0-beta.5 was promoted to Stable 0.94.0; the beta player waits for 0.95.0-beta.1.
        offer = dict(self.accept('0.94.0-beta.5'), channel='beta', format=2)
        self.make_package(self.updated, '0.94.0-beta.5')
        launcher.install_release(self.original, offer)
        baseline = launcher.track_baseline(self.original, 'beta')
        self.assertEqual(baseline, self.updated)
        published = [self.release('0.94.0'), self.release('0.94.0-beta.5', prerelease=True),
                     self.release('0.94.0-beta.4', prerelease=True), self.release('0.92.8')]
        with patch.object(launcher, 'recent_releases', return_value=published):
            self.assertIsNone(launcher.check_release(baseline, channel='beta'))
        with patch.object(launcher, 'recent_releases', return_value=[self.release('0.95.0-beta.1', prerelease=True), *published]):
            self.assertEqual(launcher.check_release(baseline, channel='beta')['version'], '0.95.0-beta.1')
        # An empty beta track still needs a beta newer than the installed stable (0.92.3).
        self.assertEqual(launcher.track_baseline(self.original, 'stable'), self.original)
        with patch.object(launcher, 'recent_releases', return_value=[self.release('0.92.3-beta.1', prerelease=True)]):
            self.assertIsNone(launcher.check_release(self.original, channel='beta'))
        # The Stable track still takes the promoted release.
        with patch.object(launcher, 'latest_release', return_value=self.release('0.94.0')):
            self.assertEqual(launcher.check_release(self.original)['version'], '0.94.0')

    def test_new_launcher_on_an_unsuffixed_beta_moves_to_the_first_suffixed_beta(self):
        # A 0.93.x beta package with the new launcher: 0.93.2 < 0.94.0-beta.1.
        self.make_beta_package('0.93.2')
        with patch.object(launcher, 'recent_releases', return_value=[self.release('0.94.0-beta.1', prerelease=True)]):
            offer = launcher.check_release(launcher.track_baseline(self.original, 'beta'), channel='beta')
        self.assertEqual(offer['version'], '0.94.0-beta.1')
        offer = self.accept('0.94.0-beta.1') | {'channel': 'beta', 'format': 2}
        self.make_package(self.updated, '0.94.0-beta.1')
        self.assertEqual(launcher.install_release(self.original, offer), self.updated)
        self.assertEqual(launcher.version_text(launcher.choose_runtime(self.original, 'beta')), '0.94.0-beta.1')

        with patch.object(launcher, 'latest_release', return_value=self.release('0.94.0-beta.1', prerelease=True)):
            with self.assertRaises(ValueError):
                launcher.check_release(self.original)
        with patch.object(launcher, 'recent_releases', return_value=[self.release('0.92.3-beta.1', prerelease=True)]):
            self.assertIsNone(launcher.check_release(self.original, channel='beta'))

    def test_beta_install_selects_only_the_beta_track(self):
        offer = dict(self.accept('0.94.0-beta.1'), channel='beta')
        self.make_package(self.updated, '0.94.0-beta.1')
        self.assertIsNone(launcher.choose_runtime(self.original, 'beta'))
        self.assertEqual(launcher.install_release(self.original, offer), self.updated)
        self.assertFalse(self.selection.exists())
        self.assertEqual(launcher.choose_runtime(self.original), self.original)
        self.assertEqual(launcher.choose_runtime(self.original, 'beta'), self.updated)
        self.assertEqual(launcher.track_baseline(self.original, 'beta'), self.updated)
        self.assertEqual(launcher.track_baseline(self.original, 'stable'), self.original)
        with self.assertRaises(ValueError):
            launcher.install_release(self.original, dict(offer, channel='nightly'))

    def test_beta_plays_with_separate_profile_and_reuses_stable_original_files(self):
        players = self.root / 'players'
        def remember(profile, assets):
            setup = players / (profile + '.setup')
            setup.mkdir(mode=0o700, parents=True, exist_ok=True)
            (setup / 'original-assets.json').write_text(json.dumps({'version': 1, 'assets': assets}))
        with patch.dict('os.environ', {'XDG_DATA_HOME': str(players)}):
            self.assertNotIn('--assets', launcher.setup_command(self.original, channel='beta'))
            remember('new-horizons-play', '/games/heroes3')
            stable = launcher.setup_command(self.original)
            beta = launcher.setup_command(self.original, ('--x',), 'beta')
            chooser = launcher.setup_command(self.original, ('--select-assets', '--setup-only'), 'beta')
            remember('new-horizons-play-beta', '/games/other')
            own = launcher.setup_command(self.original, channel='beta')
        self.assertEqual(stable[-2:], ['--profile', str(players / 'new-horizons-play')])
        self.assertEqual(beta[-5:], ['--profile', str(players / 'new-horizons-play-beta'),
                                     '--assets', '/games/heroes3', '--x'])
        self.assertNotIn('--assets', chooser)
        self.assertNotIn('--assets', own)

    def make_beta_package(self, version='0.94.0-beta.1'):
        self.make_package(self.original, version)
        (self.original / 'BUILD-IDENTITY.json').write_text(json.dumps({'source_commit': 'a' * 40, 'release_channel': 'beta'}))

    def test_package_channel_reads_the_release_marker_and_defaults_to_stable(self):
        self.assertEqual(launcher.package_channel(self.original), 'stable')
        for identity, channel in (({'release_channel': 'beta'}, 'beta'), ({'release_channel': 'stable'}, 'stable'),
                                  ({'release_channel': 'Beta'}, 'stable'), (['release_channel'], 'stable')):
            (self.original / 'BUILD-IDENTITY.json').write_text(json.dumps(identity))
            self.assertEqual(launcher.package_channel(self.original), channel)
        (self.original / 'BUILD-IDENTITY.json').write_text('{"release_channel": "beta"' + ' ' * launcher.MAX_IDENTITY + '}')
        self.assertEqual(launcher.package_channel(self.original), 'stable')

    def test_beta_package_is_the_beta_track_and_starts_with_an_empty_stable_track(self):
        self.make_beta_package()
        self.assertEqual(launcher.choose_runtime(self.original, 'beta'), self.original)
        self.assertIsNone(launcher.choose_runtime(self.original))
        self.assertIsNone(launcher.track_baseline(self.original, 'stable'))
        self.assertEqual(launcher.track_baseline(self.original, 'beta'), self.original)
        # The empty stable track is offered the latest stable even though it is older than the beta.
        with patch.object(launcher, 'latest_release', return_value=self.release('0.92.8')):
            self.assertIsNone(launcher.check_release(self.original))
            offer = launcher.check_release(None)
        self.assertEqual((offer['version'], offer.get('channel')), ('0.92.8', None))
        result = subprocess.CompletedProcess([], 0, json.dumps({'offer': None, 'notes': {}}), '')
        with patch.object(launcher, 'run_process', return_value=result) as owned:
            launcher.check_release_notes_bounded(None, None)
        self.assertIn('--any-version', owned.call_args.args[0])
        with patch.object(launcher, 'check_release', return_value=None) as check, patch('builtins.print'):
            launcher.main(['--package', str(ROOT / 'tools/linux'), '--any-version', '--check-release'])
        self.assertIsNone(check.call_args.args[0])
        # Installing that stable never touches the beta.
        offer = self.accept('0.92.8')
        self.make_package(self.updated, '0.92.8')
        self.assertEqual(launcher.install_release(self.original, offer), self.updated)
        self.assertFalse((self.store / 'beta.json').exists())
        self.assertEqual(launcher.choose_runtime(self.original), self.updated)
        self.assertEqual(launcher.choose_runtime(self.original, 'beta'), self.original)
        self.assertEqual(launcher.track_baseline(self.original, 'stable'), self.updated)
        self.assertEqual(launcher.track_baseline(self.original, 'beta'), self.original)
        # The older stable launcher never takes over the beta package's window.
        (self.updated / 'PortableReleaseLauncher.py').write_text(f'print({launcher.SELF_TEST!r})\n')
        self.assertIsNone(launcher.newer_launcher(self.original))

    def test_beta_package_installs_newer_betas_and_plays_the_beta_profile(self):
        self.make_beta_package()
        offer = dict(self.accept('0.94.0-beta.1'), channel='beta', format=2)
        self.assertEqual(launcher.install_release(self.original, offer), self.original)
        offer = dict(self.accept('0.94.0-beta.2'), channel='beta', format=2)
        self.make_package(self.updated, '0.94.0-beta.2')
        self.assertEqual(launcher.install_release(self.original, offer), self.updated)
        self.assertFalse(self.selection.exists())
        self.assertEqual(launcher.choose_runtime(self.original, 'beta'), self.updated)
        self.assertIsNone(launcher.choose_runtime(self.original))
        code = self.updated / 'PortableReleaseLauncher.py'
        code.write_text(f'print({launcher.SELF_TEST!r})\n')
        self.assertEqual(launcher.newer_launcher(self.original), code)
        players = self.root / 'players'
        desktop = unittest.mock.Mock()
        with patch.dict('os.environ', {'XDG_DATA_HOME': str(players)}), \
                patch.object(launcher, 'newer_launcher', return_value=None), patch.object(launcher.os, 'execve') as execute:
            launcher.main(['--package', str(self.original), '--', '--verify-only'])
            with patch.dict(sys.modules, {'PortableLauncherWindow': desktop}):
                launcher.main(['--package', str(self.original)])
        arguments = execute.call_args.args[1]
        self.assertEqual(arguments[1], str(self.updated / 'linux_assets_setup.py'))
        self.assertEqual(arguments[-3:], ['--profile', str(players / 'new-horizons-play-beta'), '--verify-only'])
        desktop.run_window.assert_called_once_with(self.original, self.updated)

    def test_window_shows_and_checks_an_empty_stable_track(self):
        desktop = launcher_window()
        self.make_beta_package()
        label, status = unittest.mock.Mock(), unittest.mock.Mock()
        state = SimpleNamespace(channel='beta', packages={'stable': None, 'beta': self.original}, package=self.original,
                                offer=None, busy=False, version_label=label, status=status, fetched={'stable': None},
                                install=unittest.mock.Mock(), set_busy=unittest.mock.Mock(),
                                check_clicked=unittest.mock.Mock(), fetch_banner=unittest.mock.Mock())
        state.refresh_version = lambda: desktop.LauncherWindow.refresh_version(state)
        state.refresh_version()
        label.set_text.assert_called_with('0.94.0 Beta 1 · separate saves')
        desktop.LauncherWindow.track_changed(state, SimpleNamespace(get_selected=lambda: 0), None)
        self.assertIsNone(state.package)
        label.set_text.assert_called_with('No stable version installed yet. Check for updates to find one.')
        state.check_clicked.assert_called_once_with(None)
        desktop.LauncherWindow.checked(state, 'stable', None, {})
        status.set_text.assert_called_with('No stable release is available right now.')
        desktop.LauncherWindow.checked(state, 'stable', {'version': '0.92.8'}, {})
        status.set_text.assert_called_with('Version 0.92.8 is available.')

    def track_memory(self):
        return self.root / 'state/new-horizons' / launcher.TRACK_MEMORY

    def play(self, desktop, channel, package):
        """Press Play on a window double; returns the setup command the game started with."""
        commands = []
        state = SimpleNamespace(package=package, channel=channel, ready=threading.Event(), cancel=threading.Event(),
                                busy=False, cancel_button=unittest.mock.Mock(), status=unittest.mock.Mock(),
                                status_changed=lambda text: None)
        state.begin = lambda kind, operation, finished: finished(operation())
        def process(command, env, on_stdout, cancel):
            commands.append(command)
            return subprocess.CompletedProcess(command, 0, '', '')
        with patch.object(desktop, 'run_process', side_effect=process):
            desktop.LauncherWindow.play_clicked(state, None)
        return commands

    def opened(self, desktop):
        """The track, package and version line a new window opens with, and the automatic-check source."""
        label = unittest.mock.Mock()
        state = SimpleNamespace(version_label=label)
        desktop.LauncherWindow.open_track(state, self.original)
        desktop.LauncherWindow.refresh_version(state)
        return state, label

    def test_window_reopens_on_the_track_last_played_and_not_on_a_track_only_selected(self):
        desktop = launcher_window()
        self.accept('0.94.0-beta.2')
        self.make_package(self.updated, '0.94.0-beta.2')
        launcher.atomic_selection(self.store, {'format': 1, 'version': '0.94.0-beta.2', 'sha256': self.SHA256},
                                  'beta.json')
        players = self.root / 'players'
        data = patch.dict('os.environ', {'XDG_DATA_HOME': str(players)})
        data.start()
        self.addCleanup(data.stop)
        # Nothing remembered: the stable package opens on Stable, as before.
        self.assertIsNone(launcher.remembered_track())
        state, label = self.opened(desktop)
        self.assertEqual((state.channel, state.package), ('stable', self.original))
        label.set_text.assert_called_with('Installed version 0.92.3')
        # Selecting Beta without playing is not remembered.
        vars(state).update(offer=None, busy=False, status=unittest.mock.Mock(), set_busy=unittest.mock.Mock(),
                     check_clicked=unittest.mock.Mock(),
                     refresh_version=lambda: desktop.LauncherWindow.refresh_version(state))
        desktop.LauncherWindow.track_changed(state, SimpleNamespace(get_selected=lambda: 1), None)
        self.assertEqual(state.channel, 'beta')
        self.assertFalse(self.track_memory().exists())
        # Playing it is; the next window opens on Beta with its runtime, label and colour.
        commands = self.play(desktop, 'beta', self.updated)
        self.assertEqual(commands[0][commands[0].index('--profile') + 1], str(players / 'new-horizons-play-beta'))
        self.assertEqual(json.loads(self.track_memory().read_text()), {'format': 1, 'track': 'beta'})
        self.assertEqual(self.track_memory().stat().st_mode & 0o777, 0o600)
        self.assertEqual(list(self.track_memory().parent.glob('.launcher-track-*')), [])
        self.assertEqual(launcher.remembered_track(), 'beta')
        state, label = self.opened(desktop)
        self.assertEqual((state.channel, state.package), ('beta', self.updated))
        label.set_text.assert_called_with('0.94.0 Beta 2 · separate saves')
        label.add_css_class.assert_called_with('beta')
        # The automatic check follows the opening track's own preference.
        settings = players / 'new-horizons-play-beta/config/vcmi/settings.json'
        settings.parent.mkdir(parents=True)
        settings.write_text('{"general": {"updateChecks": false}}')
        self.assertFalse(launcher.automatic_checks(state.channel))
        self.assertTrue(launcher.automatic_checks('stable'))
        # Playing Stable again moves the memory back.
        self.play(desktop, 'stable', self.original)
        self.assertEqual(launcher.remembered_track(), 'stable')
        self.assertEqual(self.opened(desktop)[0].channel, 'stable')

    def test_remembered_track_missing_from_this_installation_opens_on_the_package_track(self):
        desktop = launcher_window()
        self.make_beta_package()
        self.assertTrue(launcher.remember_track('stable'))
        # This beta package has no stable installed: it opens on Beta, never on an empty track.
        state, label = self.opened(desktop)
        self.assertEqual((state.channel, state.package), ('beta', self.original))
        self.assertEqual(launcher.remembered_track(), 'stable')

    def test_corrupt_or_unknown_track_memory_opens_on_the_package_track(self):
        desktop = launcher_window()
        self.make_beta_package()
        memory = self.track_memory()
        memory.parent.mkdir(parents=True)
        packages = {'stable': self.updated, 'beta': self.original}
        for content in (b'', b'beta', b'"stable"', b'null', b'[1, 2]', b'{"format": 1, "track": "Stable"}',
                        b'{"format": 1, "track": "nightly"}', b'{"format": 1, "track": ["stable"]}',
                        b'{"format": 1, "Track": "stable"}', b'{"format": 2, "track": "stable"}',
                        b'{"format": "1", "track": "stable"}', b'{"format": true, "track": "stable"}',
                        b'{"format": 1.0, "track": "stable"}', b'{"format": 1, "track": "stable", "extra": 0}',
                        b'{"format": 1, "track": "stable"' + b' ' * launcher.MAX_TRACK_MEMORY + b'}',
                        b'\xff\xfe{"format": 1}', b'[' * 120 + b']' * 120):
            with self.subTest(content=content[:40]):
                memory.write_bytes(content)
                self.assertIsNone(launcher.remembered_track())
                self.assertEqual(launcher.opening_track(self.original, packages), 'beta')
        # A link or a folder in its place is not followed.
        target = self.root / 'elsewhere.json'
        target.write_text('{"format": 1, "track": "stable"}')
        memory.unlink()
        memory.symlink_to(target)
        self.assertIsNone(launcher.remembered_track())
        memory.unlink()
        memory.mkdir()
        self.assertIsNone(launcher.remembered_track())
        self.assertEqual(self.opened(desktop)[0].channel, 'beta')

    def test_unwritable_track_memory_never_stops_the_game(self):
        desktop = launcher_window()
        self.assertFalse(launcher.remember_track('nightly'))
        self.assertFalse((self.root / 'state').exists())
        # The state folder cannot be created: a file is in its place.
        (self.root / 'state').write_text('not a folder')
        self.assertFalse(launcher.remember_track('beta'))
        self.assertEqual(len(self.play(desktop, 'stable', self.original)), 1)
        self.assertIsNone(launcher.remembered_track())
        # A read-only state folder keeps the previous memory and still plays.
        (self.root / 'state').unlink()
        self.assertTrue(launcher.remember_track('stable'))
        folder = self.track_memory().parent
        folder.chmod(0o500)
        self.addCleanup(folder.chmod, 0o700)
        if not os.access(folder, os.W_OK):  # root ignores the mode
            self.assertFalse(launcher.remember_track('beta'))
            self.assertEqual(len(self.play(desktop, 'beta', self.original)), 1)
            self.assertEqual(launcher.remembered_track(), 'stable')

    def test_launcher_hands_over_to_the_selected_stable_launcher_after_its_self_test(self):
        self.assertIsNone(launcher.newer_launcher(self.original))
        offer = self.accept()
        self.make_package(self.updated, '0.92.4')
        launcher.install_release(self.original, offer)
        code = self.updated / 'PortableReleaseLauncher.py'
        code.write_text(f'print({launcher.SELF_TEST!r})\n')
        self.assertEqual(launcher.newer_launcher(self.original), code)
        for broken in ('raise SystemExit(3)\n', 'print("something else")\n', 'import time\ntime.sleep(30)\n'):
            code.write_text(broken)
            with patch.object(launcher.subprocess, 'run', wraps=launcher.subprocess.run) as run:
                if 'sleep' in broken:
                    run.side_effect = launcher.subprocess.TimeoutExpired('launcher', 10)
                self.assertIsNone(launcher.newer_launcher(self.original))

    def select_track(self, channel, version, code=None):
        """An installed update of a track, whose launcher passes its self-test by default."""
        digest = {'stable': 'd', 'beta': 'e'}[channel] * 64
        package = self.store / 'releases' / digest / launcher.INSTALL_NAME
        self.store.mkdir(mode=0o700, exist_ok=True)
        self.make_package(package, version)
        (package / 'PortableReleaseLauncher.py').write_text(code or f'print({launcher.SELF_TEST!r})\n')
        launcher.atomic_selection(self.store, {'format': 1, 'version': version, 'sha256': digest},
                                  launcher.SELECTIONS[channel])
        return package

    def test_beta_package_hands_over_to_a_newer_stable_launcher(self):
        self.make_beta_package('0.94.0-beta.19')
        beta = self.select_track('beta', '0.94.0-beta.26')
        stable = self.select_track('stable', '0.94.3')
        launcher_log.start_session()
        self.assertEqual(launcher.newer_launcher(self.original), stable / 'PortableReleaseLauncher.py')
        self.assertIn('Handing over to the launcher of the selected stable update 0.94.3',
                      launcher_log._session.path.read_text())
        # An older original reaches its own track first; that launcher passes on, then the chain ends.
        self.assertEqual(launcher.newer_launcher(self.original, beta), stable / 'PortableReleaseLauncher.py')
        self.assertIsNone(launcher.newer_launcher(self.original, stable))
        # The hand-over changes neither the installed versions nor the remembered track.
        launcher.remember_track('beta')
        state, label = self.opened(launcher_window())
        self.assertEqual((state.channel, state.package), ('beta', beta))
        self.assertEqual(state.packages, {'stable': stable, 'beta': beta})
        label.set_text.assert_called_with('0.94.0 Beta 26 · separate saves')

    def test_stable_package_hands_over_only_to_a_newer_beta_launcher(self):
        self.make_package(self.original, '0.94.3')
        self.select_track('beta', '0.94.0-beta.26')
        with patch.object(launcher.subprocess, 'run') as run:
            self.assertIsNone(launcher.newer_launcher(self.original))
        run.assert_not_called()
        beta = self.select_track('beta', '0.95.0-beta.1')
        self.assertEqual(launcher.newer_launcher(self.original), beta / 'PortableReleaseLauncher.py')

    def test_other_track_launcher_with_any_doubt_is_passed_over(self):
        self.make_beta_package('0.94.0-beta.19')
        beta = self.select_track('beta', '0.94.0-beta.26')
        self.select_track('stable', '0.94.3', 'raise SystemExit(3)\n')
        self.assertEqual(launcher.newer_launcher(self.original), beta / 'PortableReleaseLauncher.py')
        (self.store / 'beta.json').unlink()
        self.assertIsNone(launcher.newer_launcher(self.original))
        stable = self.select_track('stable', '0.94.3')
        code = stable / 'PortableReleaseLauncher.py'
        self.assertEqual(launcher.newer_launcher(self.original), code)
        # A version that differs from the selection, a linked launcher and a linked package.
        (stable / 'config/newHorizonsVersion.json').write_text(json.dumps({'version': '0.94.4'}))
        with patch('sys.stderr'):
            self.assertIsNone(launcher.newer_launcher(self.original))
        (stable / 'config/newHorizonsVersion.json').write_text(json.dumps({'version': '0.94.3'}))
        copy = self.root / 'copy.py'
        shutil.copyfile(code, copy)
        code.unlink()
        code.symlink_to(copy)
        with patch('sys.stderr'):
            self.assertIsNone(launcher.newer_launcher(self.original))
        code.unlink()
        shutil.copyfile(copy, code)
        self.assertEqual(launcher.newer_launcher(self.original), code)
        moved = self.root / 'moved'
        stable.rename(moved)
        stable.symlink_to(moved)
        with patch('sys.stderr'):
            self.assertIsNone(launcher.newer_launcher(self.original))

    def test_original_launcher_hands_over_and_delegated_launcher_runs_its_own_code(self):
        self.addCleanup(setattr, launcher, 'CODE_ROOT', None)
        offer = self.accept()
        self.make_package(self.updated, '0.92.4')
        launcher.install_release(self.original, offer)
        newer = self.updated / 'PortableReleaseLauncher.py'
        with patch.object(launcher, 'newer_launcher', return_value=newer), \
                patch.object(launcher.os, 'execve') as execute:
            launcher.main(['--package', str(self.original), '--', '--verify-only'])
        self.assertEqual(execute.call_args_list[0].args[1][2:],
                         [str(newer), '--package', str(self.original), '--delegated', '--', '--verify-only'])
        # A handed-over launcher looks again, against its own version.
        with patch.object(launcher, 'newer_launcher', return_value=None) as newer_check, \
                patch.object(launcher.os, 'execve') as execute:
            launcher.main(['--package', str(self.original), '--delegated', '--', '--verify-only'])
        newer_check.assert_called_once_with(self.original, ROOT / 'tools/linux')
        self.assertEqual(execute.call_args.args[1][1], str(self.updated / 'linux_assets_setup.py'))
        self.assertEqual(launcher.CODE_ROOT, ROOT / 'tools/linux')

    def test_desktop_completion_releases_application_even_on_bad_finish_callback(self):
        desktop = launcher_window()
        application = unittest.mock.Mock()
        state = SimpleNamespace(busy=False, set_busy=unittest.mock.Mock(), status=unittest.mock.Mock(), closed=True,
                                get_application=lambda: application, play_after=False, kind='install', started=0)
        def fail(result):
            raise RuntimeError('startup verification failed')
        self.assertFalse(desktop.LauncherWindow.complete(state, None, None, fail))
        application.release.assert_called_once()
        application.quit.assert_called_once()
        state.status.set_text.assert_called_with('startup verification failed')


def png(width=1280, height=640, colour=6):
    """A PNG signature and header; the launcher reads only these before GDK decodes the file."""
    import struct
    import zlib
    header = struct.pack('>IIBBBBB', width, height, 8, colour, 0, 0, 0)
    return (b'\x89PNG\r\n\x1a\n' + struct.pack('>I', 13) + b'IHDR' + header
            + struct.pack('>I', zlib.crc32(b'IHDR' + header)) + b'\0' * 64)


class LauncherBannerTest(unittest.TestCase):
    """A newer release's launcher artwork: its own asset only, verified, cached, optional."""

    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name).resolve()
        environment = patch.dict('os.environ', {'XDG_STATE_HOME': str(self.root / 'state'),
                                                'XDG_CACHE_HOME': str(self.root / 'cache')})
        environment.start()
        self.addCleanup(environment.stop)
        self.data = png()

    def asset(self, version='0.94.3', **changes):
        import hashlib
        name = f'new-horizons-{version}-launcher-banner.png'
        asset = {'name': name, 'state': 'uploaded', 'size': len(self.data),
                 'digest': 'sha256:' + hashlib.sha256(self.data).hexdigest(),
                 'browser_download_url': launcher.RELEASE_ROOT + f'download/v{version}/{name}'}
        asset.update(changes)
        return asset

    def opener(self, data=None, url=None):
        calls = []

        def open_(request, timeout):
            calls.append(request.full_url)
            response = io.BytesIO(self.data if data is None else data)
            response.status, response.headers = 200, {}
            response.geturl = lambda: url or request.full_url
            return response
        return open_, calls

    def test_only_the_offered_releases_own_uploaded_asset_is_accepted(self):
        banner = launcher.release_banner({'assets': [self.asset()]}, '0.94.3')
        self.assertEqual(set(banner), {'version', 'url', 'bytes', 'sha256'})
        self.assertTrue(launcher.valid_banner(banner))
        for changes in ({'state': 'new'}, {'digest': None}, {'digest': 'md5:' + 'a' * 64}, {'size': 0},
                        {'size': launcher.MAX_BANNER_BYTES + 1}, {'size': '100'},
                        {'browser_download_url': 'https://example.org/new-horizons-0.94.3-launcher-banner.png'},
                        {'browser_download_url': launcher.RELEASE_ROOT + 'download/v0.94.2/'
                         'new-horizons-0.94.3-launcher-banner.png'}):
            with self.subTest(changes=changes):
                self.assertIsNone(launcher.release_banner({'assets': [self.asset(**changes)]}, '0.94.3'))
        # Another release's banner, two assets of one name, or no assets give none.
        self.assertIsNone(launcher.release_banner({'assets': [self.asset('0.94.2')]}, '0.94.3'))
        self.assertIsNone(launcher.release_banner({'assets': [self.asset(), self.asset()]}, '0.94.3'))
        self.assertIsNone(launcher.release_banner({'assets': None}, '0.94.3'))
        self.assertIsNone(launcher.release_banner([], '0.94.3'))

    def test_only_plain_png_images_of_banner_proportions_pass(self):
        self.assertEqual(launcher.png_size(png()), (1280, 640))
        self.assertEqual(launcher.png_size(png(2560, 1280, 2)), (2560, 1280))
        for data in (b'', b'GIF89a' + b'\0' * 40, png(640, 640), png(8192, 4096), png(320, 160), png(1280, 640, 3),
                     png()[:20]):
            with self.subTest(size=len(data)):
                with self.assertRaises(ValueError):
                    launcher.png_size(data)

    def test_download_checks_size_digest_and_format_then_caches_privately(self):
        banner = launcher.release_banner({'assets': [self.asset()]}, '0.94.3')
        opener, calls = self.opener()
        path = launcher.download_banner(banner, opener)
        self.assertEqual(path.read_bytes(), self.data)
        self.assertEqual(path.parent, self.root / 'cache/new-horizons/launcher-banners')
        self.assertEqual(path.stat().st_mode & 0o777, 0o600)
        self.assertEqual(path.parent.stat().st_mode & 0o777, 0o700)
        self.assertEqual(calls, [banner['url']])
        # A cached banner is checked again and used without a request.
        self.assertEqual(launcher.download_banner(banner, self.opener()[0]), path)
        path.write_bytes(self.data[:-1] + b'x')
        opener, calls = self.opener()
        self.assertEqual(launcher.download_banner(banner, opener).read_bytes(), self.data)
        self.assertEqual(len(calls), 1)

    def test_download_refuses_changed_or_foreign_content(self):
        banner = launcher.release_banner({'assets': [self.asset()]}, '0.94.3')
        for data, url in ((self.data[:-1] + b'x', None), (self.data + b'x', None), (self.data[:-1], None),
                          (self.data, 'https://example.org/banner.png')):
            with self.subTest(length=len(data), url=url):
                with self.assertRaises(Exception):
                    launcher.download_banner(banner, self.opener(data, url)[0])
        self.assertEqual(list((self.root / 'cache').rglob('*.png')), [])
        # A digest that matches content which is not a PNG is still refused.
        import hashlib
        self.data = b'not an image' * 8
        banner = dict(banner, bytes=len(self.data), sha256=hashlib.sha256(self.data).hexdigest())
        with self.assertRaises(ValueError):
            launcher.download_banner(banner, self.opener()[0])
        with self.assertRaises(ValueError):
            launcher.download_banner(dict(banner, url='http://github.com/x.png'), self.opener()[0])

    def test_window_opens_with_the_newest_cached_banner_else_the_packages_own(self):
        code = self.root / 'package'
        code.mkdir()
        self.assertIsNone(launcher.launcher_banner(code, '0.94.2'))
        (code / 'launcher-banner.jpg').write_bytes(b'art')
        self.assertEqual(launcher.launcher_banner(code, '0.94.2'), code / 'launcher-banner.jpg')
        paths = {}
        for version in ('0.94.2', '0.94.3', '0.95.0-beta.1'):
            banner = launcher.release_banner({'assets': [self.asset(version)]}, version)
            paths[version] = launcher.download_banner(banner, self.opener()[0])
        self.assertEqual(launcher.launcher_banner(code, '0.94.2'), paths['0.95.0-beta.1'])
        # Art of an installed version is pruned: the package now ships it.
        self.assertFalse(paths['0.94.2'].exists())
        self.assertEqual(launcher.launcher_banner(code, '0.95.0-beta.1'), code / 'launcher-banner.jpg')
        self.assertFalse(paths['0.94.3'].exists())
        # A changed cached file is never shown.
        banner = launcher.release_banner({'assets': [self.asset('0.96.0')]}, '0.96.0')
        launcher.download_banner(banner, self.opener()[0]).write_bytes(b'changed')
        self.assertEqual(launcher.launcher_banner(code, '0.95.0-beta.1'), code / 'launcher-banner.jpg')

    def package(self, name, version, art=True):
        package = self.root / name
        (package / 'config').mkdir(parents=True)
        (package / 'config/newHorizonsVersion.json').write_text(json.dumps({'version': version}))
        if art:
            (package / 'launcher-banner.jpg').write_bytes(version.encode())
        return package

    def install(self, code, packages, channel, updated):
        """Finish an installation in an open window double; returns the artwork and version it shows."""
        window = launcher_window()
        state = SimpleNamespace(packages=packages, package=packages[channel], channel=channel, busy=False,
                                offer={'channel': channel}, status=unittest.mock.Mock(),
                                version_label=unittest.mock.Mock(), show_banner=unittest.mock.Mock())
        for name in ('refresh_version', 'refresh_banner', 'installed_version'):
            setattr(state, name, getattr(window.LauncherWindow, name).__get__(state))
        state.begin = lambda kind, operation, finished: finished(updated)
        with patch.object(window, 'CODE', code):
            window.LauncherWindow.install_clicked(state, None)
        state.show_banner.assert_called_once()
        return state.show_banner.call_args.args[0], state.version_label.set_text.call_args.args[0]

    def test_an_installation_shows_the_updates_artwork_and_version_without_a_restart(self):
        old, new = self.package('old', '0.95.0'), self.package('new', '0.95.1')
        shown, label = self.install(old, {'stable': old, 'beta': None}, 'stable', new)
        self.assertEqual(shown, new / 'launcher-banner.jpg')
        self.assertEqual(label, 'Installed version 0.95.1')

    def test_an_installation_older_than_the_launcher_keeps_the_launchers_artwork(self):
        code, stable = self.package('code', '0.96.0-beta.1'), self.package('stable', '0.95.1')
        shown, label = self.install(code, {'stable': None, 'beta': code}, 'stable', stable)
        self.assertEqual(shown, code / 'launcher-banner.jpg')
        self.assertEqual(label, 'Installed version 0.95.1')

    def test_an_update_without_artwork_keeps_the_artwork_shown(self):
        old, new = self.package('old', '0.95.0'), self.package('new', '0.95.1', art=False)
        self.assertIsNone(self.install(old, {'stable': old, 'beta': None}, 'stable', new)[0])

    def test_bounded_check_keeps_only_the_offers_valid_banner(self):
        banner = launcher.release_banner({'assets': [self.asset()]}, '0.94.3')
        offer = {'version': '0.94.3'}
        for answer, expected in (({'offer': offer, 'notes': {}, 'banner': banner}, banner),
                                 ({'offer': offer, 'notes': {}, 'banner': dict(banner, bytes=0)}, None),
                                 ({'offer': {'version': '0.94.4'}, 'notes': {}, 'banner': banner}, None),
                                 ({'offer': offer, 'notes': {}}, None)):
            with self.subTest(answer=answer):
                with patch.object(launcher, 'bounded_check', return_value=answer):
                    retained = launcher.check_release_notes_bounded(self.root, '0.94.2', threading.Event(), 'stable')
                self.assertEqual(retained[2], expected)

    def test_a_check_with_an_offer_fetches_its_banner_in_the_background(self):
        banner = launcher.release_banner({'assets': [self.asset()]}, '0.94.3')
        window = launcher_window()
        fetched = []
        state = SimpleNamespace(installed_version=lambda channel: '0.94.2', channel='stable',
                                show_banner=unittest.mock.Mock())
        with patch.object(window.threading, 'Thread') as thread, \
                patch.object(window.release, 'download_banner', side_effect=lambda b: fetched.append(b) or Path('x')), \
                patch.object(window.GLib, 'idle_add', create=True):
            window.LauncherWindow.fetch_banner(state, banner)
            thread.call_args.kwargs['target']()
            window.LauncherWindow.fetch_banner(state, None)
            window.LauncherWindow.fetch_banner(state, dict(banner, version='0.94.2'))
        self.assertEqual(fetched, [banner])
        self.assertEqual(thread.call_count, 1)



class LauncherDiscordTest(unittest.TestCase):
    """The Discord link opens one fixed https invite through GTK; a failure only names it."""

    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        environment = patch.dict('os.environ', {'XDG_STATE_HOME': temporary.name})
        environment.start()
        self.addCleanup(environment.stop)
        self.window = launcher_window()
        self.state = SimpleNamespace(status=unittest.mock.Mock())
        for name in ('discord_opened', 'discord_failed'):
            setattr(self.state, name, getattr(self.window.LauncherWindow, name).__get__(self.state))

    def test_the_link_opens_the_fixed_invite(self):
        self.assertEqual(self.window.DISCORD, 'https://discord.gg/SqYw5DEvsf')
        with patch.object(self.window.Gtk, 'UriLauncher', create=True) as uri:
            self.window.LauncherWindow.discord_clicked(self.state, None)
        uri.new.assert_called_once_with('https://discord.gg/SqYw5DEvsf')
        uri.new.return_value.launch.assert_called_once_with(self.state, None, self.state.discord_opened)
        opened = unittest.mock.Mock()
        self.state.discord_opened(opened, 'result')
        opened.launch_finish.assert_called_once_with('result')
        self.state.status.set_text.assert_not_called()

    def test_a_missing_browser_names_the_invite(self):
        with patch.object(self.window.Gtk, 'UriLauncher', create=True) as uri:
            uri.new.side_effect = RuntimeError('no portal')
            self.window.LauncherWindow.discord_clicked(self.state, None)
        failed = unittest.mock.Mock()
        failed.launch_finish.side_effect = RuntimeError('no handler')
        self.state.discord_opened(failed, 'result')
        self.assertEqual(self.state.status.set_text.call_args_list,
                         [unittest.mock.call('Could not open your browser. The Discord invite is '
                                             'https://discord.gg/SqYw5DEvsf')] * 2)


if __name__ == '__main__':
    unittest.main()
