#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Pack a hosted Linux build in the layout of a local build's bin directory.

The archive holds BUILD-MANIFEST.json and bin/: the game, vcmitest, the shared
libraries, config, Mods and the test data, each as a regular file. A local build
links config and Mods to its checkout; here they are copied, so the build stands
alone. tools/ci/fetch_hosted_linux_build.py downloads and verifies the archive.
"""
import argparse
import hashlib
import io
import json
import os
from pathlib import Path
import re
import subprocess
import tarfile

from client_features import FILENAME as CLIENT_FEATURES

FORMAT = 1
MANIFEST = 'BUILD-MANIFEST.json'
SDL3_LIBRARIES = ('libSDL3.so.0', 'libSDL3_image.so.0', 'libSDL3_mixer.so.0', 'libSDL3_ttf.so.0')
PROGRAMS = ('new-horizons', 'libvcmi.so', 'vcmitest')
TREES = ('config', 'Mods', 'test')
OPTIONS = re.compile(r'^((?:ENABLE_|COPY_CONFIG|NH_UNITY)\w*|CMAKE_BUILD_TYPE|CMAKE_C(?:XX)?_FLAGS(?:_RELEASE)?):\w+=(.*)$', re.MULTILINE)


def archive_name(commit):
    return f'New-Horizons-Linux-build-{commit}.tar.gz'


def digest(path):
    result = hashlib.sha256()
    with open(path, 'rb') as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b''):
            result.update(block)
    return result.hexdigest()


def payload(build, sdl3):
    """Archive path -> source file. Links are followed; everything is a file."""
    binaries = build / 'bin'
    files = {'bin/' + name: binaries / name for name in (*PROGRAMS, CLIENT_FEATURES)}
    files.update({'bin/' + name: sdl3 / name for name in SDL3_LIBRARIES})
    for tree in TREES:
        root = (binaries / tree).resolve(strict=True)
        for path in root.rglob('*'):
            if path.is_symlink():
                raise RuntimeError(f'Unexpected link in {tree}: {path.relative_to(root)}')
            if path.is_file():
                files[f'bin/{tree}/{path.relative_to(root).as_posix()}'] = path
    missing = [name for name, path in files.items() if not path.is_file()]
    if missing:
        raise RuntimeError('The build is incomplete: ' + ', '.join(missing))
    return dict(sorted(files.items()))


def output_of(*command):
    return subprocess.run(command, check=True, capture_output=True, text=True).stdout


def linked_packages(files):
    """Versions of the distribution packages whose libraries the build loads."""
    environment = dict(os.environ, LC_ALL='C')
    libraries = set()
    for name in PROGRAMS:
        listing = subprocess.run(['ldd', files['bin/' + name]], check=True, capture_output=True,
                                 text=True, env=environment).stdout
        libraries.update(re.findall(r'=> (/(?:usr/)?lib\S+)', listing))
    packages = {}
    for library in libraries:
        # dpkg records some libraries under /lib and some under /usr/lib.
        for candidate in (library, os.path.realpath(library), library.removeprefix('/usr')):
            found = subprocess.run(['dpkg-query', '--search', candidate], capture_output=True, text=True).stdout
            if found:
                package = found.split(': ')[0].split(',')[0]
                packages[package] = output_of('dpkg-query', '--show', '--showformat=${Version}', package)
                break
    return dict(sorted(packages.items()))


def manifest_for(commit, build, files):
    cache = (build / 'CMakeCache.txt').read_text()
    compiler = re.search(r'^CMAKE_CXX_COMPILER:\w+=(.*)$', cache, re.MULTILINE).group(1)
    system = dict(re.findall(r'^(\w+)="?([^"\n]*)"?$', Path('/etc/os-release').read_text(), re.MULTILINE))
    return {
        'format': FORMAT,
        'commit': commit,
        'compiler': output_of(compiler, '--version').splitlines()[0],
        'system': system.get('PRETTY_NAME'),
        'options': dict(sorted(OPTIONS.findall(cache))),
        'packages': linked_packages(files),
        'files': {name: {'sha256': digest(path), 'bytes': path.stat().st_size,
                         'executable': os.access(path, os.X_OK) and name.count('/') == 1}
                  for name, path in files.items()},
    }


def write_archive(output, manifest, files):
    archive = output / archive_name(manifest['commit'])

    def member(name, size, executable=False):
        info = tarfile.TarInfo(name)
        info.size = size
        info.mode = 0o755 if executable else 0o644
        return info

    # Members are built by hand, so a hard-linked input is still a whole file.
    with tarfile.open(archive, 'x:gz', compresslevel=6) as tar:
        data = (json.dumps(manifest, indent=1) + '\n').encode()
        tar.addfile(member(MANIFEST, len(data)), io.BytesIO(data))
        for name, path in files.items():
            record = manifest['files'][name]
            with open(path, 'rb') as stream:
                tar.addfile(member(name, record['bytes'], record['executable']), stream)
    return archive


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--build', type=Path, required=True, help='CMake build directory')
    parser.add_argument('--sdl3', type=Path, required=True, help='directory of the SDL3 libraries')
    parser.add_argument('--commit', required=True)
    parser.add_argument('--output', type=Path, required=True, help='existing directory for the archive')
    arguments = parser.parse_args()
    if not re.fullmatch('[0-9a-f]{40}', arguments.commit):
        parser.error('--commit must be a full lowercase commit hash')
    files = payload(arguments.build, arguments.sdl3)
    if arguments.commit.encode() not in files['bin/libvcmi.so'].read_bytes():
        raise RuntimeError('libvcmi.so does not carry the given commit')
    manifest = manifest_for(arguments.commit, arguments.build, files)
    archive = write_archive(arguments.output, manifest, files)
    print(f'{archive.name}: {len(files)} files, {archive.stat().st_size / 2**20:.0f} MiB, '
          f'built with {manifest["compiler"]} on {manifest["system"]}')


if __name__ == '__main__':
    main()
