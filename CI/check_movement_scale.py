#!/usr/bin/env python3
"""Check that no flat Movement amount is left on the original scale.

A hero has about 200 Movement a day and a straight step costs 10; the original game
used about 2000 and 100. The core data keeps its original amounts and the New Horizons
module patches them, so this check merges both the way the game does and looks at the
result: every `movePoints` reward and every flat MOVEMENT bonus must stay within
LIMIT points. Percentages (`movePercentage`, PERCENT_TO_* bonuses) are not flat amounts.
An original amount that never reaches a hero is listed in EXEMPT with its reason; an
entry there that no longer matches anything is reported too.
"""
import argparse
import json
from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[1]
MODULE = 'Mods/new-horizons'
LIMIT = 100  # half a day of a starting hero; the largest shipped amount is the Oasis with 80
CATEGORIES = ('artifacts', 'creatures', 'factions', 'heroes', 'heroClasses', 'objects', 'skills', 'spells')
MOVEMENT_BONUSES = {'MOVEMENT', 'QUICK_VICTORY_MOVEMENT', 'VISIT_MOVEMENT'}
FLAT_VALUE_TYPES = {None, 'ADDITIVE_VALUE', 'BASE_NUMBER'}
EXEMPT = {
    'factions/core:castle/town/buildings/special1/bonuses':
        'the engine replaces this exact bonus by the percentage given on departure (newHorizonsLighthouse)',
    'heroes/core:sylvia/specialty':
        'needs the retired Navigation skill, which no hero can have',
    'heroes/core:voy/specialty':
        'needs the retired Navigation skill, which no hero can have',
    'config/buildingsLibrary.json/lighthouse':
        'template for towns of other modules; no shipped town uses it',
    'config/buildingsLibrary.json/stables':
        'template for towns of other modules; no shipped town uses it',
}
_COMMENT = re.compile(r'"(?:\\.|[^"\\])*"|//[^\r\n]*|/\*[\s\S]*?\*/')
_TRAILING_COMMA = re.compile(r'"(?:\\.|[^"\\])*"|,(?=\s*[}\]])')


def load_jsonc(path):
    """Read VCMI JSON with comments and trailing commas, keeping string contents."""
    def keep(match):
        return match.group(0) if match.group(0).startswith('"') else ''
    return json.loads(_TRAILING_COMMA.sub(keep, _COMMENT.sub(keep, path.read_text(encoding='utf-8'))))


def merge(base, patch):
    """Merge a patch the way JsonUtils::merge does."""
    if patch is None:
        return None
    if isinstance(patch, dict) and isinstance(base, dict):
        result = dict(base)
        for key, value in patch.items():
            name, _, override = key.partition('#')
            result[name] = value if override == 'override' else merge(result.get(name), value)
        return result
    if isinstance(patch, dict) and isinstance(base, list):
        result = list(base)
        for key, value in sorted(patch.items()):
            index = int(key.partition('@')[2] or 1) - 1  # entries are numbered from one
            if not 0 <= index < max(1, len(result)):
                raise ValueError(f'{key} names no entry of a list of {len(result)}; the game ignores it')
            if key == 'append':
                result.append(value)
            elif key == 'appendItems':
                result.extend(value)
            elif key.startswith('insert@'):
                result.insert(index, value)
            elif key.startswith('modify@'):
                result[index] = merge(result[index], value)
        return result
    return patch


def merged_content(root):
    """Every entry of the shipped content after the New Horizons module patched it."""
    core = load_jsonc(root / 'config/gameConfig.json')
    module = load_jsonc(root / MODULE / 'mod.json')
    content = {}
    for category in CATEGORIES:
        for sources, folder, scope in ((core, '', 'core:'), (module, f'{MODULE}/Content', 'new-horizons:')):
            sources_of_category = sources.get(category) or []
            if isinstance(sources_of_category, dict):  # written into the module description itself
                for key, value in sources_of_category.items():
                    identity = f'{category}/{key if ":" in key else scope + key}'
                    content[identity] = merge(content.get(identity), value)
                continue
            for name in sources_of_category:
                path = root / folder / name
                if not path.exists():
                    path = root / folder / 'config' / name
                for key, value in load_jsonc(path).items():
                    identity = f'{category}/{key if ":" in key else scope + key}'
                    content[identity] = merge(content.get(identity), value)
    for path in [root / 'config/buildingsLibrary.json', *sorted((root / 'config').glob('newHorizons*.json'))]:
        if path.exists():
            content[path.relative_to(root).as_posix()] = load_jsonc(path)
    return content


def numbers(value):
    """The amounts a reward value can take: a number, or numbers inside a range or a choice."""
    if isinstance(value, bool):
        return []
    if isinstance(value, (int, float)):
        return [value]
    children = value.values() if isinstance(value, dict) else value if isinstance(value, list) else []
    return [number for child in children for number in numbers(child)]


def flat_amounts(node, path):
    """Yield (path, amount) for every flat Movement amount below a node."""
    if isinstance(node, dict):
        if str(node.get('type', '')).split('.')[-1] in MOVEMENT_BONUSES and node.get('valueType') in FLAT_VALUE_TYPES:
            updater = node.get('updater')
            growth = updater.get('valPer20') if isinstance(updater, dict) else None
            yield from ((path, amount) for value in (node.get('val'), growth) for amount in numbers(value))
        for key, value in node.items():
            if key == 'movePoints':
                yield from ((f'{path}/{key}', amount) for amount in numbers(value))
            else:
                yield from flat_amounts(value, f'{path}/{key}')
    elif isinstance(node, list):
        for index, value in enumerate(node):
            yield from flat_amounts(value, f'{path}/{index}')


def issues_of(content, exempt=None):
    exempt = EXEMPT if exempt is None else exempt
    issues, used = [], set()
    for identity, value in content.items():
        for path, amount in flat_amounts(value, identity):
            if abs(amount) <= LIMIT:
                continue
            reason = next((prefix for prefix in exempt if path == prefix or path.startswith(prefix + '/')), None)
            if reason:
                used.add(reason)
            else:
                issues.append(f'{path}: {amount} flat Movement; a day is about 200 and a step 10, so at most {LIMIT} is allowed')
    issues += [f'{prefix}: this exemption matches nothing any more; remove it' for prefix in exempt if prefix not in used]
    return issues


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=ROOT)
    content = merged_content(parser.parse_args(argv).root)
    issues = issues_of(content)
    for issue in issues:
        print(issue, file=sys.stderr)
    if issues:
        return 1
    count = sum(1 for identity, value in content.items() for _ in flat_amounts(value, identity))
    print(f'Movement scale: {count} flat amounts, all within {LIMIT} or exempt with a reason')
    return 0


if __name__ == '__main__':
    sys.exit(main())
