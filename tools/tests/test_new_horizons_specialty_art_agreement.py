# SPDX-License-Identifier: GPL-2.0-or-later
"""Hero specialty icons: the resolved-artwork expectations agree with the art pack.

The native test NewHorizonsSpecialtyArtAgreementTest resolves every hero's
specialty exactly as the hero window does at a fresh default start and compares
it with its EXPECTED table. This check binds that table to the art pack: a hero
whose newest packed specialty icon is not the one the game shows must say why.
"""

import json
import re
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]
NATIVE_TEST = ROOT / "test/server/battles/NewHorizonsSpecialtyArtAgreementTest.cpp"
ADDITIONS = ROOT / "assets/new-horizons/runtime-art-additions.json"
MANIFEST = ROOT / "assets/new-horizons/runtime-art-manifest.json"
STEM = re.compile(r"SPRITES/newHorizons/heroSpecialties/([A-Za-z0-9]+)/44\.json$")
ROW = re.compile(r'^\s*\{"((?:core|new-horizons):[A-Za-z0-9]+)", "([A-Za-z0-9]*)", "([^"]*)"\},?\s*$')


# A renamed hero keeps its identifier; stems made after the rename use the new name.
RENAMED = {"core:gelare": "Elandris"}


def hero_prefix(hero):
    name = hero.split(":", 1)[1]
    return name[0].upper() + name[1:]


def owner_of(stem, prefixes):
    """The hero whose name begins the stem; the next letter must start a new word."""
    names = [(hero, prefix) for hero, prefix in prefixes.items()]
    names += [(hero, name) for hero, name in RENAMED.items() if hero in prefixes]
    matches = [(hero, prefix) for hero, prefix in names
               if stem.startswith(prefix) and len(stem) > len(prefix) and stem[len(prefix)].isupper()]
    return max(matches, key=lambda match: len(match[1]))[0] if matches else None


class SpecialtyArtAgreementTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.expected = {}
        for line in NATIVE_TEST.read_text(encoding="utf-8").splitlines():
            if match := ROW.match(line):
                hero, stem, reason = match.groups()
                if hero in cls.expected:
                    raise AssertionError(f"duplicate expectation for {hero}")
                cls.expected[hero] = (stem, reason)
        # Waves are appended in delivery order, so a later wave holds newer art.
        cls.newest = {}
        prefixes = {hero: hero_prefix(hero) for hero in cls.expected}
        cls.unowned = []
        for wave in json.loads(ADDITIONS.read_text(encoding="utf-8"))["waves"]:
            for resource in wave.get("resources", []):
                if match := STEM.match(resource):
                    hero = owner_of(match.group(1), prefixes)
                    if hero is None:
                        cls.unowned.append(match.group(1))
                    else:
                        cls.newest[hero] = match.group(1)
        manifest = json.loads(MANIFEST.read_text(encoding="utf-8"))
        cls.packed = {entry["resource"] for entry in manifest["entries"]}

    def test_table_is_parsed_and_covers_every_packed_specialty_icon(self):
        self.assertGreaterEqual(len(self.expected), 150)
        self.assertEqual(self.unowned, [], "packed specialty icons whose hero has no expectation row")

    def test_expected_icons_are_packed_at_both_sizes(self):
        for hero, (stem, _) in self.expected.items():
            if not stem:
                continue
            for size in ("32", "44"):
                resource = f"SPRITES/newHorizons/heroSpecialties/{stem}/{size}.json"
                self.assertIn(resource, self.packed, hero)

    def test_newest_packed_icon_is_shown_or_the_exception_is_explained(self):
        for hero, (stem, reason) in self.expected.items():
            with self.subTest(hero=hero):
                newest = self.newest.get(hero, "")
                if stem == newest:
                    self.assertEqual(reason, "", f"{hero} shows its newest icon; drop the stale reason")
                else:
                    self.assertTrue(reason, f"{hero} shows {stem or 'no New Horizons icon'} "
                                    f"but its newest packed icon is {newest or 'none'}")

    def test_borrowed_icon_is_explained(self):
        prefixes = {hero: hero_prefix(hero) for hero in self.expected}
        for hero, (stem, reason) in self.expected.items():
            if stem and owner_of(stem, prefixes) != hero:
                self.assertTrue(reason, f"{hero} shows another hero's icon {stem} without a reason")


if __name__ == "__main__":
    unittest.main()
