"""Elemental Tides battle indicator and perk art (2026-12-08), added as new NHART resources.

The owner chose the indicator direction: a floating tide orb in the battlefield
sky and 16 px tide emblems on the turn-queue cards of stacks in tide. The
artist's integration-ready exports (64x64 RGBA orbs without a baked glow and
16x16 RGBA badges for the queueDefend/queueWait slot) are eight SPRITES/ PNGs.
The same additive wave adds three newly painted perk icons (Gale Strike, Spirit
Current, Bedrock; option A, chosen by Claude on the owner's delegation): native
44/32 RGBA icons, four 44 px button states derived with the perk importer
recipe and their descriptor. The wave replaces no earlier NHART row. All of it
is provisional; owner visual approval and rendered acceptance are recorded
separately. The exact selection record pins hashes, masters, selection and
approval. validate_bindings checks the perk-icon header once it binds them.
"""
import hashlib
import json
from io import BytesIO
from pathlib import Path

from PIL import Image, ImageEnhance

ROOT = Path(__file__).resolve().parents[2]
SELECTION = 'assets/new-horizons/elemental-tide-art-selections.json'
SELECTION_SHA256 = '0f12eaf5dc2f5bf7fd83814cf119ed10c87fa22f5264547d26961b696756abc4'
WAVE_SHA256 = '6aff654d99dc148fab616ca95ec304f558acc1b431bf5a8084b1775a1b431f7e'
TIDES = ('fire', 'air', 'water', 'earth')
FAMILY = 'elemental-tide-indicators'
SOURCE_STEM = 'Mods/new-horizons/Images/'
PERK_FAMILY = 'builtin-skills-perks-orders-and-ui'
PERKS = {'NH_perk_elemental_tides_gale_strike': 'new-horizons:elementalRebirth.galeStrike',
         'NH_perk_elemental_tides_spirit_current': 'new-horizons:elementalRebirth.spiritCurrent',
         'NH_perk_elemental_tides_bedrock': 'new-horizons:elementalRebirth.bedrock'}
STATES = ('normal', 'pressed', 'disabled', 'highlighted')
PREFIX = 'new-horizons:elementalRebirth.'
TIDE_REUSE = {PREFIX + current: PREFIX + old for current, old in (
    ('emberWake', 'primalBurst'), ('riptide', 'rebirthChain'), ('confluence', 'adaptiveElement'),
    ('ebb', 'swiftRebirth'), ('swell', 'elementalCataclysm'), ('phoenixTide', 'phoenixSpark'),
    ('lingeringTide', 'elementalConduit'))}
RETIRED_ATTUNEMENT_IDS = frozenset(TIDE_REUSE.values()).union(
    PREFIX + name for name in ('elementalAttunement', 'greaterEssence', 'perfectConvergence'))


def resources(tide):
    return ['SPRITES/NH_battle_elemental_tide_orb_%s.png' % tide, 'SPRITES/NH_status_elemental_tide_%s_16.png' % tide]


def tide_art():
    return {name: (64 if 'orb' in name else 16) for tide in TIDES for name in resources(tide)}


def perk_resources(stem):
    return ['SPRITES/' + stem + suffix for suffix in ('.png', '_32.png', '.json', '_normal.png', '_pressed.png',
                                                      '_disabled.png', '_highlighted.png')]


def perk_art():
    return [name for stem in PERKS for name in perk_resources(stem)]


def derived_states(native44):
    """The perk importer's button-state recipe (tools/import_new_horizons_perk_art.py)."""
    with Image.open(BytesIO(native44)) as image:
        normal = image.convert('RGBA')
    return {'normal': normal, 'pressed': ImageEnhance.Brightness(normal).enhance(0.82),
            'disabled': ImageEnhance.Brightness(ImageEnhance.Color(normal).enhance(0.15)).enhance(0.65),
            'highlighted': ImageEnhance.Brightness(normal).enhance(1.13)}


def validate_bindings(header):
    """Each newly painted Tides perk is bound to its own icon exactly once."""
    for stem, perk in PERKS.items():
        if header.count('{"' + perk + '", "' + stem + '"}') != 1 or header.count('"' + perk + '"') != 1:
            raise ValueError('Elemental Tides perk icon is not bound exactly once')


def elemental_tide_wave(waves):
    matches = [wave for wave in waves if 'elementalTideArtwork' in wave]
    if len(matches) != 1:
        raise ValueError('Missing or duplicate Elemental Tides art wave')
    payload = json.dumps(matches[0], sort_keys=True, separators=(',', ':')).encode()
    if hashlib.sha256(payload).hexdigest() != WAVE_SHA256:
        raise ValueError('Elemental Tides art wave changed')
    return matches[0]


def _key_colour_problems(data):
    import importlib.util
    spec = importlib.util.spec_from_file_location('nhart_key_colours', ROOT / 'tools/check_nhart_key_colours.py')
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module.key_colour_problems(data)


def _check_image(data, size):
    with Image.open(BytesIO(data)) as image:
        image.load()
        if (image.mode, image.size, image.info) != ('RGBA', (size, size), {}):
            raise ValueError('Elemental Tides art canvas changed')
        low, high = image.getextrema()[3]
        if low != 0 or high == 0:
            raise ValueError('Elemental Tides art lost its transparent surround')
    if _key_colour_problems(data):
        raise ValueError('Elemental Tides art uses a renderer key colour')


def validate_elemental_tide_art(wave, entries, reader):
    elemental_tide_wave([wave])
    payload = (ROOT / SELECTION).read_bytes()
    if hashlib.sha256(payload).hexdigest() != SELECTION_SHA256:
        raise ValueError('Elemental Tides art provenance changed')
    record = json.loads(payload)
    lookup = {row['resource']: row for row in entries}
    names = list(tide_art()) + perk_art()
    rows = [{'id': tide, 'resources': resources(tide), 'family': FAMILY, 'selectionRecordSha256': SELECTION_SHA256}
            for tide in TIDES]
    perk_rows = [{'id': perk, 'icon44': stem, 'image32': stem + '_32', 'resources': perk_resources(stem),
                  'family': PERK_FAMILY, 'selectionRecordSha256': SELECTION_SHA256} for stem, perk in PERKS.items()]
    if (wave['resources'] != names or wave['elementalTidePerkArtwork'] != perk_rows or wave['perks'] or wave['replacedEntries'] or wave['entryCount'] != wave['baselineCount'] + len(names)
            or wave['elementalTideArtwork'] != rows or wave['approval'] != record['approval']
            or [tide['tide'] for tide in record['tides']] != list(TIDES)
            or record['selectedOn'] != '2026-12-08' or not record['selectedBy'].startswith('owner')
            or record['selection'] == record['approval'] or 'not Final' not in record['approval']
            or sum(row['family'] == FAMILY for row in entries) != len(tide_art())):
        raise ValueError('Incomplete Elemental Tides art set')
    for tide in record['tides']:
        if [row['resource'] for row in tide['entries']] != resources(tide['tide']):
            raise ValueError('Elemental Tides art record changed')
        for row in tide['entries']:
            name = row['resource']
            meta = lookup.get(name, {})
            data = reader(name)
            size = tide_art()[name]
            if (hashlib.sha256(data).hexdigest() != row['sha256'] or meta.get('sha256') != row['sha256']
                    or meta.get('size') != len(data) or meta.get('family') != FAMILY
                    or (meta.get('selection'), meta.get('approval'), meta.get('origin'))
                    != (record['selection'], record['approval'], row['origin'])
                    or meta.get('source') != SOURCE_STEM + name.split('/', 1)[1]
                    or row['dimensions'] != [size, size] or row['mode'] != 'RGBA'):
                raise ValueError('Elemental Tides art bytes or provenance changed')
            _check_image(data, size)
    _validate_perks(record['perks'], lookup, reader)


def _validate_perks(record, lookup, reader):
    if ([row['stem'] for row in record['icons']] != list(PERKS) or [row['id'] for row in record['icons']] != list(PERKS.values())
            or record['selectedBy'] != 'Claude, by owner delegation' or record['selectedOn'] != '2026-12-08'
            or 'delegated' not in record['delegation'] or 'not Final' not in record['approval']
            or any(row['option'] != 'A' for row in record['icons'])):
        raise ValueError('Elemental Tides perk art record changed')
    for icon in record['icons']:
        stem = icon['stem']
        if [row['resource'] for row in icon['entries']] != perk_resources(stem):
            raise ValueError('Elemental Tides perk art record changed')
        pixels = {}
        for row in icon['entries']:
            name = row['resource']
            meta = lookup.get(name, {})
            data = reader(name)
            if (hashlib.sha256(data).hexdigest() != row['sha256'] or meta.get('sha256') != row['sha256']
                    or meta.get('size') != len(data) or meta.get('family') != PERK_FAMILY
                    or (meta.get('selection'), meta.get('approval'), meta.get('origin'))
                    != (record['selection'], record['approval'], icon['origin'])
                    or meta.get('source') != SOURCE_STEM + name.split('/', 1)[1]):
                raise ValueError('Elemental Tides perk art bytes or provenance changed')
            if name.endswith('.json'):
                expected = {'images': [{'group': 0, 'frame': index, 'file': stem + '_' + state + '.png'}
                                       for index, state in enumerate(STATES)]}
                if json.loads(data) != expected:
                    raise ValueError('Elemental Tides perk descriptor changed')
                continue
            size = 32 if name.endswith('_32.png') else 44
            if row['dimensions'] != [size, size] or row['mode'] != 'RGBA':
                raise ValueError('Elemental Tides perk art record changed')
            _check_image(data, size)
            with Image.open(BytesIO(data)) as image:
                pixels[name] = image.convert('RGBA').tobytes()
        for state, image in derived_states(reader('SPRITES/' + stem + '.png')).items():
            if pixels['SPRITES/' + stem + '_' + state + '.png'] != image.tobytes():
                raise ValueError('Elemental Tides perk state is not derived from the native icon')
