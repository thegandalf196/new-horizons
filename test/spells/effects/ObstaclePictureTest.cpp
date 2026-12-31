/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../OriginalDataRequirement.h"

#include "../../../lib/GameLibrary.h"
#include "../../../lib/spells/CSpell.h"
#include "../../../lib/spells/CSpellHandler.h"

namespace
{
/// Pictures that are wide enough for a shape of several hexes, and how many hexes they cover. The client
/// draws one picture with its lower left corner at the first hex. Before you add a picture here, look at
/// it on the hex grid: every hex of the shape must be visibly covered. A picture of one hex needs a shape
/// of one hex; the code that joins several such hexes gets SpellCreatedObstacle::renderAtEachHex.
const std::map<std::string, size_t> WIDE_PICTURES = {
	{"C15SPE1", 2}, {"C15SPE4", 2}, {"C15SPE7", 3}, {"C15SPE10", 3}, // Force Field
};

std::string pictureName(const JsonNode & node)
{
	return AnimationPath::builtin(node.String()).getName();
}
}

TEST(ObstaclePictureTest, EveryHexOfAnObstacleFromASpellIsVisiblyCovered)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	int wide = 0;
	for(const auto & spell : LIBRARY->spellh->objects)
		for(int level = 0; level < GameConstants::SPELL_SCHOOL_LEVELS; ++level)
			for(const auto & [name, effect] : spell->getLevelInfo(level).battleEffects.Struct())
			{
				if(effect["type"].String() == "obstacle")
					for(const std::string side : {"attacker", "defender"})
					{
						const auto hexes = effect[side]["shape"].Vector().size();
						if(hexes < 2)
							continue;
						++wide;
						const auto picture = WIDE_PICTURES.find(pictureName(effect[side]["animation"]));
						ASSERT_NE(picture, WIDE_PICTURES.end()) << spell->getJsonKey() << " level " << level << " " << side;
						EXPECT_EQ(picture->second, hexes) << spell->getJsonKey() << " level " << level << " " << side;
					}
				// The siege background shows a moat with water. Other moats are single obstacles with a picture each.
				if(effect["type"].String() == "moat" && !effect["defender"]["animation"].String().empty())
					for(const auto & patch : effect["moatHexes"].Vector())
						EXPECT_EQ(patch.Vector().size(), 1u) << spell->getJsonKey();
			}
	EXPECT_GE(wide, 2 * GameConstants::SPELL_SCHOOL_LEVELS) << "Force Field covers several hexes at every rank";
}
