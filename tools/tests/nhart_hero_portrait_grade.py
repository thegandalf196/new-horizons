"""Owner-selected colour and lighting grade of seven hero portraits (2026-12-08).

The wave replaces both slots of Veyra, Lacus, Orun, Kalt and Seth (their 75%
detail-pass rows), both slots of Fiur (his 2026-12-02 repaint rows) and
Vulnavia's 48x32 slot under unchanged resource names; her large portrait stays
the detail-pass row. Replaced portraits stay exact manifest rows in the wave
history with a typed proof, never pixels. The selected portraits are opaque RGB
and must not use a Heroes III/VCMI key colour.

The same pack rebuild carries three other owner decisions of 2026-12-08: Gem's
option C portrait adds DATA/hpl027dr.png and DATA/hps027dr.png over the
unchanged external originals; Solmyr's specialty icon B2 replaces the two native PNGs of SolmyrChainLightning
(descriptors unchanged; the 2026-10-24 rows stay typed-proof history), and the
Conflux Faerie and Elemental Nexus rows take the owner's approval: their manifest
approval text changes while payload bytes, selection and origin stay exact.
"""
import hashlib
import json
from functools import lru_cache
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SELECTION = 'assets/new-horizons/hero-portrait-colour-grade-selections.json'
SELECTION_SHA256 = 'dfad8b9e7bc979d24c83babd4bc11a220b848d64475175cbbc794e1c923c280e'
WAVE_SHA256 = 'fa047fbd04f9c6b14470663e62215342db50a17c11af2b41980d41022e8d9e3c'
DETAIL_SELECTION = 'assets/new-horizons/hero-portrait-detail-selections.json'
REPAINT_SELECTION = 'assets/new-horizons/hero-portrait-repaint-selections.json'
GRADED = ('core:pasis', 'core:lacus', 'core:monere', 'core:fiur', 'core:kalt', 'core:nimbus')
VULNAVIA_SMALL = 'DATA/newHorizons/heroes/VulnaviaSmall.png'
SOLMYR_STEM = 'SPRITES/newHorizons/heroSpecialties/SolmyrChainLightning/'
SOLMYR_ICONS = {SOLMYR_STEM + 'icon-44.png': 44, SOLMYR_STEM + 'icon-32.png': 32}
GEM_SELECTION = 'assets/new-horizons/gem-portrait-selection.json'
GEM_SELECTION_SHA256 = 'fc58e184b781f20e26709967ac6a6a64ce12ef4b05497af64e7caa4056471982'
GEM_PORTRAITS = {'DATA/hpl027dr.png': (58, 64), 'DATA/hps027dr.png': (48, 32)}
GEM_FAMILY = 'rampart-hero-portraits'
CONFLUX_KEY = 'confluxFaerieNexusArtwork'
CONFLUX_OLD_APPROVAL = ('Owner-selected handoff art for the Conflux Faerie and Elemental Nexus beta integration, '
                        '2026-12-07; provisional, not Final; rendered acceptance pending')
CONFLUX_APPROVAL = ('Owner-approved 2026-12-08 after reviewing rendered in-game screenshots of the beta integration; '
                    'selection (2026-12-07) and origin unchanged')


def portraits():
    """The thirteen graded slots, from the 2026-12-02 repaint table."""
    from .nhart_hero_portrait_repaint import PORTRAITS
    return {name: slot for name, slot in PORTRAITS.items() if slot[0] in GRADED or name == VULNAVIA_SMALL}


def validate_wave(wave):
    payload = json.dumps(wave, sort_keys=True, separators=(',', ':')).encode()
    if hashlib.sha256(payload).hexdigest() != WAVE_SHA256:
        raise ValueError('Hero portrait colour grade wave changed')


def portrait_grade_wave(waves):
    matches = [wave for wave in waves if 'heroPortraitColourGrade' in wave]
    if len(matches) != 1:
        raise ValueError('Missing or duplicate hero portrait colour grade wave')
    validate_wave(matches[0])
    return matches[0]


@lru_cache(maxsize=1)
def shipping_wave():
    from .nhart_test_resources import later_art_waves
    return portrait_grade_wave(later_art_waves())


def _approval_only(replacement):
    previous, current = replacement['previous'], replacement['current']
    return (set(previous) == set(current) and previous['approval'] == CONFLUX_OLD_APPROVAL
            and current['approval'] == CONFLUX_APPROVAL
            and all(previous[key] == current[key] for key in previous if key != 'approval'))


def historical_payload(wave, replacement, payload):
    """Check the shipped replacement; a replaced portrait stays a typed proof, never pixels.

    Conflux approval rows change text only, so the shipped payload is also the old one."""
    validate_wave(wave)
    current = replacement['current']
    if (replacement not in wave['replacedEntries']
            or (len(payload), hashlib.sha256(payload).hexdigest()) != (current['size'], current['sha256'])):
        raise ValueError('Hero portrait colour grade payload changed')
    return payload


def is_portrait_replacement(replacement):
    return replacement['current']['resource'] in portraits()


def is_artwork_replacement(replacement):
    """New pixels (a portrait or Solmyr's icon); the old row stands on a typed proof."""
    return is_portrait_replacement(replacement) or replacement['current']['resource'] in SOLMYR_ICONS


def current_specialty_native(name, selected_hash):
    """The shipped hash and selection for a specialty PNG first selected as `selected_hash`."""
    for replacement in shipping_wave()['replacedEntries']:
        if replacement['current']['resource'] == name and replacement['previous']['sha256'] == selected_hash:
            return replacement['current']['sha256'], replacement['current']['selection']
    return selected_hash, None


def grade_replacement_proof(row, payload):
    """True when this wave replaced artwork `row` and `payload` is its shipped successor."""
    wave = shipping_wave()
    for replacement in wave['replacedEntries']:
        if row == replacement['previous'] and is_artwork_replacement(replacement):
            historical_payload(wave, replacement, payload)
            return True
    return False


def shipped_row(row):
    """The manifest row now shipped for a row this wave replaced."""
    for replacement in shipping_wave()['replacedEntries']:
        if replacement['previous'] == row:
            return replacement['current']
    return row


def _validate_solmyr(wave, lookup, reader):
    from io import BytesIO
    from PIL import Image
    from .nhart_test_resources import later_art_waves
    earlier = [row for w in later_art_waves() for row in w.get('specialties', []) if row['id'] == 'core:solmyr']
    rows = [r for r in wave['replacedEntries'] if r['current']['resource'] in SOLMYR_ICONS]
    record = wave['solmyrSpecialtyIcon']
    if (len(earlier) != 1 or [r['current']['resource'] for r in rows] != list(SOLMYR_ICONS)
            or record['resources'] != list(SOLMYR_ICONS) or record['id'] != earlier[0]['id']
            or record['identity'] != earlier[0]['identity'] or record['previousSelection'] != earlier[0]['selection']
            or record['unchangedDescriptors'] != [SOLMYR_STEM + '32.json', SOLMYR_STEM + '44.json']
            or any(lookup.get(name, {}).get('selection') != earlier[0]['selection']
                   for name in record['unchangedDescriptors'])):
        raise ValueError('Incomplete Solmyr specialty icon replacement')
    for replacement in rows:
        previous, current = replacement['previous'], replacement['current']
        size = SOLMYR_ICONS[current['resource']]
        if (set(replacement) != {'previous', 'current'} or lookup.get(current['resource']) != current
                or previous['sha256'] != earlier[0]['native%dSha256' % size]
                or previous['sha256'] != record['previousNative%dSha256' % size]
                or current['sha256'] != record['native%dSha256' % size]
                or previous['selection'] != earlier[0]['selection'] or previous['source'] != current['source']
                or previous['family'] != current['family']
                or (current['selection'], current['approval'], current['origin'])
                != (record['selection'], record['approval'], record['origin'])):
            raise ValueError('Solmyr specialty icon record changed')
        data = reader(current['resource'])
        historical_payload(wave, replacement, data)
        with Image.open(BytesIO(data)) as image:
            image.load()
            alpha = image.getchannel('A')
            if ((image.mode, image.size, image.info) != ('RGBA', (size, size), {})
                    or alpha.getextrema() != (0, 255) or list(alpha.getbbox()) != record['alphaBBox%d' % size]):
                raise ValueError('Solmyr specialty icon canvas changed')


def _validate_gem(wave, lookup, reader):
    from .nhart_hero_portrait_repaint import _check_portrait
    payload = (ROOT / GEM_SELECTION).read_bytes()
    if hashlib.sha256(payload).hexdigest() != GEM_SELECTION_SHA256:
        raise ValueError('Gem portrait provenance changed')
    record = json.loads(payload)
    names = list(GEM_PORTRAITS)
    if (wave['resources'] != names or [row['resource'] for row in record['entries']] != names
            or wave['gemPortraitArtwork'] != [{'id': record['hero'], 'resources': names, 'family': GEM_FAMILY,
                                               'selectionRecordSha256': GEM_SELECTION_SHA256}]
            or record['hero'] != 'core:gem'
            or sum(row['family'] == GEM_FAMILY for row in lookup.values()) != len(names)):
        raise ValueError('Incomplete Gem portrait pair')
    for row in record['entries']:
        name = row['resource']
        meta = lookup.get(name, {})
        data = reader(name)
        if (hashlib.sha256(data).hexdigest() != row['sha256'] or meta.get('sha256') != row['sha256']
                or meta.get('size') != len(data) or meta.get('family') != GEM_FAMILY
                or (meta.get('selection'), meta.get('approval'), meta.get('origin'))
                != (record['selection'], record['approval'], record['origin'])
                or meta.get('source') != 'Mods/new-horizons/Images/RampartHeroes/' + name
                or row['dimensions'] != list(GEM_PORTRAITS[name]) or row['mode'] != 'RGB'):
            raise ValueError('Gem portrait bytes or provenance changed')
        _check_portrait(data, GEM_PORTRAITS[name])


def _validate_conflux(wave, lookup, reader):
    from .nhart_test_resources import later_art_waves
    added = [w for w in later_art_waves() if CONFLUX_KEY in w]
    rows = [r for r in wave['replacedEntries'] if not is_artwork_replacement(r)]
    names = [r['current']['resource'] for r in rows]
    if (len(added) != 1 or sorted(added[0]['resources'], key=str.encode) != names
            or wave['confluxFaerieNexusApproval'] != {
                'wave': CONFLUX_KEY, 'handoff': added[0][CONFLUX_KEY]['handoff'], 'approvedBy': 'owner',
                'approvedOn': '2026-12-08', 'previousApproval': CONFLUX_OLD_APPROVAL, 'approval': CONFLUX_APPROVAL,
                'replaced': names,
                'note': 'Manifest approval text only; payload bytes, selection and origin unchanged'}):
        raise ValueError('Incomplete Conflux approval update')
    for replacement in rows:
        current = replacement['current']
        if (set(replacement) != {'previous', 'current'} or not _approval_only(replacement)
                or lookup.get(current['resource']) != current):
            raise ValueError('Conflux approval update changed more than its approval')
        historical_payload(wave, replacement, reader(current['resource']))


def validate_portrait_grade(wave, entries, reader):
    from .nhart_hero_portrait_repaint import _check_portrait
    validate_wave(wave)
    payload = (ROOT / SELECTION).read_bytes()
    if hashlib.sha256(payload).hexdigest() != SELECTION_SHA256:
        raise ValueError('Hero portrait colour grade provenance changed')
    record = json.loads(payload)
    earlier = {}
    for path in (DETAIL_SELECTION, REPAINT_SELECTION):
        previous_record = json.loads((ROOT / path).read_bytes())
        for row in previous_record['entries']:
            earlier.setdefault(row['resource'], (path, previous_record, row))
    selected = {row['resource']: row for row in record['entries']}
    lookup = {row['resource']: row for row in entries}
    expected = portraits()
    portrait_rows = [r for r in wave['replacedEntries'] if is_portrait_replacement(r)]
    replaced = [row['current']['resource'] for row in portrait_rows]
    if (replaced != sorted(expected, key=str.encode) or set(selected) != set(expected)
            or wave['replacedEntries'][:len(portrait_rows)] != portrait_rows
            or set(wave) - {'confluxFaerieNexusApproval', 'solmyrSpecialtyIcon', 'heroPortraitColourGrade', 'gemPortraitArtwork'}
            != {'baselineArchiveSha256', 'baselineManifestSha256', 'baselineEntriesSha256', 'baselineHeaderSha256',
                'baselineCount', 'entryCount', 'newArchiveSha256', 'resources', 'replacedEntries', 'perks',
                'statuses', 'reusedBindings', 'approval'}
            or len(lookup) != len(entries) or wave['entryCount'] != wave['baselineCount'] + len(GEM_PORTRAITS)
            or wave['heroPortraitColourGrade'] != [{'resources': [], 'replaced': replaced,
                                                    'selectionRecordSha256': SELECTION_SHA256}]
            or wave['approval'] != record['approval']):
        raise ValueError('Incomplete hero portrait colour grade family')
    for replacement in portrait_rows:
        previous, current = replacement['previous'], replacement['current']
        name = current['resource']
        row = selected[name]
        hero, size = expected[name]
        # Fiur's outgoing row is the 2026-12-02 repaint; every other slot's is the detail pass.
        path, previous_record, earlier_row = earlier[name]
        if (lookup.get(name) != current or set(replacement) != {'previous', 'current'}
                or path != (REPAINT_SELECTION if hero == 'core:fiur' else DETAIL_SELECTION)
                or row['previousRecord'] != path
                or previous['resource'] != name or previous['source'] != current['source']
                or previous['family'] != current['family']
                or previous['sha256'] != row['previousSha256'] or previous['sha256'] == current['sha256']
                or previous['sha256'] != earlier_row['sha256']
                or previous['selection'] != previous_record['selection']
                or previous['approval'] != previous_record['approval']
                or current['sha256'] != row['sha256'] or current['origin'] != row['origin']
                or current['selection'] != record['selection'] or current['approval'] != record['approval']
                or row['hero'] != hero or row['dimensions'] != list(size) or row['mode'] != 'RGB'):
            raise ValueError('Hero portrait colour grade record changed')
        data = reader(name)
        historical_payload(wave, replacement, data)
        _check_portrait(data, size)
    _validate_gem(wave, lookup, reader)
    _validate_solmyr(wave, lookup, reader)
    _validate_conflux(wave, lookup, reader)
