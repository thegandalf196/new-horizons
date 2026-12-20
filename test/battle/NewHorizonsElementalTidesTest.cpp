/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../ElementalAttunementHistoricalRules.h"
#include "../OriginalDataRequirement.h"
#include "../../lib/CCreatureHandler.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/battle/NewHorizonsElementalAttunement.h"
#include "../../lib/battle/NewHorizonsElementalTides.h"
#include "../../lib/bonuses/Bonus.h"
#include "../../lib/json/JsonNode.h"
#include "../../lib/constants/StringConstants.h"
#include "../../lib/modding/CModHandler.h"
#include "../../lib/nativeRules/CapturedRuleEnvelope.h"
#include "../../lib/serializer/CMemorySerializer.h"

using TidesTestPerk = newHorizonsElementalTides::Perk;
using TidesTestTide = newHorizonsElementalTides::Tide;

namespace
{
CreatureID tidesCreature(const std::string & name)
{
	const auto id = CreatureID::decode(name);
	if(id < 0)
		throw std::runtime_error("Unknown creature " + name);
	return CreatureID(id);
}

newHorizonsElementalTides::Profile tidesProfile(int rank, std::initializer_list<TidesTestPerk> perks = {})
{
	newHorizonsElementalTides::Profile profile;
	profile.rank = rank;
	for(const auto perk : perks)
		profile.perks[static_cast<size_t>(perk)] = true;
	return profile;
}

/// Sum of the round's tide bonuses of one type (subtype ignored unless given).
int tidesSum(const std::vector<Bonus> & bonuses, BonusType type, std::optional<BonusSubtypeID> subtype = std::nullopt,
	std::string_view stackingSuffix = {})
{
	int total = 0;
	for(const auto & bonus : bonuses)
		if(bonus.type == type && (!subtype || bonus.subtype == *subtype)
			&& (stackingSuffix.empty() || bonus.stacking.ends_with(stackingSuffix)))
			total += static_cast<int>(bonus.val);
	return total;
}

class ElementalTidesTest : public ::testing::Test
{
protected:
	void SetUp() override
	{
		if(!LIBRARY || !vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires shipped New Horizons content";
	}
};
}

TEST(ElementalTidesCycleTest, RoundOneIsFireAndTheCycleRepeatsEveryFourRounds)
{
	EXPECT_FALSE(newHorizonsElementalTides::tideForRound(0).has_value()); // tactics and setup
	EXPECT_FALSE(newHorizonsElementalTides::tideForRound(-1).has_value());
	const std::array expected{TidesTestTide::FIRE, TidesTestTide::AIR, TidesTestTide::WATER, TidesTestTide::EARTH};
	for(int32_t round = 1; round <= 12; ++round)
		EXPECT_EQ(newHorizonsElementalTides::tideForRound(round), expected[(round - 1) % 4]) << round;
	EXPECT_EQ(newHorizonsElementalTides::nextTide(TidesTestTide::EARTH), TidesTestTide::FIRE);
	EXPECT_EQ(newHorizonsElementalTides::nextTide(TidesTestTide::FIRE), TidesTestTide::AIR);
	EXPECT_EQ(newHorizonsElementalTides::familyMask(TidesTestTide::AIR), 1);
	EXPECT_EQ(newHorizonsElementalTides::familyMask(TidesTestTide::FIRE), 2);
	EXPECT_EQ(newHorizonsElementalTides::familyMask(TidesTestTide::WATER), 4);
	EXPECT_EQ(newHorizonsElementalTides::familyMask(TidesTestTide::EARTH), 8);
}

TEST(ElementalTidesPolicyTest, PolicyTwoIsTidesAndNeedsTheTidesFormat)
{
	JsonNode rules;
	rules[newHorizonsElementalAttunement::POLICY_KEY]["version"].Integer() = 2;
	EXPECT_TRUE(newHorizonsElementalTides::usesTides(rules));
	EXPECT_FALSE(newHorizonsElementalAttunement::usesRules(rules));
	EXPECT_NO_THROW(newHorizonsElementalAttunement::validatePolicy(rules));
	EXPECT_TRUE(newHorizonsElementalAttunement::requiresElementalTidesFormat(rules));
	EXPECT_THROW(newHorizonsElementalAttunement::validatePolicySerialization(rules, true, false), std::runtime_error);
	EXPECT_THROW(newHorizonsElementalAttunement::validatePolicySerialization(rules, false, false), std::runtime_error);
	EXPECT_NO_THROW(newHorizonsElementalAttunement::validatePolicySerialization(rules, true, true));
	rules[newHorizonsElementalAttunement::POLICY_KEY]["version"].Integer() = 3;
	EXPECT_THROW(newHorizonsElementalAttunement::validatePolicy(rules), std::runtime_error);
}

TEST(ElementalTidesPolicyTest, InstalledRulesAreTidesAndHistoricalRulesKeepAttunement)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const JsonNode installed(JsonPath::builtin("config/newHorizonsPerks"));
	EXPECT_TRUE(newHorizonsElementalTides::usesTides(installed));
	EXPECT_FALSE(newHorizonsElementalAttunement::usesRules(installed));
	const auto & perks = installed["skills"][newHorizonsElementalAttunement::SKILL_ID]["perks"].Vector();
	ASSERT_EQ(perks.size(), newHorizonsElementalTides::PERK_COUNT);
	for(size_t index = 0; index < newHorizonsElementalTides::PERK_COUNT; ++index)
		EXPECT_EQ(perks[index]["id"].String(), std::string(newHorizonsElementalAttunement::SKILL_ID) + "."
			+ std::string(newHorizonsElementalTides::perkSuffix(static_cast<TidesTestPerk>(index))));
	const auto historical = elementalAttunementHistoricalRules();
	EXPECT_FALSE(newHorizonsElementalTides::usesTides(historical));
	EXPECT_TRUE(newHorizonsElementalAttunement::usesRules(historical));
	EXPECT_FALSE(newHorizonsElementalAttunement::requiresElementalTidesFormat(historical));
}

TEST_F(ElementalTidesTest, EachTideScalesWithRankForItsOwnElementalsOnly)
{
	const auto fire = tidesCreature("core:fireElemental");
	const auto plasma = tidesCreature("core:energyElemental");
	const auto air = tidesCreature("core:airElemental");
	const auto storm = tidesCreature("core:stormElemental");
	const auto water = tidesCreature("core:waterElemental");
	const auto ice = tidesCreature("core:iceElemental");
	const auto earth = tidesCreature("core:earthElemental");
	const auto magma = tidesCreature("core:magmaElemental");
	const BonusSubtypeID attack(PrimarySkill::ATTACK);
	const BonusSubtypeID defense(PrimarySkill::DEFENSE);
	for(int rank = 1; rank <= 3; ++rank)
	{
		SCOPED_TRACE(rank);
		const auto profile = tidesProfile(rank);
		const std::array fireDamage{0, 25, 35, 50};
		const std::array airInitiative{0, 25, 35, 50};
		const std::array airAttack{0, 3, 5, 7};
		const std::array airSpeed{0, 1, 2, 3};
		const std::array waterDefense{0, 3, 5, 7};
		const std::array earthBasisPoints{0, 1500, 2500, 3500};
		for(const auto creature : {fire, plasma})
			EXPECT_EQ(tidesSum(newHorizonsElementalTides::roundBonuses(profile, creature, 1), BonusType::GENERAL_DAMAGE_PREMY), fireDamage[rank]);
		for(const auto creature : {air, storm})
		{
			const auto bonuses = newHorizonsElementalTides::roundBonuses(profile, creature, 2);
			EXPECT_EQ(tidesSum(bonuses, BonusType::STACKS_INITIATIVE), airInitiative[rank]);
			EXPECT_EQ(tidesSum(bonuses, BonusType::PRIMARY_SKILL, attack), airAttack[rank]);
			EXPECT_EQ(tidesSum(bonuses, BonusType::STACKS_SPEED), airSpeed[rank]);
			EXPECT_EQ(tidesSum(bonuses, BonusType::NO_DISTANCE_PENALTY), 0); // Gale Strike only
		}
		for(const auto creature : {water, ice})
			EXPECT_EQ(tidesSum(newHorizonsElementalTides::roundBonuses(profile, creature, 3), BonusType::PRIMARY_SKILL, defense),
				waterDefense[rank]);
		for(const auto creature : {earth, magma})
		{
			const auto bonuses = newHorizonsElementalTides::roundBonuses(profile, creature, 4);
			EXPECT_EQ(tidesSum(bonuses, BonusType::PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS), earthBasisPoints[rank]);
			EXPECT_EQ(tidesSum(bonuses, BonusType::ADDITIONAL_RETALIATION), 1);
		}
		// Off-tide Elementals, other creatures and round 0 get nothing without perks.
		for(const auto creature : {air, water, earth, tidesCreature("core:firebird"), tidesCreature("core:pixie")})
			EXPECT_TRUE(newHorizonsElementalTides::roundBonuses(profile, creature, 1).empty());
		EXPECT_TRUE(newHorizonsElementalTides::roundBonuses(profile, fire, 0).empty());
		EXPECT_EQ(tidesSum(newHorizonsElementalTides::roundBonuses(profile, fire, 5), BonusType::GENERAL_DAMAGE_PREMY), fireDamage[rank]);
	}
	EXPECT_TRUE(newHorizonsElementalTides::roundBonuses(tidesProfile(0), fire, 1).empty());
}

TEST_F(ElementalTidesTest, EveryRoundBonusIsAOneRoundSkillBonusWithAStrengthMarker)
{
	const auto bonuses = newHorizonsElementalTides::roundBonuses(tidesProfile(3), tidesCreature("core:airElemental"), 2);
	ASSERT_FALSE(bonuses.empty());
	for(const auto & bonus : bonuses)
	{
		EXPECT_EQ(bonus.duration, BonusDuration::N_TURNS);
		EXPECT_EQ(bonus.turnsRemain, 1);
		EXPECT_TRUE(newHorizonsElementalTides::isTideBonus(&bonus));
		EXPECT_FALSE(newHorizonsElementalTides::isTideDebuff(&bonus));
	}
	EXPECT_EQ(tidesSum(bonuses, BonusType::NONE), 100);
}

TEST_F(ElementalTidesTest, GaleStrikeRemovesTheRangePenaltyOfAirAndStormElementalsInTheAirTide)
{
	const auto profile = tidesProfile(1, {TidesTestPerk::GALE_STRIKE});
	for(const auto * name : {"core:airElemental", "core:stormElemental"})
	{
		EXPECT_EQ(tidesSum(newHorizonsElementalTides::roundBonuses(profile, tidesCreature(name), 2), BonusType::NO_DISTANCE_PENALTY), 1);
		EXPECT_EQ(tidesSum(newHorizonsElementalTides::roundBonuses(profile, tidesCreature(name), 1), BonusType::NO_DISTANCE_PENALTY), 0);
	}
	// Phoenix TidesTestTide birds ride the Air tide but are not Air Elementals.
	const auto birds = tidesProfile(3, {TidesTestPerk::GALE_STRIKE, TidesTestPerk::PHOENIX_TIDE});
	EXPECT_EQ(tidesSum(newHorizonsElementalTides::roundBonuses(birds, tidesCreature("core:phoenix"), 2), BonusType::NO_DISTANCE_PENALTY), 0);
}

TEST_F(ElementalTidesTest, SpiritCurrentGivesSpiritsHalfOfTheCurrentTide)
{
	const auto profile = tidesProfile(3, {TidesTestPerk::SPIRIT_CURRENT});
	for(const auto * name : {"core:pixie", "core:sprite", "new-horizons:faerie", "new-horizons:wisp", "new-horizons:wispUpgrade"})
	{
		SCOPED_TRACE(name);
		const auto creature = tidesCreature(name);
		EXPECT_EQ(tidesSum(newHorizonsElementalTides::roundBonuses(profile, creature, 1), BonusType::GENERAL_DAMAGE_PREMY), 25);
		EXPECT_EQ(tidesSum(newHorizonsElementalTides::roundBonuses(profile, creature, 1), BonusType::NONE), 50);
		// Binary effects need full strength.
		EXPECT_EQ(tidesSum(newHorizonsElementalTides::roundBonuses(profile, creature, 4), BonusType::ADDITIONAL_RETALIATION), 0);
	}
	EXPECT_TRUE(newHorizonsElementalTides::roundBonuses(tidesProfile(3), tidesCreature("core:pixie"), 1).empty());
}

TEST_F(ElementalTidesTest, PhoenixTideLetsBirdsRideEveryTide)
{
	const auto profile = tidesProfile(2, {TidesTestPerk::PHOENIX_TIDE});
	for(const auto * name : {"core:firebird", "core:phoenix"})
	{
		const auto creature = tidesCreature(name);
		EXPECT_EQ(tidesSum(newHorizonsElementalTides::roundBonuses(profile, creature, 1), BonusType::GENERAL_DAMAGE_PREMY), 35);
		EXPECT_EQ(tidesSum(newHorizonsElementalTides::roundBonuses(profile, creature, 2), BonusType::STACKS_INITIATIVE), 35);
		EXPECT_EQ(tidesSum(newHorizonsElementalTides::roundBonuses(profile, creature, 3), BonusType::PRIMARY_SKILL,
			BonusSubtypeID(PrimarySkill::DEFENSE)), 5);
		EXPECT_EQ(tidesSum(newHorizonsElementalTides::roundBonuses(profile, creature, 4), BonusType::ADDITIONAL_RETALIATION), 1);
	}
}

TEST_F(ElementalTidesTest, LingeringTideKeepsThePreviousTideAtHalfStrength)
{
	const auto profile = tidesProfile(3, {TidesTestPerk::LINGERING_TIDE});
	const auto fire = newHorizonsElementalTides::roundBonuses(profile, tidesCreature("core:fireElemental"), 2);
	EXPECT_EQ(tidesSum(fire, BonusType::GENERAL_DAMAGE_PREMY), 25);
	EXPECT_EQ(tidesSum(fire, BonusType::NONE), 50);
	const auto earth = newHorizonsElementalTides::roundBonuses(profile, tidesCreature("core:earthElemental"), 5);
	EXPECT_EQ(tidesSum(earth, BonusType::PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS), 1750);
	EXPECT_EQ(tidesSum(earth, BonusType::ADDITIONAL_RETALIATION), 0);
	// Round 1 has no previous tide.
	EXPECT_TRUE(newHorizonsElementalTides::roundBonuses(profile, tidesCreature("core:earthElemental"), 1).empty());
}

TEST_F(ElementalTidesTest, ConfluenceAddsThreePercentPerRiddenTideUpToTwelve)
{
	const auto profile = tidesProfile(2, {TidesTestPerk::CONFLUENCE});
	const auto fire = tidesCreature("core:fireElemental");
	const auto confluence = [&](int32_t round)
	{
		return tidesSum(newHorizonsElementalTides::roundBonuses(profile, fire, round), BonusType::GENERAL_DAMAGE_PREMY, std::nullopt,
			":confluence");
	};
	EXPECT_EQ(confluence(1), 0);
	EXPECT_EQ(confluence(2), 3);
	EXPECT_EQ(confluence(5), 3);
	EXPECT_EQ(confluence(6), 6);
	EXPECT_EQ(confluence(14), 12);
	EXPECT_EQ(confluence(40), 12);
	EXPECT_EQ(tidesSum(newHorizonsElementalTides::roundBonuses(tidesProfile(2), fire, 6), BonusType::GENERAL_DAMAGE_PREMY, std::nullopt,
		":confluence"), 0);
}

TEST_F(ElementalTidesTest, EbbProtectsElementalsOutsideTheirTide)
{
	const auto profile = tidesProfile(2, {TidesTestPerk::EBB});
	const auto water = newHorizonsElementalTides::roundBonuses(profile, tidesCreature("core:waterElemental"), 1);
	EXPECT_EQ(tidesSum(water, BonusType::PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS), 1000);
	EXPECT_EQ(tidesSum(water, BonusType::SPELL_DAMAGE_REDUCTION), 10);
	const auto fire = newHorizonsElementalTides::roundBonuses(profile, tidesCreature("core:fireElemental"), 1);
	EXPECT_EQ(tidesSum(fire, BonusType::PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS), 0);
	EXPECT_TRUE(newHorizonsElementalTides::roundBonuses(profile, tidesCreature("core:pikeman"), 1).empty());
}

TEST(ElementalTidesDebuffTest, SlowAndEmberWakeLastUntilTheTargetsNextActivation)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const auto slow = newHorizonsElementalTides::slowBonuses(25);
	ASSERT_EQ(slow.size(), 2);
	for(const auto & bonus : slow)
	{
		EXPECT_EQ(bonus.duration, BonusDuration::STACK_GETS_TURN);
		EXPECT_EQ(bonus.source, BonusSource::OTHER);
		EXPECT_EQ(bonus.val, -25);
		EXPECT_TRUE(newHorizonsElementalTides::isTideDebuff(&bonus));
		EXPECT_FALSE(newHorizonsElementalTides::isTideBonus(&bonus));
	}
	EXPECT_EQ(slow[0].type, BonusType::STACKS_SPEED);
	EXPECT_EQ(slow[0].valType, BonusValueType::PERCENT_TO_ALL);
	EXPECT_EQ(slow[1].type, BonusType::STACKS_INITIATIVE);
	const auto ember = newHorizonsElementalTides::emberWakeBonuses(20);
	ASSERT_EQ(ember.size(), 1);
	EXPECT_EQ(ember[0].type, BonusType::PRIMARY_SKILL);
	EXPECT_EQ(ember[0].subtype, BonusSubtypeID(PrimarySkill::DEFENSE));
	EXPECT_EQ(ember[0].valType, BonusValueType::PERCENT_TO_ALL);
	EXPECT_EQ(ember[0].val, -20);
	EXPECT_TRUE(newHorizonsElementalTides::slowBonuses(0).empty());
}

TEST(ElementalTidesPolicyTest, TidesCapturesRoundTripAndRefuseOlderFormats)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	const JsonNode current(JsonPath::builtin("config/newHorizonsPerks"));
	nativeRules::CapturedRulePool pool;
	const auto currentId = pool.intern(nativeRules::CapturedRuleKind::Perks, current);
	CMemorySerializer older;
	older.oser.version = ESerializationVersion::NEW_HORIZONS_GOVERNOR_ONLY_STEWARDS;
	EXPECT_THROW(older.oser & pool, std::runtime_error);

	CMemorySerializer forged;
	forged.oser.version = ESerializationVersion::NEW_HORIZONS_GOVERNOR_ONLY_STEWARDS;
	forged.iser.version = ESerializationVersion::NEW_HORIZONS_GOVERNOR_ONLY_STEWARDS;
	forged.oser & int64_t{1} & int64_t{static_cast<int64_t>(nativeRules::CapturedRuleKind::Perks)} & current & int64_t{0};
	nativeRules::CapturedRulePool forgedPool;
	EXPECT_THROW(forged.iser & forgedPool, std::runtime_error);

	CMemorySerializer stored;
	ASSERT_NO_THROW(stored.oser & pool);
	nativeRules::CapturedRulePool restored;
	ASSERT_NO_THROW(stored.iser & restored);
	ASSERT_EQ(restored.documentCount(), 1u);
	EXPECT_TRUE(newHorizonsElementalTides::usesTides(restored.document(currentId, nativeRules::CapturedRuleKind::Perks)->document()));

	// A policy-1 capture still writes to older formats and keeps Attunement.
	nativeRules::CapturedRulePool legacy;
	// Format 1197 predates the reinforced machine and Sylvan Tactics 6 captures.
	auto previous = elementalAttunementHistoricalRules();
	previous.Struct().erase("supportMachinePolicy");
	previous["sylvanTacticsPolicy"].Integer() = 5;
	const auto legacyId = legacy.intern(nativeRules::CapturedRuleKind::Perks, previous);
	CMemorySerializer nexus;
	nexus.oser.version = ESerializationVersion::NEW_HORIZONS_GOVERNOR_ONLY_STEWARDS;
	nexus.iser.version = ESerializationVersion::NEW_HORIZONS_GOVERNOR_ONLY_STEWARDS;
	ASSERT_NO_THROW(nexus.oser & legacy);
	nativeRules::CapturedRulePool legacyRestored;
	ASSERT_NO_THROW(nexus.iser & legacyRestored);
	EXPECT_TRUE(newHorizonsElementalAttunement::usesRules(legacyRestored.document(legacyId, nativeRules::CapturedRuleKind::Perks)->document()));
}
