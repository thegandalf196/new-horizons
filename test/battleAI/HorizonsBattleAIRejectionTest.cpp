/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "../StdInc.h"
#include "../server/battles/HeroCommandFixture.h"
#include "../PerkStateFixture.h"
#include "../hero/NewHorizonsHeroRulesFixture.h"
#include "../../lib/callback/AIFactory.h"
#include "../../lib/callback/CBattleCallback.h"
#include "../../lib/callback/CBattleGameInterface.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/BattleInfo.h"

namespace
{
// Records what the controller submits, in order, without sending it anywhere.
class RejectionCapture final : public CBattleCallback
{
public:
	RejectionCapture() : CBattleCallback(PlayerColor(0), nullptr) {}
	std::vector<BattleAction> sent;
	void battleMakeUnitAction(const BattleID &, const BattleAction & action) override { sent.push_back(action); }
	void battleMakeSpellAction(const BattleID &, const BattleAction & action) override { sent.push_back(action); }
	void battleMakeTacticAction(const BattleID &, const BattleAction & action) override { sent.push_back(action); }
};

class HorizonsBattleAIRejection : public HeroCommandFixture
{
protected:
	std::shared_ptr<RejectionCapture> callback;
	std::shared_ptr<CBattleGameInterface> controller;

	void mapLoaded(CMap * map) override
	{
		HeroCommandFixture::mapLoaded(map);
		if(!useCommands)
			captureLegacyPerkOfferPolicy(*map);
	}

	void connect()
	{
		callback = std::make_shared<RejectionCapture>();
		callback->onBattleStarted(battle());
		controller = AIFactory::createBattleAI("HorizonsBattleAI");
		ASSERT_TRUE(controller);
		controller->initBattleInterface(nullptr, callback);
	}

	/// The prompt the server sends: the reason first, then the request for input.
	void prompt(const CStack * unit, BattleUnitTurnReason reason)
	{
		controller->battleActiveStackReasonChanged(BattleID(0), unit->unitId(), reason);
		controller->activeStack(BattleID(0), unit);
	}

	bool submitLast()
	{
		return gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), callback->sent.back());
	}
};

TEST_F(HorizonsBattleAIRejection, aReturnedPromptGetsDefendThenNoActionAndNeverTheRefusedActionAgain)
{
	useCommands = false;
	startGame();
	startBattle();
	auto * archers = addStack(BattleSide::ATTACKER, CreatureID::ARCHER, BattleHex(leftHex - 3), 10);
	addStack(BattleSide::DEFENDER, CreatureID::ARCHER, BattleHex(rightHex + 2), 30);
	beginCombat();
	connect();
	BattleSetActiveStack activation;
	activation.battleID = BattleID(0);
	activation.stack = archers->unitId();
	activation.reason = BattleUnitTurnReason::TURN_QUEUE;
	gameHandler->sendAndApply(activation);

	prompt(archers, BattleUnitTurnReason::TURN_QUEUE);
	ASSERT_EQ(callback->sent.size(), 1u);
	ASSERT_EQ(callback->sent.back().actionType, EActionType::SHOOT);
	// The server refuses the shot and returns the prompt.
	prompt(archers, BattleUnitTurnReason::ACTION_REJECTED);
	ASSERT_EQ(callback->sent.size(), 2u);
	EXPECT_EQ(callback->sent.back().actionType, EActionType::DEFEND);
	EXPECT_EQ(callback->sent.back().stackNumber, static_cast<int32_t>(archers->unitId()));
	prompt(archers, BattleUnitTurnReason::ACTION_REJECTED);
	ASSERT_EQ(callback->sent.size(), 3u);
	EXPECT_EQ(callback->sent.back().actionType, EActionType::NO_ACTION);
	// Nothing ordinary is left: leave the battle or stop, but never repeat a request without end.
	for(int round = 0; round < 6; ++round)
		prompt(archers, BattleUnitTurnReason::ACTION_REJECTED);
	EXPECT_LE(callback->sent.size(), 5u);
	for(size_t index = 3; index < callback->sent.size(); ++index)
		EXPECT_EQ(callback->sent[index].actionType, EActionType::RETREAT);

	// An ordinary prompt starts afresh, and the server accepts the fallback of a returned one.
	const auto before = callback->sent.size();
	prompt(archers, BattleUnitTurnReason::TURN_QUEUE);
	ASSERT_EQ(callback->sent.size(), before + 1);
	EXPECT_EQ(callback->sent.back().actionType, EActionType::SHOOT);
	prompt(archers, BattleUnitTurnReason::ACTION_REJECTED);
	ASSERT_EQ(callback->sent.back().actionType, EActionType::DEFEND);
	EXPECT_TRUE(submitLast());
}

TEST_F(HorizonsBattleAIRejection, aRefusedHeroActionLeavesTheCreatureItsOwnAction)
{
	startGame();
	startBattle();
	const CreatureID swordsman(CreatureID::decode("core:swordsman"));
	const auto * active = addStack(BattleSide::ATTACKER, swordsman, BattleHex(leftHex - 2), 50);
	addStack(BattleSide::DEFENDER, swordsman, BattleHex(rightHex), 45);
	beginCombat();
	connect();
	BattleSetActiveStack activation;
	activation.battleID = BattleID(0);
	activation.stack = active->unitId();
	activation.reason = BattleUnitTurnReason::TURN_QUEUE;
	gameHandler->sendAndApply(activation);
	prompt(active, BattleUnitTurnReason::TURN_QUEUE);
	ASSERT_EQ(callback->sent.size(), 1u);
	ASSERT_EQ(callback->sent.back().actionType, EActionType::HERO_COMMAND);
	// The hero is not asked again, and the stack does what it would do without one.
	prompt(active, BattleUnitTurnReason::ACTION_REJECTED);
	ASSERT_EQ(callback->sent.size(), 2u);
	EXPECT_EQ(callback->sent.back().actionType, EActionType::WALK_AND_ATTACK);
	EXPECT_EQ(callback->sent.back().stackNumber, static_cast<int32_t>(active->unitId()));
	// That one refused as well: Defend, no action, and then an end.
	prompt(active, BattleUnitTurnReason::ACTION_REJECTED);
	ASSERT_EQ(callback->sent.size(), 3u);
	EXPECT_EQ(callback->sent.back().actionType, EActionType::DEFEND);
	prompt(active, BattleUnitTurnReason::ACTION_REJECTED);
	ASSERT_EQ(callback->sent.size(), 4u);
	EXPECT_EQ(callback->sent.back().actionType, EActionType::NO_ACTION);
	for(int round = 0; round < 6; ++round)
		prompt(active, BattleUnitTurnReason::ACTION_REJECTED);
	EXPECT_LE(callback->sent.size(), 6u);

	EXPECT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), callback->sent[1]));
}

TEST_F(HorizonsBattleAIRejection, aRefusedRelocationStillEndsTheTacticsPhase)
{
	useCommands = false;
	startGame();
	startBattle();
	addStack(BattleSide::DEFENDER, CreatureID(CreatureID::decode("core:pikeman")), BattleHex(rightHex + 4), 30);
	battle()->tacticDistance = 5;
	battle()->tacticsSide = BattleSide::ATTACKER;
	connect();
	controller->yourTacticPhase(BattleID(0), 5);
	ASSERT_EQ(callback->sent.size(), 1u);
	ASSERT_EQ(callback->sent.back().actionType, EActionType::WALK) << "the scenario must make the controller relocate a stack";
	// The server refuses the relocation: no action finishes and no prompt follows.
	controller->battleRequestRejected();
	ASSERT_EQ(callback->sent.size(), 2u);
	EXPECT_EQ(callback->sent.back().actionType, EActionType::END_TACTIC_PHASE);
	EXPECT_TRUE(submitLast());
	EXPECT_EQ(battle()->tacticDistance, 0);
	// A later refusal has no deployment to close.
	controller->battleRequestRejected();
	EXPECT_EQ(callback->sent.size(), 2u);
}
}
