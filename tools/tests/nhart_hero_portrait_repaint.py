"""Owner-approved repaint of seven hero portraits (2026-12-02).

The wave replaces the large 58x64 and small 48x32 portraits of Veyra, Lacus,
Orun, Fiur and Kalt (the Conflux HPL/HPS slots) and of Seth and Vulnavia under
unchanged resource names. Replaced portraits stay exact manifest rows in the
wave history with a typed proof, never pixels. The selected portraits are
opaque RGB and must not use a Heroes III/VCMI key colour.

The detail pass of 2026-12-08 replaced twelve of these portraits (all but
Fiur's); their rows remain exact history proven through that wave. The colour
grade of 2026-12-08 then replaced Fiur's pair directly and eleven detail rows.
"""
import hashlib
from io import BytesIO
import json
from functools import lru_cache
from pathlib import Path
from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
SELECTION = 'assets/new-horizons/hero-portrait-repaint-selections.json'
SELECTION_SHA256 = 'af82179851719bc5eae503f5c22ca9f52ce13384eb2ffb510f558c6b25ee4486'
WAVE_SHA256 = 'b36ac093e784d9d6d4d2760f357f1d36a13ab4328c7b2382bfc156b627436110'
LARGE, SMALL = (58, 64), (48, 32)
# resource: (hero, native size)
PORTRAITS = {
    'DATA/hpl000pl.png': ('core:pasis', LARGE), 'DATA/hps000pl.png': ('core:pasis', SMALL),
    'DATA/hpl003pl.png': ('core:lacus', LARGE), 'DATA/hps003pl.png': ('core:lacus', SMALL),
    'DATA/hpl004pl.png': ('core:monere', LARGE), 'DATA/hps004pl.png': ('core:monere', SMALL),
    'DATA/hpl006pl.png': ('core:fiur', LARGE), 'DATA/hps006pl.png': ('core:fiur', SMALL),
    'DATA/hpl007pl.png': ('core:kalt', LARGE), 'DATA/hps007pl.png': ('core:kalt', SMALL),
    'DATA/newHorizons/heroes/SethLarge.png': ('core:nimbus', LARGE),
    'DATA/newHorizons/heroes/SethSmall.png': ('core:nimbus', SMALL),
    'DATA/newHorizons/heroes/VulnaviaLarge.png': ('new-horizons:vulnavia', LARGE),
    'DATA/newHorizons/heroes/VulnaviaSmall.png': ('new-horizons:vulnavia', SMALL),
}
# Exact colours the renderer turns into transparency or shadow (clientsdl3 ScalableImage
# source palette; cyan is also the colour key of opaque RGB images).
KEY_COLOURS = frozenset({(0, 255, 255), (255, 150, 255), (255, 100, 255), (255, 50, 255),
                         (255, 0, 255), (255, 255, 0), (180, 0, 255), (0, 255, 0)})


def validate_wave(wave):
    payload = json.dumps(wave, sort_keys=True, separators=(',', ':')).encode()
    if hashlib.sha256(payload).hexdigest() != WAVE_SHA256:
        raise ValueError('Hero portrait repaint wave changed')


def portrait_repaint_wave(waves):
    matches = [wave for wave in waves if 'heroPortraitRepaint' in wave]
    if len(matches) != 1:
        raise ValueError('Missing or duplicate hero portrait repaint wave')
    validate_wave(matches[0])
    return matches[0]


def historical_payload(wave, replacement, payload):
    """Check the shipped replacement; the replaced portrait stays a typed proof, never pixels."""
    validate_wave(wave)
    current = replacement['current']
    if replacement not in wave['replacedEntries']:
        raise ValueError('Hero portrait repaint payload changed')
    if (len(payload), hashlib.sha256(payload).hexdigest()) != (current['size'], current['sha256']):
        # A later detail pass or colour grade may ship the successor of this row: prove that chain instead.
        from .nhart_hero_portrait_detail import detail_replacement_proof
        from .nhart_hero_portrait_grade import grade_replacement_proof
        if not (detail_replacement_proof(current, payload) or grade_replacement_proof(current, payload)):
            raise ValueError('Hero portrait repaint payload changed')
    return payload


@lru_cache(maxsize=1)
def shipping_wave():
    from .nhart_test_resources import later_art_waves
    return portrait_repaint_wave(later_art_waves())


def hero_portrait_replacement_proof(row, payload):
    wave = shipping_wave()
    for replacement in wave['replacedEntries']:
        if row == replacement['previous']:
            historical_payload(wave, replacement, payload)
            return True
    return False


def superseded_portrait(row):
    """The current replacement of a previously selected portrait row, or None."""
    for replacement in shipping_wave()['replacedEntries']:
        if replacement['previous'] == row:
            return replacement['current']
    return None


def _check_portrait(data, size):
    with Image.open(BytesIO(data)) as image:
        image.load()
        if (image.mode, image.size, image.info) != ('RGB', size, {}):
            raise ValueError('Hero portrait canvas or metadata changed')
        if any(colour in KEY_COLOURS for _, colour in image.getcolors(size[0] * size[1])):
            raise ValueError('Hero portrait uses a transparency key colour')


def validate_portrait_repaint(wave, entries, reader):
    from .nhart_hero_portrait_detail import shipped_row
    validate_wave(wave)
    payload = (ROOT / SELECTION).read_bytes()
    if hashlib.sha256(payload).hexdigest() != SELECTION_SHA256:
        raise ValueError('Hero portrait repaint provenance changed')
    record = json.loads(payload)
    selected = {row['resource']: row for row in record['entries']}
    lookup = {row['resource']: row for row in entries}
    replaced = [row['current']['resource'] for row in wave['replacedEntries']]
    if (wave['resources'] or replaced != sorted(PORTRAITS) or set(selected) != set(PORTRAITS)
            or wave['entryCount'] != wave['baselineCount']
            or wave['heroPortraitRepaint'] != [{'resources': [], 'replaced': replaced,
                                                'selectionRecordSha256': SELECTION_SHA256}]):
        raise ValueError('Incomplete hero portrait repaint family')
    for replacement in wave['replacedEntries']:
        previous, current = replacement['previous'], replacement['current']
        name = current['resource']
        row = selected[name]
        hero, size = PORTRAITS[name]
        if (lookup.get(name) != shipped_row(current) or previous['source'] != current['source']
                or previous['family'] != current['family']
                or previous['sha256'] != row['previousSha256'] or current['sha256'] != row['sha256']
                or current['origin'] != row['origin'] or current['selection'] != record['selection']
                or current['approval'] != record['approval'] or row['hero'] != hero
                or row['dimensions'] != list(size)):
            raise ValueError('Hero portrait repaint record changed')
        data = reader(name)
        historical_payload(wave, replacement, data)
        _check_portrait(data, size)
