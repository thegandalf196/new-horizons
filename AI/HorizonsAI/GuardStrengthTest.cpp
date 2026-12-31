/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "../../test/StdInc.h"
#include "RewardRows.h"
#include "../../lib/CCreatureHandler.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/filesystem/ResourcePath.h"
#include "../../lib/json/JsonNode.h"
#include "../../test/OriginalDataRequirement.h"
#include <map>
#include <set>

namespace
{
/// What one creature of a kind counts for as a guard: its AI value times its forecast strength. The figures come
/// from the fit to recorded fights.
/// A correction of a value belongs in the value and in the figure of "guardStrength" that makes up for it.
/// Only a new fit, new statistics or a new creature change this table.
const std::map<std::string, double> guardStrengths{
	{"core:airElemental", 812.4}, {"core:ammoCart", 400.0}, {"core:ancientBehemoth", 9275.8}, {"core:angel", 9851.0},
	{"core:archDevil", 9863.8}, {"core:archMage", 1640.0}, {"core:archangel", 14471.5}, {"core:archer", 131.9},
	{"core:arrowTower", 400.0}, {"core:azureDragon", 58273.4}, {"core:ballista", 1769.7}, {"core:basilisk", 449.7},
	{"core:battleDwarf", 181.2}, {"core:behemoth", 6448.9}, {"core:beholder", 355.5}, {"core:blackDragon", 12790.0},
	{"core:blackKnight", 2951.0}, {"core:boar", 118.0}, {"core:boneDragon", 3812.5}, {"core:catapult", 500.0},
	{"core:cavalier", 2616.2}, {"core:centaur", 78.7}, {"core:centaurCaptain", 92.6}, {"core:cerberus", 411.8},
	{"core:champion", 2221.3}, {"core:chaosHydra", 9120.7}, {"core:crusader", 587.9}, {"core:crystalDragon", 37862.1},
	{"core:cyclop", 2712.8}, {"core:cyclopKing", 2106.1}, {"core:demon", 531.5}, {"core:dendroidGuard", 1100.1},
	{"core:dendroidSoldier", 881.6}, {"core:devil", 7106.7}, {"core:diamondGolem", 1305.7},
	{"core:dreadKnight", 3510.6}, {"core:dwarf", 194.8}, {"core:earthElemental", 941.4}, {"core:efreet", 2378.2},
	{"core:efreetSultan", 2442.9}, {"core:enchanter", 1342.2}, {"core:energyElemental", 996.1}, {"core:evilEye", 356.5},
	{"core:fairieDragon", 9114.2}, {"core:familiar", 28.4}, {"core:fireDragonFly", 251.0},
	{"core:fireElemental", 1066.1}, {"core:firebird", 5616.1}, {"core:firstAidTent", 300.0}, {"core:genie", 620.2},
	{"core:ghostDragon", 6641.2}, {"core:giant", 5778.1}, {"core:gnoll", 70.2}, {"core:gnollMarauder", 68.7},
	{"core:goblin", 33.2}, {"core:goblinWolfRider", 105.1}, {"core:gog", 171.0}, {"core:goldDragon", 11957.2},
	{"core:goldGolem", 832.2}, {"core:gorgon", 1219.8}, {"core:grandElf", 387.8}, {"core:greaterBasilisk", 537.6},
	{"core:greenDragon", 8057.7}, {"core:gremlin", 43.5}, {"core:griffin", 912.3}, {"core:halberdier", 94.8},
	{"core:halfling", 76.7}, {"core:harpy", 111.0}, {"core:harpyHag", 138.0}, {"core:hellHound", 253.4},
	{"core:hobgoblin", 32.6}, {"core:hobgoblinWolfRider", 161.8}, {"core:hornedDemon", 544.2}, {"core:hydra", 9829.8},
	{"core:iceElemental", 1565.0}, {"core:imp", 30.6}, {"core:infernalTroglodyte", 44.7}, {"core:ironGolem", 327.1},
	{"core:lich", 1086.5}, {"core:lizardWarrior", 268.4}, {"core:lizardman", 170.0}, {"core:mage", 1148.8},
	{"core:magicElemental", 3698.4}, {"core:magmaElemental", 1454.0}, {"core:magog", 211.5}, {"core:manticore", 1968.2},
	{"core:marksman", 187.6}, {"core:masterGenie", 668.7}, {"core:masterGremlin", 59.0}, {"core:medusa", 510.1},
	{"core:medusaQueen", 612.9}, {"core:mightyGorgon", 1620.1}, {"core:minotaur", 1131.1},
	{"core:minotaurKing", 1176.3}, {"core:monk", 856.0}, {"core:mummy", 300.7}, {"core:naga", 3352.7},
	{"core:nagaQueen", 4248.5}, {"core:nomad", 293.7}, {"core:obsidianGargoyle", 133.6}, {"core:ogre", 594.4},
	{"core:ogreMage", 999.5}, {"core:orc", 204.1}, {"core:orcChieftain", 254.1}, {"core:peasant", 3.8},
	{"core:pegasus", 622.8}, {"core:phoenix", 6846.6}, {"core:pikeman", 82.6}, {"core:pitFiend", 1061.9},
	{"core:pitLord", 977.3}, {"core:pixie", 26.6}, {"core:powerLich", 1372.1}, {"core:psychicElemental", 2081.2},
	{"core:redDragon", 8354.8}, {"core:roc", 990.2}, {"core:rogue", 106.2}, {"core:royalGriffin", 1381.6},
	{"core:rustDragon", 25967.1}, {"core:scorpicore", 2043.8}, {"core:serpentFly", 196.6}, {"core:sharpshooter", 543.6},
	{"core:silverPegasus", 648.1}, {"core:skeleton", 57.8}, {"core:skeletonWarrior", 44.3}, {"core:sprite", 39.9},
	{"core:stoneGargoyle", 130.7}, {"core:stoneGolem", 395.7}, {"core:stormElemental", 942.6},
	{"core:swordsman", 341.4}, {"core:thunderbird", 1336.8}, {"core:titan", 18118.5}, {"core:troglodyte", 74.5},
	{"core:troll", 772.9}, {"core:unicorn", 2158.6}, {"core:vampire", 473.7}, {"core:vampireLord", 717.5},
	{"core:walkingDead", 133.8}, {"core:warUnicorn", 2725.9}, {"core:waterElemental", 937.4}, {"core:wight", 212.7},
	{"core:woodElf", 324.6}, {"core:wraith", 255.6}, {"core:wyvern", 1750.0}, {"core:wyvernMonarch", 2018.0},
	{"core:zealot", 877.3}, {"core:zombieLord", 153.6}, {"new-horizons:faerie", 70.0}, {"new-horizons:ghost", 217.2},
	{"new-horizons:livingArmor", 90.1}, {"new-horizons:royalMummy", 466.0}, {"new-horizons:wisp", 192.9},
	{"new-horizons:wispUpgrade", 315.2}
};
}

/// A new creature has to be fitted, or named among those that go without: it must not pass for well known.
TEST(HorizonsGuardStrength, everyCreatureIsFittedOrNamedAsUnfitted)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const auto figures = JsonNode(JsonPath::builtin("config/ai/horizons/adventure.json"))["guardStrength"];
	std::set<std::string> fitted, unfitted, present;
	for(const auto & [name, factor] : figures["creatures"].Struct())
		fitted.insert(name);
	for(const auto & name : figures["unfitted"]["creatures"].Vector())
		unfitted.insert(name.String());
	for(const auto & creature : LIBRARY->creh->objects)
	{
		const auto key = creature->getJsonKey();
		if(creature->getAIValue() <= 0 || (!key.starts_with("core:") && !key.starts_with("new-horizons:")))
			continue;
		present.insert(key);
		EXPECT_EQ(fitted.count(key) + unfitted.count(key), 1u) << key << " belongs in one list of \"guardStrength\"";
	}
	for(const auto & list : {fitted, unfitted})
		for(const auto & name : list)
			EXPECT_TRUE(present.contains(name)) << name << " is no creature of the game";
}

TEST(HorizonsGuardStrength, everyCreatureCountsForWhatTheFitGaveIt)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const auto & settings = horizons::adventureSettings();
	size_t found = 0;
	for(const auto & creature : LIBRARY->creh->objects)
	{
		const auto key = creature->getJsonKey();
		if(creature->getAIValue() <= 0 || (!key.starts_with("core:") && !key.starts_with("new-horizons:")))
			continue;
		const auto expected = guardStrengths.find(key);
		if(expected == guardStrengths.end())
		{
			ADD_FAILURE() << key << " has no figure";
			continue;
		}
		++found;
		EXPECT_NEAR(creature->getAIValue() * settings.strengthOf(creature->getId()), expected->second,
			0.001 * expected->second + 0.05) << key;
	}
	EXPECT_EQ(found, guardStrengths.size());
}
