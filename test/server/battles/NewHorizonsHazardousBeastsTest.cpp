/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
// Handling of Hazardous Beasts, the Fortress faction Skill that replaced Bulwark of the Mire,
// and the Shroud of Nighon perk Permanent Shadow that replaced Vanish.
#include "StdInc.h"
#include "HeroCommandFixture.h"
#include "../../../lib/CStack.h"
#include "../../../lib/entities/hero/NewHorizonsPerkRules.h"
#include "../../../lib/gameState/CGameState.h"
#include "../../../lib/mapObjects/CGHeroInstance.h"
#include "../../../lib/modding/CModHandler.h"

namespace
{
constexpr auto BEASTS = "new-horizons:bulwarkOfTheMire";
constexpr auto SHROUD = "new-horizons:shroudOfMalassa";

SecondarySkill skillNamed(const char * id)
{
	return SecondarySkill(SecondarySkill::decode(id));
}
}

class NewHorizonsHazardousBeastsTest : public HeroCommandFixture
{
protected:
	bool capture1211 = false;

	void SetUp() override
	{
		HeroCommandFixture::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires curated New Horizons content";
	}

	void mapLoaded(CMap * loaded) override
	{
		HeroCommandFixture::mapLoaded(loaded);
		if(!capture1211)
			return;
		// A world started before Handling of Hazardous Beasts: Bulwark of the Mire, Vanish,
		// Bron and Broghild starting with Thick Hide and Toxic Spines, no marker.
		JsonNode perks(JsonPath::builtin("config/newHorizonsPerks"));
		const JsonNode old(JsonPath::builtin("test/newHorizonsBulwarkOfTheMire1211"));
		perks.Struct().erase("hazardousBeastsPolicy");
		perks["skills"][BEASTS] = old[BEASTS];
		perks["skills"][SHROUD] = old[SHROUD];
		perks.setOverrideFlag(true);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, std::move(perks));
		JsonNode heroes(JsonPath::builtin("config/newHorizonsHeroes"));
		auto & bron = heroes["startingSkills"]["startingPerkProfiles"]["core:bron"].Vector().front();
		bron["perk"].String() = "new-horizons:bulwarkOfTheMire.thickHide";
		auto & broghild = heroes["startingSkills"]["startingPerkProfiles"]["core:broghild"].Vector().front();
		broghild["perk"].String() = "new-horizons:bulwarkOfTheMire.toxicSpines";
		heroes.setOverrideFlag(true);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, std::move(heroes));
	}

	const CStack * stackOf(BattleSide side, const char * creature)
	{
		for(const auto * stack : battle()->battleGetAllStacks(true))
			if(stack && stack->unitSide() == side && stack->creatureId() == creatureByName(creature))
				return stack;
		return nullptr;
	}
};

TEST_F(NewHorizonsHazardousBeastsTest, StartedGameTakesTheNewSkillsRefundsBulwarkPerksAndMapsVanish)
{
	capture1211 = true;
	startGame();
	ASSERT_FALSE(newHorizonsHeroes::usesHazardousBeastsPolicy(gameState()->getHeroPerkRules()));
	attackerSideHero->setSecSkillLevel(skillNamed(BEASTS), 2, ChangeValueMode::ABSOLUTE);
	attackerSideHero->applyPerkSelection({BEASTS, "new-horizons:bulwarkOfTheMire.mireborn"});
	attackerSideHero->applyPerkSelection({BEASTS, "new-horizons:bulwarkOfTheMire.mireGrip"});
	defenderSideHero->setSecSkillLevel(skillNamed(SHROUD), 3, ChangeValueMode::ABSOLUTE);
	defenderSideHero->applyPerkSelection({SHROUD, "new-horizons:shroudOfMalassa.backstab"});
	defenderSideHero->applyPerkSelection({SHROUD, "new-horizons:shroudOfMalassa.deepFlank"});
	defenderSideHero->applyPerkSelection({SHROUD, "new-horizons:shroudOfMalassa.vanish"});
	ASSERT_TRUE(defenderSideHero->hasActivePerk(SHROUD, "new-horizons:shroudOfMalassa.vanish"));

	gameState()->migrateHazardousBeasts(JsonNode(JsonPath::builtin("config/newHorizonsPerks")),
		JsonNode(JsonPath::builtin("config/newHorizonsHeroes")));

	EXPECT_TRUE(newHorizonsHeroes::usesHazardousBeastsPolicy(gameState()->getHeroPerkRules()));
	EXPECT_EQ(gameState()->getHeroPerkRules()["skills"][BEASTS]["name"].String(), "Handling of Hazardous Beasts");
	EXPECT_EQ(gameState()->getHeroDevelopmentRules()["startingSkills"]["startingPerkProfiles"]["core:bron"]
		.Vector().front()["perk"].String(), "new-horizons:bulwarkOfTheMire.healthySpecimens");
	EXPECT_EQ(gameState()->getHeroDevelopmentRules()["startingSkills"]["startingPerkProfiles"]["core:broghild"]
		.Vector().front()["perk"].String(), "new-horizons:bulwarkOfTheMire.animalInstinct");
	for(auto * hero : {attackerSideHero, defenderSideHero})
	{
		EXPECT_TRUE(newHorizonsHeroes::usesHazardousBeastsPolicy(hero->getPerkState().getRules()));
		EXPECT_NO_THROW(hero->getPerkState().validate());
	}
	// The rank stays; its perks are refunded and both tiers reopen.
	EXPECT_EQ(attackerSideHero->getPerkSkillRank(BEASTS), 2);
	EXPECT_FALSE(attackerSideHero->getPerkState().hasPerkForTier(BEASTS, 1));
	EXPECT_FALSE(attackerSideHero->getPerkState().hasPerkForTier(BEASTS, 2));
	EXPECT_TRUE(attackerSideHero->getPerkState().canAcquirePerk(BEASTS, "new-horizons:bulwarkOfTheMire.healthySpecimens", 3));
	// Vanish is gone; the other Shroud perks stay.
	EXPECT_FALSE(defenderSideHero->hasActivePerk(SHROUD, "new-horizons:shroudOfMalassa.vanish"));
	EXPECT_TRUE(defenderSideHero->hasActivePerk(SHROUD, "new-horizons:shroudOfMalassa.backstab"));
	EXPECT_TRUE(defenderSideHero->hasActivePerk(SHROUD, "new-horizons:shroudOfMalassa.deepFlank"));
	// A second load finds nothing to convert.
	gameState()->migrateHazardousBeasts(JsonNode(JsonPath::builtin("config/newHorizonsPerks")),
		JsonNode(JsonPath::builtin("config/newHorizonsHeroes")));
	EXPECT_TRUE(defenderSideHero->hasActivePerk(SHROUD, "new-horizons:shroudOfMalassa.deepFlank"));
}

TEST_F(NewHorizonsHazardousBeastsTest, HealthySpecimensAndAnimalInstinctReachOnlyFortressCreatures)
{
	startGame();
	attackerSideHero->setSecSkillLevel(skillNamed(BEASTS), 1, ChangeValueMode::ABSOLUTE);
	attackerSideHero->applyPerkSelection({BEASTS, "new-horizons:bulwarkOfTheMire.healthySpecimens"});
	defenderSideHero->setSecSkillLevel(skillNamed(BEASTS), 1, ChangeValueMode::ABSOLUTE);
	defenderSideHero->applyPerkSelection({BEASTS, "new-horizons:bulwarkOfTheMire.animalInstinct"});
	const std::vector<std::pair<const char *, int>> healthGain{
		{"core:gnoll", 1}, {"core:lizardWarrior", 2}, {"core:basilisk", 4}, {"core:hydra", 18}, {"core:chaosHydra", 25}};
	attackerSideHero->clearSlots();
	defenderSideHero->clearSlots();
	int slot = 0;
	for(const auto & [creature, gain] : healthGain)
		ASSERT_TRUE(attackerSideHero->setCreature(SlotID(slot++), creatureByName(creature), 10));
	ASSERT_TRUE(attackerSideHero->setCreature(SlotID(slot), creatureByName("core:pikeman"), 10));
	ASSERT_TRUE(defenderSideHero->setCreature(SlotID(0), creatureByName("core:wyvern"), 10));
	ASSERT_TRUE(defenderSideHero->setCreature(SlotID(1), creatureByName("core:pikeman"), 10));
	startBattle();
	for(const auto & [creature, gain] : healthGain)
	{
		const auto * stack = stackOf(BattleSide::ATTACKER, creature);
		ASSERT_NE(stack, nullptr) << creature;
		const int base = stack->unitType()->getMaxHealth();
		EXPECT_EQ(gain, std::max(1, (base + 9) / 10)) << creature;
		EXPECT_EQ(stack->getMaxHealth(), base + gain) << creature;
	}
	const auto * pikeman = stackOf(BattleSide::ATTACKER, "core:pikeman");
	ASSERT_NE(pikeman, nullptr);
	EXPECT_EQ(pikeman->getMaxHealth(), pikeman->unitType()->getMaxHealth());
	const auto * wyvern = stackOf(BattleSide::DEFENDER, "core:wyvern");
	const auto * defenderPikeman = stackOf(BattleSide::DEFENDER, "core:pikeman");
	ASSERT_NE(wyvern, nullptr);
	ASSERT_NE(defenderPikeman, nullptr);
	EXPECT_EQ(wyvern->valOfBonuses(BonusType::STACKS_INITIATIVE_FLAT), 2);
	EXPECT_EQ(defenderPikeman->valOfBonuses(BonusType::STACKS_INITIATIVE_FLAT), 0);
}
