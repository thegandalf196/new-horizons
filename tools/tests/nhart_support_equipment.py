"""Owner-approved decorative faction Ammo Cart props in the shipped NHART.

The siege machine rework of 2026-12-08 replaced each prop and descriptor; their
2026-11-30 rows remain exact history proven through that wave.
"""
import hashlib
from io import BytesIO
import json
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
SELECTION = 'assets/new-horizons/support-equipment-cart-selection.json'
SELECTION_SHA256 = 'd49ad605ff03a0595e16eb3486f10c8b015264c46528fe4a15712890cf08c2fd'
FACTIONS = ('castle', 'rampart', 'tower', 'inferno', 'necropolis',
            'dungeon', 'stronghold', 'fortress', 'conflux')
FAMILY = 'support-equipment-carts'


def validate_support_equipment(wave, entries, reader):
    payload = (ROOT / SELECTION).read_bytes()
    digest = hashlib.sha256(payload).hexdigest()
    if digest != SELECTION_SHA256:
        raise ValueError('Selected Cart provenance changed')
    record = json.loads(payload)
    selected = {row['resource']: row for row in record['entries']}
    current = {row['resource']: row for row in entries}
    from .nhart_support_cart_rework import historical_payload, shipping_wave, superseding_cart_row
    later = set(shipping_wave()['resources'])
    actual = {row['resource'] for row in entries if row['family'] == FAMILY} - later
    if (len(selected) != 3 * len(FACTIONS) or len(current) != len(entries)
            or set(selected) != actual or set(wave['resources']) != actual
            or wave['entryCount'] != wave['baselineCount'] + len(selected)
            or wave['supportEquipmentArtwork'] != [
                {'resources': wave['resources'], 'selectionRecordSha256': digest}]):
        raise ValueError('Incomplete selected Cart family')
    previous_rows = {row['current']['resource']: row['previous'] for row in shipping_wave()['replacedEntries']}
    for name, row in selected.items():
        data = reader(name)
        meta = current[name]
        if name in previous_rows:
            # Superseded by the rework: prove the replacement, then check the old row.
            replacement = superseding_cart_row(previous_rows[name])
            if replacement is None or replacement['current'] != meta:
                raise ValueError('Selected Cart bytes or provenance changed')
            historical_payload(shipping_wave(), replacement, data)
            meta = replacement['previous']
            if (meta['sha256'] != row['sha256'] or meta['family'] != FAMILY
                    or meta['selection'] != record['selection'] or meta['approval'] != record['approval']):
                raise ValueError('Selected Cart bytes or provenance changed')
            continue
        if (hashlib.sha256(data).hexdigest() != row['sha256'] or meta['sha256'] != row['sha256']
                or meta['family'] != FAMILY or meta['selection'] != record['selection']
                or meta['approval'] != record['approval']):
            raise ValueError('Selected Cart bytes or provenance changed')
        if name.endswith('.png'):
            with Image.open(BytesIO(data)) as image:
                image.load()
                if list(image.size) != row['dimensions'] or image.mode != row['mode']:
                    raise ValueError('Selected Cart native canvas changed')
        elif json.loads(data) != row['descriptor']:
            raise ValueError('Selected Cart animation changed')
    for faction in FACTIONS:
        cart = f'SPRITES/nh/support-review/faction-carts/{faction}'
        frame = selected[cart + '/prop.png']
        icon = selected[cart + '/inventory-44.png']
        expected = {'basepath': f'nh/support-review/faction-carts/{faction}/',
                    'sequences': [{'group': 0, 'frames': ['prop.png']}]}
        if (frame['dimensions'] != [64, 54] or icon['dimensions'] != [44, 44]
                or frame['mode'] != 'RGBA' or icon['mode'] != 'RGBA'
                or selected[cart + '.json']['descriptor'] != expected):
            raise ValueError('Decorative Cart export contract changed')
