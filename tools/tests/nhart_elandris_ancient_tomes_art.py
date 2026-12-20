"""Owner-selected Elandris specialty icon for Connoisseur of Ancient Tomes (D2, 2026-12-08)."""
from .nhart_inexhaustible_knowledge_art import validate_specialty_icon_pair
import hashlib
import json

KEY = 'elandrisAncientTomesSpecialty'
WAVE_SHA256 = 'edbbb6788b9ee9e1836f0e55a216bc11bd65ddbda703d001bfc41a5ada01f2df'
SELECTION = 'assets/new-horizons/elandris-ancient-tomes-specialty-selection.json'
SELECTION_SHA256 = '1a32a3d465255cdac6ed4c6a383f5bb6d1c60fbadcbdb0440e77995135490349'
STEM = 'newHorizons/heroSpecialties/ElandrisAncientTomes'
EXPECTED = {'SPRITES/%s/%s' % (STEM, name) for name in ('32.json', '44.json', 'icon-32.png', 'icon-44.png')}


def elandris_ancient_tomes_wave(waves):
    matches = [wave for wave in waves if KEY in wave]
    if len(matches) != 1:
        raise ValueError('Missing or duplicate Elandris specialty wave')
    payload = json.dumps(matches[0], sort_keys=True, separators=(',', ':')).encode()
    if hashlib.sha256(payload).hexdigest() != WAVE_SHA256:
        raise ValueError('Elandris specialty wave changed')
    return matches[0]


def validate_elandris_ancient_tomes(wave, entries, reader):
    elandris_ancient_tomes_wave([wave])
    if wave['replacedEntries']:
        raise ValueError('The Elandris specialty icon replaces no earlier resource')
    validate_specialty_icon_pair(wave, entries, reader, KEY, WAVE_SHA256,
                                SELECTION, SELECTION_SHA256, STEM)
