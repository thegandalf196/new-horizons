"""Finite Handling of Hazardous Beasts artwork wave (2026-12-20).

One additive NHART wave adds 96 resources for the Fortress Skill that replaced Bulwark of the Mire
(its stable id stays new-horizons:bulwarkOfTheMire): twelve rank images on the pinned native
templates, eleven opaque perk icons (the ten Skill perks and Permanent Shadow, each a native 44/32,
four derived 44 px button states and a descriptor) and seven transparent BEAST_ABILITY icons.
The wave replaces no earlier row; the Bulwark rank art and the replaced perk icons stay packed.
Selection, owner approval, origin and rendered acceptance are separate fields of the record.
"""
import hashlib
from io import BytesIO
import json
from pathlib import Path
import sys

from PIL import Image

from .nhart_quartermaster_art import derived_states, descriptor
from .nhart_resistance_ability_icons import KEYS

ROOT = Path(__file__).resolve().parents[2]
SELECTION = 'assets/new-horizons/hazardous-beasts-art-selections.json'
SELECTION_SHA256 = 'a552318f19b925d79f98c422be2485dee299c4e498b2305bfb7be4e77793bd81'
WAVE_SHA256 = 'bad70902f380968f28ca9468533d757f67b7bde202cfbe697cd5aef416e918f8'
KEY = 'hazardousBeastsArtwork'
FAMILY = 'builtin-skills-perks-orders-and-ui'
SKILL = 'new-horizons:bulwarkOfTheMire'
RANKS = ('basic', 'advanced', 'expert')
SIZES = {'small': (32, 32), 'medium': (44, 44), 'large': (82, 93), 'scenarioBonus': (58, 64)}
STATES = ('normal', 'pressed', 'disabled', 'highlighted')
RANK_IMAGES = {rank: {role: 'NH_hazardousBeasts_rankart_v1_%s_%s.png' % (rank, role) for role in SIZES}
               for rank in RANKS}
BEASTS = SKILL + '.'
PERKS = {
    'NH_perk_domestication': (BEASTS + 'domestication', 'Domestication'),
    'NH_perk_healthy_specimens': (BEASTS + 'healthySpecimens', 'Healthy Specimens'),
    'NH_perk_animal_instinct': (BEASTS + 'animalInstinct', 'Animal Instinct'),
    'NH_perk_natural_venom': (BEASTS + 'naturalVenom', 'Natural Venom'),
    'NH_perk_frenzied_appetite': (BEASTS + 'frenziedAppetite', 'Frenzied Appetite'),
    'NH_perk_leeching_parasites': (BEASTS + 'leechingParasites', 'Leeching Parasites'),
    'NH_perk_lethal_secretions': (BEASTS + 'lethalSecretions', 'Lethal Secretions'),
    'NH_perk_prolific_brood': (BEASTS + 'prolificBrood', 'Prolific Brood'),
    'NH_perk_patient_stalkers': (BEASTS + 'patientStalkers', 'Patient Stalkers'),
    'NH_perk_survival_of_the_fittest': (BEASTS + 'survivalOfTheFittest', 'Survival of the Fittest'),
    'NH_perk_permanent_shadow': ('new-horizons:shroudOfMalassa.permanentShadow', 'Permanent Shadow'),
}
ABILITIES = {
    'bonusSubtype.cannibalism': 'NH_ability_cannibalism.png',
    'bonusSubtype.caudalAutotomy': 'NH_ability_caudal_autotomy.png',
    'bonusSubtype.parasitism': 'NH_ability_parasitism.png',
    'bonusSubtype.livingStone': 'NH_ability_living_stone.png',
    'bonusSubtype.deathIncarnate': 'NH_ability_death_incarnate.png',
    'bonusSubtype.oviposition': 'NH_ability_oviposition.png',
    'bonusSubtype.immortalFlesh': 'NH_ability_immortal_flesh.png',
}
SPECIALTY_HEROES = ('core:tiva', 'core:verdish', 'core:andra', 'core:rosic', 'core:styg')

# resource -> (group, canvas, mode); descriptors have no canvas.
EXPECTED = {'SPRITES/' + name: ('rankArt', SIZES[role], 'RGBA')
            for rank in RANKS for role, name in RANK_IMAGES[rank].items()}
for _stem in PERKS:
    EXPECTED.update({'SPRITES/' + _stem + '.png': ('perks', (44, 44), 'RGB'),
                     'SPRITES/' + _stem + '_32.png': ('perks', (32, 32), 'RGB'),
                     'SPRITES/' + _stem + '.json': ('perks', None, None)})
    EXPECTED.update({'SPRITES/' + _stem + '_' + state + '.png': ('perks', (44, 44), 'RGBA') for state in STATES})
EXPECTED.update({'SPRITES/' + icon: ('abilities', (44, 44), 'RGBA') for icon in ABILITIES.values()})


def hazardous_beasts_wave(waves):
    matches = [wave for wave in waves if KEY in wave]
    if len(matches) != 1:
        raise ValueError('Missing or duplicate Handling of Hazardous Beasts artwork wave')
    payload = json.dumps(matches[0], sort_keys=True, separators=(',', ':')).encode()
    if hashlib.sha256(payload).hexdigest() != WAVE_SHA256:
        raise ValueError('Handling of Hazardous Beasts artwork wave changed')
    return matches[0]


def selection_record():
    payload = (ROOT / SELECTION).read_bytes()
    if hashlib.sha256(payload).hexdigest() != SELECTION_SHA256:
        raise ValueError('Handling of Hazardous Beasts artwork provenance changed')
    return json.loads(payload)


def _opaque(name, data, row):
    _, size, mode = EXPECTED[name]
    with Image.open(BytesIO(data)) as image:
        image.load()
        if (image.format, image.mode, image.size, image.info) != ('PNG', mode, size, {}) or row['dimensions'] != list(size):
            raise ValueError('Hazardous Beasts artwork canvas or metadata changed: ' + name)
        if image.convert('RGBA').getchannel('A').getextrema() != (255, 255):
            raise ValueError('Hazardous Beasts rank or perk artwork is no longer opaque: ' + name)
        return image.convert('RGBA').tobytes()


def check_ability_icon(data, alpha_box=None):
    image = Image.open(BytesIO(data))
    image.load()
    if (image.format, image.mode, image.size, image.info) != ('PNG', 'RGBA', (44, 44), {}):
        raise ValueError('Ability icon is not a clean 44x44 RGBA PNG')
    alpha = image.getchannel('A')
    bounds = alpha.getbbox()
    if (alpha.getextrema() != (0, 255) or bounds is None or min(bounds[0], bounds[1], 44 - bounds[2], 44 - bounds[3]) < 2
            or (alpha_box is not None and list(bounds) != alpha_box)):
        raise ValueError('Ability icon transparency or two-pixel inset changed')
    pixels = image.get_flattened_data() if hasattr(image, 'get_flattened_data') else image.getdata()
    if any(a and (r, g, b) in KEYS for r, g, b, a in pixels):
        raise ValueError('Ability icon uses a renderer key colour')
    return image.tobytes()


def validate_hazardous_beasts_art(wave, entries, reader):
    hazardous_beasts_wave([wave])
    selected = selection_record()
    record = {row['resource']: row for row in selected['entries']}
    lookup = {row['resource']: row for row in entries}
    resources = sorted(EXPECTED)
    if (len(lookup) != len(entries) or wave['resources'] != resources or set(record) != set(EXPECTED)
            or len(selected['entries']) != 96 or len(EXPECTED) != 96 or wave['replacedEntries']
            or wave['entryCount'] != wave['baselineCount'] + 96
            or wave[KEY] != [{'skill': SKILL, 'resources': resources, 'family': FAMILY,
                              'selectionRecordSha256': SELECTION_SHA256}]):
        raise ValueError('Incomplete Handling of Hazardous Beasts artwork wave')
    groups = selected['groups']
    if set(groups) != {'rankArt', 'perks', 'abilities'} or 'Pending' not in selected['renderedAcceptance']:
        raise ValueError('Hazardous Beasts selection, approval or rendered-acceptance record changed')
    pixels = {}
    for name, row in record.items():
        data = reader(name)
        digest = hashlib.sha256(data).hexdigest()
        meta = lookup.get(name)
        group = groups[EXPECTED[name][0]]
        if (meta is None or row['group'] != EXPECTED[name][0] or digest != row['sha256'] or len(data) != row['size']
                or (meta['sha256'], meta['size']) != (digest, len(data)) or not row['sourceMasterSha256']
                or (meta.get('family', FAMILY), meta.get('selection', group['selection']),
                    meta.get('approval', group['approval']), meta.get('origin', group['origin']))
                != (FAMILY, group['selection'], group['approval'], group['origin'])
                or meta.get('source', 'Mods/new-horizons/Images/' + name[8:]) != 'Mods/new-horizons/Images/' + name[8:]):
            raise ValueError('Hazardous Beasts artwork bytes or provenance changed: ' + name)
        if EXPECTED[name][0] == 'abilities':
            pixels[name] = check_ability_icon(data, row['alphaBoundingBox'])
        elif EXPECTED[name][1] is not None:
            pixels[name] = _opaque(name, data, row)
    for stem in PERKS:
        if json.loads(reader('SPRITES/' + stem + '.json')) != descriptor([stem + '_' + s + '.png' for s in STATES]):
            raise ValueError('Hazardous Beasts perk descriptor changed')
        for state, image in derived_states(reader('SPRITES/' + stem + '.png')).items():
            if pixels['SPRITES/' + stem + '_' + state + '.png'] != image.tobytes():
                raise ValueError('Hazardous Beasts perk state is not derived from the native icon')
    for role in SIZES:
        if len({pixels['SPRITES/' + RANK_IMAGES[rank][role]] for rank in RANKS}) != len(RANKS):
            raise ValueError('Hazardous Beasts ranks are not distinct')
    if len({pixels['SPRITES/' + stem + '.png'] for stem in PERKS}) != len(PERKS):
        raise ValueError('Hazardous Beasts perk paintings are not distinct')
    if len({pixels['SPRITES/' + icon] for icon in ABILITIES.values()}) != len(ABILITIES):
        raise ValueError('Hazardous Beasts ability paintings are not distinct')


def current_sources():
    sys.path.insert(0, str(ROOT / 'tools'))
    from import_new_horizons_spell_art import parse_jsonc
    return {'header': (ROOT / 'client/windows/NewHorizonsPerkIcons.h').read_text(),
            'skills': json.loads((ROOT / 'config/newHorizonsSkills.json').read_text()),
            'module': json.loads((ROOT / 'Mods/new-horizons/mod.json').read_text())['skills'],
            'heroes': json.loads((ROOT / 'Mods/new-horizons/Content/config/heroes/halon.json').read_text()),
            'bonuses': parse_jsonc((ROOT / 'config/bonuses.json').read_text())}


def validate_bindings(header, skills, module_skills, heroes, bonuses, selected):
    """Rank art in config and mod.json, specialty aliases, each perk icon bound once, ability subtype icons."""
    expected_perks = [{'id': identity, 'name': name, 'icon44': stem} for stem, (identity, name) in PERKS.items()]
    if ([{key: row[key] for key in ('id', 'name', 'icon44')} for row in selected['perkBindings']] != expected_perks
            or selected['skill']['images'] != RANK_IMAGES or selected['skill']['id'] != SKILL
            or {row['subtype']: row['icon'] for row in selected['abilityBindings']} != ABILITIES):
        raise ValueError('Hazardous Beasts binding record changed')
    key = SKILL.split(':')[1]
    for source in (skills, module_skills):
        if key not in source or {rank: source[key][rank]['images'] for rank in RANKS} != RANK_IMAGES:
            raise ValueError('Hazardous Beasts rank art is not bound in every role')
    for hero in SPECIALTY_HEROES:
        images = heroes.get(hero, {}).get('images', {})
        if (images.get('specialtyLarge'), images.get('specialtySmall')) != (RANK_IMAGES['basic']['medium'],
                                                                            RANK_IMAGES['basic']['small']):
            raise ValueError('Hazardous Beasts specialty alias does not use the current Basic art: ' + hero)
    for row in expected_perks:
        if header.count('{"' + row['id'] + '", "' + row['icon44'] + '"}') != 1 or header.count('"' + row['id'] + '"') != 1:
            raise ValueError('Hazardous Beasts or Permanent Shadow perk icon is not bound exactly once')
    if bonuses.get('BEAST_ABILITY', {}).get('graphics', {}).get('subtypeIcons') != ABILITIES:
        raise ValueError('BEAST_ABILITY subtype icons are not bound to the selected art')
