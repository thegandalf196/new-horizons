"""Charge creature-ability icon (2026-12-08): one new NHART resource bound to JOUSTING.

Cavaliers, Champions and the matching commander ability used to show the Charge!
Order art (SPRITES/NH_charge_icon.png) on their ability card. The wave adds
SPRITES/NH_ability_charge.png, a transparent 44x44 icon in the NH_ability_* set,
and config/bonuses.json binds JOUSTING to it. The wave replaces no earlier row,
and the Order's own resources are unchanged. The exact selection record pins
hashes, provenance and approval.
"""
from io import BytesIO
import hashlib
import json
from pathlib import Path
import sys

from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
SELECTION = 'assets/new-horizons/charge-ability-icon-selection.json'
SELECTION_SHA256 = '14e000aa2438e4c8ddff6c8f83b1cab1260f2fc1254f86963897dd6f2b7ddbcd'
WAVE_SHA256 = 'b358c7f3507818c7ac42363bd281d5bd8001f64a55e93562dab3335a48fc1304'
RESOURCE = 'SPRITES/NH_ability_charge.png'
ICON = 'NH_ability_charge.png'
FAMILY = 'builtin-skills-perks-orders-and-ui'
SOURCE = 'Mods/new-horizons/Images/' + ICON
# Renderer key colours (docs/NH_ART_ASSET_SPECIFICATIONS.md#renderer-key-colours).
KEYS = {(0, 255, 255), (255, 150, 255), (255, 100, 255), (255, 50, 255), (255, 0, 255), (255, 255, 0),
        (180, 0, 255), (0, 255, 0)}


def charge_ability_wave(waves):
    matches = [wave for wave in waves if 'chargeAbilityArtwork' in wave]
    if len(matches) != 1:
        raise ValueError('Missing or duplicate Charge ability icon wave')
    payload = json.dumps(matches[0], sort_keys=True, separators=(',', ':')).encode()
    if hashlib.sha256(payload).hexdigest() != WAVE_SHA256:
        raise ValueError('Charge ability icon wave changed')
    return matches[0]


def jousting_icon(bonuses_text=None):
    sys.path.insert(0, str(ROOT / 'tools'))
    from import_new_horizons_spell_art import parse_jsonc
    text = (ROOT / 'config/bonuses.json').read_text() if bonuses_text is None else bonuses_text
    return parse_jsonc(text)['JOUSTING']['graphics']['icon']


def check_icon(data):
    image = Image.open(BytesIO(data))
    if image.format != 'PNG' or image.mode != 'RGBA' or image.size != (44, 44):
        raise ValueError('Charge ability icon is not a 44x44 RGBA PNG')
    alpha = image.getchannel('A')
    box = alpha.getbbox()
    if not box or min(box[:2]) < 2 or max(box[2:]) > 42 or any(
            alpha.getpixel(corner) for corner in ((0, 0), (43, 0), (0, 43), (43, 43))):
        raise ValueError('Charge ability icon leaves the transparent inset')
    pixels = image.get_flattened_data() if hasattr(image, 'get_flattened_data') else image.getdata()
    if any(a and (r, g, b) in KEYS for r, g, b, a in pixels):
        raise ValueError('Charge ability icon uses a renderer key colour')


def validate_charge_ability_icon(wave, entries, reader, binding=None):
    charge_ability_wave([wave])
    payload = (ROOT / SELECTION).read_bytes()
    if hashlib.sha256(payload).hexdigest() != SELECTION_SHA256:
        raise ValueError('Charge ability icon provenance changed')
    record = json.loads(payload)
    rows = [row for row in entries if row['family'] == FAMILY and row['resource'] == RESOURCE]
    if (wave['resources'] != [RESOURCE] or wave['replacedEntries'] or wave['entryCount'] != wave['baselineCount'] + 1
            or [row['resource'] for row in record['entries']] != [RESOURCE] or record['bonus'] != 'JOUSTING'
            or wave['chargeAbilityArtwork'] != [{'id': 'JOUSTING', 'resources': [RESOURCE], 'family': FAMILY,
                                                 'selectionRecordSha256': SELECTION_SHA256}]
            or wave['approval'] != record['approval'] or len(rows) != 1):
        raise ValueError('Incomplete Charge ability icon wave')
    if (jousting_icon() if binding is None else binding) != ICON:
        raise ValueError('JOUSTING is not bound to the selected Charge ability icon')
    meta, row = rows[0], record['entries'][0]
    data = reader(RESOURCE)
    if (hashlib.sha256(data).hexdigest() != row['sha256'] or meta['sha256'] != row['sha256']
            or meta['size'] != len(data) or meta['source'] != SOURCE
            or (meta['selection'], meta['approval'], meta['origin'])
            != (record['selection'], record['approval'], record['origin'])
            or row['dimensions'] != [44, 44] or row['mode'] != 'RGBA'):
        raise ValueError('Charge ability icon bytes or provenance changed')
    check_icon(data)
