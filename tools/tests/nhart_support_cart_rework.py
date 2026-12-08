"""Owner-approved faction Ammo Cart battlefield animation (siege machine rework, 2026-12-08).

The wave adds twenty hit and destruction frames per cart and replaces the idle
prop and the descriptor of each of the nine carts under unchanged resource
names. Frames are the handoff's bytes. The only integration change is the
descriptor registration (margins, width and height), measured against the
stock SMCART idle frame; removing it gives back the handoff descriptor bytes.
Replaced rows stay exact manifest history with a typed proof, never pixels.
"""
import hashlib
from io import BytesIO
import json
from functools import lru_cache
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
SELECTION = 'assets/new-horizons/support-equipment-cart-rework-selection.json'
SELECTION_SHA256 = 'e173f204214201bfb9b0d2714c97edce125d4ad93ea5bb48a71afb52c8530d6e'
WAVE_SHA256 = '23dd75fd1360357bb681fb1736085b052f68aac6fae37cb77ef1dadc91189b70'
FACTIONS = ('castle', 'rampart', 'tower', 'inferno', 'necropolis',
            'dungeon', 'stronghold', 'fortress', 'conflux')
FAMILY = 'support-equipment-carts'
FRAME = (64, 54)
# Stock SMCART group 2 frame 0 on its 450x400 canvas: body columns 174-218, ground row 265.
# The 64x54 frames are bottom-centred on column 31.5 with their ground on row 51.
REGISTRATION = {'margins': {'left': 164, 'top': 214}, 'width': 450, 'height': 400}
HITS = ['hit-%02d.png' % index for index in range(1, 11)]
DEATHS = ['death-%02d.png' % index for index in range(1, 11)]
SEQUENCES = [{'group': 0, 'frames': ['prop.png']}, {'group': 2, 'frames': ['prop.png']},
             {'group': 3, 'frames': HITS}, {'group': 4, 'frames': HITS}, {'group': 5, 'frames': DEATHS}]


def cart_base(faction):
    return 'SPRITES/nh/support-review/faction-carts/' + faction


def expected_resources():
    added, replaced = [], []
    for faction in FACTIONS:
        base = cart_base(faction)
        added += [base + '/' + name for name in HITS + DEATHS]
        replaced += [base + '.json', base + '/prop.png']
    return sorted(added), sorted(replaced)


def validate_wave(wave):
    payload = json.dumps(wave, sort_keys=True, separators=(',', ':')).encode()
    if hashlib.sha256(payload).hexdigest() != WAVE_SHA256:
        raise ValueError('Support Cart rework wave changed')


def cart_rework_wave(waves):
    matches = [wave for wave in waves if 'supportEquipmentCartRework' in wave]
    if len(matches) != 1:
        raise ValueError('Missing or duplicate support Cart rework wave')
    validate_wave(matches[0])
    return matches[0]


@lru_cache(maxsize=1)
def shipping_wave():
    from .nhart_test_resources import later_art_waves
    return cart_rework_wave(later_art_waves())


def historical_payload(wave, replacement, payload):
    """Check the shipped replacement; the replaced row stays a typed proof, never pixels."""
    validate_wave(wave)
    current = replacement['current']
    if (replacement not in wave['replacedEntries']
            or (len(payload), hashlib.sha256(payload).hexdigest()) != (current['size'], current['sha256'])):
        raise ValueError('Support Cart rework payload changed')
    return payload


def cart_rework_replacement_proof(row, payload):
    wave = shipping_wave()
    for replacement in wave['replacedEntries']:
        if row == replacement['previous']:
            historical_payload(wave, replacement, payload)
            return True
    return False


def superseding_cart_row(row):
    """The current replacement of a 2026-11-30 Cart row, or None."""
    for replacement in shipping_wave()['replacedEntries']:
        if replacement['previous'] == row:
            return replacement
    return None


def handoff_descriptor_bytes(data):
    """Remove only the integration registration and re-serialize as the handoff wrote it."""
    descriptor = json.loads(data)
    if list(descriptor) != ['basepath', 'margins', 'width', 'height', 'sequences']:
        raise ValueError('Support Cart descriptor keys changed')
    if {key: descriptor[key] for key in REGISTRATION} != REGISTRATION:
        raise ValueError('Support Cart registration changed')
    original = {'basepath': descriptor['basepath'], 'sequences': descriptor['sequences']}
    return (json.dumps(original, indent=2).replace('\n', '\r\n') + '\r\n').encode()


def _check_frame(data):
    with Image.open(BytesIO(data)) as image:
        image.load()
        if (image.mode, image.size) != ('RGBA', FRAME):
            raise ValueError('Support Cart frame canvas changed')
        box = image.getchannel('A').getbbox()
        # One origin: every pose and the settled wreck stand on the same ground rows.
        if box is None or not 51 <= box[3] <= 53:
            raise ValueError('Support Cart frame left the shared ground line')


def validate_support_cart_rework(wave, entries, reader):
    validate_wave(wave)
    payload = (ROOT / SELECTION).read_bytes()
    if hashlib.sha256(payload).hexdigest() != SELECTION_SHA256:
        raise ValueError('Support Cart rework provenance changed')
    record = json.loads(payload)
    selected = {row['resource']: row for row in record['entries']}
    lookup = {row['resource']: row for row in entries}
    added, replaced = expected_resources()
    names = [row['current']['resource'] for row in wave['replacedEntries']]
    if (wave['resources'] != added or names != replaced or len(lookup) != len(entries)
            or set(selected) != set(added) | set(replaced)
            or wave['entryCount'] != wave['baselineCount'] + len(added)
            or wave['supportEquipmentCartRework'] != [{'resources': added, 'replaced': replaced,
                                                       'selectionRecordSha256': SELECTION_SHA256}]
            or {key: record['registration'][key] for key in REGISTRATION} != REGISTRATION):
        raise ValueError('Incomplete support Cart rework family')
    currents = {row['current']['resource']: row for row in wave['replacedEntries']}
    for name, row in selected.items():
        meta = lookup.get(name)
        replacement = currents.get(name)
        descriptor = name.endswith('.json')
        origin = record['descriptorOrigin'] if descriptor else record['frameOrigin']
        if (meta is None or meta['family'] != FAMILY or meta['sha256'] != row['sha256']
                or meta['size'] != row['size'] or meta['selection'] != record['selection']
                or meta['approval'] != record['approval'] or meta['origin'] != origin
                or meta['source'] != 'Mods/new-horizons/Images/' + name.removeprefix('SPRITES/')):
            raise ValueError('Support Cart rework bytes or provenance changed')
        if replacement is not None:
            previous = replacement['previous']
            if (replacement['current'] != meta or previous['sha256'] != row['previousSha256']
                    or previous['source'] != meta['source'] or previous['family'] != FAMILY):
                raise ValueError('Support Cart rework replacement record changed')
        elif 'previousSha256' in row:
            raise ValueError('Support Cart rework addition claims a predecessor')
        data = reader(name)
        if replacement is not None:
            historical_payload(wave, replacement, data)
        elif hashlib.sha256(data).hexdigest() != row['sha256']:
            raise ValueError('Support Cart rework payload changed')
        if descriptor:
            faction = name.removeprefix(cart_base('')).removesuffix('.json')
            parsed = json.loads(data)
            if (parsed['basepath'] != 'nh/support-review/faction-carts/' + faction + '/'
                    or parsed['sequences'] != SEQUENCES or row['registration'] != REGISTRATION
                    or hashlib.sha256(handoff_descriptor_bytes(data)).hexdigest() != row['handoffSha256']):
                raise ValueError('Support Cart descriptor differs from the handoff beyond registration')
        else:
            if (row['handoffSha256'] != row['sha256'] or row['dimensions'] != list(FRAME)
                    or row['mode'] != 'RGBA'):
                raise ValueError('Support Cart frame differs from the handoff')
            _check_frame(data)
    for icon in record['inventoryIcons']['unchanged']:
        if (lookup[icon['resource']]['sha256'] != icon['sha256']
                or hashlib.sha256(reader(icon['resource'])).hexdigest() != icon['sha256']):
            raise ValueError('Support Cart inventory icon changed')
    if len(record['inventoryIcons']['unchanged']) != len(FACTIONS):
        raise ValueError('Support Cart inventory icon record incomplete')
