"""Exact Sorcery revision before the unchanged historical config proof chain."""
import copy
import hashlib
import json
from pathlib import Path
from .nhart_release_presentation import before_presentation

ROOT = Path(__file__).resolve().parents[2]
CONFIG = 'Mods/new-horizons/Content/config/spells/newHorizons.json'
RECORD = 'assets/new-horizons/runtime-art-sorcery-config-transition.json'
RECORD_SHA256 = '9e15a51db424790572465e58dbe63f84a23642ae27f1b31605888ee8a3f49df7'

DIRECT_HEALING_DESCRIPTION = 'Deal 25 + 1.8 x Spell Power Shadow damage to one enemy stack, then heal one friendly stack for 60% of actual damage dealt. Choose a surviving ally of any creature type. Heal wounds first, then permanently restore eligible original casualties. Blood Drinker raises the transfer to 75%.'
HISTORICAL_DRAIN_DESCRIPTION = 'Deal 25 + 1.8 x Spell Power Shadow damage to one enemy stack, then heal one friendly stack for 60% of actual damage dealt. Healing affects surviving creatures only; all creature types are valid. Blood Drinker raises the healing to 75%.'
CHOSEN_CHARGE_DESCRIPTION = 'Choose one friendly living, non-mechanical stack. It gains at least double offensive attacks, unlimited retaliations, Flying and intrinsic creature Charge (+5% damage per charged hex). Existing stronger abilities are retained. Only one stack per original army may be Chosen; a successful recast replaces the previous effect. Nominal duration is min(4, 2 + floor(School coefficient x raw Spell Power / 150)); Expert Light coefficient is 1.45. Spellcraft does not strengthen this duration.'
HISTORICAL_CHOSEN_DESCRIPTION = CHOSEN_CHARGE_DESCRIPTION.replace('intrinsic creature Charge', 'native Jousting')


MASS = 'Mods/new-horizons/Content/config/spells/massVariants.json'

# The casualty-restoration revision changed only these two descriptions, at
# all four ranks. Pin each successor before restoring its selection-time text.
REGENERATION = {
    'regeneration': (
        '92cf1e2e1ec10f0313eafa19720291c5ce170e6853bc51bab1d674f76df98983',
        'For 3 rounds, mark 25% + 0.15% x Spell Power of damage suffered by surviving creatures as '
        'Regenerable, up to 50%. In saved v3 battles, Nature School rank scales only the Spell Power term; '
        'Herbalist adds 10 percentage points before the cap. Restore marked health at the start of the '
        "stack's next activation; casualties cannot be restored."
    ),
    'massRegeneration': (
        '0f9401ac95a877b7ea71da0d5f1e2554fb0aaf5d39119b50db98167cd37ed730',
        'Apply Regeneration to every eligible friendly living stack. For 3 rounds, mark 25% + 0.15% x Spell '
        'Power of damage suffered by surviving creatures as Regenerable, up to 50%; Nature Magic rank scales '
        'only the Spell Power term and Herbalist adds 10 percentage points before the cap. Restore marked '
        "health at the start of the stack's next activation; casualties cannot be restored. Granted only by "
        "Verdant Communion; costs three times Regeneration's listed Mana cost before Wisdom."
    ),
}


def restore_regeneration(config, spell):
    levels = config.get(spell, {}).get('levels', {})
    ranks = ('none', 'basic', 'advanced', 'expert')
    current, historical = REGENERATION[spell]
    descriptions = [levels.get(rank, {}).get('description') for rank in ranks]
    if all(text == historical for text in descriptions):
        return
    if any(not isinstance(text, str) or hashlib.sha256(text.encode()).hexdigest() != current
           for text in descriptions):
        raise ValueError('Unrecognized Regeneration description revision')
    for rank in ranks:
        levels[rank]['description'] = historical


def transition_record():
    payload = (ROOT / RECORD).read_bytes()
    if hashlib.sha256(payload).hexdigest() != RECORD_SHA256:
        raise ValueError('Sorcery artwork config transition metadata changed')
    return json.loads(payload)


def projection(config, excluded, retired=()):
    result = copy.deepcopy(config)
    for pointer in excluded:
        spell, graphics, role = pointer.strip('/').split('/')
        if spell not in result and spell in retired:
            continue
        if spell not in result or graphics not in result[spell] or role not in result[spell][graphics]:
            raise ValueError('Selected artwork graphics pointer changed')
        del result[spell][graphics][role]
    return hashlib.sha256(json.dumps(result, sort_keys=True, separators=(',', ':')).encode()).hexdigest()


def before_sorcery(config, path=CONFIG):
    """Restore exact retired definitions for tests, never for runtime loading."""
    if path != CONFIG:
        result = copy.deepcopy(config)
        if path == MASS:
            restore_regeneration(result, 'massRegeneration')
        return result
    config = before_presentation(config)
    restore_regeneration(config, 'regeneration')
    if config.get('plague', {}).get('animation') == {'hit': ['SP05_']}:
        config['plague']['animation'] = {'hit': ['C18SPW0']}
    # Replay the art proof against the descriptions present at selection time.
    levels = config.get('lifeDrain', {}).get('levels', {})
    if levels and all(levels.get(rank, {}).get('description') == DIRECT_HEALING_DESCRIPTION
                      for rank in ('none', 'basic', 'advanced', 'expert')):
        for rank in ('none', 'basic', 'advanced', 'expert'):
            levels[rank]['description'] = HISTORICAL_DRAIN_DESCRIPTION
    chosen = config.get('theChosen', {}).get('levels', {})
    if chosen and all(chosen.get(rank, {}).get('description') == CHOSEN_CHARGE_DESCRIPTION
                      for rank in ('none', 'basic', 'advanced', 'expert')):
        for rank in ('none', 'basic', 'advanced', 'expert'):
            chosen[rank]['description'] = HISTORICAL_CHOSEN_DESCRIPTION
    record = transition_record()
    excluded = record['excludedGraphics']
    retired = [row['key'] for row in record['changes'] if 'after' not in row]
    digest = projection(config, excluded, retired)
    if digest == record['historicalProjectionSha256']:
        return copy.deepcopy(config)
    if digest != record['currentProjectionSha256']:
        raise ValueError('Current Sorcery artwork config projection changed')
    historical = copy.deepcopy(config)
    for row in record['changes']:
        key = row['key']
        if 'before' in row:
            historical[key] = copy.deepcopy(row['before'])
        else:
            del historical[key]
    if projection(historical, excluded) != record['historicalProjectionSha256']:
        raise ValueError('Sorcery artwork historical projection changed')
    return historical
