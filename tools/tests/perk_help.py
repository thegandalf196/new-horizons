# SPDX-License-Identifier: GPL-2.0-or-later
"""Separate the bounded primary summary from the exact secondary help."""
GOVERNOR_HELP = {
    'new-horizons:recruitment.externalRecruiter':
        'Adds 15% of base work to dwelling development at each eligible dawn.',
    'new-horizons:estates.stewardship':
        'During active governor service, contributes 1,000 Gold per day instead of 500, before income modifiers.',
    'new-horizons:learning.scholar':
        'Adds 20% of base work to spell research at each eligible dawn.',
}


def primary_summary(perk):
    text = perk['description']
    if perk['id'] in GOVERNOR_HELP:
        suffix = '\n\n{yellowBold|Governor:} {white|' + GOVERNOR_HELP[perk['id']] + '}'
    elif perk['id'] == 'new-horizons:authority.regimentalOrganization':
        suffix = ' Upgrades belong to their base creature line.'
    else:
        return text
    if not text.endswith(suffix):
        raise AssertionError(f"Missing or changed secondary help for {perk['id']}")
    return text.removesuffix(suffix)
