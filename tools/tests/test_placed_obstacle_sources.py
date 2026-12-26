"""Every place that builds a spell obstacle is known, so that none hides a hex that hurts or blocks."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
# A file that joins several hexes into one obstacle must give it a picture for every hex: a wide picture
# listed in test/spells/effects/ObstaclePictureTest.cpp, or renderAtEachHex. Check that before adding a file.
REVIEWED = {
    'lib/battle/BattleInfo.cpp',  # reads an obstacle that was already announced
    'lib/battle/BattleObstacleTriggers.cpp',  # changes an obstacle that is already there
    'lib/battle/NewHorizonsLivingInferno.cpp',  # sets renderAtEachHex
    'lib/spells/effects/native/StructurePackets.cpp',  # the common start of ObstaclePlacement and Moat
}


class PlacedObstacleSourcesTest(unittest.TestCase):
    def test_every_builder_of_a_spell_obstacle_is_reviewed(self):
        builders = set()
        for folder in ('lib', 'server'):
            for path in (ROOT / folder).rglob('*.cpp'):
                if re.search(r'(^|[^\w<])SpellCreatedObstacle \w+\s*(;|=|\{)|make_\w+<SpellCreatedObstacle>',
                             path.read_text(encoding='utf-8'), re.M):
                    builders.add(path.relative_to(ROOT).as_posix())
        self.assertEqual(REVIEWED, builders)

    def test_joined_hexes_are_drawn_one_by_one(self):
        inferno = (ROOT / 'lib/battle/NewHorizonsLivingInferno.cpp').read_text(encoding='utf-8')
        placement = (ROOT / 'lib/spells/effects/native/ObstaclePlacement.cpp').read_text(encoding='utf-8')
        self.assertIn('wall.renderAtEachHex = true;', inferno)
        self.assertIn('result.renderAtEachHex = footprint.size() > ', placement)


if __name__ == '__main__':
    unittest.main()
