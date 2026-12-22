#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Authored preview export wiring and explicit opt-in early-bootstrap denials."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[2]
FILTER = "NewHorizonsSkirmisherPreviewFixtureExportTest.ExportAuthoredPreinitAdventureSave"
PREFIX = "NH_EXPORT_SKIRMISHER_PREVIEW_"


@unittest.skipUnless(os.environ.get("NH_NATIVE_TEST_BINARY"), "Explicit native bootstrap-denial invocation required")
class SkirmisherPreviewBootstrapDenialTest(unittest.TestCase):
    def test_partial_wrong_filter_and_mixed_invocations_fail_before_library(self):
        binary = Path(os.environ["NH_NATIVE_TEST_BINARY"])
        self.assertTrue(binary.is_absolute() and binary.is_file())
        with tempfile.TemporaryDirectory(prefix="nh-export-denial-") as temporary:
            root = Path(temporary)
            private = root / "private"
            save = private / "Saves"
            save.mkdir(parents=True)
            base = {"PATH": os.environ.get("PATH", "/usr/bin:/bin"), "LANG": "C.UTF-8",
                    "NH_ISOLATED_PROFILE_ROOT": str(root),
                    "HOME": str(root / "home"), "XDG_CONFIG_HOME": str(root / "config"),
                    "XDG_CACHE_HOME": str(root / "cache"), "XDG_DATA_HOME": str(root / "data"),
                    "XDG_STATE_HOME": str(root / "state"), "XDG_RUNTIME_DIR": str(root / "runtime"),
                    "SDL_AUDIODRIVER": "dummy", "SDL_AUDIO_DRIVER": "dummy",
                    "SDL_VIDEODRIVER": "dummy", "SDL_VIDEO_DRIVER": "dummy",
                    PREFIX + "ORDINARY_BOOTSTRAP": "1", PREFIX + "SAVE_ROOT": str(save),
                    PREFIX + "PRIVATE_ROOT": str(private), PREFIX + "SOURCE_ROOT": str(ROOT)}
            cases = []
            for suffix in ("ORDINARY_BOOTSTRAP", "SAVE_ROOT", "PRIVATE_ROOT", "SOURCE_ROOT"):
                changed = dict(base)
                changed.pop(PREFIX + suffix)
                cases.append(("missing_" + suffix, changed, FILTER))
            for value in ("", "0", "true"):
                cases.append(("bad_flag_" + value, {**base, PREFIX + "ORDINARY_BOOTSTRAP": value}, FILTER))
            cases.append(("empty_root", {**base, PREFIX + "SAVE_ROOT": ""}, FILTER))
            for pattern in ("*", FILTER + ":OtherTest.*"):
                cases.append(("wrong_filter_" + pattern, dict(base), pattern))
            for mixed in ("NH_EXPORT_HERO_PROC_ORDINARY_BOOTSTRAP", "NH_EXPORT_HERO_PROC_FAMILY", "NH_EXPORT_HERO_PROC_SAVE_ROOT"):
                cases.append(("mixed_" + mixed, {**base, mixed: "1"}, FILTER))
            for label, environment, pattern in cases:
                with self.subTest(label=label):
                    result = subprocess.run([str(binary), "--gtest_filter=" + pattern], cwd=root,
                                            env=environment, capture_output=True, text=True, timeout=10)
                    output = result.stdout + result.stderr
                    self.assertNotEqual(result.returncode, 0)
                    self.assertIn("export bootstrap requires its exact isolated export invocation", output)
                    self.assertNotIn("Initializing content handler", output)
                    self.assertFalse(any(save.iterdir()))


if __name__ == "__main__":
    unittest.main()
