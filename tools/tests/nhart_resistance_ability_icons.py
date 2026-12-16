"""Magic Shot and Spell Grounding creature-ability icons (2026-12-14 selection).

One additive NHART wave adds SPRITES/NH_ability_magic_shot.png and
SPRITES/NH_ability_spell_grounding.png, transparent 44x44 icons in the
NH_ability_* set, and config/bonuses.json binds MAGIC_SHOT and SPELL_GROUNDING
to them. The wave replaces no earlier row. The selection record pins hashes,
the candidate each icon was toned from, provenance and approval.
"""
from io import BytesIO
import hashlib
import json
from pathlib import Path
import sys

from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
SELECTION = 'assets/new-horizons/resistance-ability-icon-selection.json'
SELECTION_SHA256 = 'de9d4e4d03b7ccf6453399056ee6dfbac3a37901b8fd25a2cf23e3b280ba8646'
WAVE_SHA256 = '253bae63fdedcbcb1262ce2e7947098b9b6436ec16a9fec9c05a5bcccba03608'
FAMILY = 'builtin-skills-perks-orders-and-ui'
ICONS = {'MAGIC_SHOT': 'NH_ability_magic_shot.png', 'SPELL_GROUNDING': 'NH_ability_spell_grounding.png'}
# Renderer key colours (docs/NH_ART_ASSET_SPECIFICATIONS.md#renderer-key-colours).
KEYS = {(0, 255, 255), (255, 150, 255), (255, 100, 255), (255, 50, 255), (255, 0, 255), (255, 255, 0),
        (180, 0, 255), (0, 255, 0)}


def resistance_ability_wave(waves):
    matches = [wave for wave in waves if 'resistanceAbilityArtwork' in wave]
    if len(matches) != 1:
        raise ValueError('Missing or duplicate Magic Shot and Spell Grounding icon wave')
    payload = json.dumps(matches[0], sort_keys=True, separators=(',', ':')).encode()
    if hashlib.sha256(payload).hexdigest() != WAVE_SHA256:
        raise ValueError('Magic Shot and Spell Grounding icon wave changed')
    return matches[0]


def bound_icons(bonuses_text=None):
    sys.path.insert(0, str(ROOT / 'tools'))
    from import_new_horizons_spell_art import parse_jsonc
    bonuses = parse_jsonc((ROOT / 'config/bonuses.json').read_text() if bonuses_text is None else bonuses_text)
    return {kind: bonuses[kind]['graphics']['icon'] for kind in ICONS}


def check_icon(data):
    image = Image.open(BytesIO(data))
    if image.format != 'PNG' or image.mode != 'RGBA' or image.size != (44, 44):
        raise ValueError('Ability icon is not a 44x44 RGBA PNG')
    alpha = image.getchannel('A')
    if not alpha.getbbox() or any(alpha.getpixel(corner) for corner in ((0, 0), (43, 0), (0, 43), (43, 43))):
        raise ValueError('Ability icon corners are not transparent')
    pixels = image.get_flattened_data() if hasattr(image, 'get_flattened_data') else image.getdata()
    if any(a and (r, g, b) in KEYS for r, g, b, a in pixels):
        raise ValueError('Ability icon uses a renderer key colour')


def validate_resistance_ability_icons(wave, entries, reader, binding=None):
    resistance_ability_wave([wave])
    payload = (ROOT / SELECTION).read_bytes()
    if hashlib.sha256(payload).hexdigest() != SELECTION_SHA256:
        raise ValueError('Magic Shot and Spell Grounding icon provenance changed')
    record = json.loads(payload)
    resources = ['SPRITES/' + icon for icon in ICONS.values()]
    if (wave['resources'] != resources or wave['replacedEntries'] or wave['entryCount'] != wave['baselineCount'] + 2
            or [row['resource'] for row in record['entries']] != resources or record['bonuses'] != ICONS
            or wave['resistanceAbilityArtwork'] != [
                {'id': kind, 'resources': ['SPRITES/' + icon], 'family': FAMILY, 'selectionRecordSha256': SELECTION_SHA256}
                for kind, icon in ICONS.items()]
            or wave['approval'] != record['approval']):
        raise ValueError('Incomplete Magic Shot and Spell Grounding icon wave')
    if (bound_icons() if binding is None else binding) != ICONS:
        raise ValueError('MAGIC_SHOT or SPELL_GROUNDING is not bound to its selected icon')
    for row in record['entries']:
        metas = [meta for meta in entries if meta['family'] == FAMILY and meta['resource'] == row['resource']]
        data = reader(row['resource'])
        if (len(metas) != 1 or hashlib.sha256(data).hexdigest() != row['sha256'] or metas[0]['sha256'] != row['sha256']
                or metas[0]['size'] != len(data)
                or metas[0]['source'] != 'Mods/new-horizons/Images/' + row['resource'].split('/', 1)[1]
                or (metas[0]['selection'] is None) or metas[0]['approval'] != record['approval']
                or metas[0]['origin'] != record['origin'] or row['dimensions'] != [44, 44] or row['mode'] != 'RGBA'):
            raise ValueError('Ability icon bytes or provenance changed: ' + row['resource'])
        check_icon(data)
