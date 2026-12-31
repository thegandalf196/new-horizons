#!/usr/bin/env python3
"""Activate a verified Linux player update before launching the game."""
# SPDX-License-Identifier: GPL-2.0-or-later

import argparse
from contextlib import contextmanager
import fcntl
import json
import os
from pathlib import Path
import re
import stat
import subprocess
import sys
import tempfile
import time

from PortableReleaseUpdate import (ASSET_NAME, CHANNELS, MAX_ARCHIVE_BYTES, PACKAGE_ROOT as INSTALL_NAME,
                                   RELEASE_ROOT, ReleaseRedirects, is_beta_version, latest_release, open_https,
                                   private_directory, recent_releases, release_version, validate_release_metadata,
                                   verify_player_files, version_key)
import hashlib
import struct
from urllib.request import build_opener
from PortableLauncherProcess import run_process
import PortableLauncherLog as launcher_log
import PortableReleaseNotes as release_notes

STORE_NAME = '.nh-player-updates'
# Each track selects its own verified package and plays with its own profile.
SELECTIONS = {'stable': 'current.json', 'beta': 'beta.json'}
PROFILES = {'stable': 'new-horizons-play', 'beta': 'new-horizons-play-beta'}
SELF_TEST = 'NH_PORTABLE_LAUNCHER_V2'
# Set when an older installed launcher handed over to this newer copy.
CODE_ROOT = None
DIGEST = re.compile(r'[0-9a-f]{64}')
MAX_IDENTITY = 2 * 1024 * 1024  # A release identity, which lists every packaged library.
# Two capped notes, JSON-escaped, plus the offer.
MAX_NOTES_RESPONSE = 512 * 1024
# The whole owned check child: interpreter start, one GitHub request and parsing.
# Play never waits for it.
CHECK_DEADLINE = 45
# A stalled GitHub request fails with its own error before that deadline.
REQUEST_TIMEOUT = 20
# Phases the check child reports, and how a timeout names the step still running.
CHECK_PHASES = {'launch': 'starting the update check', 'request': 'contacting GitHub',
                'release': 'checking the published release', 'notes': 'reading release notes'}
# The track the player last started the game on, beside the launcher log: shared by
# both tracks and outside the package, which an update replaces and may be read-only.
TRACK_MEMORY = 'launcher-track.json'
MAX_TRACK_MEMORY = 256
# The window shows the newest release banner it can verify. Each package ships its own: a
# untitled launcher variant, over which the window draws the title and status, or else the
# release banner itself, which carries its own title. A newer offered release may publish
# its launcher variant as BANNER_ASSET; it is verified like the package and cached per version.
BANNER = 'launcher-banner.jpg'
BANNER_ASSET = 'new-horizons-{}-launcher-banner.png'
BANNER_CACHE = 'launcher-banners'
MAX_BANNER_BYTES = 4 * 1024 * 1024
PNG_SIGNATURE = b'\x89PNG\r\n\x1a\n'


def plain(path, directory=False):
    """Reject linked path components before following a player update path."""
    for component in reversed(path.parents):
        if not stat.S_ISDIR(component.lstat().st_mode):
            raise OSError(f'Unexpected parent of {path.name}')
    mode = path.lstat().st_mode
    if not (stat.S_ISDIR(mode) if directory else stat.S_ISREG(mode)):
        raise OSError(f'Unexpected file type for {path.name}')
    return path


def small_json(path):
    with plain(path).open('rb') as source:
        value = source.read(8193)
    if len(value) > 8192:
        raise ValueError(f'Invalid size for {path.name}')
    return json.loads(value)


def version_text(path):
    value = small_json(path / 'config/newHorizonsVersion.json')['version']
    if version_key(value) is None:
        raise ValueError('Invalid product version')
    return value


def version(path):
    """The installed product version's semantic-version precedence key."""
    return version_key(version_text(path))


def package_channel(package):
    """The track a package was published on. Packages without the marker predate it and are stable."""
    try:
        with plain(package / 'BUILD-IDENTITY.json').open('rb') as source:
            data = source.read(MAX_IDENTITY + 1)
        identity = json.loads(data) if len(data) <= MAX_IDENTITY else None
    except (OSError, ValueError):
        return 'stable'
    return 'beta' if isinstance(identity, dict) and identity.get('release_channel') == 'beta' else 'stable'


def selected_package(store, selection):
    if not isinstance(selection, dict) or set(selection) != {'format', 'version', 'sha256'}:
        raise ValueError('Invalid installed update selection')
    digest = selection['sha256']
    if selection['format'] != 1 or not isinstance(digest, str) or not DIGEST.fullmatch(digest):
        raise ValueError('Invalid installed update identity')
    package = plain(store / 'releases' / digest / INSTALL_NAME, directory=True)
    if version_text(package) != selection['version']:
        raise ValueError('Installed update version differs from its selection')
    verify_player_files(package)
    return package


def atomic_selection(store, selection, name='current.json'):
    fd, filename = tempfile.mkstemp(prefix='.activate-', dir=store)
    staging = Path(filename)
    try:
        with os.fdopen(fd, 'w', encoding='utf-8') as stream:
            json.dump(selection, stream)
            stream.flush()
            os.fsync(stream.fileno())
        os.replace(staging, store / name)
    finally:
        staging.unlink(missing_ok=True)


def prepare_update(original, store, request, current, progress=None, cancel=None, channel='stable'):
    wanted = small_json(request)
    if not isinstance(wanted, dict) or not isinstance(wanted.get('version'), str):
        raise ValueError('Invalid update request')
    release = wanted['version']
    if version_key(release) is None:
        raise ValueError('Invalid requested version')
    if current is not None and version_key(release) <= version(current):
        return current
    worker = plain((CODE_ROOT or original) / 'PortableReleaseUpdate.py')
    prepared = run_worker(worker, store, request, progress=progress, cancel=cancel)
    selection = {'format': 1, 'version': prepared['version'], 'sha256': prepared['sha256']}
    if selection['version'] != release or selection['sha256'] != wanted.get('sha256'):
        raise ValueError('Prepared update differs from the accepted release')
    updated = selected_package(store, selection)
    # Run the same noninteractive version probe used for portable smoke checks.
    environment = dict(os.environ)
    environment['LD_LIBRARY_PATH'] = str(updated)
    environment.pop('LD_PRELOAD', None)
    environment.pop('LD_AUDIT', None)
    if progress:
        progress({'phase': 'probe'})
    started = time.monotonic()
    # The first start of a new executable can be slow on a busy system.
    probe = subprocess.run([str(updated / 'new-horizons'), '--version'], cwd=updated,
                           env=environment, check=False, capture_output=True, timeout=60)
    launcher_log.write(f'New client --version check exited with code {probe.returncode} '
                       f'in {int((time.monotonic() - started) * 1000)} ms')
    probe.check_returncode()
    if cancel is not None and cancel.is_set():
        raise InterruptedError('Update cancelled before activation')
    atomic_selection(store, selection, SELECTIONS[channel])
    return updated


def run_worker(worker, store, request, timeout=1800, progress=None, cancel=None):
    command = [sys.executable, str(worker), '--store', str(store), '--request', str(request)]
    if progress:
        command.append('--progress')
    def receive(line):
        try:
            value = json.loads(line)
        except ValueError:
            return
        if progress and isinstance(value, dict) and value.get('phase') in ('check', 'download', 'extract', 'verify'):
            progress(value)
    result = run_process(command, launcher_log.child_environment(), on_stderr=receive, cancel=cancel, timeout=timeout)
    launcher_log.write(f'Update worker exited with code {result.returncode}')
    if result.returncode:
        raise RuntimeError(result.stderr[-2000:] or 'Update verification failed')
    return json.loads(result.stdout)


def current_package(original, store, channel='stable'):
    """A track falls back to the original install when published on it; the other track starts empty."""
    fallback = original if package_channel(original) == channel else None
    try:
        return selected_package(store, small_json(store / SELECTIONS[channel]))
    except FileNotFoundError:
        return fallback
    except (OSError, ValueError, KeyError, TypeError):
        print(f'New Horizons: Could not open the selected {channel} update.', file=sys.stderr)
        return fallback


def choose_runtime(original, channel='stable'):
    store = original / STORE_NAME
    fallback = original if package_channel(original) == channel else None
    try:
        plain(original, directory=True)
        plain(original / 'BUILD-IDENTITY.json')
        status = plain(store, directory=True).stat()
        if status.st_uid != os.getuid() or status.st_mode & 0o077:
            return fallback
        return current_package(original, store, channel)
    except OSError:
        # A read-only installation or another launch can still play normally.
        return fallback


def track_baseline(original, channel):
    """The package an offer must be newer than: the installed stable, or the newer of both
    tracks for a beta. None when stable starts empty (a beta package): any stable is offered."""
    packages = [choose_runtime(original)] + ([choose_runtime(original, 'beta')] if channel == 'beta' else [])
    return max(filter(None, packages), key=version, default=None)


@contextmanager
def update_lock(original):
    store = original / STORE_NAME
    plain(original, directory=True)
    private_directory(store)
    descriptor = os.open(store / 'lock', os.O_RDWR | os.O_CREAT | os.O_NOFOLLOW, 0o600)
    with os.fdopen(descriptor, 'rb') as lock:
        info = os.fstat(lock.fileno())
        if not stat.S_ISREG(info.st_mode) or info.st_uid != os.getuid() or info.st_mode & 0o077:
            raise OSError('Update lock must be a private owned regular file')
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        yield store


def newest_beta(releases):
    """The newest published prerelease with a -beta.N version and a Linux package; never a stable release."""
    def eligible(release):
        return (isinstance(release, dict) and release.get('draft') is False and release.get('prerelease') is True
                and is_beta_version(release_version(release))
                and isinstance(release.get('assets'), list)
                and sum(isinstance(asset, dict) and isinstance(asset.get('name'), str)
                        and bool(ASSET_NAME.fullmatch(asset['name'])) for asset in release['assets']) == 1)
    candidates = [release for release in releases if eligible(release)]
    return max(candidates, key=lambda release: version_key(release_version(release)), default=None)


def check_release(current, opener=None, channel='stable', notes=None, banners=None):
    """notes, when given, maps wanted versions to None. The same response fills
    it with the plain notes of those versions and of the offer, and banners, when
    given, with the offer's launcher banner asset."""
    opener = opener or build_opener(ReleaseRedirects()).open
    launcher_log.phase('request')
    if channel == 'beta':
        releases = recent_releases(opener, timeout=REQUEST_TIMEOUT)
        release = newest_beta(releases)
    else:
        release = latest_release(opener, timeout=REQUEST_TIMEOUT)
        releases = [release]
    launcher_log.phase('release')
    offer = None if release is None else release_offer(current, release, channel)
    if notes is not None:
        launcher_log.phase('notes')
        notes.update(release_notes.retained(releases, {*notes, offer and offer['version']}))
    if banners is not None and offer:
        banners.update(release_banner(release, offer['version']) or {})
    return offer


def release_banner(release, version):
    """The offered release's launcher banner asset, held to the package's URL, size and digest rules; else None."""
    name = BANNER_ASSET.format(version)
    assets = release.get('assets') if isinstance(release, dict) else None
    found = [asset for asset in assets if isinstance(asset, dict) and asset.get('name') == name] \
        if isinstance(assets, list) else []
    if len(found) != 1:
        return None
    asset = found[0]
    digest, size = asset.get('digest'), asset.get('size')
    banner = {'version': version, 'url': asset.get('browser_download_url'), 'bytes': size,
              'sha256': digest[7:] if isinstance(digest, str) and digest.startswith('sha256:') else None}
    return banner if asset.get('state') == 'uploaded' and valid_banner(banner) else None


def valid_banner(banner):
    return (isinstance(banner, dict) and set(banner) == {'version', 'url', 'bytes', 'sha256'}
            and isinstance(banner['version'], str) and version_key(banner['version']) is not None
            and banner['url'] == RELEASE_ROOT + 'download/v' + banner['version'] + '/'
            + BANNER_ASSET.format(banner['version'])
            and type(banner['bytes']) is int and 0 < banner['bytes'] <= MAX_BANNER_BYTES
            and isinstance(banner['sha256'], str) and DIGEST.fullmatch(banner['sha256']) is not None)


def png_size(data):
    """Width and height of a plain 8-bit RGB or RGBA PNG of banner proportions; raises otherwise."""
    if len(data) < 33 or data[:8] != PNG_SIGNATURE or data[12:16] != b'IHDR':
        raise ValueError('The banner is not a PNG image')
    width, height = struct.unpack('>II', data[16:24])
    depth, colour, compression, filtering, interlace = data[24:29]
    if (depth != 8 or colour not in (2, 6) or compression or filtering or interlace not in (0, 1)
            or not (640 <= width <= 4096 and 320 <= height <= 2048 and 1.5 <= width / height <= 2.5)):
        raise ValueError('Unexpected banner image format')
    return width, height


def banner_cache():
    root = os.environ.get('XDG_CACHE_HOME', '')
    return (Path(root) if root.startswith('/') else Path.home() / '.cache') / 'new-horizons' / BANNER_CACHE


def download_banner(banner, opener=None):
    """Fetch a release's launcher banner from its own release asset, verify it and cache it."""
    if not valid_banner(banner):
        raise ValueError('Invalid banner asset')
    cache = banner_cache()
    target = cache / f"{banner['version']}-{banner['sha256']}.png"
    try:
        return cached_file(target)
    except OSError:
        pass
    opener = opener or build_opener(ReleaseRedirects()).open
    with open_https(banner['url'], opener, timeout=REQUEST_TIMEOUT) as response:
        data = response.read(banner['bytes'] + 1)
    if len(data) != banner['bytes'] or hashlib.sha256(data).hexdigest() != banner['sha256']:
        raise ValueError('The banner differs from its published digest')
    png_size(data)
    cache.parent.mkdir(mode=0o700, parents=True, exist_ok=True)
    private_directory(cache)
    descriptor, filename = tempfile.mkstemp(prefix='.banner-', dir=cache)
    staging = Path(filename)
    try:
        with os.fdopen(descriptor, 'wb') as stream:
            stream.write(data)
            stream.flush()
            os.fsync(stream.fileno())
        os.replace(staging, target)
    finally:
        staging.unlink(missing_ok=True)
    return target


def cached_file(path):
    """A cached banner whose name holds its version and digest; checked again on every use."""
    name = re.fullmatch(r'(.+)-([0-9a-f]{64})\.png', path.name)
    if name is None or version_key(name.group(1)) is None:
        raise OSError('Not a cached banner')
    with plain(path).open('rb') as source:
        data = source.read(MAX_BANNER_BYTES + 1)
    try:
        if len(data) > MAX_BANNER_BYTES or hashlib.sha256(data).hexdigest() != name.group(2):
            raise ValueError('Cached banner changed')
        png_size(data)
    except ValueError as error:
        raise OSError(str(error)) from None
    return path


def launcher_banner(code, installed):
    """The untitled artwork the window opens with: a cached banner of a release newer than the
    opening track's installed version, else the package's own. Missing art is None."""
    newest = None
    try:
        for path in plain(banner_cache(), directory=True).iterdir():
            try:
                version_text = cached_file(path).name.rsplit('-', 1)[0]
            except OSError:
                continue
            if installed and version_key(version_text) <= version_key(installed):
                path.unlink(missing_ok=True)  # The installed package now ships this art.
            elif newest is None or version_key(version_text) > version_key(newest.name.rsplit('-', 1)[0]):
                newest = path
    except OSError:
        pass
    if newest is not None:
        return newest
    try:
        return plain(code / BANNER)
    except OSError:
        return None


def newest_package(running, packages):
    """The newest of the running launcher's package and the installed ones: the package whose
    launcher, and so whose artwork, opens next time (newer_launcher)."""
    def precedence(package):
        try:
            return version(package)
        except (OSError, ValueError, KeyError, TypeError):
            return ()
    return max((running, *(package for package in packages if package)), key=precedence)


def release_offer(current, release, channel):
    if not isinstance(release, dict):
        raise ValueError('Invalid official release response')
    if release.get('draft') is not False or release.get('prerelease') is not (channel == 'beta'):
        raise ValueError('Expected a published beta' if channel == 'beta' else 'Expected an official stable release')
    wanted = release_version(release)
    if wanted is None or is_beta_version(wanted) != (channel == 'beta'):
        raise ValueError('Invalid official release version')
    if current is not None and version_key(wanted) <= version(current):
        return None
    assets = release.get('assets', [])
    if not isinstance(assets, list) or len(assets) > 128:
        raise ValueError('Invalid official release assets')
    candidates = [asset for asset in assets if isinstance(asset, dict)
                  and isinstance(asset.get('name'), str) and ASSET_NAME.fullmatch(asset['name'])]
    if len(candidates) != 1:
        raise ValueError('The latest release has no unambiguous Linux update package')
    asset = candidates[0]
    digest = asset.get('digest', '')
    if not isinstance(digest, str) or not digest.startswith('sha256:') or not DIGEST.fullmatch(digest[7:]):
        raise ValueError('The official release has no verified Linux package digest')
    offer = {'format': 1, 'version': wanted, 'name': asset['name'], 'url': asset.get('browser_download_url'),
             'bytes': asset.get('size'), 'sha256': digest[7:]}
    if channel == 'beta':
        offer.update(format=2, channel='beta')
    if type(offer['bytes']) is not int or not 0 < offer['bytes'] <= MAX_ARCHIVE_BYTES:
        raise ValueError('Invalid official package size')
    validate_release_metadata(offer, release)
    return offer


def check_release_bounded(current, cancel=None, channel='stable'):
    """A separate owned process bounds DNS and all I/O, not just each read."""
    offer = bounded_check(current, cancel, channel, (), 16384)
    if offer is not None and not isinstance(offer, dict):
        raise ValueError('Invalid update-check response')
    return offer


def check_release_notes_bounded(current, installed, cancel=None, channel='stable'):
    """The same check, also returning plain release notes of the installed and offered versions
    and the offered release's launcher banner asset, or None."""
    wanted = [installed] if installed else []
    result = bounded_check(current, cancel, channel, ('--notes-for', *wanted), MAX_NOTES_RESPONSE)
    if not isinstance(result, dict) or set(result) - {'banner'} != {'offer', 'notes'}:
        raise ValueError('Invalid update-check response')
    offer, notes, banner = result['offer'], result['notes'], result.get('banner')
    if offer is not None and not isinstance(offer, dict) or not isinstance(notes, dict):
        raise ValueError('Invalid update-check response')
    banner = banner if offer and valid_banner(banner) and banner['version'] == offer.get('version') else None
    return offer, {key: value for key, value in notes.items() if version_key(key) is not None
                   and isinstance(value, str) and len(value) <= release_notes.MAX_CHARS + 64}, banner


def bounded_check(current, cancel, channel, extra, limit, deadline=CHECK_DEADLINE):
    # Without a baseline the child takes any release; --package then only names this code.
    floor = ('--package', str(current)) if current else ('--package', str(Path(__file__).absolute().parent), '--any-version')
    command = [sys.executable, str(Path(__file__).absolute()), *floor, '--check-release', '--channel', channel, *extra]
    phase, errors = ['launch'], []
    def receive(line):
        try:
            value = json.loads(line)
        except ValueError:
            value = None
        if isinstance(value, dict) and value.get('phase') in CHECK_PHASES:
            phase[0] = value['phase']
        elif line.strip():
            errors.append(line)
    started = time.monotonic()
    launcher_log.write(f'Check child started for the {channel} track; deadline {deadline} s')
    try:
        result = run_process(command, launcher_log.child_environment(), on_stderr=receive, cancel=cancel,
                             timeout=deadline)
    except InterruptedError:
        if cancel is not None and cancel.is_set():
            launcher_log.write('Check stopped by the player')
            raise
        launcher_log.write(f'Check deadline of {deadline} s reached after {int((time.monotonic() - started) * 1000)} ms; '
                           f'the child was in phase {phase[0]} and was stopped')
        raise TimeoutError(f'Update check timed out while {CHECK_PHASES[phase[0]]} after {deadline} s. '
                           'You can still play the installed game.') from None
    launcher_log.write(f'Check child exited with code {result.returncode} after '
                       f'{int((time.monotonic() - started) * 1000)} ms')
    if result.returncode:
        raise RuntimeError(''.join(errors)[-1500:] or 'Could not check the official release')
    if len(result.stdout) > limit:
        raise ValueError('Update-check response exceeds the launcher limit')
    return json.loads(result.stdout)


def install_release(original, offer, progress=None, cancel=None):
    channel = offer.get('channel', 'stable')
    if channel not in CHANNELS:
        raise ValueError('Unknown release track')
    with update_lock(original) as store:
        descriptor, name = tempfile.mkstemp(prefix='.accepted-update-', suffix='.json', dir=store)
        request = Path(name)
        try:
            with os.fdopen(descriptor, 'w', encoding='utf-8') as stream:
                json.dump(offer, stream)
                stream.flush()
                os.fsync(stream.fileno())
            # Newer than the track's own package; an empty beta beats stable, an empty stable takes any.
            current = current_package(original, store, channel)
            if current is None and channel == 'beta':
                current = current_package(original, store)
            return prepare_update(original, store, request, current, progress, cancel, channel)
        finally:
            request.unlink(missing_ok=True)


def profile_path(channel='stable'):
    return Path(os.environ.get('XDG_DATA_HOME') or Path.home() / '.local/share') / PROFILES[channel]


def remembered_assets(channel):
    """The path a track's setup remembered, read without trusting its contents."""
    try:
        path = plain(profile_path(channel).with_name(PROFILES[channel] + '.setup') / 'original-assets.json')
        value = small_json(path)
        assets = value.get('assets') if isinstance(value, dict) else value
        return assets if isinstance(assets, str) and assets.startswith('/') else None
    except (OSError, ValueError):
        return None


def setup_command(package, forward=(), channel='stable'):
    command = [sys.executable, str(package / 'linux_assets_setup.py'),
               '--launcher', str(package / 'new-horizons-launch.sh'), '--client', str(package / 'new-horizons'),
               '--resources', str(package), '--profile', str(profile_path(channel))]
    # Beta keeps separate saves but reuses the stable original-game selection
    # until the player chooses a different folder for it. Setup validates it.
    if channel == 'beta' and '--select-assets' not in forward and remembered_assets('beta') is None:
        stable = remembered_assets('stable')
        if stable:
            command += ['--assets', stable]
    return [*command, *forward]


def remembered_track():
    """The track the player last pressed Play on, or None. The file's contents are never trusted."""
    try:
        with plain(launcher_log.log_directory() / TRACK_MEMORY).open('rb') as source:
            data = source.read(MAX_TRACK_MEMORY + 1)
        value = json.loads(data) if len(data) <= MAX_TRACK_MEMORY else None
    except (OSError, ValueError, RecursionError):
        return None
    if not isinstance(value, dict) or set(value) != {'format', 'track'} or type(value['format']) is not int:
        return None
    track = value['track']
    return track if value['format'] == 1 and isinstance(track, str) and track in SELECTIONS else None


def remember_track(channel):
    """Record the track the game starts on. A failure only loses the memory, never the start."""
    try:
        if channel not in SELECTIONS:
            raise ValueError('Unknown release track')
        directory = launcher_log.log_directory()
        directory.mkdir(mode=0o700, parents=True, exist_ok=True)
        plain(directory, directory=True)
        descriptor, filename = tempfile.mkstemp(prefix='.launcher-track-', dir=directory)
        staging = Path(filename)
        try:
            with os.fdopen(descriptor, 'w', encoding='utf-8') as stream:
                json.dump({'format': 1, 'track': channel}, stream)
                stream.flush()
                os.fsync(stream.fileno())
            os.replace(staging, directory / TRACK_MEMORY)
        finally:
            staging.unlink(missing_ok=True)
    except Exception as error:
        launcher_log.write(f'Could not remember the {channel} track: {launcher_log.describe_error(error)}')
        return False
    return True


def opening_track(original, packages):
    """The window opens on the track last played when this installation has it; else the package's own."""
    own, remembered = package_channel(original), remembered_track()
    if remembered is None or remembered == own:
        return own
    if packages.get(remembered) is None:
        launcher_log.write(f'The remembered {remembered} track is not installed here; opening on {own}')
        return own
    launcher_log.write(f'Opening on the remembered {remembered} track')
    return remembered


def automatic_checks(channel='stable'):
    try:
        path = plain(profile_path(channel) / 'config/vcmi/settings.json')
        with path.open('rb') as stream:
            data = stream.read(1024 * 1024 + 1)
        if len(data) > 1024 * 1024:
            raise ValueError('Settings file exceeds the launcher limit')
        return json.loads(data).get('general', {}).get('updateChecks') is not False
    except (OSError, ValueError, AttributeError):
        return True


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--package', type=Path, required=True)
    parser.add_argument('--check-release', action='store_true', help=argparse.SUPPRESS)
    parser.add_argument('--channel', choices=CHANNELS, default='stable', help=argparse.SUPPRESS)
    parser.add_argument('--notes-for', nargs='*', help=argparse.SUPPRESS)
    parser.add_argument('--any-version', action='store_true', help=argparse.SUPPRESS)
    parser.add_argument('--delegated', action='store_true', help=argparse.SUPPRESS)
    parser.add_argument('--self-test', action='store_true', help=argparse.SUPPRESS)
    parser.add_argument('arguments', nargs=argparse.REMAINDER)
    args = parser.parse_args(argv)
    forward = args.arguments[1:] if args.arguments[:1] == ['--'] else args.arguments
    original = args.package.absolute()
    if args.self_test:
        print(SELF_TEST)
        return 0
    if args.check_release:
        if forward:
            raise ValueError('Update checks do not accept game arguments')
        return check_child(None if args.any_version else original, args.channel, args.notes_for)
    if not forward:
        # The window's session log starts before a hand-over and records its self-test.
        code = Path(__file__).absolute().parent
        launcher_log.start_session()
        launcher_log.write_header(launcher_version(code), code)
    if args.delegated:
        global CODE_ROOT
        CODE_ROOT = Path(__file__).absolute().parent
    # A handed-over launcher looks again, because an older original knows only its own
    # track. Each step must be strictly newer, so the chain ends.
    newer = newer_launcher(original, CODE_ROOT or original)
    if newer:
        environment = launcher_log.child_environment()
        environment.pop('NH_PORTABLE_UPDATE_REQUEST', None)
        os.execve(sys.executable, [sys.executable, '-B', str(newer), '--package', str(original),
                                   '--delegated', '--', *forward], environment)
    # An installation plays its own track: a beta package plays the beta profile.
    own = package_channel(original)
    package = choose_runtime(original, own)
    if not forward:
        launcher_log.write(f'Installation {original} ({own} package); {own} plays {package}')
        from PortableLauncherWindow import run_window
        return run_window(original, package)
    environment = dict(os.environ)
    environment.pop('NH_PORTABLE_UPDATE_REQUEST', None)
    os.execve(sys.executable, setup_command(package, forward, own), environment)


def launcher_version(code):
    try:
        return version_text(code)
    except (OSError, ValueError, KeyError):
        return 'unknown'


def newer_launcher(original, current=None):
    """Hand over to the launcher inside the newest selected update of either track, so
    launcher improvements arrive with any update. current is the running launcher's package;
    only a strictly newer one takes over. A candidate with any doubt is passed over."""
    current = current or original
    try:
        running = version(current)
    except (OSError, ValueError, KeyError, TypeError) as error:
        launcher_log.write(f'This launcher has no readable version; keeping it: {launcher_log.describe_error(error)}')
        return None
    candidates = []
    for channel in CHANNELS:
        package = choose_runtime(original, channel)
        if package is None or package in (original, current):
            continue
        try:
            precedence = version(package)
        except (OSError, ValueError, KeyError, TypeError) as error:
            launcher_log.write(f'The selected {channel} update launcher is unavailable: '
                               f'{launcher_log.describe_error(error)}')
            continue
        if precedence > running:
            candidates.append((precedence, channel, package))
    for _, channel, package in sorted(candidates, reverse=True):
        code = package / 'PortableReleaseLauncher.py'
        if launcher_self_test(original, package, code):
            launcher_log.write(f'Handing over to the launcher of the selected {channel} update {launcher_version(package)}')
            return code
        launcher_log.write(f'Not handing over to the {channel} update launcher: its self-test did not pass')
    if candidates:
        launcher_log.write('No newer launcher is usable; keeping this launcher')
    return None


def launcher_self_test(original, package, code):
    started = time.monotonic()
    try:
        result = subprocess.run([sys.executable, '-B', str(plain(code)), '--package', str(original), '--self-test'],
                                cwd=package, capture_output=True, text=True, timeout=10, check=False)
    except (OSError, subprocess.SubprocessError) as error:
        launcher_log.write(f'Launcher self-test of {package} failed: {launcher_log.describe_error(error)}')
        return False
    passed = result.returncode == 0 and result.stdout.strip() == SELF_TEST
    launcher_log.write(f'Launcher self-test of {package} exited with code {result.returncode} in '
                       f'{int((time.monotonic() - started) * 1000)} ms; {"passed" if passed else "failed"}')
    return passed


def check_child(original, channel, notes_for):
    """The owned update-check process: one JSON answer on stdout, phases on stderr."""
    if notes_for is not None and (len(notes_for) > 2 or not all(version_key(value) for value in notes_for)):
        raise ValueError('Invalid release notes version')
    launcher_log.join_session('check', report_phases=True)
    started = time.monotonic()
    launcher_log.write(f'Check child pid {os.getpid()} running; Python {sys.version.split()[0]}, track {channel}')
    try:
        if notes_for is None:
            answer = check_release(original, channel=channel)
        else:
            notes, banner = dict.fromkeys(notes_for), {}
            offer = check_release(original, channel=channel, notes=notes, banners=banner)
            answer = {'offer': offer, 'notes': {key: value for key, value in notes.items() if value}}
            if banner:
                answer['banner'] = banner
    except Exception as error:
        launcher_log.write(f'Check failed after {int((time.monotonic() - started) * 1000)} ms: '
                           f'{launcher_log.describe_error(error)}')
        print(f'Could not check the official release: {launcher_log.describe_error(error)}', file=sys.stderr)
        return 1
    found = (answer.get('offer') if notes_for is not None else answer) or {}
    launcher_log.write(f'Check succeeded in {int((time.monotonic() - started) * 1000)} ms: '
                       + (f'version {found["version"]}' if found else 'nothing newer'))
    print(json.dumps(answer))
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
