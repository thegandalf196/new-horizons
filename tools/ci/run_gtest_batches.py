#!/usr/bin/env python3
"""Run a GoogleTest binary in suite batches so that one aborting case cannot hide the rest.

A debug-CRT assertion or an access violation ends the whole process. The batch that
contained it is resumed after the case that was running, which is reported as crashed.
The engine's test binaries need a profile of their own; each run here gets a temporary one.
Writes a Markdown summary to stdout and exits non-zero on any failed or crashed case.
"""
# SPDX-License-Identifier: GPL-2.0-or-later

import argparse
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

RESULT = re.compile(r'^\[ +(OK|FAILED|SKIPPED) +\] (\S+?)(?:, where .*)? \(\d+ ms\)\s*$')
RUN = re.compile(r'^\[ RUN {6}\] (\S+)\s*$')
MAX_FILTER = 8000
MAX_LISTED = 200


def list_tests(binary, cwd):
    """Suite name -> case names, without disabled cases."""
    output = subprocess.run([binary, '--gtest_list_tests'], cwd=cwd, capture_output=True,
                            text=True, errors='replace', check=True).stdout
    suites, suite = {}, None
    for line in output.splitlines():
        name = line.split('#', 1)[0].strip()
        if not name or line.startswith(('Running main', 'Note:')):
            continue
        if not line.startswith(' '):
            suite = name.rstrip('.')
            suites.setdefault(suite, [])
        elif suite and not any(part.startswith('DISABLED_') for part in (*suite.split('/'), name)):
            suites[suite].append(name)
    return {suite: cases for suite, cases in suites.items() if cases}


def batches(patterns):
    """Group filter patterns so that each command line stays short."""
    group, size = [], 0
    for pattern in patterns:
        if group and size + len(pattern) + 1 > MAX_FILTER:
            yield group
            group, size = [], 0
        group.append(pattern)
        size += len(pattern) + 1
    if group:
        yield group


def parse(output, results):
    """Record case results; return the last case that started without a result."""
    running = None
    for line in output.splitlines():
        started = RUN.match(line)
        if started:
            running = started.group(1)
            continue
        finished = RESULT.match(line)
        if finished:
            results[finished.group(2)] = finished.group(1)
            if finished.group(2) == running:
                running = None
    return running


def remaining(suites, pattern_suites, results):
    """Patterns for the cases of these suites that have no result yet."""
    patterns = []
    for suite in pattern_suites:
        cases = [f'{suite}.{case}' for case in suites[suite]]
        left = [case for case in cases if case not in results]
        if len(left) == len(cases):
            patterns.append(suite + '.*')
        else:
            patterns.extend(left)
    return patterns


def as_text(stream):
    # TimeoutExpired can carry bytes even when subprocess.run used text=True.
    if isinstance(stream, bytes):
        return stream.decode(errors='replace')
    return stream or ''


def run(args, profile):
    environment = dict(os.environ, NH_ISOLATED_PROFILE_ROOT=profile)
    # Leftover XDG directories would point outside the profile.
    for name in ('XDG_CONFIG_HOME', 'XDG_DATA_HOME', 'XDG_CACHE_HOME'):
        environment.pop(name, None)
    suites = list_tests(args.binary, args.cwd)
    results, queue = {}, [suite + '.*' for suite in suites]
    errors = []
    with open(args.log, 'w', encoding='utf-8', errors='replace') as log:
        while queue:
            group = next(batches(queue))
            queue = queue[len(group):]
            command = [args.binary, '--gtest_filter=' + ':'.join(group), '--gtest_color=no']
            try:
                process = subprocess.run(command, cwd=args.cwd, env=environment, capture_output=True, text=True,
                                         errors='replace', timeout=args.timeout)
                output, code = process.stdout + process.stderr, process.returncode
            except subprocess.TimeoutExpired as error:
                output = as_text(error.stdout) + as_text(error.stderr)
                code = None
            log.write(output)
            current = {}
            crashed = parse(output, current)
            results.update(current)
            if crashed is None:
                if code != 0 and not (code == 1 and 'FAILED' in current.values()):
                    reason = 'timeout' if code is None else f'exit code {code}'
                    message = f'Batch ended outside a case ({reason})'
                    errors.append(message)
                    print(message + ':\n' + '\n'.join(output.splitlines()[-10:]))
                continue
            results[crashed] = 'CRASHED' if code is not None else 'TIMEOUT'
            print(f'`{crashed}` ended the process (exit code {code}):\n```\n'
                  + '\n'.join(output.splitlines()[-10:]) + '\n```')
            group_suites = sorted({pattern.split('.', 1)[0] for pattern in group})
            queue = remaining(suites, group_suites, results) + queue
    return suites, results, errors


def summarize(suites, results, title, errors=()):
    expected = [f'{suite}.{case}' for suite, cases in suites.items() for case in cases]
    counts = {'OK': 0, 'FAILED': 0, 'SKIPPED': 0, 'CRASHED': 0, 'TIMEOUT': 0, 'MISSING': 0}
    problems = ['- ' + error for error in errors]
    if not expected:
        problems.append('- No eligible GoogleTest cases were discovered')
    for name in expected:
        status = results.get(name, 'MISSING')
        counts[status] += 1
        if status not in ('OK', 'SKIPPED'):
            problems.append(f'- {status}: `{name}`')
    lines = [f'## {title}', ', '.join(f'{key.lower()}: {value}' for key, value in counts.items())]
    lines += problems[:MAX_LISTED]
    if len(problems) > MAX_LISTED:
        lines.append(f'- and {len(problems) - MAX_LISTED} more')
    return '\n'.join(lines), not problems


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('binary', help='GoogleTest executable')
    parser.add_argument('--cwd', type=Path, default=None, help='Working directory for every run')
    parser.add_argument('--log', type=Path, required=True, help='Combined output of all runs')
    parser.add_argument('--timeout', type=int, default=1200, help='Seconds allowed for one batch')
    parser.add_argument('--title', default='GoogleTest results')
    args = parser.parse_args(argv)
    args.binary = str(Path(args.binary).resolve())
    # The binary may still hold a log open for a moment on Windows.
    with tempfile.TemporaryDirectory(prefix='nh-test-profile-', ignore_cleanup_errors=True) as profile:
        suites, results, errors = run(args, profile)
    summary, passed = summarize(suites, results, args.title, errors)
    print(summary)
    return 0 if passed else 1


if __name__ == '__main__':
    sys.exit(main())
