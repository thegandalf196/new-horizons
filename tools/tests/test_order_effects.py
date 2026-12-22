#!/usr/bin/env python3
"""Synthetic tests for CI/check_order_effects.py."""
import importlib.util
import json
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]
SPEC = importlib.util.spec_from_file_location("check_order_effects", ROOT / "CI/check_order_effects.py")
check = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(check)

SPELL = {"config/spells/timed.json": '{"haste": {"animation": {"hit": ["C15SPA0"]}, "sounds": {"cast": "TAILWIND"}}}'}


class OrderEffectsTest(unittest.TestCase):
    def setUp(self):
        self.rows = {command: [f"NH_{command}", None, f"nh_{command}.wav"] for command in check.ORDERS}
        self.rows["PROTECT"] = ["C15SPA0", None, "TAILWIND"]
        self.rows["FLANK"] = ["C15SPA0", None, "TAILWIND"]
        self.rows["FEINT"][1] = "NH_FEINT_mirrored"
        self.pack = {}
        for name in [f"NH_{command}" for command in check.ORDERS] + ["NH_FEINT_mirrored"]:
            self.pack[f"SPRITES/{name}.json"] = json.dumps(
                {"basepath": "frames/", "sequences": [{"group": 0, "frames": ["00.png"]}]}).encode()
        self.pack["SPRITES/frames/00.png"] = b""
        self.sounds = {f"nh_{command}.wav" for command in check.ORDERS}

    def problems(self):
        text = "\n".join(
            'OrderEffect{HeroCommand::%s, "%s", %s, "%s", 1.f},' % (
                command, animation, f'"{mirrored}"' if mirrored else "nullptr", sound)
            for command, (animation, mirrored, sound) in self.rows.items())
        return check.find_problems(text, SPELL, self.pack, self.sounds)

    def test_own_resources_pass_and_retired_orders_are_exempt(self):
        self.assertEqual(self.problems(), [])

    def test_spell_animation_is_rejected_whatever_its_spelling(self):
        self.pack["SPRITES/C15SPA0.json"] = self.pack["SPRITES/NH_CHARGE.json"]
        for name in ("C15SPA0", "c15spa0.def", "SPRITES/C15SPA0"):
            self.rows["CHARGE"][0] = name
            with self.subTest(name=name):
                self.assertEqual(self.problems(), [f"CHARGE: animation {name} is also used by config/spells/timed.json"])

    def test_spell_sound_is_rejected(self):
        self.rows["CHARGE"][2] = "tailwind.wav"
        self.sounds.add("tailwind.wav")
        self.assertEqual(self.problems(), ["CHARGE: sound tailwind.wav is also used by config/spells/timed.json"])

    def test_two_orders_cannot_share(self):
        self.rows["BRACE"][2] = self.rows["RIPOSTE"][2]
        self.rows["BRACE"][0] = self.rows["FEINT"][1]
        self.assertEqual(len(self.problems()), 2)

    def test_missing_resources_are_reported(self):
        self.sounds.remove("nh_CHARGE.wav")
        del self.pack["SPRITES/NH_FEINT_mirrored.json"]
        self.assertEqual(len(self.problems()), 2)
        del self.pack["SPRITES/frames/00.png"]
        self.assertEqual(sum("missing frames: 00.png" in problem for problem in self.problems()), len(check.ORDERS))

    def test_every_order_needs_a_readable_row(self):
        del self.rows["VANGUARD"]
        self.assertEqual(len(self.problems()), 1)
        self.assertTrue(check.find_problems("OrderEffect{HeroCommand::CHARGE, animation, nullptr, sound, 1.f}", {}, {}, set()))


if __name__ == "__main__":
    unittest.main()
