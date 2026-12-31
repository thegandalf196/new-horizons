/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "../StdInc.h"
#include "../server/battles/HeroCommandFixture.h"
#include "../hero/NewHorizonsHeroRulesFixture.h"
#include "../../AI/HorizonsBattleAI/OrderForecast.h"
#include "../../AI/HorizonsBattleAI/RoundOutlook.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/BattleInfo.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/callback/AIFactory.h"
#include "../../lib/callback/CBattleCallback.h"
#include "../../lib/callback/CBattleGameInterface.h"

namespace
{
class PlanCapture final : public CBattleCallback
{
public:
	PlanCapture() : CBattleCallback(PlayerColor(0), nullptr) {}
	std::vector<BattleAction> sent;
	void battleMakeUnitAction(const BattleID &, const BattleAction & action) override { sent.push_back(action); }
	void battleMakeSpellAction(const BattleID &, const BattleAction & action) override { sent.push_back(action); }
	void battleMakeTacticAction(const BattleID &, const BattleAction & action) override { sent.push_back(action); }
};
}

class HorizonsBattleAIPlan : public HeroCommandFixture
{
protected:
	std::shared_ptr<PlanCapture> callback;

	void mapLoaded(CMap * map) override
	{
		HeroCommandFixture::mapLoaded(map);
		if(!useCommands)
			captureLegacyPerkOfferPolicy(*map);
	}

	void watch()
	{
		callback = std::make_shared<PlanCapture>();
		callback->onBattleStarted(battle());
	}

	void activate(const CStack * unit)
	{
		BattleSetActiveStack activation;
		activation.battleID = BattleID(0);
		activation.stack = unit->unitId();
		activation.reason = BattleUnitTurnReason::TURN_QUEUE;
		gameHandler->sendAndApply(activation);
	}

	/// What each Order is worth when the active stack is about to do the given action.
	std::map<HeroCommand, double> worthOfOrders(const CStack * actor, const BattleAction & action)
	{
		watch();
		activate(actor);
		const auto view = callback->getBattle(BattleID(0));
		const horizonsCombat::RoundOutlook outlook(*view, *actor);
		std::map<HeroCommand, double> result;
		for(const auto & [order, value] : horizonsCombat::orderForecasts(*view, *actor, outlook, action))
		{
			const auto [entry, added] = result.try_emplace(order.command, value);
			if(!added)
				entry->second = std::max(entry->second, value);
		}
		return result;
	}
};

TEST_F(HorizonsBattleAIPlan, EngagedLinesHaveUseForEveryMeleeCommand)
{
	startGame();
	attackerSideHero->setPrimarySkill(PrimarySkill::ATTACK, 10, ChangeValueMode::ABSOLUTE); // more than the price of the stance
	startBattle();
	const auto swordsman = creatureByName("core:swordsman");
	auto * infantry = addStack(BattleSide::ATTACKER, swordsman, BattleHex(leftHex), 50);
	const auto * enemy = addStack(BattleSide::DEFENDER, swordsman, BattleHex(rightHex), 45);
	beginCombat();
	const auto worth = worthOfOrders(infantry, BattleAction::makeMeleeAttack(infantry, enemy->getPosition(), infantry->getPosition()));
	EXPECT_GT(worth.at(HeroCommand::FOCUS_FIRE), 0.0);
	EXPECT_GT(worth.at(HeroCommand::STAND_READY), 0.0);
	EXPECT_GT(worth.at(HeroCommand::FEINT), 0.0) << "the attacked stack answers";
	EXPECT_LE(worth.at(HeroCommand::VOLLEY), 0.0) << "nobody shoots";
	EXPECT_LT(worth.at(HeroCommand::SPREAD_OUT), 0.0) << "nobody shoots, and the melee attacks hurt more";
	EXPECT_GT(std::max(worth.at(HeroCommand::PRESS_THE_ATTACK), worth.at(HeroCommand::HOLD_THE_LINE)), worth.at(HeroCommand::SPREAD_OUT));
}

TEST_F(HorizonsBattleAIPlan, StandReadyAwaitsEnemiesThatRunIn)
{
	startGame();
	startBattle();
	auto * infantry = addStack(BattleSide::ATTACKER, creatureByName("core:swordsman"), BattleHex(5, 5), 50);
	addStack(BattleSide::DEFENDER, creatureByName("core:cavalier"), BattleHex(11, 5), 20);
	beginCombat();
	const auto worth = worthOfOrders(infantry, BattleAction::makeDefend(infantry));
	EXPECT_GT(worth.at(HeroCommand::STAND_READY), 0.0);
	EXPECT_EQ(worth.at(HeroCommand::FEINT), 0.0) << "nobody of ours attacks";
	EXPECT_GT(worth.at(HeroCommand::HOLD_THE_LINE), worth.at(HeroCommand::PRESS_THE_ATTACK)) << "ours stands and is attacked";
	infantry->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::NO_RETALIATION, BonusSource::OTHER, 1, BonusSourceID()));
	EXPECT_EQ(worthOfOrders(infantry, BattleAction::makeDefend(infantry)).at(HeroCommand::STAND_READY), 0.0) << "it cannot strike";
}

TEST_F(HorizonsBattleAIPlan, SpreadOutAnswersMassedShooters)
{
	startGame();
	startBattle();
	auto * infantry = addStack(BattleSide::ATTACKER, creatureByName("core:swordsman"), BattleHex(3, 5), 50);
	addStack(BattleSide::DEFENDER, creatureByName("core:marksman"), BattleHex(9, 3), 80);
	addStack(BattleSide::DEFENDER, creatureByName("core:marksman"), BattleHex(9, 7), 80);
	beginCombat();
	const auto worth = worthOfOrders(infantry, BattleAction::makeDefend(infantry));
	EXPECT_GT(worth.at(HeroCommand::SPREAD_OUT), 0.0);
	EXPECT_GT(worth.at(HeroCommand::SPREAD_OUT), worth.at(HeroCommand::PRESS_THE_ATTACK));
}

TEST_F(HorizonsBattleAIPlan, TheWholeLineDeploysAndThePhaseEnds)
{
	useCommands = false;
	startGame();
	startBattle();
	auto * archers = addStack(BattleSide::ATTACKER, CreatureID::ARCHER, BattleHex(5, 2), 60);
	auto * swordsmen = addStack(BattleSide::ATTACKER, creatureByName("core:swordsman"), BattleHex(1, 9), 40);
	const auto * hostile = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(10, 2), 45);
	battle()->tacticDistance = 6;
	battle()->tacticsSide = BattleSide::ATTACKER;
	watch();
	const auto controller = AIFactory::createBattleAI("HorizonsBattleAI");
	controller->initBattleInterface(nullptr, callback);
	controller->yourTacticPhase(BattleID(0), 6);

	std::set<int32_t> moved;
	for(size_t index = 0; index < 20 && index < callback->sent.size(); ++index)
	{
		const auto action = callback->sent[index];
		ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action)) << action.toString();
		if(action.actionType == EActionType::END_TACTIC_PHASE)
			break;
		ASSERT_EQ(action.actionType, EActionType::WALK);
		EXPECT_TRUE(moved.insert(action.stackNumber).second) << "a stack is moved at most once";
		controller->actionFinished(BattleID(0), action);
	}
	EXPECT_EQ(callback->sent.back().actionType, EActionType::END_TACTIC_PHASE);
	EXPECT_EQ(battle()->tacticDistance, 0);
	EXPECT_TRUE(moved.contains(static_cast<int32_t>(archers->unitId())));
	EXPECT_TRUE(moved.contains(static_cast<int32_t>(swordsmen->unitId())));
	const BattleHex enemy(10, 2);
	const int reach = static_cast<int>(hostile->getMovementRange(0)) + 1;
	EXPECT_GT(static_cast<int>(BattleHex::getDistance(archers->getPosition(), enemy)), reach) << "shooters stand out of the first attack";
	EXPECT_GE(BattleHex::getDistance(archers->getPosition(), enemy), BattleHex::getDistance(swordsmen->getPosition(), enemy));
}
