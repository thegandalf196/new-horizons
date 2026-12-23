/*
 * FocusFireCompatibilityTest.cpp, part of VCMI engine
 * Authors: listed in file AUTHORS in main folder
 * License: GNU General Public License v2.0 or later; see license.txt.
 */
#include "StdInc.h"
#include "HistoricalOrderFixture.h"
#include "../../../lib/GameLibrary.h"
#include "../../../lib/battle/CPlayerBattleCallback.h"

namespace
{
class FocusCompatibilityEnvironment final : public Environment
{
	std::shared_ptr<CGameState> state;
public:
	explicit FocusCompatibilityEnvironment(std::shared_ptr<CGameState> state) : state(std::move(state)) {}
	const Services * services() const override { return LIBRARY; }
	const BattleCb * battle(const BattleID & id) const override { return state->getBattle(id); }
	const GameCb * game() const override { return state.get(); }
};
}

class FocusFireCompatibilityTest : public HistoricalFocusPreparationFixture
{
protected:
	bool canonical = false;
	bool unsupported = false;
	std::shared_ptr<FocusCompatibilityEnvironment> environment;
	std::shared_ptr<CPlayerBattleCallback> live;

	void mapLoaded(CMap * map) override
	{
		if(unsupported)
		{
			TinyMapGameTest::mapLoaded(map);
			auto rules = JsonNode(JsonPath::builtin("config/newHorizonsCombatV2"))["combat"]["heroCommands"];
			rules["rulesetVersion"].Integer() = heroCommands::RULESET_VERSION;
			rules["commands"].Struct().erase("focusFire");
			historicalOrderTest::install(*map, rules);
		}
		else if(canonical)
			HeroCommandFixture::mapLoaded(map);
		else
			HistoricalFocusPreparationFixture::mapLoaded(map);
	}

	void prepare()
	{
		ASSERT_NO_FATAL_FAILURE(startGame());
		ASSERT_NO_FATAL_FAILURE(startBattle());
		shooter = addShooter(BattleSide::ATTACKER, BattleHex(leftHex));
		target = addStack(BattleSide::DEFENDER, creatureByName("core:angel"), BattleHex(rightHex + 4), 100);
		ASSERT_NO_FATAL_FAILURE(beginCombat());
		activate(shooter);
		environment = std::make_shared<FocusCompatibilityEnvironment>(gameState());
		live = std::make_shared<CPlayerBattleCallback>(battle(), PlayerColor(0));
	}

	void expectPremium(const CBattleInfoCallback & view, int expected)
	{
		const auto * own = view.battleGetUnitByID(shooter->unitId());
		const auto * enemy = view.battleGetUnitByID(target->unitId());
		EXPECT_EQ(view.battleTargetedRangedCommandPercent(own, enemy, true), expected);
		EXPECT_EQ(view.battleTargetedRangedCommandPercent(own, enemy, true, true), 0);
		EXPECT_EQ(view.battleTargetedRangedCommandPercent(own, enemy, false), 0);
	}
};

TEST_F(FocusFireCompatibilityTest, UnsupportedSavedRulesNeverActivateAnInjectedMark)
{
	unsupported = true;
	ASSERT_NO_FATAL_FAILURE(prepare());
	FocusFireState mark;
	mark.issuedRound = battle()->battleGetRound();
	mark.targetUnitId = target->unitId();
	mark.recipientUnitIds = {shooter->unitId()};
	mark.rangedDamagePercent = 30;
	auto & side = battle()->getSide(BattleSide::ATTACKER);
	side.focusFire = mark;
	side.activeOrder = HeroCommand::FOCUS_FIRE;
	side.heroCommandUsed = true;
	EXPECT_FALSE(live->battleIsFocusFireTargetActive(BattleSide::ATTACKER));
	ASSERT_NO_FATAL_FAILURE(expectPremium(*live, 0));
	EXPECT_THROW(battle()->validateFocusFireStates(), std::runtime_error);
}

TEST_F(FocusFireCompatibilityTest, CanonicalMarkStillRequiresItsAcceptedOrder)
{
	canonical = true;
	ASSERT_NO_FATAL_FAILURE(prepare());
	ASSERT_TRUE(submit(focusAction(target->unitId())));
	const auto mark = live->battleGetFocusFireState(BattleSide::ATTACKER);
	ASSERT_TRUE(mark);
	ASSERT_FALSE(battle()->getHeroOrderStates(BattleSide::ATTACKER).empty());
	ASSERT_NO_FATAL_FAILURE(expectPremium(*live, mark->rangedDamagePercent));
	EXPECT_NO_THROW(battle()->validateFocusFireStates());
}

TEST_F(FocusFireCompatibilityTest, AcceptedLegacyChargeKeepsItsMarkerWithoutInventingCanonicalOrders)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	ASSERT_TRUE(submit(BattleAction::makeHeroCommand(BattleSide::ATTACKER, HeroCommand::CHARGE)));
	EXPECT_EQ(battle()->getActiveOrder(BattleSide::ATTACKER), HeroCommand::CHARGE);
	EXPECT_TRUE(battle()->getHeroCommandUsed(BattleSide::ATTACKER));
	EXPECT_TRUE(battle()->getHeroOrderStates(BattleSide::ATTACKER).empty());
	EXPECT_FALSE(battle()->battleGetFocusFireState(BattleSide::ATTACKER));
	EXPECT_NO_THROW(battle()->validateFocusFireStates());
}

TEST_F(FocusFireCompatibilityTest, AcceptedLegacyHoldTheLineKeepsItsMarkerWithoutInventingCanonicalOrders)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	ASSERT_TRUE(submit(BattleAction::makeHeroCommand(BattleSide::ATTACKER, HeroCommand::HOLD_THE_LINE)));
	EXPECT_EQ(battle()->getActiveOrder(BattleSide::ATTACKER), HeroCommand::HOLD_THE_LINE);
	EXPECT_TRUE(battle()->getHeroCommandUsed(BattleSide::ATTACKER));
	EXPECT_TRUE(battle()->getHeroOrderStates(BattleSide::ATTACKER).empty());
	EXPECT_FALSE(battle()->battleGetFocusFireState(BattleSide::ATTACKER));
	EXPECT_NO_THROW(battle()->validateFocusFireStates());
}
