"""Owner-approved Beta 19 faction Cart icons (9 factions) and 6 Quartermaster perk icons."""
import hashlib
from io import BytesIO
import json
from pathlib import Path
from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
SELECTION = 'assets/new-horizons/beta19-support-and-quartermaster-art-selections.json'
SELECTION_SHA256 = 'a0b9002dba6f203e51356ae93d09444f0f3a28fa69ff2cedb0c8063ba8ebf418'
WAVE_SHA256 = 'ab0a56600316e83ec7e8b9b0f01d5bb88129c6f6ef423302d238b52d4b7f43e8'
CART_FAMILY = 'support-equipment-cart-icons'
PERK_FAMILY = 'builtin-skills-perks-orders-and-ui'
STATES = ('normal', 'pressed', 'disabled', 'highlighted')


def selection_record():
    payload = (ROOT / SELECTION).read_bytes()
    if hashlib.sha256(payload).hexdigest() != SELECTION_SHA256:
        raise ValueError('Beta 19 support/Quartermaster artwork selection changed')
    return json.loads(payload)


def beta19_predecessor_digest(wave, earlier, entries):
    """Beta 19 hashed the ordered predecessor that appended the 29 Tides rows."""
    from .nhart_elemental_tide_art import elemental_tide_wave
    added = set(elemental_tide_wave([earlier])['resources'])
    payload = json.dumps(wave, sort_keys=True, separators=(',', ':')).encode()
    if (hashlib.sha256(payload).hexdigest() != WAVE_SHA256
            or earlier['newArchiveSha256'] != wave['baselineArchiveSha256']):
        raise ValueError('Beta 19 predecessor changed')
    ordered = sorted(entries, key=lambda row: (row['resource'] in added, row['resource'].encode()))
    return hashlib.sha256(json.dumps(ordered, sort_keys=True, separators=(',', ':')).encode()).hexdigest()


def validate_beta19_support_qm_art(wave, entries, reader):
    record = selection_record()
    selected = {row['resource']: row for row in record['entries']}
    lookup = {row['resource']: row for row in entries}
    if len(selected) != 60 or set(wave['resources']) != set(selected):
        raise ValueError('Incomplete Beta 19 support/Quartermaster artwork wave')
    for block in wave.get('beta19SupportAndQuartermasterArtwork', []):
        if block.get('selectionRecordSha256') != SELECTION_SHA256:
            raise ValueError('Beta 19 artwork wave selectionRecordSha256 mismatch')
    for name, row in selected.items():
        data = reader(name)
        meta = lookup[name]
        provenance = (meta['family'], meta['approval']) if 'family' in meta else None
        if (hashlib.sha256(data).hexdigest() != row['sha256']
                or meta['sha256'] != row['sha256']
                or provenance not in (None, (row['family'], record['approval']))):
            raise ValueError('Beta 19 artwork bytes or provenance changed: ' + name)
        if name.endswith('.png'):
            with Image.open(BytesIO(data)) as image:
                image.load()
                if list(image.size) != row['dimensions'] or image.mode != row['mode']:
                    raise ValueError('Beta 19 artwork canvas changed: ' + name)
        elif name.endswith('.json'):
            stem = row['stem']
            expected = {'images': [{'group': 0, 'frame': idx, 'file': f'{stem}_{st}.png'}
                                   for idx, st in enumerate(STATES)]}
            if json.loads(data) != expected:
                raise ValueError('Beta 19 perk descriptor changed: ' + name)
