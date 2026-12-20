"""Finite owner-supplied Vulnavia portrait crops and their exact provenance.

The hero portrait repaint of 2026-12-02 replaced both crops; their rows remain
exact history proven through that wave. The detail pass of 2026-12-08 replaced
the repaint in turn, and the colour grade of 2026-12-08 replaced the small crop
once more; each step is proven through its wave.
"""
import hashlib
from io import BytesIO
import json
from pathlib import Path
from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
SELECTION = 'assets/new-horizons/vulnavia-portrait-selection.json'
SELECTION_SHA256 = '628a3d68df9011e4ab7e8858255a6ac951f7ee7d2ed0bf704f7be7dbfa639630'
WAVE_SHA256 = '5473dd1e8dbdb3c0abe1262a82c4a42c398af6ddac2c58465e14871c9accc81c'
EXPECTED = {'DATA/newHorizons/heroes/VulnaviaLarge.png': (58, 64),
            'DATA/newHorizons/heroes/VulnaviaSmall.png': (48, 32)}


def validate_vulnavia_portrait(wave, entries, reader):
    digest = hashlib.sha256(json.dumps(wave, sort_keys=True, separators=(',', ':')).encode()).hexdigest()
    payload = (ROOT / SELECTION).read_bytes()
    if digest != WAVE_SHA256 or hashlib.sha256(payload).hexdigest() != SELECTION_SHA256:
        raise ValueError('Vulnavia portrait selection changed')
    selected = json.loads(payload)
    lookup = {row['resource']: row for row in entries}
    rows = {row['resource']: row for row in selected['entries']}
    if (len(lookup) != len(entries) or set(rows) != set(EXPECTED)
            or set(wave['resources']) != set(EXPECTED)
            or wave['entryCount'] != wave['baselineCount'] + 2
            or wave['heroPortraitArtwork'] != [{'resources': wave['resources'],
                                                'selectionRecordSha256': SELECTION_SHA256}]):
        raise ValueError('Incomplete Vulnavia portrait pair')
    from .nhart_hero_portrait_repaint import historical_payload, shipping_wave
    later = {row['previous']['resource']: row for row in shipping_wave()['replacedEntries']}
    for name, dimensions in EXPECTED.items():
        data = reader(name)
        meta = lookup.get(name, {})
        replacement = later.get(name)
        if replacement:
            # The 2026-12-02 repaint superseded these crops: keep their exact rows and
            # prove the replacement, never reconstructed pixels.
            try:
                historical_payload(shipping_wave(), replacement, data)
            except ValueError as error:
                raise ValueError('Vulnavia portrait bytes or provenance changed') from error
            from .nhart_hero_portrait_detail import shipped_row
            if meta != shipped_row(replacement['current']):
                raise ValueError('Vulnavia portrait bytes or provenance changed')
            meta = replacement['previous']
            if (meta.get('sha256') != rows[name]['sha256'] or meta.get('family') != 'original-hero-portraits'
                    or meta.get('selection') != selected['selection'] or meta.get('approval') != selected['approval']
                    or meta.get('origin') != selected['origin']):
                raise ValueError('Vulnavia portrait bytes or provenance changed')
            continue
        digest = hashlib.sha256(data).hexdigest()
        if (digest != rows[name]['sha256'] or digest != meta.get('sha256')
                or meta.get('family') != 'original-hero-portraits'
                or meta.get('selection') != selected['selection']
                or meta.get('approval') != selected['approval']
                or meta.get('origin') != selected['origin']):
            raise ValueError('Vulnavia portrait bytes or provenance changed')
        with Image.open(BytesIO(data)) as image:
            image.load()
            if (image.mode, image.size, image.info) != ('RGB', dimensions, {}):
                raise ValueError('Vulnavia portrait native size or metadata changed')
