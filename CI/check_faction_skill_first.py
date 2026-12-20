#!/usr/bin/env python3
"""Check that every default starting profile lists the hero's Faction Skill first.

A hero's faction is the faction of the hero type's class (config/heroes/*.json,
the New Horizons heroes in Mods/new-horizons/Content/config/heroes/*.json and
config/heroClasses.json). A class's Faction Skill is
startingSkills.factionSkills for that faction, and it must carry weight 10 (the
highest offer weight) in that class's skillOfferWeights row. A default profile in
startingSkills.startingDevelopmentProfiles that contains its Faction Skill must
list it first; the other Skills keep their authored order. The canonical
config/newHorizonsHeroes.json and its generated module copy are both checked.
Saved heroes are not data here: their stored order is never rewritten.
"""
import argparse
import json
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[1]
FACTION_WEIGHT = 10
SOURCES = (
    ('config/newHorizonsHeroes.json', ()),
    ('Mods/new-horizons/mod.json', ('settings', 'heroes', 'newHorizons')),
)
_COMMENT = re.compile(r'"(?:\\.|[^"\\])*"|//[^\r\n]*|/\*[\s\S]*?\*/')
_TRAILING_COMMA = re.compile(r'"(?:\\.|[^"\\])*"|,(?=\s*[}\]])')


def load_jsonc(path):
    """Read VCMI JSON with comments and trailing commas, keeping string contents."""
    text = path.read_text(encoding='utf-8')
    keep = lambda match: match.group(0) if match.group(0).startswith('"') else ''
    return json.loads(_TRAILING_COMMA.sub(keep, _COMMENT.sub(keep, text)))


HERO_ROSTERS = (('config/heroes', 'core:'), ('Mods/new-horizons/Content/config/heroes', 'new-horizons:'))


def hero_factions(root):
    """Map core and New Horizons hero identities to core factions through their class."""
    classes = load_jsonc(root / 'config/heroClasses.json')
    result = {}
    for folder, scope in HERO_ROSTERS:
        for roster in sorted((root / folder).glob('*.json')):
            for hero, definition in load_jsonc(roster).items():
                if isinstance(definition, dict) and 'class' in definition:
                    hero_class = definition['class'].removeprefix('core:')
                    result[scope + hero] = 'core:' + classes[hero_class]['faction']
    return result


def class_issues(rules, classes):
    issues = []
    faction_skills = rules['startingSkills']['factionSkills']
    for name, definition in sorted(classes.items()):
        weights = rules['skillOfferWeights'].get('core:' + name)
        own = faction_skills.get('core:' + definition['faction'])
        if own is None:
            issues.append(f"core:{name}: missing Faction Skill for core:{definition['faction']}")
            continue
        if weights is None:
            issues.append(f'core:{name}: missing skill offer weights')
            continue
        if weights.get(own) != FACTION_WEIGHT:
            issues.append(f'core:{name}: its Faction Skill {own} does not have offer weight {FACTION_WEIGHT}')
    return issues


def profile_issues(rules, factions):
    issues = []
    starting = rules['startingSkills']
    for hero, profile in starting['startingDevelopmentProfiles'].items():
        faction = factions.get(hero)
        if faction is None:
            issues.append(f'{hero}: no hero class with a faction')
            continue
        own = starting['factionSkills'].get(faction)
        if own is None:
            issues.append(f'{hero}: missing Faction Skill for {faction}')
            continue
        skills = [row['skill'] for row in profile['skills']]
        if own in skills and skills[0] != own:
            issues.append(f'{hero}: lists {skills}; its Faction Skill {own} must be first')
    return issues


def check(root):
    factions = hero_factions(root)
    classes = load_jsonc(root / 'config/heroClasses.json')
    issues = []
    for relative, path in SOURCES:
        rules = load_jsonc(root / relative)
        for key in path:
            rules = rules[key]
        issues += [f'{relative}: {issue}' for issue in class_issues(rules, classes) + profile_issues(rules, factions)]
    return issues


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=ROOT)
    args = parser.parse_args(argv)
    issues = check(args.root)
    for issue in issues:
        print(issue, file=sys.stderr)
    if issues:
        return 1
    print('Faction Skill first: every default starting profile passes')
    return 0


if __name__ == '__main__':
    sys.exit(main())
