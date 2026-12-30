/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
// Handling of Hazardous Beasts, the Fortress faction Skill that replaced Bulwark of the Mire,
// and the Shroud of Nighon perk Permanent Shadow that replaced Vanish.
#include "StdInc.h"
#include "HeroCommandFixture.h"
#include "../../../lib/CStack.h"
#include "../../../lib/battle/BeastAbility.h"
#include "../../../lib/battle/NewHorizonsOpportunityAttack.h"
#include "../../../lib/entities/hero/NewHorizonsPerkRules.h"
#include "../../../lib/gameState/CGameState.h"
#include "../../../lib/mapObjects/CGHeroInstance.h"
#include "../../../lib/modding/CModHandler.h"

namespace newHorizonsHazardousBeastsTest
{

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
		.Vector().front()["perk"].String(), "new-horizons:bulwarkOfTheMire.naturalVenom");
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
	// Vanish became Permanent Shadow; the other Shroud perks stay.
	EXPECT_FALSE(defenderSideHero->hasActivePerk(SHROUD, "new-horizons:shroudOfMalassa.vanish"));
	EXPECT_TRUE(defenderSideHero->hasActivePerk(SHROUD, "new-horizons:shroudOfMalassa.permanentShadow"));
	EXPECT_TRUE(defenderSideHero->hasActivePerk(SHROUD, "new-horizons:shroudOfMalassa.backstab"));
	EXPECT_TRUE(defenderSideHero->hasActivePerk(SHROUD, "new-horizons:shroudOfMalassa.deepFlank"));
	// A second load finds nothing to convert.
	gameState()->migrateHazardousBeasts(JsonNode(JsonPath::builtin("config/newHorizonsPerks")),
		JsonNode(JsonPath::builtin("config/newHorizonsHeroes")));
	EXPECT_TRUE(defenderSideHero->hasActivePerk(SHROUD, "new-horizons:shroudOfMalassa.deepFlank"));
	EXPECT_TRUE(defenderSideHero->hasActivePerk(SHROUD, "new-horizons:shroudOfMalassa.permanentShadow"));
}

TEST_F(NewHorizonsHazardousBeastsTest, EachMasteryUnlocksItsCreatureLinesAndKeepsTheLowerOnes)
{
	using beastAbility::Ability;
	startGame();
	const std::vector<std::tuple<const char *, Ability, int>> lines{
		{"core:gnollMarauder", Ability::CANNIBALISM, 1},
		{"core:lizardWarrior", Ability::CAUDAL_AUTOTOMY, 1}, {"core:fireDragonFly", Ability::PARASITISM, 1},
		{"core:greaterBasilisk", Ability::LIVING_STONE, 2}, {"core:mightyGorgon", Ability::DEATH_INCARNATE, 2},
		{"core:wyvernMonarch", Ability::OVIPOSITION, 2}, {"core:chaosHydra", Ability::IMMORTAL_FLESH, 3}};
	attackerSideHero->clearSlots();
	int slot = 0;
	for(const auto & [creature, ability, rank] : lines)
		ASSERT_TRUE(attackerSideHero->setCreature(SlotID(slot++), creatureByName(creature), 10));
	defenderSideHero->clearSlots();
	ASSERT_TRUE(defenderSideHero->setCreature(SlotID(0), creatureByName("core:hydra"), 10));
	ASSERT_TRUE(defenderSideHero->setCreature(SlotID(1), creatureByName("core:pikeman"), 10));
	for(int mastery = 0; mastery <= 3; ++mastery)
	{
		attackerSideHero->setSecSkillLevel(skillNamed(BEASTS), mastery, ChangeValueMode::ABSOLUTE);
		defenderSideHero->setSecSkillLevel(skillNamed(BEASTS), mastery, ChangeValueMode::ABSOLUTE);
		for(const auto & [creature, ability, rank] : lines)
		{
			for(const auto & [slotId, stack] : attackerSideHero->Slots())
			{
				if(stack->getCreatureID() != creatureByName(creature))
					continue;
				SCOPED_TRACE(std::string(creature) + " at mastery " + std::to_string(mastery));
				EXPECT_EQ(beastAbility::potency(*stack, ability), mastery >= rank ? 100 : 0);
				// One line, one ability.
				for(int other = 0; other < static_cast<int>(Ability::IMMORTAL_FLESH) + 1; ++other)
					if(static_cast<Ability>(other) != ability)
						EXPECT_FALSE(beastAbility::has(*stack, static_cast<Ability>(other)));
			}
		}
		for(const auto & [slotId, stack] : defenderSideHero->Slots())
		{
			const bool hydra = stack->getCreatureID() == creatureByName("core:hydra");
			EXPECT_EQ(beastAbility::has(*stack, Ability::IMMORTAL_FLESH), hydra && mastery == 3);
		}
	}
}

TEST_F(NewHorizonsHazardousBeastsTest, PermanentShadowFreesOnlyDungeonCreaturesFromAttacksOfOpportunity)
{
	startGame();
	defenderSideHero->setSecSkillLevel(skillNamed(SHROUD), 3, ChangeValueMode::ABSOLUTE);
	defenderSideHero->applyPerkSelection({SHROUD, "new-horizons:shroudOfMalassa.backstab"});
	defenderSideHero->applyPerkSelection({SHROUD, "new-horizons:shroudOfMalassa.deepFlank"});
	defenderSideHero->applyPerkSelection({SHROUD, "new-horizons:shroudOfMalassa.permanentShadow"});
	ASSERT_TRUE(defenderSideHero->hasActivePerk(SHROUD, "new-horizons:shroudOfMalassa.permanentShadow"));
	defenderSideHero->clearSlots();
	ASSERT_TRUE(defenderSideHero->setCreature(SlotID(0), creatureByName("core:minotaur"), 10));
	ASSERT_TRUE(defenderSideHero->setCreature(SlotID(1), creatureByName("core:pikeman"), 10));
	attackerSideHero->clearSlots();
	ASSERT_TRUE(attackerSideHero->setCreature(SlotID(0), creatureByName("core:minotaur"), 10));
	startBattle();
	const auto * shadowed = stackOf(BattleSide::DEFENDER, "core:minotaur");
	const auto * pikeman = stackOf(BattleSide::DEFENDER, "core:pikeman");
	const auto * enemyMinotaur = stackOf(BattleSide::ATTACKER, "core:minotaur");
	ASSERT_NE(shadowed, nullptr);
	ASSERT_NE(pikeman, nullptr);
	ASSERT_NE(enemyMinotaur, nullptr);
	EXPECT_TRUE(shadowed->hasBonusOfType(BonusType::IGNORES_OPPORTUNITY_ATTACKS));
	EXPECT_TRUE(newHorizonsOpportunityAttack::moverExempt(*battle(), *shadowed, false));
	EXPECT_FALSE(newHorizonsOpportunityAttack::moverExempt(*battle(), *pikeman, false));
	EXPECT_FALSE(newHorizonsOpportunityAttack::moverExempt(*battle(), *enemyMinotaur, false));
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
}
