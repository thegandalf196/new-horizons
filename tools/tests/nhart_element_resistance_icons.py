"""Elemental Resistances panel icons (2026-12-16 selection, provisional).

One additive NHART wave adds the Water, Fire, Air and Earth glyphs of the
creature window's Elemental Resistances panel as
SPRITES{,2X,3X,4X}/stackWindow/NH_iconElement<Element>.png: monochrome gold
icons the size of the stock stat-row icons (17x19 at 1x) with their 2x, 3x and
4x drawings. The wave replaces no earlier row. The selection record pins
hashes, sizes, provenance and approval.
"""
from io import BytesIO
import hashlib
import json
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
SELECTION = 'assets/new-horizons/element-resistance-icon-selection.json'
SELECTION_SHA256 = '9d148cc5e753a538b972319e838558bc4653fc5c507b8f699c3947fbefa9418d'
WAVE_SHA256 = '6262254c6c9c66b722299f03b8d4a07d80f6d3469d1f44706135a23b58021f48'
FAMILY = 'builtin-skills-perks-orders-and-ui'
ELEMENTS = ('Water', 'Fire', 'Air', 'Earth')
SCALES = {'SPRITES': 1, 'SPRITES2X': 2, 'SPRITES3X': 3, 'SPRITES4X': 4}
PANEL_SOURCE = 'client/windows/CreatureElementalResistancePanel.cpp'
# Renderer key colours (docs/NH_ART_ASSET_SPECIFICATIONS.md#renderer-key-colours).
KEYS = {(0, 255, 255), (255, 150, 255), (255, 100, 255), (255, 50, 255), (255, 0, 255), (255, 255, 0),
        (180, 0, 255), (0, 255, 0)}


def resources():
    return [f'{prefix}/stackWindow/NH_iconElement{element}.png' for prefix in SCALES for element in ELEMENTS]


def element_resistance_wave(waves):
    matches = [wave for wave in waves if 'elementResistanceArtwork' in wave]
    if len(matches) != 1:
        raise ValueError('Missing or duplicate Elemental Resistances icon wave')
    payload = json.dumps(matches[0], sort_keys=True, separators=(',', ':')).encode()
    if hashlib.sha256(payload).hexdigest() != WAVE_SHA256:
        raise ValueError('Elemental Resistances icon wave changed')
    return matches[0]


def check_icon(data, scale):
    image = Image.open(BytesIO(data))
    if image.format != 'PNG' or image.mode != 'RGBA' or image.size != (17 * scale, 19 * scale):
        raise ValueError('Element icon is not an RGBA PNG of the stat-icon size')
    if not image.getchannel('A').getbbox():
        raise ValueError('Element icon is empty')
    pixels = image.get_flattened_data() if hasattr(image, 'get_flattened_data') else image.getdata()
    if any(a and (r, g, b) in KEYS for r, g, b, a in pixels):
        raise ValueError('Element icon uses a renderer key colour')


def validate_element_resistance_icons(wave, entries, reader, panel_text=None):
    element_resistance_wave([wave])
    payload = (ROOT / SELECTION).read_bytes()
    if hashlib.sha256(payload).hexdigest() != SELECTION_SHA256:
        raise ValueError('Elemental Resistances icon provenance changed')
    record = json.loads(payload)
    names = resources()
    if (wave['resources'] != names or wave['replacedEntries'] or wave['entryCount'] != wave['baselineCount'] + len(names)
            or [row['resource'] for row in record['entries']] != names
            or wave['elementResistanceArtwork'] != [
                {'id': element.upper(), 'resources': [name for name in names if name.endswith(f'NH_iconElement{element}.png')],
                 'family': FAMILY, 'selectionRecordSha256': SELECTION_SHA256} for element in ELEMENTS]
            or wave['approval'] != record['approval'] or 'provisional' not in record['approval']):
        raise ValueError('Incomplete Elemental Resistances icon wave')
    panel = (ROOT / PANEL_SOURCE).read_text() if panel_text is None else panel_text
    if 'stackWindow/NH_iconElement' not in panel:
        raise ValueError('The Elemental Resistances panel does not load its icons')
    for row in record['entries']:
        metas = [meta for meta in entries if meta['family'] == FAMILY and meta['resource'] == row['resource']]
        data = reader(row['resource'])
        scale = SCALES[row['resource'].split('/', 1)[0]]
        if (len(metas) != 1 or hashlib.sha256(data).hexdigest() != row['sha256'] or metas[0]['sha256'] != row['sha256']
                or metas[0]['size'] != len(data) or metas[0]['source'] != 'Mods/new-horizons/Images/' + row['resource']
                or metas[0]['approval'] != record['approval'] or metas[0]['origin'] != record['origin']
                or row['dimensions'] != [17 * scale, 19 * scale] or row['mode'] != 'RGBA'):
            raise ValueError('Element icon bytes or provenance changed: ' + row['resource'])
        check_icon(data, scale)
