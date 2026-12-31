# Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt.
"""A map skips three lists of write checks when the world ran them already.
Every check in those lists must therefore stand in the world's own lists."""

import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SKIPPED = ("validateMapRulesWriteCompatibility", "validateMapSpecialtiesWriteCompatibility",
           "validateMapHeroAndBonusWriteCompatibility")
# Written differently by the world, with the same check behind it.
RENAMED = {
    "newHorizonsNeutralArmies::calibration::validateSerialization(getSettings(),"
    "h.hasFeature(Handler::Version::NEW_HORIZONS_LEADERSHIP_NEUTRAL_CALIBRATION))":
    "validateNeutralLeadershipCalibrationSerialization("
    "h.hasFeature(Handler::Version::NEW_HORIZONS_LEADERSHIP_NEUTRAL_CALIBRATION))",
}


def calls(text):
    found = re.findall(r"((?:\w+::)*validate\w+Serialization\(.*?\));", text, re.S)
    return [re.sub(r"\s+", "", call) for call in found]


class WorldWriteChecksTest(unittest.TestCase):
    def test_world_runs_every_check_the_map_skips(self):
        source = (ROOT / "lib/mapping/CMapSerialization.h").read_text(encoding="utf-8")
        world = calls((ROOT / "lib/gameState/CGameStateWriteCompatibility.h").read_text(encoding="utf-8"))
        for name in SKIPPED:
            body = re.search(r"void CMap::" + name + r"\(Handler & h\) const\n\{(.*?)\n\}", source, re.S)
            self.assertIsNotNone(body, name)
            checks = calls(body[1])
            self.assertGreater(len(checks), 5, name)
            for check in checks:
                self.assertIn(RENAMED.get(check, check), world, name)


if __name__ == "__main__":
    unittest.main()
