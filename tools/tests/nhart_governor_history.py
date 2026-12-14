"""Exact Beta 14 Governor additions and the following summary-only art waves."""
import hashlib
import json


# Six 22px icons shipped between two ledger entries. The later picker and its
# expansion add different 44px resources in the same family.
GOVERNOR_ICONS = tuple('DATA/GovernorProjectIcons/' + name + '.png' for name in (
    'dwelling', 'fortifications', 'jurisdiction', 'mine-guards', 'mine', 'research'))
GOVERNOR_ROWS_SHA256 = '5b054d95af5031503cedc2f15918eb8505f8496cb63799c86375b0b3bd05353e'
BEFORE_ARCHIVE = '137202ce9639f9cb264d348e142c7a9c4debe8677643076aff3bae4373535fab'
AFTER_ARCHIVE = 'a0b3e0e424fd07df680d7efa1fea38bb0c2591f3335e630d5d7132b12c4b4255'

# These three waves declare top-level resource lists with a summary object,
# unlike the later selections with one list per record. Pin their entire
# records, including the archive, predecessor and approval metadata.
SUMMARY_WAVES = {
    'governorProjectMenuArtwork': {
        '0f1a2bb4ebf936935858d9af677f4845b270275061bda22a5e1881d154a62468': 37,
        'dd8b9c56f3cb3a1645647bfbfd831172933c2fcdca2f210230a0304837b61b5f': 6,
    },
    'confluxFaerieNexusArtwork': {
        '8c29bc68f5edef658613c48e822c09f458fcbc1ba476642368b14f309d8ab6a0': 115,
    },
}


def digest(value):
    return hashlib.sha256(json.dumps(value, sort_keys=True, separators=(',', ':')).encode()).hexdigest()


def governor_boundary(earlier, later):
    before, after = earlier.get('newArchiveSha256'), later.get('baselineArchiveSha256')
    if before != BEFORE_ARCHIVE and after != AFTER_ARCHIVE:
        return False
    if (before, after, earlier['entryCount'], later['baselineCount']) != (BEFORE_ARCHIVE, AFTER_ARCHIVE, 6904, 6910):
        raise ValueError('Governor icon archive boundary changed')
    return True


def remove_governor_icons(entries):
    """Reverse exactly the six historical rows, including provenance."""
    if digest([entries.get(name) for name in GOVERNOR_ICONS]) != GOVERNOR_ROWS_SHA256:
        raise ValueError('Governor icon selection or provenance changed')
    for name in GOVERNOR_ICONS:
        del entries[name]


def summary_header_digest(wave, header):
    """The first picker recorded CRLF, the expansion and Faerie recorded LF."""
    from .nhart_source_transitions import reverse_changes, source_records
    changes = source_records()['client/windows/NewHorizonsPerkIcons.h']['changes']
    # Keep the ten transitions through Quartermaster. Tides and Beta 19 came later.
    historical = reverse_changes(header, changes[10:])
    if wave['baselineArchiveSha256'] == AFTER_ARCHIVE:
        historical = historical.replace('\n', '\r\n')
    return hashlib.sha256(historical.encode()).hexdigest()


def summary_resources(wave):
    for key, approved in SUMMARY_WAVES.items():
        if key in wave:
            if approved.get(digest(wave)) != len(wave['resources']):
                raise ValueError('Unrecognized art summary for ' + key)
            return set(wave['resources'])
    return set()
