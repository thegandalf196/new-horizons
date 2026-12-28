#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Compiler-cache handoff between runs of the hosted build workflows.

The cache travels as a workflow artifact, not through actions/cache: Actions
caches are scoped to a ref, so the short-lived ci/<name>-<sha> check branches
could never read beta's cache, and each of their saves pushed beta's entries out
of the repository's 10 GB cache budget.

select  Choose earlier runs whose artifact to restore:
        1. the newest run of the same commit (a beta push of a commit that a
           ci/ check already built, or a rerun);
        2. otherwise the newest beta run, plus, on ci/<name>-<sha>, the newest
           run of an earlier ci/<name>-* check of the same change;
        3. failing both, the newest run of any branch.
        With --branch-first (the Linux build, whose ci/<name> branches keep
        their name) the newest run of the same branch goes before step 2.
trim    After the build, delete cache entries this run neither read nor wrote,
        so the artifact holds exactly the current object set.
"""

import argparse
import json
import os
import re
import sys
import urllib.request
from pathlib import Path


def artifacts(repository, name, token):
    url = f'https://api.github.com/repos/{repository}/actions/artifacts?name={name}&per_page=100'
    request = urllib.request.Request(url, headers={
        'Accept': 'application/vnd.github+json',
        'Authorization': f'Bearer {token}',
        'X-GitHub-Api-Version': '2022-11-28',
    })
    with urllib.request.urlopen(request, timeout=60) as response:
        return json.load(response)['artifacts']


def choose(candidates, sha, branch, current_run, branch_first=False):
    usable = [artifact for artifact in candidates
              if not artifact.get('expired') and artifact.get('workflow_run')
              and artifact['workflow_run'].get('id') != current_run]
    usable.sort(key=lambda artifact: artifact['created_at'], reverse=True)

    def newest(predicate):
        return next((artifact['workflow_run']['id'] for artifact in usable
                     if predicate(artifact['workflow_run'])), None)

    same_commit = newest(lambda run: run.get('head_sha') == sha)
    if same_commit:
        return [same_commit]
    same_branch = newest(lambda run: run.get('head_branch') == branch) if branch_first else None
    if same_branch:
        return [same_branch]
    chosen = [newest(lambda run: run.get('head_branch') == 'beta')]
    match = re.fullmatch(r'(ci/.+-)[0-9a-f]{7,40}', branch)
    if match:
        prefix = match.group(1)
        chosen.append(newest(lambda run: (run.get('head_branch') or '').startswith(prefix)
                             and re.fullmatch(r'[0-9a-f]{7,40}', run['head_branch'][len(prefix):])))
    chosen = [run for run in dict.fromkeys(chosen) if run]
    # A first beta run, or one after a quiet spell, still starts from the newest cache.
    return chosen or [run for run in [newest(lambda run: True)] if run]


def select(arguments):
    try:
        runs = choose(artifacts(arguments.repository, arguments.name, os.environ['GH_TOKEN']),
                      arguments.sha, arguments.branch, arguments.run_id, arguments.branch_first)
    except Exception as error:  # A cold build is slower, never wrong.
        print(f'::warning::No compiler cache selected: {error}')
        runs = []
    print('Restoring the compiler cache of runs:', ' '.join(map(str, runs)) or 'none (cold build)')
    with open(os.environ['GITHUB_OUTPUT'], 'a', encoding='utf-8') as output:
        output.write(f'primary={runs[0] if runs else ""}\n')
        output.write(f'secondary={runs[1] if len(runs) > 1 else ""}\n')


def trim(arguments):
    mark = Path(arguments.mark).stat().st_mtime
    kept = removed = kept_bytes = 0
    for path in Path(arguments.directory).rglob('*'):
        if not path.is_file():
            continue
        status = path.stat()
        if status.st_mtime < mark:
            path.unlink()
            removed += 1
        else:
            kept += 1
            kept_bytes += status.st_size
    print(f'Compiler cache: kept {kept} entries ({kept_bytes / 2**30:.2f} GiB) used by this run, '
          f'removed {removed} older entries')


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(dest='command', required=True)
    chooser = commands.add_parser('select')
    chooser.add_argument('--repository', required=True)
    chooser.add_argument('--name', required=True)
    chooser.add_argument('--sha', required=True)
    chooser.add_argument('--branch', required=True)
    chooser.add_argument('--run-id', type=int, required=True)
    chooser.add_argument('--branch-first', action='store_true')
    chooser.set_defaults(handler=select)
    trimmer = commands.add_parser('trim')
    trimmer.add_argument('directory')
    trimmer.add_argument('mark', help='file touched after the restore and before the first compile')
    trimmer.set_defaults(handler=trim)
    arguments = parser.parse_args()
    arguments.handler(arguments)


if __name__ == '__main__':
    sys.exit(main())
