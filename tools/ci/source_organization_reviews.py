"""Age unresolved source reviews independently of native or rendered acceptance."""
from __future__ import annotations

from datetime import UTC, date, datetime
import json
from pathlib import Path
import subprocess

from source_organization_inventory import git


PENDING_REVIEW_STATUSES = {
    'AUTHOR_GENERATED_PENDING_INDEPENDENT_REVIEW',
    'AUTHOR_GENERATED_PENDING_INTEGRATOR_REVIEW_NO_NATIVE_ACCEPTANCE',
    'AUTHOR_RECORDED_EXACT_SOURCE_PENDING_INDEPENDENT_REVIEW',
    'PENDING_INDEPENDENT_EXACT_SOURCE_REVIEW',
    'PROPOSED_AWAITING_INDEPENDENT_REVIEW',
}


def pending_keys(baseline: dict) -> set[tuple[str, str]]:
    result = set()
    for section in ('units', 'manual_functions'):
        for key, record in baseline.get(section, {}).items():
            status = record.get('review_status', '')
            if not isinstance(status, str):
                raise ValueError(f'{section} {key}: review_status must be a string')
            if status.strip().upper() in PENDING_REVIEW_STATUSES:
                result.add((section, key))
    return result


def baseline_history(root: Path, path: str):
    """Newest first. Limit history to this baseline on the integration branch."""
    if git(root, 'rev-parse', '--is-shallow-repository').strip() != b'false':
        raise ValueError('Pending review age requires full Git history. Fetch without a depth limit.')
    log = git(root, '--literal-pathspecs', 'log', '--first-parent', '--format=%ct',
              '--no-abbrev', '--no-renames', '--no-color', '--no-notes', '--no-show-signature',
              '--diff-merges=first-parent', '--raw', '--', path)
    # Each change supplies a UTC timestamp and one raw diff for the selected path.
    lines = iter(line for line in log.splitlines() if line)
    for stamp in lines:
        _, _, _, identifier, action = next(lines, b'').partition(b'\t')[0].split()
        if action == b'D':
            break
        yield datetime.fromtimestamp(int(stamp), UTC).date(), identifier
        if action == b'A':
            break


def read_baseline(reader, identifier: bytes) -> dict:
    reader.stdin.write(identifier + b'\n')
    reader.stdin.flush()
    header = reader.stdout.readline().split()
    if len(header) != 3 or header[:2] != [identifier, b'blob']:
        raise ValueError('Missing historical baseline blob')
    data = reader.stdout.read(int(header[2]))
    if reader.stdout.read(1) != b'\n':
        raise ValueError('Truncated historical baseline blob')
    return json.loads(data)


def pending_review_errors(root: Path, path: str, baseline: dict, max_days: int,
                          *, today: date | None = None) -> list[str]:
    """Find the start of each uninterrupted run even with nonmonotonic commit dates."""
    active = pending_keys(baseline)
    if not active:
        return []
    today = today or datetime.now(UTC).date()
    # A new working-tree transition has no committed age yet. Neither a different
    # pending label nor a new review identifier resolves an existing review.
    since = dict.fromkeys(active, today)
    with subprocess.Popen(['git', '-C', str(root), 'cat-file', '--batch'],
                          stdin=subprocess.PIPE, stdout=subprocess.PIPE) as reader:
        for day, identifier in baseline_history(root, path):
            active.intersection_update(pending_keys(read_baseline(reader, identifier)))
            if not active:
                break
            since.update(dict.fromkeys(active, day))
        reader.stdin.close()
        if reader.wait():
            raise ValueError('Git failed to read baseline history')

    errors = []
    for (section, key), day in sorted(since.items()):
        if day > today:
            errors.append(f'{section} {key}: future pending review date {day}')
        elif (today - day).days > max_days:
            errors.append(f'{section} {key}: review pending since {day} (limit {max_days} days)')
    return errors
