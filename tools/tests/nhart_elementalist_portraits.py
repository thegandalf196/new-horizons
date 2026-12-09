"""Owner-selected Conflux Elementalist portraits (2026-12-08), added as new NHART resources.

Luna (candidate A, her Heroes II look), Inteus (A), Aenain (A) and Grindan (C,
made rougher, with a gold front tooth) keep their imageIndex 136, 140, 141 and
143, which the stock PortraitsLarge/PortraitsSmall descriptors bind to HPL/HPS
000EL, 004EL, 005EL and 007EL. One additive wave adds the eight
DATA/hp?00?el.png overrides over the unchanged external originals and replaces
no earlier NHART row. The portraits are opaque RGB without a Heroes III/VCMI key
colour; the exact selection record pins hashes, provenance, selection and
approval.
"""
import hashlib
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SELECTION = 'assets/new-horizons/elementalist-portrait-selections.json'
SELECTION_SHA256 = 'ab37e36f6c9affb5ba53d471dfb00febaaeb57e48182a9b288e3dfc16d483891'
WAVE_SHA256 = '072506f7baa19755a00bddcd8a53b3d81f5bfeafd2fa91474e39281804bafdf8'
HEROES = {'core:luna': ('000', 'A'), 'core:inteus': ('004', 'A'), 'core:aenain': ('005', 'A'),
          'core:grindan': ('007', 'C R2 with a gold front tooth')}
SIZES = {'l': (58, 64), 's': (48, 32)}
FAMILY = 'elementalist-hero-portraits'
SOURCE_STEM = 'Mods/new-horizons/Images/ConfluxHeroes/'


def resources(stem):
    return ['DATA/hp%s%sel.png' % (slot, stem) for slot in SIZES]


def portraits():
    return {name: SIZES[name[7]] for stem, _ in HEROES.values() for name in resources(stem)}


def elementalist_portrait_wave(waves):
    matches = [wave for wave in waves if 'elementalistPortraitArtwork' in wave]
    if len(matches) != 1:
        raise ValueError('Missing or duplicate Elementalist portrait wave')
    payload = json.dumps(matches[0], sort_keys=True, separators=(',', ':')).encode()
    if hashlib.sha256(payload).hexdigest() != WAVE_SHA256:
        raise ValueError('Elementalist portrait wave changed')
    return matches[0]


def validate_elementalist_portraits(wave, entries, reader):
    from .nhart_hero_portrait_repaint import _check_portrait
    elementalist_portrait_wave([wave])
    payload = (ROOT / SELECTION).read_bytes()
    if hashlib.sha256(payload).hexdigest() != SELECTION_SHA256:
        raise ValueError('Elementalist portrait provenance changed')
    record = json.loads(payload)
    lookup = {row['resource']: row for row in entries}
    names = list(portraits())
    rows = [{'id': hero, 'candidate': candidate, 'resources': resources(stem), 'family': FAMILY,
             'selectionRecordSha256': SELECTION_SHA256} for hero, (stem, candidate) in HEROES.items()]
    if (wave['resources'] != names or wave['replacedEntries'] or wave['entryCount'] != wave['baselineCount'] + len(names)
            or wave['elementalistPortraitArtwork'] != rows or wave['approval'] != record['approval']
            or [(hero['hero'], hero['candidate']) for hero in record['heroes']]
            != [(hero, candidate) for hero, (_, candidate) in HEROES.items()]
            or record['selectedBy'] != 'owner' or record['selectedOn'] != '2026-12-08'
            or record['selection'] == record['approval']
            or sum(row['family'] == FAMILY for row in entries) != len(names)):
        raise ValueError('Incomplete Elementalist portrait set')
    for hero in record['heroes']:
        stem = HEROES[hero['hero']][0]
        if [row['resource'] for row in hero['entries']] != resources(stem):
            raise ValueError('Elementalist portrait record changed')
        for row in hero['entries']:
            name = row['resource']
            meta = lookup.get(name, {})
            data = reader(name)
            if (hashlib.sha256(data).hexdigest() != row['sha256'] or meta.get('sha256') != row['sha256']
                    or meta.get('size') != len(data) or meta.get('family') != FAMILY
                    or (meta.get('selection'), meta.get('approval'), meta.get('origin'))
                    != (record['selection'], record['approval'], hero['origin'])
                    or meta.get('source') != SOURCE_STEM + name
                    or row['dimensions'] != list(SIZES[name[7]]) or row['mode'] != 'RGB'):
                raise ValueError('Elementalist portrait bytes or provenance changed')
            _check_portrait(data, SIZES[name[7]])
