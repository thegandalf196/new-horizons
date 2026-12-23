#!/usr/bin/env python3
"""Make the release asset that carries a Windows build's debug symbols.

The Windows workflow retains the PDBs of the shipped modules as an artifact for
90 days. A release keeps them for as long as it exists: this packs the downloaded
artifact as ``New-Horizons-Windows-x64-<revision>-symbols.zip``, an asset of its
own beside the player archive. Nothing in it runs, and no launcher installs it.

Before packing it checks that the artifact is complete and unchanged, that it
belongs to the player archive being released, and that no symbol file names a
personal home or profile folder.
"""
# SPDX-License-Identifier: GPL-2.0-or-later

import argparse
import hashlib
import json
import re
import sys
import zipfile
from pathlib import Path

from binary_privacy import PATTERNS

MANIFEST = 'SYMBOLS.json'
# What both launchers accept as the player's Windows update; the symbols must never match it.
PLAYER_ARCHIVE = re.compile(r'New-Horizons-Windows-x64-[a-f0-9]{12}\.zip\Z')
# The account GitHub's hosted Windows runners build under, and the short name Windows
# gives its folder in the linker's temporary paths. Neither names a person.
SERVICE_ACCOUNTS = frozenset(('runneradmin', 'runner~1'))
CHUNK = 8 << 20
OVERLAP = 1 << 10
FIXED_TIME = (1980, 1, 1, 0, 0, 0)


def asset_name(revision):
    name = f'New-Horizons-Windows-x64-{revision[:12]}-symbols.zip'
    if PLAYER_ARCHIVE.match(name):
        raise RuntimeError('The symbols asset name could be taken for the player archive')
    return name


def sha256(path):
    digest = hashlib.sha256()
    with open(path, 'rb') as stream:
        for block in iter(lambda: stream.read(1 << 20), b''):
            digest.update(block)
    return digest.hexdigest()


def profile_owner(text):
    """The account a matched home or profile path belongs to."""
    parts = [part for part in re.split(r'[\\/]', text) if part]
    return parts[-1] if parts else ''


def personal_paths(path):
    """Count home or profile paths in a file that belong to anyone but a build service.

    The file is read in overlapping pieces, as text of one and of two bytes per
    character, so a symbol file of any size is inspected in bounded memory. The
    paths themselves are never returned or printed.
    """
    personal = service = 0
    seen = set()
    with open(path, 'rb') as stream:
        base = 0
        carry = b''
        while True:
            block = stream.read(CHUNK)
            if not block:
                break
            data = carry + block
            start = base - len(carry)
            views = [(data.decode('latin-1'), 1, 0)]
            for shift in (0, 1):
                payload = data[shift:shift + ((len(data) - shift) // 2) * 2]
                views.append((payload.decode('utf-16-le', errors='replace'), 2, shift))
            for text, width, shift in views:
                for pattern in PATTERNS.values():
                    for match in pattern.finditer(text):
                        key = (start + shift + match.start() * width, width)
                        if key in seen:
                            continue
                        seen.add(key)
                        if profile_owner(match.group(0)).lower() in SERVICE_ACCOUNTS:
                            service += 1
                        else:
                            personal += 1
            # Positions before the kept tail cannot be reported again.
            seen = {key for key in seen if key[0] >= start + len(data) - OVERLAP}
            carry = data[-OVERLAP:]
            base += len(block)
    return personal, service


def checked_artifact(directory, player_archive=None):
    """Return (manifest, files) for a complete artifact that matches what ships."""
    directory = Path(directory)
    manifest_path = directory / MANIFEST
    if directory.is_symlink() or not directory.is_dir() or manifest_path.is_symlink() or not manifest_path.is_file():
        raise RuntimeError('Not a symbols artifact: ' + MANIFEST + ' is missing')
    manifest = json.loads(manifest_path.read_text(encoding='utf-8'))
    revision = manifest.get('sourceRevision') if isinstance(manifest, dict) else None
    modules = manifest.get('modules') if isinstance(manifest, dict) else None
    if (manifest.get('format') != 1 or not isinstance(revision, str) or not re.fullmatch(r'[0-9a-f]{40}', revision)
            or not isinstance(modules, list) or not modules):
        raise RuntimeError('Unsupported or incomplete ' + MANIFEST)
    expected = {}
    for entry in modules:
        name = entry.get('symbols') if isinstance(entry, dict) else None
        if (not isinstance(name, str) or not re.fullmatch(r'[A-Za-z0-9][A-Za-z0-9._-]{0,120}\.pdb', name)
                or name in expected or not isinstance(entry.get('module'), str)
                or not re.fullmatch(r'[0-9a-f]{64}', str(entry.get('symbolsSha256')))
                or not re.fullmatch(r'[0-9a-f]{64}', str(entry.get('moduleSha256')))):
            raise RuntimeError('Invalid module record in ' + MANIFEST)
        expected[name] = entry
    present = sorted(path for path in directory.rglob('*') if not path.is_dir())
    if any(path.is_symlink() for path in present) or {path.relative_to(directory).as_posix() for path in present} != set(expected) | {MANIFEST}:
        raise RuntimeError('The artifact holds other files than its manifest lists')
    for name, entry in expected.items():
        if sha256(directory / name) != entry['symbolsSha256']:
            raise RuntimeError('Changed symbol file: ' + name)
    if player_archive is not None:
        player_archive = Path(player_archive)
        if not PLAYER_ARCHIVE.match(player_archive.name) or revision[:12] != player_archive.name[len('New-Horizons-Windows-x64-'):][:12]:
            raise RuntimeError('The player archive is not the build these symbols were written for')
        with zipfile.ZipFile(player_archive) as package:
            shipped = {}
            for info in package.infolist():
                if info.filename.lower().endswith(('.exe', '.dll')):
                    with package.open(info) as stream:
                        digest = hashlib.sha256()
                        for block in iter(lambda: stream.read(1 << 20), b''):
                            digest.update(block)
                    shipped[info.filename] = digest.hexdigest()
        for entry in expected.values():
            # Packaging moves modules to other folders, so the file name and the content decide.
            file_name = entry['module'].rsplit('/', 1)[-1]
            matches = [digest for name, digest in shipped.items() if name.rsplit('/', 1)[-1] == file_name]
            if entry['moduleSha256'] not in matches:
                raise RuntimeError('The player archive ships a different ' + entry['module'])
    return manifest, [MANIFEST] + sorted(expected)


def package(directory, output_dir, player_archive=None):
    directory, output_dir = Path(directory), Path(output_dir)
    manifest, files = checked_artifact(directory, player_archive)
    service = 0
    for name in files:
        personal, accepted = personal_paths(directory / name)
        if personal:
            raise RuntimeError(f'{name} names a personal home or profile folder {personal} times; do not publish it')
        service += accepted
    target = output_dir / asset_name(manifest['sourceRevision'])
    if target.exists():
        raise RuntimeError('The symbols asset already exists: ' + target.name)
    output_dir.mkdir(parents=True, exist_ok=True)
    partial = target.with_name(target.name + '.partial')
    try:
        with zipfile.ZipFile(partial, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as archive:
            for name in files:
                info = zipfile.ZipInfo(target.name[:-len('.zip')] + '/' + name, FIXED_TIME)
                info.compress_type = zipfile.ZIP_DEFLATED
                info.external_attr = 0o644 << 16
                with open(directory / name, 'rb') as source, archive.open(info, 'w', force_zip64=True) as sink:
                    for block in iter(lambda: source.read(1 << 20), b''):
                        sink.write(block)
        partial.replace(target)
    finally:
        partial.unlink(missing_ok=True)
    return target, service


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--symbols-dir', required=True, help='Downloaded New-Horizons-Windows-x64-symbols-<commit> artifact')
    parser.add_argument('--player-archive', help='The New-Horizons-Windows-x64-<revision>.zip being released')
    parser.add_argument('--output-dir', required=True, help='Folder of staged release assets')
    args = parser.parse_args(argv)
    try:
        target, service = package(args.symbols_dir, args.output_dir, args.player_archive)
    except (OSError, ValueError, RuntimeError, zipfile.BadZipFile) as error:
        print(f'Could not package debug symbols: {error}', file=sys.stderr)
        return 1
    print(f'{sha256(target)}  {target.name}')
    print(f'No personal home or profile paths; {service} paths of the hosted build account.', file=sys.stderr)
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
