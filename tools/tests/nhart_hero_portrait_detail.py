"""Owner-selected 75% detail pass of six hero portraits (2026-12-08).

The wave replaces the large 58x64 and small 48x32 portraits of Vulnavia, Seth,
Veyra, Lacus, Orun and Kalt under unchanged resource names. Their 2026-12-02
repaint rows stay exact history with a typed proof, never pixels; Fiur keeps
its 2026-12-02 portrait. The selected portraits are opaque RGB and must not use
a Heroes III/VCMI key colour.

The colour and lighting grade of 2026-12-08 replaced eleven of these rows (all
but Vulnavia's large portrait); they remain exact history proven through that wave.
"""
import hashlib
import json
from functools import lru_cache
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SELECTION = 'assets/new-horizons/hero-portrait-detail-selections.json'
SELECTION_SHA256 = '9be45380b46ef491380f560a3ce7ab41b09033bfb29c9cdffcdb2e0782e9ebf6'
WAVE_SHA256 = '8e7ddd7bd1395f4e9339afe9444afdf5f68a59530e8826abc72f210498b76263'
PREVIOUS_SELECTION = 'assets/new-horizons/hero-portrait-repaint-selections.json'
DETAILED = ('core:pasis', 'core:lacus', 'core:monere', 'core:kalt', 'core:nimbus', 'new-horizons:vulnavia')


def portraits():
    """The twelve slots of the six heroes, from the 2026-12-02 repaint table."""
    from .nhart_hero_portrait_repaint import PORTRAITS
    return {name: slot for name, slot in PORTRAITS.items() if slot[0] in DETAILED}


def validate_wave(wave):
    payload = json.dumps(wave, sort_keys=True, separators=(',', ':')).encode()
    if hashlib.sha256(payload).hexdigest() != WAVE_SHA256:
        raise ValueError('Hero portrait detail wave changed')


def portrait_detail_wave(waves):
    matches = [wave for wave in waves if 'heroPortraitDetailPass' in wave]
    if len(matches) != 1:
        raise ValueError('Missing or duplicate hero portrait detail wave')
    validate_wave(matches[0])
    return matches[0]


@lru_cache(maxsize=1)
def shipping_wave():
    from .nhart_test_resources import later_art_waves
    return portrait_detail_wave(later_art_waves())


def historical_payload(wave, replacement, payload):
    """Check the shipped replacement; the replaced portrait stays a typed proof, never pixels."""
    validate_wave(wave)
    current = replacement['current']
    if replacement not in wave['replacedEntries']:
        raise ValueError('Hero portrait detail payload changed')
    if (len(payload), hashlib.sha256(payload).hexdigest()) != (current['size'], current['sha256']):
        # The later colour grade may ship the successor of this row: prove that chain instead.
        from .nhart_hero_portrait_grade import grade_replacement_proof
        if not grade_replacement_proof(current, payload):
            raise ValueError('Hero portrait detail payload changed')
    return payload


def detail_replacement_proof(row, payload):
    """True when this pass replaced `row` and `payload` is its shipped successor."""
    wave = shipping_wave()
    for replacement in wave['replacedEntries']:
        if row == replacement['previous']:
            historical_payload(wave, replacement, payload)
            return True
    return False


def shipped_row(row):
    """The manifest row now shipped for a 2026-12-02 portrait row, through the later colour grade."""
    from .nhart_hero_portrait_grade import shipped_row as graded_row
    for replacement in shipping_wave()['replacedEntries']:
        if replacement['previous'] == row:
            return graded_row(replacement['current'])
    return graded_row(row)


def validate_portrait_detail(wave, entries, reader):
    from .nhart_hero_portrait_repaint import _check_portrait
    from .nhart_hero_portrait_grade import shipped_row as graded_row
    validate_wave(wave)
    payload = (ROOT / SELECTION).read_bytes()
    if hashlib.sha256(payload).hexdigest() != SELECTION_SHA256:
        raise ValueError('Hero portrait detail provenance changed')
    record = json.loads(payload)
    previous_record = json.loads((ROOT / PREVIOUS_SELECTION).read_bytes())
    earlier = {row['resource']: row for row in previous_record['entries']}
    selected = {row['resource']: row for row in record['entries']}
    lookup = {row['resource']: row for row in entries}
    expected = portraits()
    replaced = [row['current']['resource'] for row in wave['replacedEntries']]
    if (wave['resources'] or replaced != sorted(expected) or set(selected) != set(expected)
            or len(lookup) != len(entries) or wave['entryCount'] != wave['baselineCount']
            or wave['heroPortraitDetailPass'] != [{'resources': [], 'replaced': replaced,
                                                   'selectionRecordSha256': SELECTION_SHA256}]
            or record['previousSelection'] != {'record': PREVIOUS_SELECTION,
                                               'selection': previous_record['selection'],
                                               'approval': previous_record['approval']}
            or wave['approval'] != record['approval']):
        raise ValueError('Incomplete hero portrait detail family')
    for replacement in wave['replacedEntries']:
        previous, current = replacement['previous'], replacement['current']
        name = current['resource']
        row = selected[name]
        hero, size = expected[name]
        if (lookup.get(name) != graded_row(current) or set(replacement) != {'previous', 'current'}
                or previous['resource'] != name or previous['source'] != current['source']
                or previous['family'] != current['family']
                or previous['sha256'] != row['previousSha256'] or previous['sha256'] == current['sha256']
                or previous['sha256'] != earlier[name]['sha256']
                or previous['selection'] != previous_record['selection']
                or previous['approval'] != previous_record['approval']
                or current['sha256'] != row['sha256'] or current['origin'] != row['origin']
                or current['selection'] != record['selection'] or current['approval'] != record['approval']
                or row['hero'] != hero or row['dimensions'] != list(size) or row['mode'] != 'RGB'):
            raise ValueError('Hero portrait detail record changed')
        data = reader(name)
        historical_payload(wave, replacement, data)
        _check_portrait(data, size)
