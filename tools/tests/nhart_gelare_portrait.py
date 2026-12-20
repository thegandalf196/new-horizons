"""Owner-selected Elandris (core:gelare, formerly Gelare) portrait (2026-12-08): a from-scratch repaint, added as new NHART resources.

Elandris keeps imageIndex 142, which the stock PortraitsLarge/PortraitsSmall
descriptors bind to HPL006EL and HPS006EL. The wave adds DATA/hpl006el.png and
DATA/hps006el.png over the unchanged external originals; it replaces no
earlier NHART row. The portraits are opaque RGB without a Heroes III/VCMI key
colour, and the exact selection record pins hashes, provenance and approval.
"""
import hashlib
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SELECTION = 'assets/new-horizons/gelare-portrait-selection.json'
SELECTION_SHA256 = '900804487351abe4bb6821e3460bbe7b54549ad63d8d9051ac3c17387d69d0ac'
WAVE_SHA256 = '5d322e82453ceafad3e953218160fcfd11aa67875ee21e6ebba9759a60aecc41'
PORTRAITS = {'DATA/hpl006el.png': (58, 64), 'DATA/hps006el.png': (48, 32)}
FAMILY = 'gelare-portrait-runtime'
SOURCE_STEM = 'Mods/new-horizons/Images/ConfluxHeroes/'


def gelare_portrait_wave(waves):
    matches = [wave for wave in waves if 'gelarePortraitArtwork' in wave]
    if len(matches) != 1:
        raise ValueError('Missing or duplicate Gelare portrait wave')
    payload = json.dumps(matches[0], sort_keys=True, separators=(',', ':')).encode()
    if hashlib.sha256(payload).hexdigest() != WAVE_SHA256:
        raise ValueError('Gelare portrait wave changed')
    return matches[0]


def validate_gelare_portrait(wave, entries, reader):
    from .nhart_hero_portrait_repaint import _check_portrait
    gelare_portrait_wave([wave])
    payload = (ROOT / SELECTION).read_bytes()
    if hashlib.sha256(payload).hexdigest() != SELECTION_SHA256:
        raise ValueError('Gelare portrait provenance changed')
    record = json.loads(payload)
    lookup = {row['resource']: row for row in entries}
    names = list(PORTRAITS)
    if (wave['resources'] != names or wave['replacedEntries'] or wave['entryCount'] != wave['baselineCount'] + 2
            or [row['resource'] for row in record['entries']] != names or record['hero'] != 'core:gelare'
            or wave['gelarePortraitArtwork'] != [{'id': record['hero'], 'resources': names, 'family': FAMILY,
                                                  'selectionRecordSha256': SELECTION_SHA256}]
            or wave['approval'] != record['approval']
            or sum(row['family'] == FAMILY for row in entries) != len(names)):
        raise ValueError('Incomplete Gelare portrait pair')
    for row in record['entries']:
        name = row['resource']
        meta = lookup.get(name, {})
        data = reader(name)
        if (hashlib.sha256(data).hexdigest() != row['sha256'] or meta.get('sha256') != row['sha256']
                or meta.get('size') != len(data) or meta.get('family') != FAMILY
                or (meta.get('selection'), meta.get('approval'), meta.get('origin'))
                != (record['selection'], record['approval'], record['origin'])
                or meta.get('source') != SOURCE_STEM + name
                or row['dimensions'] != list(PORTRAITS[name]) or row['mode'] != 'RGB'):
            raise ValueError('Gelare portrait bytes or provenance changed')
        _check_portrait(data, PORTRAITS[name])
