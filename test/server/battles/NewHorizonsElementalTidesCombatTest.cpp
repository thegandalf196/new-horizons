/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HeroCommandFixture.h"
#include "EngagementStateGuard.h"
#include "../../ElementalAttunementHistoricalRules.h"
#include "../../../lib/battle/BattleAttackInfo.h"
#include "../../../lib/battle/NewHorizonsElementalAttunement.h"
#include "../../../lib/battle/NewHorizonsElementalTides.h"
#include "../../../lib/bonuses/BonusList.h"
#include "../../../lib/modding/CModHandler.h"

using TidesTestPerk = newHorizonsElementalTides::Perk;
using TidesTestTide = newHorizonsElementalTides::Tide;

namespace
{
class ElementalTidesCombatTest : public HeroCommandFixture
{
protected:
	bool historical = false;

	void SetUp() override
	{
		HeroCommandFixture::SetUp();
		useRevisedOrders = true;
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires shipped New Horizons content";
	}
	void mapLoaded(CMap * map) override
	{
		HeroCommandFixture::mapLoaded(map);
		map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, historical
			? elementalAttunementHistoricalHeroes() : JsonNode(JsonPath::builtin("config/newHorizonsHeroes")));
		map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, historical
			? elementalAttunementHistoricalRules() : JsonNode(JsonPath::builtin("config/newHorizonsPerks")));
		map->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS, JsonNode(JsonPath::builtin("config/newHorizonsMagic")));
	}
	/// A Conflux hero with the Skill at `rank` and the given perks (one per rank tier).
	void prepare(int rank, std::initializer_list<const char *> perks = {})
	{
		startGame();
		attackerSideHero->setHeroType(HeroTypeID(HeroTypeID::decode("core:brissa")));
		const SecondarySkill skill(SecondarySkill::decode(newHorizonsElementalAttunement::SKILL_ID));
		int level = 1;
		attackerSideHero->setSecSkillLevel(skill, level, ChangeValueMode::ABSOLUTE);
		for(const auto * perk : perks)
		{
			attackerSideHero->applyPerkSelection({newHorizonsElementalAttunement::SKILL_ID,
				std::string(newHorizonsElementalAttunement::SKILL_ID) + "." + perk});
			if(level < 3)
				attackerSideHero->setSecSkillLevel(skill, ++level, ChangeValueMode::ABSOLUTE);
		}
		attackerSideHero->setSecSkillLevel(skill, rank, ChangeValueMode::ABSOLUTE);
		startBattle();
	}
	static int tideValue(const CStack * stack, BonusType type, std::optional<BonusSubtypeID> subtype = std::nullopt)
	{
		int total = 0;
		if(const auto bonuses = stack->getBonuses(CSelector(newHorizonsElementalTides::isTideBonus)))
			for(const auto & bonus : *bonuses)
				if(bonus->type == type && (!subtype || bonus->subtype == *subtype))
					total += static_cast<int>(bonus->val);
		return total;
	}
	static int debuffValue(const CStack * stack, BonusType type)
	{
		int total = 0;
		if(const auto bonuses = stack->getBonuses(CSelector(newHorizonsElementalTides::isTideDebuff)))
			for(const auto & bonus : *bonuses)
				if(bonus->type == type)
					total += static_cast<int>(bonus->val);
		return total;
	}
	void defendUntilActive(const CStack * stack)
	{
		for(int attempt = 0; attempt < 24 && battle()->battleActiveUnit() != stack; ++attempt)
		{
			const auto * active = battle()->battleActiveUnit();
			ASSERT_NE(active, nullptr);
			ASSERT_TRUE(act(active, BattleAction::makeDefend(active)));
		}
		ASSERT_EQ(battle()->battleActiveUnit(), stack);
	}
	bool act(const battle::Unit * unit, const BattleAction & action)
	{
		return gameHandler->battles->makePlayerBattleAction(BattleID(0), battle()->sideToPlayer(unit->unitSide()), action);
	}
	/// The slowed stack's next activation: Initiative is back, the loss of Speed stays until it has acted.
	void expectSpeedLossThroughNextActivation(CStack * slowed, int percent)
	{
		ASSERT_NO_FATAL_FAILURE(defendUntilActive(slowed));
		EXPECT_EQ(debuffValue(slowed, BonusType::STACKS_INITIATIVE), 0);
		EXPECT_EQ(debuffValue(slowed, BonusType::STACKS_SPEED), -percent);
		ASSERT_TRUE(act(slowed, BattleAction::makeWait(slowed)));
		EXPECT_EQ(debuffValue(slowed, BonusType::STACKS_SPEED), -percent);
		ASSERT_NO_FATAL_FAILURE(defendUntilActive(slowed));
		EXPECT_EQ(debuffValue(slowed, BonusType::STACKS_SPEED), -percent);
		ASSERT_TRUE(act(slowed, BattleAction::makeDefend(slowed)));
		EXPECT_EQ(debuffValue(slowed, BonusType::STACKS_SPEED), 0);
	}
	/// Plays defends until the battle reaches `round`.
	void reachRound(int32_t round)
	{
		while(battle()->getRound() < round)
			ASSERT_NO_FATAL_FAILURE(endRound());
	}
};
}

TEST_F(ElementalTidesCombatTest, HeroProfileReadsRankAndPerksOnlyUnderTides)
{
	ASSERT_NO_FATAL_FAILURE(prepare(3, {"emberWake", "swell", "phoenixTide"}));
	EXPECT_TRUE(newHorizonsElementalTides::usesTides(attackerSideHero));
	const auto profile = newHorizonsElementalTides::captureProfile(attackerSideHero);
	EXPECT_EQ(profile.rank, 3);
	EXPECT_TRUE(profile.has(TidesTestPerk::EMBER_WAKE));
	EXPECT_TRUE(profile.has(TidesTestPerk::SWELL));
	EXPECT_TRUE(profile.has(TidesTestPerk::PHOENIX_TIDE));
	EXPECT_FALSE(profile.has(TidesTestPerk::RIPTIDE));
	EXPECT_EQ(newHorizonsElementalAttunement::captureProfile(attackerSideHero).rank, 0);
	EXPECT_TRUE(newHorizonsElementalTides::battleHasTides(*battle()));
}

TEST_F(ElementalTidesCombatTest, ServerAppliesEachRoundsTideToItsElementalsOnly)
{
	ASSERT_NO_FATAL_FAILURE(prepare(3));
	auto * fire = addStack(BattleSide::ATTACKER, creatureByName("core:fireElemental"), BattleHex(18), 10);
	auto * air = addStack(BattleSide::ATTACKER, creatureByName("core:airElemental"), BattleHex(52), 10);
	auto * water = addStack(BattleSide::ATTACKER, creatureByName("core:waterElemental"), BattleHex(86), 10);
	auto * earth = addStack(BattleSide::ATTACKER, creatureByName("core:earthElemental"), BattleHex(120), 10);
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	ASSERT_EQ(battle()->getRound(), 1);
	EXPECT_EQ(tideValue(fire, BonusType::GENERAL_DAMAGE_PREMY), 50);
	EXPECT_EQ(newHorizonsElementalTides::ridingTide(*fire, 1), TidesTestTide::FIRE);
	for(const auto * other : {air, water, earth})
		EXPECT_FALSE(newHorizonsElementalTides::ridingTide(*other, 1).has_value());

	ASSERT_NO_FATAL_FAILURE(reachRound(2));
	EXPECT_EQ(tideValue(fire, BonusType::GENERAL_DAMAGE_PREMY), 0); // the Fire tide expired
	EXPECT_EQ(tideValue(air, BonusType::STACKS_INITIATIVE), 50);
	EXPECT_EQ(tideValue(air, BonusType::PRIMARY_SKILL, BonusSubtypeID(PrimarySkill::ATTACK)), 7);
	EXPECT_EQ(tideValue(air, BonusType::STACKS_SPEED), 3);

	ASSERT_NO_FATAL_FAILURE(reachRound(3));
	EXPECT_EQ(tideValue(air, BonusType::STACKS_INITIATIVE), 0);
	EXPECT_EQ(tideValue(water, BonusType::PRIMARY_SKILL, BonusSubtypeID(PrimarySkill::DEFENSE)), 7);

	ASSERT_NO_FATAL_FAILURE(reachRound(4));
	EXPECT_EQ(tideValue(earth, BonusType::PHYSICAL_DAMAGE_REDUCTION_BASIS_POINTS), 3500);
	EXPECT_EQ(tideValue(earth, BonusType::ADDITIONAL_RETALIATION), 1);

	ASSERT_NO_FATAL_FAILURE(reachRound(5));
	EXPECT_EQ(tideValue(earth, BonusType::ADDITIONAL_RETALIATION), 0);
	EXPECT_EQ(tideValue(fire, BonusType::GENERAL_DAMAGE_PREMY), 50);
}

TEST_F(ElementalTidesCombatTest, WaterTideAttackSlowsTheTargetUntilItsNextActivation)
{
	ASSERT_NO_FATAL_FAILURE(prepare(2));
	auto * water = addStack(BattleSide::ATTACKER, creatureByName("core:waterElemental"), BattleHex(80), 10);
	auto * target = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(81), 100);
	blockRetaliation(target);
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	ASSERT_NO_FATAL_FAILURE(reachRound(3));
	ASSERT_TRUE(water->alive() && target->alive());
	ASSERT_TRUE(attack(water, target->getPosition()));
	EXPECT_EQ(debuffValue(target, BonusType::STACKS_SPEED), -20);
	EXPECT_EQ(debuffValue(target, BonusType::STACKS_INITIATIVE), -20);
	// The debuff never stacks with itself.
	ASSERT_TRUE(attack(water, target->getPosition()));
	EXPECT_EQ(debuffValue(target, BonusType::STACKS_INITIATIVE), -20);
	ASSERT_NO_FATAL_FAILURE(expectSpeedLossThroughNextActivation(target, 20));
}

TEST_F(ElementalTidesCombatTest, OffTideAttackDoesNotSlow)
{
	ASSERT_NO_FATAL_FAILURE(prepare(3));
	auto * water = addStack(BattleSide::ATTACKER, creatureByName("core:waterElemental"), BattleHex(80), 10);
	auto * target = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(81), 100);
	blockRetaliation(target);
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	ASSERT_TRUE(attack(water, target->getPosition())); // round 1: Fire tide
	EXPECT_EQ(debuffValue(target, BonusType::STACKS_SPEED), 0);
}

TEST_F(ElementalTidesCombatTest, EmberWakeLowersTheTargetsDefenseDuringTheFireTide)
{
	ASSERT_NO_FATAL_FAILURE(prepare(1, {"emberWake"}));
	auto * fire = addStack(BattleSide::ATTACKER, creatureByName("core:fireElemental"), BattleHex(80), 10);
	auto * target = addStack(BattleSide::DEFENDER, creatureByName("core:dendroidGuard"), BattleHex(81), 100);
	blockRetaliation(target);
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	ASSERT_TRUE(attack(fire, target->getPosition()));
	EXPECT_EQ(debuffValue(target, BonusType::PRIMARY_SKILL), -20);
}

TEST_F(ElementalTidesCombatTest, RiptideSlowsAnEnemyThatMeleeAttacksAWaterRider)
{
	ASSERT_NO_FATAL_FAILURE(prepare(3, {"riptide"}));
	auto * water = addStack(BattleSide::ATTACKER, creatureByName("core:waterElemental"), BattleHex(80), 10);
	auto * enemy = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(81), 20);
	enemy->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::NO_MORALE, BonusSource::OTHER, 1, BonusSourceID()));
	blockRetaliation(water);
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	ASSERT_NO_FATAL_FAILURE(reachRound(3));
	ASSERT_TRUE(attack(enemy, water->getPosition()));
	// The end of the attack that earned it does not end it.
	EXPECT_EQ(debuffValue(enemy, BonusType::STACKS_SPEED), -25);
	ASSERT_NO_FATAL_FAILURE(expectSpeedLossThroughNextActivation(enemy, 25));
}

/// The tides' debuffs on the units an attack forecast walks are those the server leaves.
class ElementalTidesGuardTest : public ElementalTidesCombatTest
{
protected:
	engagementGuard::Tally tally;

	void guardMelee(CStack * attacker, CStack * defender)
	{
		for(auto * stack : {attacker, defender})
			for(const auto type : {BonusType::NO_MORALE, BonusType::NO_LUCK})
				stack->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, type, BonusSource::OTHER, 1, BonusSourceID()));
		engagementGuard::guard(*this, battle::engagement::meleeEngagement(*battle(), *attacker, *defender, {attacker->getPosition()}),
			attacker, defender, [&] { return attack(attacker, defender->getPosition()); }, tally);
	}
};

TEST_F(ElementalTidesGuardTest, TheWaterTidesSlowLeavesTheUnitsAsTheServerDoes)
{
	ASSERT_NO_FATAL_FAILURE(prepare(2));
	auto * water = addStack(BattleSide::ATTACKER, creatureByName("core:waterElemental"), BattleHex(80), 10);
	auto * target = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(81), 100);
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	ASSERT_NO_FATAL_FAILURE(reachRound(3));
	ASSERT_NO_FATAL_FAILURE(guardMelee(water, target));
	EXPECT_EQ(tally.guarded, 1);
	EXPECT_EQ(debuffValue(target, BonusType::STACKS_SPEED), -20);
}

TEST_F(ElementalTidesGuardTest, EmberWakeLeavesTheUnitsAsTheServerDoes)
{
	ASSERT_NO_FATAL_FAILURE(prepare(1, {"emberWake"}));
	auto * fire = addStack(BattleSide::ATTACKER, creatureByName("core:fireElemental"), BattleHex(80), 10);
	auto * target = addStack(BattleSide::DEFENDER, creatureByName("core:dendroidGuard"), BattleHex(81), 100);
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	ASSERT_NO_FATAL_FAILURE(guardMelee(fire, target));
	EXPECT_EQ(tally.guarded, 1);
	EXPECT_EQ(debuffValue(target, BonusType::PRIMARY_SKILL), -20);
}

TEST_F(ElementalTidesGuardTest, RiptideLeavesTheUnitsAsTheServerDoes)
{
	ASSERT_NO_FATAL_FAILURE(prepare(3, {"riptide"}));
	auto * water = addStack(BattleSide::ATTACKER, creatureByName("core:waterElemental"), BattleHex(80), 10);
	auto * enemy = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(81), 20);
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	ASSERT_NO_FATAL_FAILURE(reachRound(3));
	ASSERT_NO_FATAL_FAILURE(guardMelee(enemy, water));
	EXPECT_EQ(tally.guarded, 1);
	EXPECT_EQ(debuffValue(enemy, BonusType::STACKS_SPEED), -25);
}

TEST_F(ElementalTidesCombatTest, BedrockShieldsNeighboursOfAnEarthRider)
{
	ASSERT_NO_FATAL_FAILURE(prepare(1, {"bedrock"}));
	auto * earth = addStack(BattleSide::ATTACKER, creatureByName("core:earthElemental"), BattleHex(80), 10);
	auto * neighbour = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(81), 10);
	auto * distant = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(150), 10);
	auto * enemy = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(100), 10);
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	EXPECT_EQ(newHorizonsElementalTides::bedrockReductionPercent(*battle(), BattleAttackInfo(enemy, neighbour, 0, false)), 0); // Fire tide
	ASSERT_NO_FATAL_FAILURE(reachRound(4));
	ASSERT_TRUE(earth->alive());
	EXPECT_EQ(newHorizonsElementalTides::bedrockReductionPercent(*battle(), BattleAttackInfo(enemy, neighbour, 0, false)), 10);
	EXPECT_EQ(newHorizonsElementalTides::bedrockReductionPercent(*battle(), BattleAttackInfo(enemy, distant, 0, false)), 0);
	BattleAttackInfo magical(enemy, neighbour, 0, false);
	magical.physicalDamage = false;
	EXPECT_EQ(newHorizonsElementalTides::bedrockReductionPercent(*battle(), magical), 0);
}

TEST_F(ElementalTidesCombatTest, SwellShieldsTheRidersForTheirRoundOnly)
{
	ASSERT_NO_FATAL_FAILURE(prepare(2, {"emberWake", "swell"}));
	auto * fire = addStack(BattleSide::ATTACKER, creatureByName("core:fireElemental"), BattleHex(18), 10);
	auto * air = addStack(BattleSide::ATTACKER, creatureByName("core:airElemental"), BattleHex(52), 10);
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	const int64_t expected = 10 * fire->getMaxHealth() / 10;
	EXPECT_EQ(fire->getHealth().getTemporaryHitPoints(), expected);
	EXPECT_EQ(newHorizonsElementalTides::swellGranted(*fire), expected);
	EXPECT_EQ(air->getHealth().getTemporaryHitPoints(), 0);
	ASSERT_NO_FATAL_FAILURE(reachRound(2));
	EXPECT_EQ(fire->getHealth().getTemporaryHitPoints(), 0); // unused Swell expired
	EXPECT_EQ(air->getHealth().getTemporaryHitPoints(), 10 * air->getMaxHealth() / 10);
}

TEST_F(ElementalTidesCombatTest, ConfluenceAndLingeringFollowTheRoundsServed)
{
	ASSERT_NO_FATAL_FAILURE(prepare(3, {"emberWake", "confluence", "lingeringTide"}));
	auto * fire = addStack(BattleSide::ATTACKER, creatureByName("core:fireElemental"), BattleHex(18), 10);
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	ASSERT_NO_FATAL_FAILURE(reachRound(2));
	// Lingering Fire at half strength plus one completed Fire tide of Confluence.
	EXPECT_EQ(tideValue(fire, BonusType::GENERAL_DAMAGE_PREMY), 25 + 3);
	EXPECT_EQ(newHorizonsElementalTides::ridingStrength(*fire, TidesTestTide::FIRE), 50);
	ASSERT_NO_FATAL_FAILURE(reachRound(3));
	EXPECT_EQ(tideValue(fire, BonusType::GENERAL_DAMAGE_PREMY), 3);
}

TEST_F(ElementalTidesCombatTest, SummonedRidersJoinTheTideWhenTheyFirstAct)
{
	ASSERT_NO_FATAL_FAILURE(prepare(3));
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	auto * late = addStack(BattleSide::ATTACKER, creatureByName("core:fireElemental"), BattleHex(18), 10);
	EXPECT_EQ(tideValue(late, BonusType::GENERAL_DAMAGE_PREMY), 0);
	for(int actions = 0; actions < 100 && battle()->getRound() == 1; ++actions)
	{
		const auto * active = battle()->battleActiveUnit();
		ASSERT_NE(active, nullptr);
		if(active->unitId() == late->unitId())
			break;
		ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0),
			battle()->sideToPlayer(active->unitSide()), BattleAction::makeDefend(active)));
	}
	ASSERT_EQ(battle()->getRound(), 1);
	ASSERT_EQ(battle()->battleActiveUnit()->unitId(), late->unitId());
	EXPECT_EQ(tideValue(late, BonusType::GENERAL_DAMAGE_PREMY), 50);
}

class ElementalTidesHistoricalTest : public ElementalTidesCombatTest
{
protected:
	void SetUp() override
	{
		historical = true;
		ElementalTidesCombatTest::SetUp();
	}
};

TEST_F(ElementalTidesHistoricalTest, PolicyOneCapturesKeepSpellCastAttunementAndNoTides)
{
	startGame();
	attackerSideHero->setHeroType(HeroTypeID(HeroTypeID::decode("core:brissa")));
	const SecondarySkill skill(SecondarySkill::decode(newHorizonsElementalAttunement::SKILL_ID));
	attackerSideHero->setSecSkillLevel(skill, 3, ChangeValueMode::ABSOLUTE);
	startBattle();
	EXPECT_FALSE(newHorizonsElementalTides::usesTides(attackerSideHero));
	EXPECT_TRUE(newHorizonsElementalAttunement::usesRules(attackerSideHero));
	EXPECT_EQ(newHorizonsElementalTides::captureProfile(attackerSideHero).rank, 0);
	EXPECT_EQ(newHorizonsElementalAttunement::captureProfile(attackerSideHero).rank, 3);
	EXPECT_FALSE(newHorizonsElementalTides::battleHasTides(*battle()));
	auto * fire = addStack(BattleSide::ATTACKER, creatureByName("core:fireElemental"), BattleHex(18), 10);
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	EXPECT_EQ(tideValue(fire, BonusType::GENERAL_DAMAGE_PREMY), 0);
	EXPECT_EQ(fire->getHealth().getTemporaryHitPoints(), 0);
}
