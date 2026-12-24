/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "../../test/StdInc.h"
#include "RewardRows.h"
#include "../../lib/CCreatureHandler.h"
#include "../../lib/GameLibrary.h"
#include "../../test/OriginalDataRequirement.h"
#include <map>

namespace
{
/// What one creature of a kind counts for as a guard: its AI value times its forecast strength. The figures come
/// from the fit to recorded fights, before the AI values of the creatures with new statistics were corrected.
/// A correction of a value belongs in the value and in the figure of "guardStrength" that makes up for it.
/// Only a new fit, new statistics or a new creature change this table.
const std::map<std::string, double> guardStrengths{
	{"core:airElemental", 811.7}, {"core:ammoCart", 400.0}, {"core:ancientBehemoth", 7541.3}, {"core:angel", 7097.3},
	{"core:archangel", 11765.5}, {"core:archDevil", 8019.3}, {"core:archer", 119.2}, {"core:archMage", 1236.7},
	{"core:arrowTower", 400.0}, {"core:azureDragon", 47376.7}, {"core:ballista", 1464.3}, {"core:basilisk", 527.8},
	{"core:battleDwarf", 165.9}, {"core:behemoth", 4953.1}, {"core:beholder", 306.7}, {"core:blackDragon", 10398.4},
	{"core:blackKnight", 2724.8}, {"core:boar", 115.3}, {"core:boneDragon", 4278.9}, {"core:catapult", 500.0},
	{"core:cavalier", 2127.0}, {"core:centaur", 71.1}, {"core:centaurCaptain", 81.5}, {"core:cerberus", 321.2},
	{"core:champion", 2073.6}, {"core:chaosHydra", 7415.2}, {"core:crusader", 606.0}, {"core:crystalDragon", 30782.2},
	{"core:cyclop", 2205.6}, {"core:cyclopKing", 2296.8}, {"core:demon", 522.1}, {"core:dendroidGuard", 1127.3},
	{"core:dendroidSoldier", 1018.0}, {"core:devil", 5703.6}, {"core:diamondGolem", 1061.5},
	{"core:dreadKnight", 2882.3}, {"core:dwarf", 173.3}, {"core:earthElemental", 948.2}, {"core:efreet", 1933.5},
	{"core:efreetSultan", 1986.1}, {"core:enchanter", 1039.6}, {"core:energyElemental", 1077.4},
	{"core:evilEye", 318.0}, {"core:fairieDragon", 7410.0}, {"core:familiar", 27.1}, {"core:firebird", 4566.0},
	{"core:fireDragonFly", 192.2}, {"core:fireElemental", 1151.1}, {"core:firstAidTent", 300.0}, {"core:genie", 526.2},
	{"core:ghostDragon", 5399.3}, {"core:giant", 5508.2}, {"core:gnoll", 63.7}, {"core:gnollMarauder", 72.9},
	{"core:goblin", 35.7}, {"core:goblinWolfRider", 102.7}, {"core:gog", 163.3}, {"core:goldDragon", 9721.3},
	{"core:goldGolem", 752.4}, {"core:gorgon", 1265.4}, {"core:grandElf", 360.2}, {"core:greaterBasilisk", 583.1},
	{"core:greenDragon", 6188.7}, {"core:gremlin", 46.1}, {"core:griffin", 1222.0}, {"core:halberdier", 89.3},
	{"core:halfling", 71.0}, {"core:harpy", 108.6}, {"core:harpyHag", 127.5}, {"core:hellHound", 251.4},
	{"core:hobgoblin", 36.3}, {"core:hobgoblinWolfRider", 120.3}, {"core:hornedDemon", 568.0}, {"core:hydra", 8510.9},
	{"core:iceElemental", 1245.3}, {"core:imp", 30.3}, {"core:infernalTroglodyte", 41.1}, {"core:ironGolem", 272.9},
	{"core:lich", 904.7}, {"core:lizardman", 121.3}, {"core:lizardWarrior", 227.6}, {"core:mage", 1212.1},
	{"core:magicElemental", 2118.2}, {"core:magmaElemental", 1375.8}, {"core:magog", 183.0}, {"core:manticore", 1600.2},
	{"core:marksman", 146.3}, {"core:masterGenie", 647.3}, {"core:masterGremlin", 51.3}, {"core:medusa", 495.2},
	{"core:medusaQueen", 583.2}, {"core:mightyGorgon", 1318.2}, {"core:minotaur", 1480.4},
	{"core:minotaurKing", 1209.0}, {"core:monk", 689.0}, {"core:mummy", 263.1}, {"core:naga", 2725.8},
	{"core:nagaQueen", 3454.0}, {"core:nomad", 212.9}, {"core:obsidianGargoyle", 124.3}, {"core:ogre", 629.6},
	{"core:ogreMage", 1082.4}, {"core:orc", 207.2}, {"core:orcChieftain", 246.0}, {"core:peasant", 9.1},
	{"core:pegasus", 551.1}, {"core:phoenix", 5566.4}, {"core:pikeman", 76.2}, {"core:pitFiend", 1038.0},
	{"core:pitLord", 922.6}, {"core:pixie", 29.5}, {"core:powerLich", 1134.9}, {"core:psychicElemental", 1692.1},
	{"core:redDragon", 6466.6}, {"core:roc", 1047.9}, {"core:rogue", 98.6}, {"core:royalGriffin", 1728.5},
	{"core:rustDragon", 21111.4}, {"core:scorpicore", 1661.6}, {"core:serpentFly", 163.0}, {"core:sharpshooter", 442.0},
	{"core:silverPegasus", 591.3}, {"core:skeleton", 75.6}, {"core:skeletonWarrior", 45.4}, {"core:sprite", 26.5},
	{"core:stoneGargoyle", 121.7}, {"core:stoneGolem", 339.4}, {"core:stormElemental", 936.8},
	{"core:swordsman", 359.9}, {"core:thunderbird", 1034.7}, {"core:titan", 14730.5}, {"core:troglodyte", 78.4},
	{"core:troll", 700.8}, {"core:unicorn", 1953.4}, {"core:vampire", 463.5}, {"core:vampireLord", 552.4},
	{"core:walkingDead", 119.9}, {"core:warUnicorn", 2216.2}, {"core:waterElemental", 1063.7}, {"core:wight", 183.5},
	{"core:woodElf", 233.4}, {"core:wraith", 176.6}, {"core:wyvern", 1109.7}, {"core:wyvernMonarch", 1640.7},
	{"core:zealot", 812.4}, {"core:zombieLord", 121.4}, {"new-horizons:faerie", 46.9}, {"new-horizons:ghost", 176.6},
	{"new-horizons:livingArmor", 73.2}, {"new-horizons:royalMummy", 378.9}, {"new-horizons:wisp", 156.8},
	{"new-horizons:wispUpgrade", 256.3}
};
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
