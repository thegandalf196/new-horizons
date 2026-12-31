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


# Beta 23 gave four spells their Resistance formulas: values and descriptions
# changed at all four ranks. Pin each successor before restoring its selection-time value.
RESISTANCE_FORMULAS = (
    ('holyArmor', ('description',),
     'Grant one friendly stack Magic Resistance equal to min(40%, 25% + 0.15% x Spell Power) for 2 rounds. Light rank strengthens only the Spell Power term. Magic Resistance reduces magical damage and weakens hostile spell effects.',
     'Grant one friendly stack Magical Damage Reduction equal to min(60%, 30% + 0.20% x Spell Power) for 2 rounds. Light rank strengthens only the Spell Power term. This protects against magical damage, not non-damaging spell effects.'),
    ('holyArmor', ('battleEffects', 'holyArmor', 'bonus', 'magicalDamageReduction', 'val'),
     25,
     30),
    ('heavenlyGale', ('description',),
     'Friendly stacks gain Ranged Resistance equal to min(35%, 25% + 0.10% x Spell Power) for 2 rounds, against physical ranged attacks including siege shots. Light rank strengthens only the Spell Power term; Aegis increases that term by 20%. Melee, spells, magical shots and explosions are unaffected.',
     'Shield the entire friendly army for 2 rounds against physical ranged projectiles, including siege shots. Reduce their damage by min(80%, 50% + 0.15% x Spell Power). Light rank strengthens only the Spell Power term; Aegis increases that term by 20%. Melee, spells, magical beams and explosions are unaffected.'),
    ('shieldOfChaos', ('description',),
     'Protect one friendly or enemy stack for 2 rounds, but reduce its Morale and Luck by 10. Its Melee, Ranged and Magic Resistance rise by min(50%, 35% + 0.15% x Spell Power); Chaos rank and Spellcraft scale only the Spell Power term. A recast refreshes the shield. With Paradox Shield the stack also ignores Resistance penetration.',
     "Protect one friendly or enemy stack for 2 rounds, but reduce its Morale and Luck by 10. Physical and magical damage reduction = min(80%, 50% + 0.15% x Spell Power); Chaos rank and Spellcraft scale only the Spell Power term. Paradox Shield adds 10 percentage points; total physical reduction remains capped at 80%, while this spell's magical reduction can reach 90%. Protection does not block non-damaging magic."),
    ('shieldOfChaos', ('battleEffects', 'shieldOfChaos', 'bonus', 'physicalDamageReduction', 'val'),
     3500,
     5000),
    ('shieldOfChaos', ('battleEffects', 'shieldOfChaos', 'bonus', 'magicalDamageReduction', 'val'),
     3500,
     5000),
    ('crusade', ('description',),
     'Empower the friendly army for 3 rounds: Attack and Defense min(6, 3 + floor(Spell Power / 75)); flat Initiative min(3, 1 + floor(Spell Power / 100)); Magic Resistance min(20%, 10% + 0.05% x Spell Power). Negative Morale is treated as 0. Light rank strengthens only the Spell Power terms. Crusader adds 1 round.',
     'Empower the friendly army for 3 rounds: Attack and Defense min(6, 3 + floor(Spell Power / 75)); flat Initiative min(3, 1 + floor(Spell Power / 100)); Magical Damage Reduction min(25%, 12% + 0.065% x Spell Power), combining multiplicatively with other sources. Negative Morale is treated as 0. Light rank strengthens only the Spell Power terms. Crusader adds 1 round.'),
    ('crusade', ('battleEffects', 'crusade', 'bonus', 'magicalDamageReduction', 'val'),
     1000,
     1200),
)


# The small attribute scale halved the costs and rewrote the formulas in the texts. The
# record names every changed value; restore the earlier one before the older revisions.
SMALL_ATTRIBUTES = 'tools/tests/fixtures/new-horizons-small-attribute-spell-revision.json'


def restore_large_attribute_values(config, path):
    for row in json.loads((ROOT / SMALL_ATTRIBUTES).read_text(encoding='utf-8'))[path]:
        levels = config.get(row['spell'], {}).get('levels', {})
        nodes = [levels.get(rank, {}) for rank in row['ranks']]
        values = [node.get(row['field']) for node in nodes]
        # Configs older than the last change of a text hold neither value.
        if values and all(value == row['current'] for value in values):
            for node in nodes:
                node[row['field']] = row['historical']


def restore_resistance_formulas(config):
    for spell, path, current, historical in RESISTANCE_FORMULAS:
        levels = config.get(spell, {}).get('levels', {})
        nodes = []
        for rank in ('none', 'basic', 'advanced', 'expert'):
            node = levels.get(rank, {})
            for key in path[:-1]:
                node = node.get(key, {})
            nodes.append(node)
        values = [node.get(path[-1]) for node in nodes]
        if all(value == historical for value in values):
            continue
        if any(value != current for value in values):
            raise ValueError('Unrecognized Resistance formula revision')
        for node in nodes:
            node[path[-1]] = historical



# Beta 23 player texts: three more descriptions now speak of Resistance. Pin each
# successor before restoring its selection-time text.
RESISTANCE_TEXTS = (
    ('realityWarp', ('base',),
     "Select one friendly and one enemy stack. Exchange all transferable temporary magical buffs and debuffs, preserving captured strength and remaining duration. Effects illegal for their recipient stay where they are. Orders, intrinsic or permanent effects, equipment, terrain, summoned identity, transformations and explicitly non-transferable effects do not move. Reality Breaker permits any two legal stacks. If the hostile endpoint is immune to the spell, neither stack exchanges effects.",
     "Select one friendly and one enemy stack. Exchange all transferable temporary magical buffs and debuffs, preserving captured strength and remaining duration. Effects illegal for their recipient stay where they are. Orders, intrinsic or permanent effects, equipment, terrain, summoned identity, transformations and explicitly non-transferable effects do not move. Reality Breaker permits any two legal stacks. If a hostile endpoint resists, neither stack exchanges effects."),
    ('phantomArmy', ('none', 'basic', 'advanced', 'expert'),
     "Copy the entire current creature count of one friendly stack for two rounds. The phantom deals normal copied damage, has Phantom Integrity equal to twice the current source health x min(40%, 20% + 0.15% x Spell Power), gains +50% Melee and Ranged Resistance, takes 200% magical damage, and leaves no remains or strategic resources. In newer rulesets, Sorcery rank strengthens only the Spell Power-derived Integrity term.",
     "Copy the entire current creature count of one friendly stack for two rounds. The phantom deals normal copied damage, has Phantom Integrity equal to current source health x min(40%, 20% + 0.15% x Spell Power), takes 25% physical damage and 200% magical damage, and leaves no remains or strategic resources. In newer rulesets, Sorcery rank strengthens only the Spell Power-derived Integrity term."),
    ('forceLance', ('none', 'basic', 'advanced', 'expert'),
     "Deal 100 + 2 x scaled Spell Power magical damage to one enemy stack. It ignores Magic Resistance and Spell Grounding, as well as immunity and absorption. Pin its movement for exactly 1 round. Attacks, shooting and retaliation remain available. Normal casualties leave normal remains.",
     "Deal 100 + 20 x scaled Spell Power magical damage to one enemy stack, bypassing magical protection, resistance, immunity and absorption. Pin its movement for exactly 1 round. Attacks, shooting and retaliation remain available. Normal casualties leave normal remains."),
)


def restore_resistance_texts(config):
    for spell, ranks, current, historical in RESISTANCE_TEXTS:
        # Configs older than the spell do not hold it.
        if spell not in config:
            continue
        levels = config[spell].get('levels', {})
        values = [levels.get(rank, {}).get('description') for rank in ranks]
        if all(value == historical for value in values):
            continue
        if any(value != current for value in values):
            raise ValueError('Unrecognized Resistance text revision')
        for rank in ranks:
            levels[rank]['description'] = historical


# Frailty borrowed the obstacle-removal effect and the Magic Arrow sound until it got those of a weakening
# curse. Only these two stock references changed; its own icons did not.
FRAILTY_CURRENT = {'animation': {'affect': ['C17SPW0']}, 'sounds': {'cast': 'WEAKNESS'}}
FRAILTY_HISTORICAL = {'animation': {'hit': ['C18SPW0']}, 'sounds': {'cast': 'MAGICBLT'}}


def restore_frailty_presentation(config):
    # Configs older than the spell do not hold it.
    if 'frailty' not in config:
        return
    presentation = {key: config['frailty'].get(key) for key in FRAILTY_CURRENT}
    if presentation == FRAILTY_HISTORICAL:
        return
    if presentation != FRAILTY_CURRENT:
        raise ValueError('Unrecognized Frailty presentation revision')
    config['frailty'].update(copy.deepcopy(FRAILTY_HISTORICAL))


def restore_specialty_names(config):
    """Jeddite's specialty was renamed in Soul Chain's text; the art proof keeps the old name."""
    for level in config.get('soulChain', {}).get('levels', {}).values():
        text = level.get('description')
        if isinstance(text, str):
            level['description'] = text.replace('Chain of Souls adds', 'Soul Binder adds')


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
            restore_large_attribute_values(result, path)
            restore_regeneration(result, 'massRegeneration')
        return result
    # The newest revision first: these texts were rewritten after the presentation revision.
    config = copy.deepcopy(config)
    restore_large_attribute_values(config, path)
    restore_frailty_presentation(config)
    restore_resistance_texts(config)
    restore_specialty_names(config)
    config = before_presentation(config)
    restore_resistance_formulas(config)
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
    focus = config.get('focusMagic', {}).get('levels', {})
    current_focus = {
        'none': (
            'Enchant one friendly stack for the rest of combat. Grants +6 Ranged Attack, +3 ordinary ammo '
            '(Ammo Cart refills), Range 6 if the unit has none, and Magic Shot. If the unit already has '
            'Magic Shot, upgrades it to Superior Magic Shot (+15% Magic Penetration).'
        ),
        'basic': (
            'Enchant one friendly stack for the rest of combat. Grants +6 Ranged Attack, +3 ordinary ammo '
            '(Ammo Cart refills), Range 6 if the unit has none, and Magic Shot. If the unit already has '
            'Magic Shot, upgrades it to Superior Magic Shot (+15% Magic Penetration).'
        ),
        'advanced': (
            'Enchant one friendly stack for the rest of combat. Grants +8 Ranged Attack, +4 ordinary ammo '
            '(Ammo Cart refills), Range 6 if the unit has none, and Magic Shot. If the unit already has '
            'Magic Shot, upgrades it to Superior Magic Shot (+15% Magic Penetration).'
        ),
        'expert': (
            'Enchant one friendly stack for the rest of combat. Grants +10 Ranged Attack, +5 ordinary ammo '
            '(Ammo Cart refills), Range 6 if the unit has none, and Magic Shot. If the unit already has '
            'Magic Shot, upgrades it to Superior Magic Shot (+15% Magic Penetration).'
        ),
    }
    historical_focus = (
        'Enchant one friendly stack for the rest of combat. Nonshooters gain ranged attacks with 3 hard charges; '
        'native shooters deal +20% ranged damage. These are physical attacks with normal ranged penalties. '
        'Each projectile consumes a charge; Ammo Cart does not replenish charges. Recasting resets charges to 3. '
        'Melee attacks are unchanged.'
    )
    if focus and all(focus.get(rank, {}).get('description') == expected
                     for rank, expected in current_focus.items()):
        for rank in current_focus:
            focus[rank]['description'] = historical_focus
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
