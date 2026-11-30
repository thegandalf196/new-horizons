"""Owner-approved Vulnavia Embalmer specialty icon pair."""
from .nhart_inexhaustible_knowledge_art import validate_specialty_icon_pair

KEY = 'vulnaviaEmbalmerSpecialty'
WAVE_SHA256 = '6e2a6acb73d014f10ee9a0b8dfd0da2df5ef5955860a0486d080b21b41b28a66'
SELECTION = 'assets/new-horizons/vulnavia-embalmer-specialty-selection.json'
SELECTION_SHA256 = 'fdbb7dc8a90a8ca01f521b5eaf7525c534320219a8ec29f11cf911a29e603c92'
STEM = 'newHorizons/heroSpecialties/VulnaviaEmbalmer'


def validate_vulnavia_embalmer(wave, entries, reader):
    validate_specialty_icon_pair(wave, entries, reader, KEY, WAVE_SHA256,
                                SELECTION, SELECTION_SHA256, STEM)
