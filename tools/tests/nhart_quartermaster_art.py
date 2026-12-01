"""Finite owner-approved Quartermaster, Supply and Ballista perk artwork (2026-11-30).

Twelve rank images for new-horizons:quartermaster (Basic v1, Advanced and Expert v2, in the four
secondary-skill roles), eleven opaque perk icons (native 44/32, four derived 44px button states and their
descriptor) and the Supply capability icon in the packed Siege icon's resource set. The pack wave and its
pixels are validated on their own; the config, perk-icon and hero-window bindings are a separate check
(validate_bindings) that applies once the skill's consumers exist.
"""
import hashlib
from io import BytesIO
import json
from pathlib import Path
from PIL import Image, ImageEnhance

ROOT = Path(__file__).resolve().parents[2]
SELECTION = 'assets/new-horizons/quartermaster-art-selections.json'
SELECTION_SHA256 = '503ebb92ff241f29413e754d4898ec701d98d8898f8365ff0d66b49c3afe0d0f'
WAVE_SHA256 = '07d84f4568776a4e3a5949f9b6ab800206677c191ffc117ea77d0f6c20a83e4e'
KEY = 'quartermasterArtwork'
FAMILY = 'builtin-skills-perks-orders-and-ui'
SKILL = 'new-horizons:quartermaster'
RANKS = {'basic': 'v1', 'advanced': 'v2', 'expert': 'v2'}
SIZES = {'small': (32, 32), 'medium': (44, 44), 'large': (82, 93), 'scenarioBonus': (58, 64)}
STATES = ('normal', 'pressed', 'disabled', 'highlighted')
QM, WM = SKILL + '.', 'new-horizons:warMachines.'
PERKS = {'NH_perk_swift_orderlies': ((QM + 'swiftOrderlies', 'Swift Orderlies'),),
         'NH_perk_reinforced_pavilion': ((QM + 'reinforcedPavilion', 'Reinforced Pavilion'),),
         'NH_perk_well_stocked': ((QM + 'wellStocked', 'Well-Stocked'),),
         'NH_perk_forager': ((QM + 'forager', 'Forager'),),
         'NH_perk_triage': ((QM + 'triage', 'Triage'), (WM + 'triage', 'Triage')),
         'NH_perk_supply_line': ((QM + 'supplyLine', 'Supply Line'),),
         'NH_perk_spell_marked_quarry': ((WM + 'spellMarkedQuarry', 'Spell-Marked Quarry'),),
         'NH_perk_spell_conduit': ((WM + 'spellConduit', 'Spell Conduit'),),
         'NH_perk_mana_bolts': ((WM + 'manaBolts', 'Mana Bolts'),),
         'NH_perk_runic_bolts': ((WM + 'runicBolts', 'Runic Bolts'),),
         'NH_perk_arcane_volley': ((WM + 'arcaneVolley', 'Arcane Volley'),)}
SUPPLY = 'NH_capability_supply'
RANK_IMAGES = {rank: {role: 'NH_quartermaster_rankart_%s_%s_%s.png' % (version, rank, role) for role in SIZES}
               for rank, version in RANKS.items()}
# Every image is opaque: rank art on the native template, perk and Supply icons as full-bleed vignettes
# (the War Machines perk and Siege capability convention: RGB natives, RGBA button states).
EXPECTED = {'SPRITES/' + name: (SIZES[role], 'RGBA') for rank in RANKS for role, name in RANK_IMAGES[rank].items()}
for _stem in PERKS:
    EXPECTED.update({'SPRITES/' + _stem + '.png': ((44, 44), 'RGB'), 'SPRITES/' + _stem + '_32.png': ((32, 32), 'RGB'),
                     'SPRITES/' + _stem + '.json': None})
for _stem in (*PERKS, SUPPLY):
    EXPECTED.update({'SPRITES/' + _stem + '_' + state + '.png': ((44, 44), 'RGBA') for state in STATES})
EXPECTED.update({'SPRITES/' + SUPPLY + '.json': None, 'SPRITES/' + SUPPLY + '_32.json': None,
                 'SPRITES/' + SUPPLY + '_32.png': ((32, 32), 'RGB')})


def quartermaster_wave(waves):
    matches = [wave for wave in waves if KEY in wave]
    if len(matches) != 1:
        raise ValueError('Missing or duplicate Quartermaster artwork wave')
    payload = json.dumps(matches[0], sort_keys=True, separators=(',', ':')).encode()
    if hashlib.sha256(payload).hexdigest() != WAVE_SHA256:
        raise ValueError('Quartermaster artwork wave changed')
    return matches[0]


def derived_states(native44):
    """The perk importer's button-state recipe (tools/import_new_horizons_perk_art.py)."""
    with Image.open(BytesIO(native44)) as image:
        normal = image.convert('RGBA')
    return {'normal': normal, 'pressed': ImageEnhance.Brightness(normal).enhance(0.82),
            'disabled': ImageEnhance.Brightness(ImageEnhance.Color(normal).enhance(0.15)).enhance(0.65),
            'highlighted': ImageEnhance.Brightness(normal).enhance(1.13)}


def descriptor(files):
    return {'images': [{'group': 0, 'frame': index, 'file': name} for index, name in enumerate(files)]}


def selection_record():
    payload = (ROOT / SELECTION).read_bytes()
    if hashlib.sha256(payload).hexdigest() != SELECTION_SHA256:
        raise ValueError('Quartermaster artwork provenance changed')
    return json.loads(payload)


def bindings_present(header, skills):
    """True once any consumer of the new skill exists; from then on every binding must be exact."""
    return SKILL.split(':')[1] in skills or ('"' + QM) in header


def validate_bindings(header, skills, module_skills, layout, selected):
    """Rank images in config and mod.json, each perk bound to its icon once, Supply in the hero window."""
    expected = [{'id': identity, 'name': name, 'icon44': stem} for stem, rows in PERKS.items() for identity, name in rows]
    if (selected['perkBindings'] != expected or selected['capability']['animation32'] != SUPPLY + '_32'
            or selected['skill'] != {'id': SKILL, 'name': 'Quartermaster', 'images': RANK_IMAGES}):
        raise ValueError('Quartermaster binding record changed')
    key = SKILL.split(':')[1]
    for source in (skills, module_skills):
        if key not in source or {rank: source[key][rank]['images'] for rank in RANKS} != RANK_IMAGES:
            raise ValueError('Quartermaster rank art is not bound in every role')
    for row in expected:
        if header.count('{"' + row['id'] + '", "' + row['icon44'] + '"}') != 1 or header.count('"' + row['id'] + '"') != 1:
            raise ValueError('Quartermaster or Ballista perk icon is not bound exactly once')
    if layout.count('"' + SUPPLY + '_32"') != 1:
        raise ValueError('Supply capability icon is not bound in the hero window')


def validate_image(name, data, row):
    size, mode = EXPECTED[name]
    with Image.open(BytesIO(data)) as image:
        image.load()
        if (image.mode, image.size, image.info) != (mode, size, {}):
            raise ValueError('Quartermaster artwork canvas or metadata changed')
        alpha = image.convert('RGBA').getchannel('A')
        if alpha.getextrema() != (255, 255) or [list(image.size), list(alpha.getbbox())] != [row['dimensions'], row['alphaBoundingBox']]:
            raise ValueError('Quartermaster artwork is no longer opaque')
        return image.convert('RGBA').tobytes()


def validate_quartermaster_art(wave, entries, reader):
    quartermaster_wave([wave])
    selected = selection_record()
    record = {row['resource']: row for row in selected['entries']}
    lookup = {row['resource']: row for row in entries}
    if (len(lookup) != len(entries) or set(wave['resources']) != set(EXPECTED) or set(record) != set(EXPECTED)
            or len(EXPECTED) != 96 or wave['entryCount'] != wave['baselineCount'] + len(EXPECTED)
            or wave[KEY] != [{'resources': wave['resources'], 'selectionRecordSha256': SELECTION_SHA256}]):
        raise ValueError('Incomplete Quartermaster artwork family')
    pixels = {}
    for name, row in record.items():
        data = reader(name)
        digest = hashlib.sha256(data).hexdigest()
        meta = lookup[name]
        # Manifest rows carry provenance; a bare pack index row carries only the payload hash.
        provenance = (meta['family'], meta['selection'], meta['approval'], meta['origin']) if 'family' in meta else None
        if (digest != row['sha256'] or digest != meta['sha256'] or not row['sourceMasterSha256']
                or provenance not in (None, (FAMILY, selected['selection'], selected['approval'], row['origin']))):
            raise ValueError('Quartermaster artwork bytes or provenance changed')
        if EXPECTED[name] is not None:
            pixels[name] = validate_image(name, data, row)
    for stem in (*PERKS, SUPPLY):
        native44 = reader('SPRITES/' + stem + '.png') if stem in PERKS else None
        if json.loads(reader('SPRITES/' + stem + '.json')) != descriptor([stem + '_' + s + '.png' for s in STATES]):
            raise ValueError('Quartermaster icon descriptor changed')
        if native44 is not None:
            for state, image in derived_states(native44).items():
                if pixels['SPRITES/' + stem + '_' + state + '.png'] != image.tobytes():
                    raise ValueError('Quartermaster perk state is not derived from the native icon')
    if json.loads(reader('SPRITES/' + SUPPLY + '_32.json')) != descriptor([SUPPLY + '_32.png']):
        raise ValueError('Supply 32 px animation changed')
    supply_states = {state: pixels['SPRITES/' + SUPPLY + '_' + state + '.png'] for state in STATES}
    normal = Image.frombytes('RGBA', (44, 44), supply_states['normal'])
    if {state: image.tobytes() for state, image in derived_states(_png(normal)).items()} != supply_states:
        raise ValueError('Supply button states are not derived from one native icon')
    for role in SIZES:
        if len({pixels['SPRITES/' + RANK_IMAGES[rank][role]] for rank in RANKS}) != len(RANKS):
            raise ValueError('Quartermaster ranks are not distinct')
    if len({pixels['SPRITES/' + stem + '.png'] for stem in PERKS}) != len(PERKS):
        raise ValueError('Quartermaster perk paintings are not distinct')


def _png(image):
    buffer = BytesIO()
    image.save(buffer, format='PNG')
    return buffer.getvalue()
