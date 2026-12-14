"""Finite source-consumer projections; historical artwork approvals stay exact."""
import hashlib
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
RECORD = 'assets/new-horizons/runtime-art-source-transitions.json'
RECORD_SHA256 = 'b39c75647b44f4879f7e60b95571f9929a08c198e20bf3c8f0196447d0c77488'


SPECIALTY = 'lib/entities/hero/NewHorizonsSpecialtyArtwork.h'
SPECIALTY_SHA256 = 'd53e8b83e9de31bcc8d3271e55a65f922f1f266e9c7b7a9c2431137bb19e472a'


def specialty_transition(record, source):
    """Remove the exact identity table, including the later Elandris row."""
    if hashlib.sha256(source.encode()).hexdigest() != SPECIALTY_SHA256:
        raise ValueError('Unrecognized specialty artwork consumer')
    start = source.index('/// Named specialty identities')
    end = source.index('/// Presentation only.', start)
    if hashlib.sha256((source[:start] + source[end:]).encode()).hexdigest() != record['currentSha256']:
        raise ValueError('Unexpected predecessor of the specialty identity table')
    return {**record, 'currentSha256': SPECIALTY_SHA256,
            'changes': [*record['changes'], {'after': source[start:end], 'before': ''}]}


def source_records():
    payload = (ROOT / RECORD).read_bytes()
    if hashlib.sha256(payload).hexdigest() != RECORD_SHA256:
        raise ValueError('Artwork source transition metadata changed')
    records = json.loads(payload)['files']
    records[SPECIALTY] = specialty_transition(records[SPECIALTY], (ROOT / SPECIALTY).read_text())
    return records


def historical_source(path, source):
    """Reverse only selected exact blocks, retaining unrelated source bytes."""
    record = source_records().get(path)
    if record is None:
        raise ValueError('Unknown artwork source transition')
    if hashlib.sha256(source.encode()).hexdigest() == record['historicalSha256']:
        return source
    return reverse_changes(source, record['changes'])


def reverse_changes(source, changes):
    historical = source
    for change in reversed(changes):
        if historical.count(change['after']) != 1:
            raise ValueError('Current artwork source binding changed')
        historical = historical.replace(change['after'], change['before'], 1)
    return historical


def read_historical_source(path):
    source = (ROOT / path).read_text()
    record = source_records()[path]
    if hashlib.sha256(source.encode()).hexdigest() != record['currentSha256']:
        raise ValueError('Unrecognized current artwork consumer')
    historical = historical_source(path, source)
    if hashlib.sha256(historical.encode()).hexdigest() != record['historicalSha256']:
        raise ValueError('Artwork consumer historical projection changed')
    return historical
