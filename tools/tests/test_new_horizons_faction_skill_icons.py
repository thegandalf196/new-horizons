#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Focused audit for the nine New Horizons faction-skill icon families."""

from __future__ import annotations

import hashlib
import json
from pathlib import Path
import unittest

if __package__:
    from .nhart_test_resources import ArtPath
else:
    from nhart_test_resources import ArtPath


ROOT = Path(__file__).resolve().parents[2]
CONFIG = ROOT / "config/newHorizonsSkills.json"
IMAGES = ArtPath()
PROVENANCE = ROOT / "assets/new-horizons/art-source/skill-icons"
RANKS = ("basic", "advanced", "expert")
SIZES = {
    "small": (32, 32),
    "medium": (44, 44),
    "large": (82, 93),
    "scenarioBonus": (58, 64),
}
SKILLS = (
    "divineMandate",
    "sylvanLuck",
    "metamagic",
    "demonicGating",
    "necromancy",
    "shroudOfMalassa",
    "bloodrage",
    "bulwarkOfTheMire",
    "elementalRebirth",
)
GENERATED_SKILLS = tuple(skill for skill in SKILLS if skill != "necromancy")
# Handling of Hazardous Beasts kept the stable bulwarkOfTheMire key; its current rank art is the
# separate 2026-12-20 wave (nhart_hazardous_beasts_art.py). The manifest below keeps the
# historical Bulwark of the Mire source, whose packed exports remain.
CURRENT_RANK_STEMS = {"bulwarkOfTheMire": "NH_hazardousBeasts_rankart_v1"}
NECROMANCY_FRAMES = {"basic": 39, "advanced": 40, "expert": 41}


def digest(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


class NewHorizonsFactionSkillIconAudit(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.skills = json.loads(CONFIG.read_text(encoding="utf-8"))
        cls.manifest = json.loads(
            (PROVENANCE / "faction_skill_icon_manifest.json").read_text(encoding="utf-8")
        )

    def test_manifest_covers_exactly_the_nine_faction_families(self):
        self.assertEqual(set(self.manifest["skills"]), set(SKILLS))
        self.assertEqual(tuple(self.manifest["ranks"]), RANKS)
        self.assertEqual(self.manifest["sizes"], {key: list(value) for key, value in SIZES.items()})
        for skill in SKILLS:
            source = self.manifest["skills"][skill]["source"]
            self.assertTrue(source)
            self.assertNotIn("NH_lightMagic", source)
        metamagic_source = self.manifest["skills"]["metamagic"]["source"]
        self.assertEqual(metamagic_source, "../../release-art-selections.json")
        self.assertEqual(self.manifest["skills"]["metamagic"]["historicalSource"],
                         "../metamagic-prisms-v2/manifest.json")
        self.assertTrue((PROVENANCE / metamagic_source).resolve().is_file())

    def test_config_points_each_rank_to_its_own_family(self):
        for skill in SKILLS:
            with self.subTest(skill=skill):
                for rank in RANKS:
                    images = self.skills[skill][rank]["images"]
                    if skill == "necromancy":
                        frame = NECROMANCY_FRAMES[rank]
                        expected = {
                            "small": f"SECSK32:0:{frame}",
                            "medium": f"SECSKILL:0:{frame}",
                            "large": f"SECSK82:0:{frame}",
                            "scenarioBonus": f"SECSKILL:0:{frame}",
                        }
                    elif skill == "metamagic":
                        expected = {
                            size: f"NH_metamagic_handcasting_{rank}_{size}.png" for size in SIZES
                        }
                    else:
                        stem = CURRENT_RANK_STEMS.get(skill, f"NH_{skill}_rankart_v2")
                        expected = {size: f"{stem}_{rank}_{size}.png" for size in SIZES}
                    self.assertEqual(images, expected)
                    self.assertNotIn("NH_lightMagic_", json.dumps(images))

    def test_every_family_has_native_slot_dimensions_and_unique_rank_art(self):
        family_medium_hashes = set()
        for skill in GENERATED_SKILLS:
            rank_hashes = set()
            for rank in RANKS:
                for size_name, dimensions in SIZES.items():
                    path = IMAGES / self.skills[skill][rank]["images"][size_name]
                    self.assertTrue(path.is_file(), path)
                    with path.open_image() as image:
                        self.assertEqual(image.size, dimensions, path)
                        self.assertEqual(image.mode, "RGBA", path)
                medium = IMAGES / self.skills[skill][rank]["images"]["medium"]
                rank_hashes.add(digest(medium))
                family_medium_hashes.add(digest(medium))
            self.assertEqual(len(rank_hashes), len(RANKS), skill)
        self.assertEqual(len(family_medium_hashes), len(GENERATED_SKILLS) * len(RANKS))

    def test_selected_metamagic_manifest_matches_all_canonical_runtime_slots(self):
        source_path = (PROVENANCE / self.manifest["skills"]["metamagic"]["source"]).resolve()
        selected = json.loads(source_path.read_text(encoding="utf-8"))
        exports = {row['resource']: row for row in selected['entries']}
        for rank in RANKS:
            images = self.skills['metamagic'][rank]['images']
            self.assertEqual(images, selected['skills']['metamagic'][rank])
            for role, dimensions in SIZES.items():
                path = IMAGES / images[role]
                facts = exports['SPRITES/' + images[role]]
                self.assertEqual(facts['dimensions'], list(dimensions))
                self.assertEqual(digest(path), facts['sha256'])
                self.assertTrue(facts['sourceMasterSha256'])
                self.assertIn('template', facts['origin'])

    def test_retired_metamagic_prism_exports_remain_byte_exact(self):
        source_path = (PROVENANCE / self.manifest["skills"]["metamagic"]["historicalSource"]).resolve()
        source_manifest = json.loads(source_path.read_text(encoding="utf-8"))
        expected_offsets = {
            "small": [0, 0],
            "medium": [0, 0],
            "large": [0, 5],
            "scenarioBonus": [0, 3],
        }
        for rank in RANKS:
            with self.subTest(rank=rank):
                rank_record = source_manifest["ranks"][rank]
                self.assertTrue(rank_record["master"].endswith("-master.png"))
                self.assertEqual(len(rank_record["sha256"]), 64)
                for size_name, dimensions in SIZES.items():
                    output = rank_record["outputs"][size_name]
                    bound_name = f"NH_metamagic_prism_{rank}_{size_name}.png"
                    self.assertEqual(bound_name, output["file"])
                    self.assertEqual(output["dimensions"], list(dimensions))
                    self.assertEqual(output["offset"], expected_offsets[size_name])
                    path = IMAGES / bound_name
                    self.assertTrue(path.is_file(), path)
                    self.assertEqual(digest(path), output["sha256"])

    def test_necromancy_uses_purchaser_supplied_classic_frames(self):
        for rank, frame in NECROMANCY_FRAMES.items():
            images = self.skills["necromancy"][rank]["images"]
            self.assertEqual(images["small"], f"SECSK32:0:{frame}")
            self.assertEqual(images["medium"], f"SECSKILL:0:{frame}")
            self.assertEqual(images["large"], f"SECSK82:0:{frame}")
            self.assertEqual(images["scenarioBonus"], f"SECSKILL:0:{frame}")
        self.assertFalse(any(IMAGES.glob("NH_necromancy_*.png")))
        self.assertFalse((PROVENANCE / "classic-necromancy").exists())


if __name__ == "__main__":
    unittest.main()
