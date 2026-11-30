"""Selected provisional original Hoarded Power specialty icon pair."""
from .nhart_inexhaustible_knowledge_art import validate_specialty_icon_pair

KEY = 'hoardedPowerSpecialty'
WAVE_SHA256 = '2461195243f1a6dba61abbad4544eb672e34002cd63bf995a7ff18ab9712dcf9'
SELECTION = 'assets/new-horizons/hoarded-power-specialty-selection.json'
SELECTION_SHA256 = 'bde68a8ddfee1aa0832cb946c5a103a71d90b0db3768fde8f77ac8efe8d40ed5'
STEM = 'newHorizons/heroSpecialties/NagashHoardedPower'


def validate_hoarded_power(wave, entries, reader):
    validate_specialty_icon_pair(wave, entries, reader, KEY, WAVE_SHA256,
                                SELECTION, SELECTION_SHA256, STEM)
