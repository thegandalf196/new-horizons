"""Exact native ability artwork and current consumer bindings for the selected wave."""
import hashlib
from io import BytesIO
import json
from pathlib import Path
import sys
from PIL import Image
from .nhart_flat_interface_repaint import superseding_replacement

ROOT = Path(__file__).resolve().parents[2]
RECORD = 'assets/new-horizons/creature-ability-art-selections.json'
RECORD_SHA256 = '67011d19fe6c1be3fc0ebf7aac6f3979f96c663eb55edbded867dcb443e9621a'
WAVE_SHA256 = '79b5624955bd792b3f62ac34332b002a64240af5d85f4afa20cccf9e1c1b702f'


def ability_wave(waves):
    matches = [wave for wave in waves if 'creatureAbilityArtwork' in wave]
    if len(matches) != 1:
        raise ValueError('Missing or duplicate creature ability artwork wave')
    wave = matches[0]
    if hashlib.sha256(json.dumps(wave, sort_keys=True, separators=(',', ':')).encode()).hexdigest() != WAVE_SHA256:
        raise ValueError('Selected creature ability artwork wave changed')
    return wave


def validate_ability_art(wave, entries, reader):
    ability_wave([wave])
    payload = (ROOT / RECORD).read_bytes()
    if hashlib.sha256(payload).hexdigest() != RECORD_SHA256:
        raise ValueError('Creature ability artwork provenance changed')
    selected = json.loads(payload)
    exports = selected['exports']
    resources = {row['resource'] for row in exports}
    if (len(exports) != 33 or len(resources) != 33 or resources != set(wave['resources'])
            or wave['creatureAbilityArtwork'] != [{'resources': wave['resources'],
                                                  'selectionRecordSha256': RECORD_SHA256}]
            or {row['resource'] for row in selected['bindings']} != resources):
        raise ValueError('Incomplete or unused creature ability artwork')
    lookup = {row['resource']: row for row in entries}
    paintings = set()
    for row in exports:
        name = row['resource']
        data = reader(name)
        successor = superseding_replacement(name)
        if successor is not None:
            # A later selected repaint replaced this payload; its exact predecessor stays recorded.
            if (successor['previous']['sha256'] != row['sha256'] or not row['masterSha256']
                    or lookup[name]['sha256'] != successor['current']['sha256']
                    or hashlib.sha256(data).hexdigest() != successor['current']['sha256']):
                raise ValueError('Creature ability artwork successor changed')
            paintings.add(hashlib.sha256(data).hexdigest())
            continue
        if (hashlib.sha256(data).hexdigest() != row['sha256']
                or lookup[name]['sha256'] != row['sha256'] or not row['masterSha256']):
            raise ValueError('Creature ability artwork bytes or origin changed')
        image = Image.open(BytesIO(data))
        image.load()
        if (image.mode, image.size, image.info) != ('RGBA', (44, 44), {}):
            raise ValueError('Creature ability artwork canvas or metadata changed')
        alpha = image.getchannel('A')
        bounds = alpha.getbbox()
        if (alpha.getextrema() != (0, 255) or list(bounds) != row['alphaBounds']
                or bounds[0] < 2 or bounds[1] < 2 or bounds[2] > 42 or bounds[3] > 42):
            raise ValueError('Creature ability artwork transparency or inset changed')
        paintings.add(hashlib.sha256(image.tobytes()).hexdigest())
    if len(paintings) != 33:
        raise ValueError('Distinct ability paintings were replaced by duplicate art')
    sys.path.insert(0, str(ROOT / 'tools'))
    from import_new_horizons_spell_art import parse_jsonc
    bonuses = parse_jsonc((ROOT / 'config/bonuses.json').read_text())
    for row in selected['bindings']:
        if row['source'] == 'config/bonuses.json' and 'pointer' in row:
            value = bonuses
            for key in row['pointer'].strip('/').split('/'):
                value = value[key]
            if 'SPRITES/' + value != row['resource']:
                raise ValueError('Creature ability configuration binding changed')
        elif row['source'] == 'client/windows/NewHorizonsCreatureAbilityHelp.h' and 'literal' in row:
            if ('"' + row['literal'] + '"' not in (ROOT / row['source']).read_text()
                    or 'SPRITES/' + row['literal'] != row['resource']):
                raise ValueError('Freezing Touch presentation binding changed')
        else:
            raise ValueError('Unrecognized creature ability art consumer')

    validate_named_spell_subtypes(bonuses, selected['namedSpellSubtypeBindings'])


def validate_named_spell_subtypes(bonuses, recorded):
    named = []
    for bonus, definition in bonuses.items():
        if not isinstance(definition, dict):
            continue
        for subtype, icon in definition.get('graphics', {}).get('subtypeIcons', {}).items():
            if subtype.startswith('spell.'):
                named.append({'source': 'config/bonuses.json',
                              'pointer': '/' + bonus + '/graphics/subtypeIcons/' + subtype,
                              'icon': icon})
    if sorted(named, key=lambda row: row['pointer']) != recorded:
        raise ValueError('Named spell ability subtype artwork paths changed')
    expected = {
        '/SPELLCASTER/graphics/subtypeIcons/spell.summonDemons': 'NH_ability_raise_demons.png',
        '/SPELL_AFTER_ATTACK/graphics/subtypeIcons/spell.acidBreath': 'NH_ability_acid_breath.png',
        '/SPELL_AFTER_ATTACK/graphics/subtypeIcons/spell.acidBreathDamage': 'NH_ability_acid_breath.png',
        '/SPELL_AFTER_ATTACK/graphics/subtypeIcons/spell.dispelHelpful': 'SPELLINT.def:0:36',
        '/SPELL_LIKE_ATTACK/graphics/subtypeIcons/spell.fireballAbility': 'SPELLINT.def:0:22',
    }
    if {row['pointer']: row['icon'] for row in named} != expected:
        raise ValueError('Original typed spell icons or new explicit ability identities changed')


# Handling of Hazardous Beasts creature abilities (2026-12-20 wave, nhart_hazardous_beasts_art.py):
# BEAST_ABILITY cards resolve their icon by typed bonusSubtype identifier, like RESISTANCE.
BEAST_ABILITY_ICONS = {
    'bonusSubtype.cannibalism': 'NH_ability_cannibalism.png',
    'bonusSubtype.caudalAutotomy': 'NH_ability_caudal_autotomy.png',
    'bonusSubtype.parasitism': 'NH_ability_parasitism.png',
    'bonusSubtype.livingStone': 'NH_ability_living_stone.png',
    'bonusSubtype.deathIncarnate': 'NH_ability_death_incarnate.png',
    'bonusSubtype.oviposition': 'NH_ability_oviposition.png',
    'bonusSubtype.immortalFlesh': 'NH_ability_immortal_flesh.png',
}


def validate_beast_ability_icons(bonuses, packed):
    """Each described Hazardous Beasts ability has its own packed icon and nothing else is bound."""
    beast = bonuses['BEAST_ABILITY']
    icons = beast.get('graphics', {}).get('subtypeIcons', {})
    if icons != BEAST_ABILITY_ICONS or 'icon' in beast.get('graphics', {}):
        raise ValueError('BEAST_ABILITY subtype icons changed')
    if set(icons) != set(beast.get('subtypeDescriptions', {})) or len(set(icons.values())) != len(icons):
        raise ValueError('A described BEAST_ABILITY card lacks its own icon')
    missing = [icon for icon in icons.values() if ('SPRITES/' + icon).casefold() not in packed]
    if missing:
        raise ValueError('BEAST_ABILITY icon is not packed: ' + ', '.join(missing))
