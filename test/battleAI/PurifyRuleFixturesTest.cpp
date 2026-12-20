/*
 * PurifyRuleFixturesTest.cpp, part of VCMI engine
 * Authors: listed in file AUTHORS in main folder
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 */
#include "StdInc.h"
#include "PurifyRuleFixtures.h"
#include "../spells/HistoricalCrusadeRules.h"
#include "../../lib/GameConstants.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/constants/StringConstants.h"
#include "../../lib/battle/HeroCommand.h"
#include "../../lib/modding/CModHandler.h"
#include "../../lib/spells/NewHorizonsMagic.h"
#include "../../lib/spells/NewHorizonsPurify.h"
#include <stdexcept>

namespace
{
class PurifyRuleFixturesTest : public ::testing::Test
{
protected:
	void SetUp() override
	{
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires the New Horizons content module";
	}
};

TEST_F(PurifyRuleFixturesTest, SavedV2RecipeValidatesAndPreservesCanonicalPurifyRefusal)
{
	const auto historical = purifyTest::savedV2MagicRules();
	EXPECT_EQ(historical["rulesetVersion"].Integer(), newHorizonsMagic::DIRECT_DAMAGE_RULESET_VERSION);
	for(const auto * key : {"heroLuck", "heroMorale", "morale", "creatureAbilities",
		"protectedAdventureBarriers", "schoolRankPowerCoefficientPercent", "spellcraftEfficiencyPercent"})
		EXPECT_FALSE(historical.Struct().contains(key));
	for(const auto * identity : {"core:waterWalk", "core:fly"})
		EXPECT_FALSE(historical["adventureSpells"][identity].Struct().contains("requireLegalDayEnd"));
	EXPECT_NO_THROW(newHorizonsMagic::validateRules(historical));
	EXPECT_FALSE(newHorizonsPurify::enabled(historical, newHorizonsPurify::spellID()));
	const JsonNode current(JsonPath::builtin("config/newHorizonsMagic"));
	EXPECT_TRUE(current.Struct().contains("heroLuck"));
	EXPECT_TRUE(current.Struct().contains("morale"));
	EXPECT_FALSE(current.Struct().contains("heroMorale"));
	EXPECT_EQ(historical, historicalCrusadeRules(current, newHorizonsMagic::DIRECT_DAMAGE_RULESET_VERSION));
	// Existing consumers require these two spell rows to retain their own policies.
	for(const auto * identity : {"new-horizons:regeneration"})
		EXPECT_EQ(historical["spells"][identity], current["spells"][identity]);
}

TEST_F(PurifyRuleFixturesTest, HistoricalRecipeDoesNotRelaxTheProductionV3FieldGuard)
{
	const JsonNode current(JsonPath::builtin("config/newHorizonsMagic"));
	for(const auto * key : {"heroLuck", "morale"})
	{
		auto invalid = purifyTest::savedV2MagicRules();
		invalid[key] = current[key];
		EXPECT_THROW(newHorizonsMagic::validateRules(invalid), std::runtime_error);
	}
	// The old field also remains v3-only. Looking it up in the current
	// document would give null and leave the guard untested.
	auto legacyMorale = purifyTest::savedV2MagicRules();
	legacyMorale["heroMorale"] = JsonNode(JsonMap{});
	EXPECT_THROW(newHorizonsMagic::validateRules(legacyMorale), std::runtime_error);
	// Returning an old recipe must not admit modern revision rows under its v2 label.
	for(const auto * identity : {"new-horizons:focusMagic", "core:slow", "new-horizons:summonLivingArmor"})
	{
		auto invalid = purifyTest::savedV2MagicRules();
		invalid["spells"][identity] = current["spells"][identity];
		EXPECT_THROW(newHorizonsMagic::validateRules(invalid), std::runtime_error);
	}
}

TEST_F(PurifyRuleFixturesTest, NeutralCommandsRetainTheCompleteCurrentProfileExceptExistingNumericNeutralizer)
{
	const JsonNode file(JsonPath::builtin("config/newHorizonsCombat"));
	const auto original = file["combat"]["heroCommands"];
	auto expected = original;
	for(auto & [name, command] : expected["commands"].Struct())
	{
		if(name == "feint" || name == "vanguard" || name == "secondWind") continue;
		for(auto & [kind, effect] : command["effects"].Struct())
		{
			(void)kind;
			effect["base"].Float() = 0;
			effect["attack"].Float() = 0;
			effect["defense"].Float() = 0;
		}
	}
	// The revised formulas retain their divisors and shape; only potency inputs/caps are neutralized.
	auto & feint = expected["commands"]["feint"]["effects"]["retaliationDamageReductionPercent"];
	feint["base"].Float() = 0;
	ASSERT_TRUE(feint.Struct().contains("formationRating"));
	feint["cap"].Integer() = 0;
	auto & second = expected["commands"]["secondWind"]["effects"]["additionalActivationDamagePercent"];
	ASSERT_TRUE(second.Struct().contains("formationRating"));
	second["base"].Float() = 0;
	second["cap"].Integer() = 0;
	auto & stats = expected["commands"]["vanguard"]["effects"]["primaryAndMorale"];
	stats["base"].Float() = 0;
	stats["cap"].Integer() = 0;
	auto & initiative = expected["commands"]["vanguard"]["effects"]["initiativePercent"];
	initiative["base"].Float() = 0;
	initiative["minimumRating"].Float() = 0;
	initiative["cap"].Integer() = 0;
	const auto neutral = purifyTest::neutralSpellCompetitionCommands();
	EXPECT_EQ(neutral, expected);
	EXPECT_NO_THROW(heroCommands::validateRules(neutral));
	EXPECT_NE(neutral, JsonNode());
	EXPECT_EQ(file["combat"]["heroCommands"], original);
	EXPECT_EQ(neutral["rulesetVersion"].Integer(), heroCommands::CURRENT_RULESET_VERSION);
	const JsonNode magic(JsonPath::builtin("config/newHorizonsMagic"));
	for(const auto command : {HeroCommand::FEINT, HeroCommand::VANGUARD})
	{
		HeroOrderState order;
		order.command = command;
		order.issuedRound = 2;
		order.revision = heroCommands::nominalRevisedOrderSnapshot(command, order.issuedRound,
			450, 300, 3000, neutral["commands"][heroCommands::key(command)]);
		if(command == HeroCommand::VANGUARD)
		{
			order.revision->recipientUnitIds = {1};
			const auto raw = heroCommands::scaledRevisedOrderSnapshot(command, order.issuedRound,
				450, 300, 3000, neutral["commands"][heroCommands::key(command)], 100, 100, 100);
			EXPECT_GT(raw.vanguardStatBonus, 0); // Retained ratingStep still computes the raw term.
			EXPECT_EQ(order.revision->vanguardStatBonus, 0); // Nominal snapshot has already applied its cap.
		}
		heroCommands::finalizeRevisedOrderSnapshot(order, magic);
		EXPECT_TRUE(order.revision->potencyFinalized);
		EXPECT_EQ(order.revision->feintReductionPercent, 0);
		EXPECT_EQ(order.revision->vanguardStatBonus, 0);
		EXPECT_EQ(order.revision->vanguardInitiativePercent, 0);
		EXPECT_NO_THROW(order.revision->validate(command, order.issuedRound));
	}
}
}
