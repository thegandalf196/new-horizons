"""Selected provisional original Hoarded Power specialty icon pair."""
import hashlib
import json
from .nhart_inexhaustible_knowledge_art import validate_specialty_icon_pair

KEY = 'hoardedPowerSpecialty'
WAVE_SHA256 = '2461195243f1a6dba61abbad4544eb672e34002cd63bf995a7ff18ab9712dcf9'
SELECTION = 'assets/new-horizons/hoarded-power-specialty-selection.json'
SELECTION_SHA256 = 'bde68a8ddfee1aa0832cb946c5a103a71d90b0db3768fde8f77ac8efe8d40ed5'
STEM = 'newHorizons/heroSpecialties/NagashHoardedPower'


def validate_hoarded_power(wave, entries, reader):
    validate_specialty_icon_pair(wave, entries, reader, KEY, WAVE_SHA256,
                                SELECTION, SELECTION_SHA256, STEM)


def hoarded_power_wave(waves):
    """Return the exact Hoarded Power wave, for counts that walk the released history."""
    matches = [wave for wave in waves if KEY in wave]
    if len(matches) != 1:
        raise ValueError('Missing or duplicate Hoarded Power specialty wave')
    payload = json.dumps(matches[0], sort_keys=True, separators=(',', ':')).encode()
    if hashlib.sha256(payload).hexdigest() != WAVE_SHA256:
        raise ValueError('Hoarded Power specialty wave changed')
    return matches[0]
