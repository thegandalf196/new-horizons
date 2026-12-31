#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Download a hosted Linux build and make it ready for local games.

Finds the successful run of the "New Horizons Linux build" workflow for exactly
the given commit (or the commit a branch points at now), downloads its archive,
checks every file against the manifest, checks that this machine resolves every
library, and freezes the game into a private snapshot store. Nothing is
installed and no selected playable build changes.

The new directory OUTPUT/<commit>/ holds:
  bin/       game, vcmitest, libraries, config, Mods and test data
  store/     the frozen snapshot-<candidate>
  candidate  one line, "<candidate> <commit>", as the game scripts read it

Needs the GitHub CLI, signed in (gh auth login).
"""
import argparse
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import re
import shlex
import shutil
import subprocess
import sys
import tarfile
import tempfile
import zipfile

from pack_hosted_linux_build import FORMAT, MANIFEST, PROGRAMS, SDL3_LIBRARIES, archive_name, digest

REPOSITORY = 'thegandalf196/new-horizons'
WORKFLOW = 'new-horizons-linux-build.yml'
SNAPSHOT_TOOL = Path(__file__).with_name('linux_playable_snapshot.py')


def fail(message):
    raise RuntimeError(message)


def gh_json(path):
    result = subprocess.run(['gh', 'api', path], capture_output=True, text=True)
    if result.returncode:
        fail(f'GitHub request failed for {path}: {result.stderr.strip()}')
    return json.loads(result.stdout)


def resolve_commit(repository, reference):
    if re.fullmatch('[0-9a-f]{40}', reference):
        return reference
    if not re.fullmatch(r'[A-Za-z0-9][A-Za-z0-9._/-]*', reference) or '..' in reference:
        fail(f'Not a commit or branch name: {reference}')
    return gh_json(f'repos/{repository}/commits/{reference}')['sha']


def successful_run(repository, commit):
    runs = gh_json(f'repos/{repository}/actions/workflows/{WORKFLOW}/runs?head_sha={commit}&per_page=100')['workflow_runs']
    matching = [run for run in runs if run['head_sha'] == commit
                and run['head_repository']['full_name'] == repository]
    for run in sorted(matching, key=lambda run: run['created_at'], reverse=True):
        if run['conclusion'] == 'success':
            return run
    states = ', '.join(f"{run['id']} {run['conclusion'] or run['status']}" for run in matching) or 'no run'
    fail(f'No successful hosted build of {commit} ({states})')


def build_artifact(repository, run, commit):
    name = f'New-Horizons-Linux-build-{commit}'
    found = [artifact for artifact in gh_json(f"repos/{repository}/actions/runs/{run['id']}/artifacts?per_page=100")['artifacts']
             if artifact['name'] == name and not artifact['expired']]
    if len(found) != 1:
        fail(f"Run {run['id']} has no downloadable {name}; run the workflow again")
    return found[0]


def download(repository, artifact, target):
    with open(target, 'xb') as stream:
        result = subprocess.run(['gh', 'api', f"repos/{repository}/actions/artifacts/{artifact['id']}/zip"],
                                stdout=stream, stderr=subprocess.PIPE)
    if result.returncode:
        fail('Artifact download failed: ' + result.stderr.decode(errors='replace').strip())
    if artifact.get('digest') and artifact['digest'] != 'sha256:' + digest(target):
        fail('The downloaded artifact differs from the digest GitHub recorded')


def unpack(package, commit, directory):
    """Extract only the plain files the manifest names, each one matching it."""
    with zipfile.ZipFile(package) as outer:
        if outer.namelist() != [archive_name(commit)]:
            fail('The artifact does not hold exactly the archive of this commit')
        with outer.open(archive_name(commit)) as stream, tarfile.open(fileobj=stream, mode='r|gz') as tar:
            manifest = None
            seen = set()
            for member in tar:
                if manifest is None:
                    if member.name != MANIFEST or not member.isreg():
                        fail('The archive does not start with its manifest')
                    data = tar.extractfile(member).read()
                    manifest = json.loads(data)
                    if manifest['format'] != FORMAT or manifest['commit'] != commit:
                        fail(f"The archive was built from {manifest['commit']}, not {commit}")
                    (directory / MANIFEST).write_bytes(data)
                    continue
                name = PurePosixPath(member.name)
                record = manifest['files'].get(member.name)
                if (record is None or member.name in seen or not member.isreg() or name.is_absolute()
                        or '..' in name.parts or name.parts[0] != 'bin'):
                    fail('Unexpected archive member: ' + member.name)
                seen.add(member.name)
                target = directory / name
                target.parent.mkdir(parents=True, exist_ok=True)
                checksum = hashlib.sha256()
                with open(target, 'xb') as output:
                    source = tar.extractfile(member)
                    while block := source.read(1024 * 1024):
                        checksum.update(block)
                        output.write(block)
                if checksum.hexdigest() != record['sha256']:
                    fail('Damaged file: ' + member.name)
                target.chmod(0o755 if record['executable'] else 0o644)
    if manifest is None or seen != set(manifest['files']):
        fail('The archive lacks files of its manifest')
    return manifest


def verify_directory(directory, commit):
    """Check a build unpacked by an earlier call."""
    manifest = json.loads((directory / MANIFEST).read_text())
    if manifest['commit'] != commit:
        fail(f'{directory} holds another commit')
    actual = {path.relative_to(directory).as_posix() for path in (directory / 'bin').rglob('*') if not path.is_dir()}
    if actual != set(manifest['files']):
        fail(f'{directory}/bin has missing or added files')
    for name, record in manifest['files'].items():
        if (directory / name).is_symlink() or digest(directory / name) != record['sha256']:
            fail(f'{directory}/{name} has changed')
    return manifest


def require_commit_in_binary(binaries, commit):
    if commit.encode() not in (binaries / 'libvcmi.so').read_bytes():
        fail('libvcmi.so does not carry this commit')


def require_libraries(binaries):
    environment = dict(os.environ, LC_ALL='C', LD_LIBRARY_PATH=str(binaries))
    environment.pop('LD_PRELOAD', None)
    problems = []
    for name in (*PROGRAMS, *SDL3_LIBRARIES):
        result = subprocess.run(['ldd', str(binaries / name)], capture_output=True, text=True, env=environment)
        lines = [line.strip() for line in (result.stdout + result.stderr).splitlines() if 'not found' in line]
        if result.returncode and not lines:
            lines = [f'ldd exit code {result.returncode}: {result.stderr.strip()}']
        problems += [f'{name}: {line}' for line in lines]
    if problems:
        fail('This machine cannot load the build:\n  ' + '\n  '.join(problems))


def freeze(binaries, store):
    command = [sys.executable, str(SNAPSHOT_TOOL), 'freeze', '--no-promote', '--client', str(binaries / 'new-horizons'),
               '--resources', str(binaries), '--store', str(store)]
    for name in SDL3_LIBRARIES:
        command += ['--runtime-library', str(binaries / name)]
    result = subprocess.run(command, capture_output=True, text=True)
    if result.returncode:
        fail('Freezing failed; use the tool of a checkout with the same artwork manifest: ' + result.stderr.strip())
    return Path(result.stdout.splitlines()[-1]).name.removeprefix('snapshot-')


def outside_checkouts(output):
    output = output.expanduser().absolute()
    for parent in (output, *output.parents):
        if (parent / '.git').exists():
            fail(f'{output} lies inside the checkout {parent}')
    return output


def remove(directory):
    """Delete our own temporary directory, including a read-only snapshot in it."""
    for path in [directory, *directory.rglob('*')]:
        if path.is_dir() and not path.is_symlink():
            path.chmod(0o700)
    shutil.rmtree(directory)


def fetch(repository, reference, output):
    output = outside_checkouts(output)
    commit = resolve_commit(repository, reference)
    final = output / commit
    if final.exists():
        verify_directory(final, commit)
        require_libraries(final / 'bin')
        return final
    run = successful_run(repository, commit)
    artifact = build_artifact(repository, run, commit)
    output.mkdir(parents=True, exist_ok=True)
    temporary = Path(tempfile.mkdtemp(prefix='.fetch-', dir=output))
    try:
        package = temporary / 'artifact.zip'
        download(repository, artifact, package)
        unpack(package, commit, temporary)
        package.unlink()
        require_commit_in_binary(temporary / 'bin', commit)
        require_libraries(temporary / 'bin')
        (temporary / 'store').mkdir()
        candidate = freeze(temporary / 'bin', temporary / 'store')
        (temporary / 'candidate').write_text(f'{candidate} {commit}\n')
        temporary.chmod(0o755)
        temporary.rename(final)
    except BaseException:
        remove(temporary)
        raise
    return final


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('reference', help='commit hash or branch, such as ci/my-change')
    parser.add_argument('--output', type=Path, required=True, help='directory outside every checkout')
    parser.add_argument('--repository', default=REPOSITORY)
    arguments = parser.parse_args()
    try:
        directory = fetch(arguments.repository, arguments.reference, arguments.output)
        candidate, commit = (directory / 'candidate').read_text().split()
    except (RuntimeError, OSError, KeyError, ValueError, tarfile.TarError, zipfile.BadZipFile) as error:
        parser.exit(2, f'Hosted Linux build: {error}\n')
    print(directory)
    print(shlex.join(['--store', str(directory / 'store'), '--candidate', candidate, '--revision', commit]))


if __name__ == '__main__':
    main()
