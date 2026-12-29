#!/usr/bin/env python3
"""Check that spell texts state the damage formula the rules use.

config/newHorizonsMagic.json gives a damage spell `directDamage` with a base and a Spell
Power coefficient, divided by the `powerDivisor` of config/newHorizonsHeroes.json. Every description of such a spell that names a formula
("100 + 40 x scaled Spell Power") must name exactly that one. Descriptions generated at run
time read the same rules, so the description table in lib/spells/CoreSpellPresentation.cpp
must cover every original spell with such a formula, whose own text describes the
original game's damage.
"""
import argparse
from decimal import Decimal
from pathlib import Path
import re
import sys

from check_movement_scale import load_jsonc, merged_content

ROOT = Path(__file__).resolve().parents[1]
PRESENTATION = 'lib/spells/CoreSpellPresentation.cpp'
OWN_DESCRIPTION = {'core:chainLightning'}  # described by NewHorizonsMagicPresentation.cpp, without a formula
FORMULA = re.compile(r'(\d+) \+ (\d+(?:\.\d+)?) x (?:[a-z\' ]*)Spell Power')


def text_issues(rules, spells, divisor):
    issues = []
    for key, row in rules['spells'].items():
        damage = row.get('directDamage')
        levels = spells.get(key, {}).get('levels') or {}
        if not damage:
            continue
        expected = (Decimal(damage['base']), Decimal(damage['powerCoefficient']) / divisor)
        for level, definition in levels.items():
            for base, coefficient in FORMULA.findall((definition or {}).get('description') or ''):
                if (Decimal(base), Decimal(coefficient)) != expected:
                    issues.append(f'{key} ({level}): the text says {base} + {coefficient} x Spell Power, '
                                  f'the rules {expected[0]} + {expected[1].normalize():f} x')
    return issues


def coverage_issues(rules, source):
    described = set(re.findall(r'\{"(core:\w+)", "', source))
    damaging = {key for key, row in rules['spells'].items() if key.startswith('core:') and row.get('directDamage')}
    return ([f'{key}: {PRESENTATION} does not describe its damage, so the original text is shown'
             for key in sorted(damaging - described - OWN_DESCRIPTION)]
            + [f'{key}: {PRESENTATION} describes damage the rules do not give' for key in sorted(described - damaging)])


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=ROOT)
    root = parser.parse_args(argv).root
    rules = load_jsonc(root / 'config/newHorizonsMagic.json')
    spells = {key.removeprefix('spells/'): value for key, value in merged_content(root).items() if key.startswith('spells/')}
    divisor = load_jsonc(root / 'config/newHorizonsHeroes.json')['powerDivisor']
    issues = text_issues(rules, spells, divisor) + coverage_issues(rules, (root / PRESENTATION).read_text(encoding='utf-8'))
    for issue in issues:
        print(issue, file=sys.stderr)
    if issues:
        return 1
    checked = sum(1 for key, row in rules['spells'].items() if row.get('directDamage')
                  and any(FORMULA.search((level or {}).get('description') or '') for level in (spells.get(key, {}).get('levels') or {}).values()))
    print(f'Spell texts: {checked} written damage formulas match the rules')
    return 0


if __name__ == '__main__':
    sys.exit(main())
