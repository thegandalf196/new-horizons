#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Generate curated module metadata from canonical settings; --check detects drift."""
import argparse
import json
from pathlib import Path
import re


BIOGRAPHY_FACTIONS = (
    'castle', 'rampart', 'tower', 'inferno', 'necropolis', 'dungeon',
    'stronghold', 'fortress', 'conflux',
)

DIAGNOSTIC_MODULE_VERSIONS = {
    'hero-preview': '0.3.0',
    'capability-preview': '0.4.0',
    'mastery-preview': '0.5.0',
}


# The product version: MAJOR.MINOR.PATCH, with -beta.N or -rc.N for Beta-track prereleases.
PRODUCT_VERSION = re.compile(r'((?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*))(?:-(?:beta|rc)\.[1-9][0-9]{0,8})?')


def load_product_version(root):
    version_config = json.loads((root / 'config' / 'newHorizonsVersion.json').read_text(encoding='utf-8'))
    version = version_config.get('version')
    if not isinstance(version, str) or not PRODUCT_VERSION.fullmatch(version):
        raise ValueError('config/newHorizonsVersion.json must provide MAJOR.MINOR.PATCH with an optional -beta.N or -rc.N')
    return version


def module_version_of(product_version):
    """The mod.json version: VCMI mod versions are X.Y.Z, so a prerelease keeps its MAJOR.MINOR.PATCH."""
    found = PRODUCT_VERSION.fullmatch(product_version)
    if found is None:
        raise ValueError('Invalid New Horizons product version: ' + product_version)
    return found.group(1)


def get_diagnostic_kind(args):
    if args.mastery_preview_output is not None:
        return 'mastery-preview'
    if args.capability_preview_output is not None or args.capability_only_control_output is not None:
        return 'capability-preview'
    if args.hero_preview_output is not None:
        return 'hero-preview'
    return None


def resolve_module_version(product_version, diagnostic_kind=None):
    if diagnostic_kind is None:
        return module_version_of(product_version)
    try:
        return DIAGNOSTIC_MODULE_VERSIONS[diagnostic_kind]
    except KeyError as error:
        raise ValueError(f'Unknown New Horizons diagnostic version: {diagnostic_kind}') from error


def biography_patch(root):
    result = {}
    for faction in BIOGRAPHY_FACTIONS:
        roster = json.loads((root / 'config' / 'heroes' / f'{faction}.json').read_text(encoding='utf-8'))
        authored = json.loads((root / 'config' / 'newHorizonsHeroBiographies' /
                               f'{faction}.json').read_text(encoding='utf-8'))
        if set(authored) != set(roster):
            raise ValueError(f'Biography decisions do not match the core {faction} roster')
        for hero, biography in authored.items():
            if biography is None:
                continue
            if not isinstance(biography, str) or not biography.strip():
                raise ValueError(f'Biography override for core:{hero} must be non-empty text or null')
            result[f'core:{hero}'] = {'texts': {'biography': biography}}
    return result


def argument_parser():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true')
    parser.add_argument('--refresh-authority-weights', action='store_true',
                        help='Regenerate only Authority class weights from the authored physical growth vectors, then update the module')
    previews = parser.add_mutually_exclusive_group()
    previews.add_argument('--hero-preview-output', type=Path,
                          help='Write a separate hero-development preview only to a new path under build/; never overwrite the working module')
    previews.add_argument('--capability-preview-output', type=Path,
                          help='Write unactivated capability rules only into a separate new candidate under build/')
    previews.add_argument('--capability-only-control-output', type=Path,
                          help='Write a separate diagnostic with capabilities on and primary growth off; never mutate a live module')
    previews.add_argument('--mastery-preview-output', type=Path,
                          help='Write future Artillery mastery rules/texts only to a new candidate under build/; no live activation')
    return parser


def authority_offer_weights(heroes):
    """Prototype normalized physical-growth weights; positive half ties round up."""
    profiles = heroes['classProfiles']
    if heroes.get('commandAuthorityPolicy') != {'version': 1} or len(profiles) != 18:
        raise ValueError('Authority weight generation requires the complete current class policy')
    physical = {key: sum(row['growth'][:2]) for key, row in profiles.items()}
    low, high = min(physical.values()), max(physical.values())
    if low == high:
        raise ValueError('Authority weight normalization requires distinct physical growth values')
    span = high - low
    return {key: 1 + (18 * (value - low) + span) // (2 * span)
            for key, value in physical.items()}


def refresh_authority_weights(root, check):
    path = root / 'config/newHorizonsHeroes.json'
    text = path.read_text(encoding='utf-8')
    heroes = json.loads(text)
    expected = authority_offer_weights(heroes)
    for key, weight in expected.items():
        pattern = r'("' + re.escape(key) + r'": \{"new-horizons:authority": )\d+'
        text, count = re.subn(pattern, lambda match: match[1] + str(weight), text)
        if count != 1:
            raise ValueError(f'Expected one authored Authority offer row for {key}')
    candidate = json.loads(text)
    for key, row in heroes['skillOfferWeights'].items():
        if {k: v for k, v in row.items() if k != 'new-horizons:authority'} != {
                k: v for k, v in candidate['skillOfferWeights'][key].items() if k != 'new-horizons:authority'}:
            raise ValueError('Authority regeneration changed unrelated offer weights')
    if check and candidate != heroes:
        raise ValueError('Authority offer weights drifted from physical growth')
    if not check and candidate != heroes:
        path.write_text(text, encoding='utf-8')


def content_patch_files():
    # These patch files contain explicit hero overrides plus the
    # creation-only neutralization and faction-skill presentation replacement
    # for legacy secondary-skill specialties. Keep it in the generated
    # manifest so the curated module cannot silently omit the retired-skill
    # audit fixes.
    hero_patch_files = [
        'config/heroes/fixedCreatureSpecialties.json',
        'config/heroes/biographies.json',
        'config/heroes/fafner.json',
        'config/heroes/halon.json',
        'config/heroes/seth.json',
        'config/heroes/vulnavia.json',
        'config/heroes/solmyr.json',
        'config/heroes/elandris.json',
        'config/heroes/hortenilla.json',
        'config/heroes/classSwaps.json',
    ]
    faction_patch_files = [
        'config/factions/uniqueBuildings.json',
        'config/factions/primaryRewards.json',
        'config/factions/universalMageGuilds.json',
        'config/factions/castleCreatureRanks.json',
        'config/factions/towerCreatureRanks.json',
        'config/factions/academyArt.json',
        'config/factions/confluxCreatureRanks.json',
    ]
    creature_patch_files = [
        'config/creatures/castle.json',
        'config/creatures/special.json',
        'config/creatures/tower.json',
        'config/creatures/livingArmor.json',
        'config/creatures/ghost.json',
        'config/creatures/mummies.json',
        'config/creatures/conflux.json',
        'config/creatures/experimentalValues.json',
        'config/creatures/attackSkills.json',
        'config/creatures/necropolis.json',
        'config/creatures/currentSpells.json',
    ]
    hero_class_patch_files = [
        'config/heroClasses/names.json',
    ]
    return hero_patch_files, faction_patch_files, creature_patch_files, hero_class_patch_files


def base_metadata(settings, schools, skills, module_version):
    hero_patch_files, faction_patch_files, creature_patch_files, hero_class_patch_files = content_patch_files()
    return {
        'name': 'New Horizons',
        'description': 'New Horizons adds six magic schools, revised Skills and perks, and 32 revised existing hero specialties. '
                       'Leadership coordinates arbitrarily large stacks through square-root direct-attack efficiency; all seven army slots are unrestricted. '
                       'Authority increases Leadership; Discipline governs Morale and Warfare specializes in Orders. '
                       'Each ordinary level-up presents four fixed weighted offers for one Skill or perk advancement; '
                       'perk offers show the full live eligible pool for their captured parent Skill. '
                       'Fresh heroes use their configured starting Skills and perks. External Skill teaching grants no automatic perk. Revised Estates adds kingdom effects, '
                       'remote stewards, defended mines and shared recruitment, construction and artifact quotes. '
                       'Ordinary Castle defaults replace Griffins with Swordsmen, except for Griffin specialists. '
                       'Fresh neutrals use 100% stock counts without Leadership calibration; recruitment growth remains separately 50%. '
                       'Elemental Attunement and the Fast/Full quick-combat choice are retained. '
                       'In-battle auto-resolve uses fast Quick Combat AI. Start a new game for the current rules. '
                       'Supported existing saves retain their captured rules and hero identities. '
                       'Generated by tools/update-new-horizons-module.py from config/newHorizons*.json.',
        'modType': 'Mechanics',
        'version': module_version,
        'author': 'New Horizons contributors',
        'licenseName': 'GPL-2.0-or-later; existing independently authored artwork CC0-1.0; supplied Mage Guild assets retain original rights; supplied Academy art retains author rights',
        'licenseURL': 'https://www.gnu.org/licenses/old-licenses/gpl-2.0.html',
        'depends': ['vcmi'],
        'keepDisabled': False,
        # Named-file settings use the module's own filesystem, not core's config.
        # Inline generated settings preserve one authoring source without changing
        # that isolation or relying on an unmounted core file reference.
        'settings': settings,
        'creatures': creature_patch_files,
        'heroClasses': hero_class_patch_files,
        'heroes': hero_patch_files,
        'artifacts': ['config/artifacts/spellbindersHat.json',
                      'config/artifacts/scaledAttributesAndMovement.json',
                      'config/artifacts/speedAndInitiative.json',
                      'config/artifacts/elementalOrbs.json',
                      'config/artifacts/adventureMovementCasts.json',
                      'config/artifacts/manaRegeneration.json',
                      'config/artifacts/factionSupportEquipment.json',
                      'config/artifacts/ammoCartPrice.json',
                      'config/artifacts/repairedArtifacts.json',
                      'config/artifacts/newArtifacts.json',
                      'config/artifacts/reworkedArtifacts.json'],
        'factions': faction_patch_files,
        'objects': ['config/objects/magicSpring.json', 'config/objects/primaryRewards.json',
                    'config/objects/scaledMovement.json'],
        'scripts': ['config/scripts/cabirRepair.json', 'config/scripts/genieLuck.json', 'config/scripts/frostMantle.json', 'config/scripts/devour.json'],
        'spells': [
            'config/spells/newHorizons.json',
            'config/spells/summonLivingArmor.json',
            'config/spells/massVariants.json',
            'config/spells/elementalDamageTags.json',
            'config/spells/immunityPiercing.json',
            'config/spells/resistanceIgnoring.json',
            'config/spells/cabirRepair.json',
            'config/spells/genieLuck.json',
            'config/spells/infernoSpecialties.json',
            'config/spells/devour.json',
        ],
        'spellSchools': schools,
        'templates': ['config/templates/twinVales.json', 'config/templates/sunderedMarches.json', 'config/templates/longWatch.json'],
        'skills': skills,
        # Selected runtime art retains its full virtual paths in one container.
        # Bootstrap UI also mounts this pack in builtin scope (filesystem.json).
        'filesystem': {'': [{'type': 'nhart', 'path': '/NewHorizons.nhart'}]},
    }


def primary_reward_patches(rules):
    """Compile legacy-point templates into concrete new-world reward data."""
    if set(rules) != {'schemaVersion', 'legacyPointValue', 'objects', 'factions'}:
        raise ValueError('Invalid primary reward configuration fields')
    if type(rules['schemaVersion']) is not int or rules['schemaVersion'] != 1:
        raise ValueError('Unsupported primary reward configuration version')
    point = rules['legacyPointValue']
    if type(point) is not int or not 1 <= point <= 1000:
        raise ValueError('Primary reward point value must be an integer from 1 to 1000')

    def render(value):
        if isinstance(value, dict):
            return {key: render(item) for key, item in value.items()}
        if isinstance(value, list):
            return [render(item) for item in value]
        if isinstance(value, str):
            return value.replace('{doublePoint}', str(2 * point)).replace('{point}', str(point))
        return value

    def scale_rewards(configuration):
        for reward in configuration['rewards']:
            for attribute, amount in reward.get('primary', {}).items():
                if type(amount) is not int or amount <= 0 or amount * point > 10000:
                    raise ValueError('Invalid legacy primary reward amount')
                reward['primary'][attribute] = amount * point

    objects = render(rules['objects'])
    factions = render(rules['factions'])
    for obj in objects.values():
        for configuration in obj['types'].values():
            scale_rewards(configuration)
    for faction in factions.values():
        for building in faction['town']['buildings'].values():
            scale_rewards(building['configuration'])
    return {
        'config/objects/primaryRewards.json': objects,
        'config/factions/primaryRewards.json': factions,
    }


def write_outputs(root, parser, check, metadata, destination, preview_output, canonical):
    expected = json.dumps(metadata, indent='\t', ensure_ascii=False) + '\n'
    biographies = json.dumps(biography_patch(root), indent='\t', ensure_ascii=False) + '\n'
    biography_destination = root / 'Mods/new-horizons/Content/config/heroes/biographies.json'
    creature_values = json.dumps(canonical('newHorizonsCreatureExperimentalValues.json'),
                                indent='\t', ensure_ascii=False) + '\n'
    creature_values_destination = root / 'Mods/new-horizons/Content/config/creatures/experimentalValues.json'
    primary_rewards = primary_reward_patches(canonical('newHorizonsPrimaryRewards.json'))
    primary_outputs = {root / 'Mods/new-horizons/Content' / path:
                       json.dumps(value, indent='\t', ensure_ascii=False) + '\n'
                       for path, value in primary_rewards.items()}
    if check:
        for path, text in primary_outputs.items():
            if not path.is_file() or path.read_text(encoding='utf-8') != text:
                parser.exit(1, 'Curated primary rewards are stale; run tools/update-new-horizons-module.py\n')
        if (not creature_values_destination.is_file()
                or creature_values_destination.read_text(encoding='utf-8') != creature_values):
            parser.exit(1, 'Curated creature experimental values are stale; run tools/update-new-horizons-module.py\n')
        if not destination.is_file() or destination.read_text(encoding='utf-8') != expected:
            parser.exit(1, 'Curated module metadata is stale; run tools/update-new-horizons-module.py\n')
        if (not biography_destination.is_file()
                or biography_destination.read_text(encoding='utf-8') != biographies):
            parser.exit(1, 'Curated hero biographies are stale; run tools/update-new-horizons-module.py\n')
        print(f'PASS: module settings, six schools, {len(metadata["skills"])} Skill entities, perk registry, primary rewards, image mount and metadata match canonical data')
    else:
        destination.parent.mkdir(parents=True, exist_ok=True)
        destination.write_text(expected, encoding='utf-8')
        if preview_output is None:
            for path, text in primary_outputs.items():
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text(text, encoding='utf-8')
            creature_values_destination.parent.mkdir(parents=True, exist_ok=True)
            creature_values_destination.write_text(creature_values, encoding='utf-8')
            biography_destination.parent.mkdir(parents=True, exist_ok=True)
            biography_destination.write_text(biographies, encoding='utf-8')
        print('Updated ' + str(destination.relative_to(root)))


def apply_default_edition(settings, metadata, canonical):
    """Attach the live edition's saved registries, convenience content and resources."""
    settings['artifacts'] = canonical('newHorizonsArtifacts.json')
    settings['towns'] = {'specializations': canonical('newHorizonsTownSpecializations.json')}
    # Default edition carries current captured magic and faction rules and
    # carries the canonical perk registry for saved runtime identity.
    # Explicit historical preview/control branches retain their own identities.
    settings['heroes']['newHorizonsPerks'] = canonical('newHorizonsPerks.json')
    # Random artifact exclusions change new-game content; managed profiles
    # must not silently retain the older module settings.
    metadata['bonuses'] = canonical('newHorizonsConvenienceBonuses.json')
    metadata['filesystem'][''] = [
        {'type': 'dir', 'path': '/Content'},
        {'type': 'nhart', 'path': '/NewHorizons.nhart'},
    ]
    metadata['description'] += (f' Includes the {len(metadata["skills"])}-Skill, ten-perk registry; configured active entries '
                                'require corresponding runtime and gameplay verification while remaining entries '
                                'stay planned. '
                                'Includes independently authored quick-save/load buttons and creature ability '
                                'icons; landscape presentation only. '
                                'Selectively reviewed hero biography rewrites replace only entries proven '
                                'stronger than the installed originals.')


def main():
    parser = argument_parser()
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    if args.refresh_authority_weights:
        if get_diagnostic_kind(args) is not None:
            parser.error('Authority source regeneration cannot be combined with a diagnostic preview')
        refresh_authority_weights(root, args.check)
    def canonical(name):
        return json.loads((root / 'config' / name).read_text(encoding='utf-8'))

    product_version = load_product_version(root)
    module_version = resolve_module_version(product_version, get_diagnostic_kind(args))

    settings = canonical('newHorizonsCombat.json')
    settings['creatures'] = {'newHorizonsCategories': canonical('newHorizonsCreatureCategories.json')}
    settings['magic'] = {'newHorizons': canonical('newHorizonsMagic.json')}
    settings['heroes'] = {'newHorizons': canonical('newHorizonsHeroes.json')}
    schools = canonical('newHorizonsSchools.json')
    skills = canonical('newHorizonsSkills.json')
    hero_class_translations = canonical('newHorizonsHeroClassTexts.json')
    category_translations = canonical('newHorizonsCreatureCategoryTexts.json')
    fort_translations = canonical('newHorizonsFortTexts.json')
    muster_translations = canonical('newHorizonsMusterTexts.json')
    combat_translations = canonical('newHorizonsCombatTexts.json')
    adventure_translations = canonical('newHorizonsAdventureSpellTexts.json')
    economy_translations = canonical('newHorizonsEconomyTexts.json')
    metadata = base_metadata(settings, schools, skills, module_version)
    metadata['description'] += (' Every level grants one Primary Attribute point, drawn by the percentages of the hero class, '
                                'with no bonus rolls from Skills. '
                                'Future mastery and creature-tier work remains separate.')
    destination = root / 'Mods/new-horizons/mod.json'
    preview_output = args.mastery_preview_output or args.capability_only_control_output or args.capability_preview_output or args.hero_preview_output
    # Keep the class identity override in every non-mastery diagnostic module
    # too.  These candidates still render ordinary hero windows; omitting the
    # translation here makes a freshly generated preview regress to Alchemist
    # even though the live curated module is correctly localized.
    if preview_output is not None and args.mastery_preview_output is None:
        metadata['translations'] = dict(hero_class_translations)
        metadata['translations'].update(combat_translations)
        metadata['translations'].update(adventure_translations)
        metadata['translations'].update(economy_translations)
    if preview_output is not None:
        destination = preview_output.resolve()
        if not destination.is_relative_to((root / 'build').resolve()):
            parser.error('Hero preview output must be under the ignored build/ tree')
        if destination.exists() and not args.check:
            parser.error('Refusing to replace an existing preview; preserve frozen candidates')
    if args.hero_preview_output is None:
        settings['heroes']['newHorizonsCapabilities'] = canonical('newHorizonsCapabilities.json')
        metadata['description'] += ' Siege retains skill-trained ballista scaling.'
    if args.capability_only_control_output is not None:
        settings['heroes']['newHorizons'] = {}
        metadata['name'] = 'New Horizons (capability-only diagnostic)'
        metadata['description'] += (' DIAGNOSTIC ONLY: primary growth is disabled; authored primary values remain. '
                                    'This separate control is for ordinary saved-identity/UI testing, not a release preset.')
    if args.mastery_preview_output is not None or preview_output is None:
        settings['heroes']['newHorizonsMasteries'] = canonical('newHorizonsMasteries.json')
        metadata['translations'] = canonical('newHorizonsMasteryTexts.json')
        metadata['translations'].update(category_translations)
        metadata['translations'].update(fort_translations)
        metadata['translations'].update(muster_translations)
        metadata['translations'].update(combat_translations)
        metadata['translations'].update(adventure_translations)
        metadata['translations'].update(economy_translations)
        if preview_output is None:
            metadata['translations'].update(hero_class_translations)
        metadata['description'] += (' Separate future Artillery mastery candidate: one permanent extra choice '
                                    'after a level gained with prior Expert Artillery. Not secondary rank four '
                                    'or completion of other mastery families, creature tiers or new spell effects.')
    if preview_output is None:
        apply_default_edition(settings, metadata, canonical)
    write_outputs(root, parser, args.check, metadata, destination, preview_output, canonical)


if __name__ == '__main__':
    main()
