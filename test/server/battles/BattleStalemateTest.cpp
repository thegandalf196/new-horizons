/* BattleStalemateTest.cpp, part of VCMI engine; GPL v2.0 or later. */
#include "StdInc.h"
#include "BattleTestFixture.h"
#include "../../../server/CGameHandler.h"
#include "../../../server/battles/BattleStalemateRule.h"
#include "../../../lib/battle/BattleAction.h"
#include "../../../lib/battle/BattleInfo.h"
#include "../../../lib/battle/BattleStalemate.h"
#include "../../../lib/gameState/CGameState.h"
#include "../../../lib/GameLibrary.h"
#include "../../../lib/networkPacks/PacksForClientBattle.h"
#include "../../../lib/serializer/CMemorySerializer.h"
#include "../../../server/battles/BattleProcessor.h"
#include "../../../server/queries/BattleQueries.h"
#include "../../../server/queries/QueriesProcessor.h"
#include <functional>
#include <optional>
#include <random>

// Owner decision of 30 November 2026: after 30 full rounds in a row in which no stack is destroyed
// and neither side's creature health reaches a new low, the attacker is forced to retreat. Two
// lone stacks with First Aid Tents had fought for 52,277 rounds in an AI-only game.
namespace
{
using namespace battleStalemate;

Observation seen(int64_t attacker, int64_t defender, std::vector<uint32_t> units)
{
	Observation result;
	result.creatureHealth = {attacker, defender};
	result.livingUnits = std::move(units);
	return result;
}
}

TEST(BattleStalemateRulesTest, TentHealingBackIsNotProgressAndReachesTheLimit)
{
	auto window = begin(seen(200, 250, {1, 2, 3, 4}));
	for(int round = 1; round <= ROUND_LIMIT; ++round)
	{
		// Each side takes a hit and its Tent heals it back before the round ends.
		window = afterRound(window, seen(200, 250, {1, 2, 3, 4}));
		EXPECT_EQ(window.stalledRounds, round);
		EXPECT_EQ(warns(window), round >= WARNING_FROM && round < ROUND_LIMIT) << round;
		EXPECT_EQ(expired(window), round == ROUND_LIMIT) << round;
	}
	EXPECT_EQ(roundsLeft(window), 0);
	// Healing above the window's low is not progress either.
	auto healed = afterRound(begin(seen(180, 250, {1, 2})), seen(200, 250, {1, 2}));
	EXPECT_EQ(healed.stalledRounds, 1);
	EXPECT_EQ(healed.lowestHealth, (std::array<int64_t, 2>{180, 250}));
}

TEST(BattleStalemateRulesTest, AnyDeathOrNewHealthLowResetsTheWindow)
{
	auto window = begin(seen(200, 250, {1, 2, 3, 4}));
	for(int round = 0; round < 20; ++round)
		window = afterRound(window, seen(200, 250, {1, 2, 3, 4}));
	ASSERT_EQ(window.stalledRounds, 20);

	const auto death = afterRound(window, seen(200, 250, {1, 2, 4}));
	EXPECT_EQ(death.stalledRounds, 0);
	EXPECT_EQ(death.livingUnits, (std::vector<uint32_t>{1, 2, 4}));

	// A new low of 1% of the side's lowest health (2 of 200) is progress. The next window keeps
	// the other side's low instead of starting from its current, healed health.
	const auto lowerAttacker = afterRound(window, seen(198, 260, {1, 2, 3, 4}));
	EXPECT_EQ(lowerAttacker.stalledRounds, 0);
	EXPECT_EQ(lowerAttacker.lowestHealth, (std::array<int64_t, 2>{198, 250}));
	EXPECT_EQ(afterRound(lowerAttacker, seen(200, 259, {1, 2, 3, 4})).stalledRounds, 1);
	const auto lowerDefender = afterRound(window, seen(200, 247, {1, 2, 3, 4}));
	EXPECT_EQ(lowerDefender.stalledRounds, 0);

	// A summoned stack joins without counting as progress; it can then be destroyed for progress.
	const auto summoned = afterRound(window, seen(260, 250, {1, 2, 3, 4, 9}));
	EXPECT_EQ(summoned.stalledRounds, 21);
	EXPECT_EQ(afterRound(summoned, seen(200, 250, {1, 2, 3, 4})).stalledRounds, 0);
}

TEST(BattleStalemateRulesTest, DipsUnderOnePercentAreNotProgressButASlowDeclineAddsUp)
{
	auto window = begin(seen(200, 1000, {1, 2}));
	window = afterRound(window, seen(199, 995, {1, 2}));
	window = afterRound(window, seen(199, 991, {1, 2}));
	EXPECT_EQ(window.stalledRounds, 2);
	EXPECT_EQ(window.lowestHealth, (std::array<int64_t, 2>{200, 1000}));
	// 990 is 1% below the defender's low of 1000.
	window = afterRound(window, seen(199, 990, {1, 2}));
	EXPECT_EQ(window.stalledRounds, 0);
	EXPECT_EQ(window.lowestHealth, (std::array<int64_t, 2>{199, 990}));
	// A side without creatures (only war machines left) can make no health progress.
	EXPECT_EQ(afterRound(begin(seen(0, 0, {7})), seen(0, 0, {7})).stalledRounds, 1);
}

TEST(BattleStalemateRulesTest, RandomDamageAndHealingRollsCannotRestartTheCountForever)
{
	// One Chaos Hydra and one Arch Devil whose Tents each heal 50 a round: the Hydra takes 42-56
	// and the Arch Devil 34-62, so both wander just under full health and nothing ever dies.
	// Lows that reset to the healed health made such battles run for hundreds of rounds.
	std::mt19937 rolls(20261201);
	const std::array<int64_t, 2> full{250, 200};
	auto health = full;
	auto window = begin(seen(health[0], health[1], {1, 2, 3, 4}));
	int round = 0;
	while(!expired(window) && round < 1000)
	{
		++round;
		health[0] = std::min(full[0], health[0] - (42 + static_cast<int64_t>(rolls() % 15)) + 50);
		health[1] = std::min(full[1], health[1] - (34 + static_cast<int64_t>(rolls() % 29)) + 50);
		window = afterRound(window, seen(health[0], health[1], {1, 2, 3, 4}));
	}
	EXPECT_TRUE(expired(window));
	EXPECT_GE(round, ROUND_LIMIT);
	EXPECT_LE(round, 200);
}

TEST(BattleStalemateRulesTest, AWindowFromAnOlderSaveStartsAtTheNextBoundary)
{
	const State legacy;
	const auto started = afterRound(legacy, seen(10, 20, {1}));
	EXPECT_TRUE(started.started);
	EXPECT_EQ(started.stalledRounds, 0);
	EXPECT_THROW((State{false, 3, {0, 0}, {}}).validate(), std::runtime_error);
	EXPECT_THROW((State{true, 2, {5, 5}, {3, 1}}).validate(), std::runtime_error);
}

class BattleStalemateTest : public BattleTestFixture
{
protected:
	void stalledDuel(int defenderHex = rightHex + 4)
	{
		startGame();
		startBattle();
		ASSERT_NE(addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(leftHex), 10), nullptr);
		ASSERT_NE(addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(defenderHex), 10), nullptr);
		beginCombat();
		ASSERT_TRUE(battle()->getStalemateState().started);
	}
	/// Every unit defends: nothing is damaged or destroyed, so each round stalls.
	void stalledRounds(int rounds)
	{
		for(int round = 0; round < rounds; ++round)
			ASSERT_NO_FATAL_FAILURE(endRound());
	}
	/// Plays out the current round: a unit for which `target` names a hex attacks it, the rest defend.
	void endRoundWith(const std::function<std::optional<BattleHex>(const battle::Unit *)> & target)
	{
		const int32_t startingRound = battle()->getRound();
		while(battle()->getRound() == startingRound)
		{
			const auto * active = battle()->battleActiveUnit();
			ASSERT_NE(active, nullptr);
			BattleAction action = BattleAction::makeDefend(active);
			if(const auto hex = target(active))
				action = BattleAction::makeMeleeAttack(active, *hex, active->getPosition());
			ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), battle()->sideToPlayer(active->unitSide()), action));
		}
	}
	/// A manually controlled Tent treats the first wounded creature it may heal.
	std::optional<BattleAction> tentPatient(const battle::Unit * tent) const
	{
		if(!tent->isFirstAidTent())
			return std::nullopt;
		for(const auto * patient : battle()->battleGetUnitsIf([&](const battle::Unit * unit)
			{ return battle()->battleCanHealWithFirstAidTent(tent, unit); }))
		{
			BattleAction heal;
			heal.actionType = EActionType::STACK_HEAL;
			heal.side = tent->unitSide();
			heal.stackNumber = tent->unitId();
			heal.aimToUnit(patient);
			return heal;
		}
		return std::nullopt;
	}
	std::vector<std::string> warnings() const
	{
		std::vector<std::string> result;
		for(const auto & line : server.battleLogLines)
			if(line.find("the attacker withdraws") != std::string::npos)
				result.push_back(line);
		return result;
	}
};

TEST_F(BattleStalemateTest, TheAuthorityCountsStalledRoundsAndWarnsBothSidesFromRound25)
{
	ASSERT_NO_FATAL_FAILURE(stalledDuel());
	ASSERT_NO_FATAL_FAILURE(stalledRounds(24));
	EXPECT_EQ(battle()->getStalemateState().stalledRounds, 24);
	EXPECT_TRUE(warnings().empty());
	ASSERT_NO_FATAL_FAILURE(stalledRounds(5));
	EXPECT_EQ(battle()->getStalemateState().stalledRounds, 29);
	const auto lines = warnings();
	ASSERT_EQ(lines.size(), 5u);
	EXPECT_NE(lines.front().find("25 rounds"), std::string::npos) << lines.front();
	EXPECT_NE(lines.front().find("After 5 more"), std::string::npos) << lines.front();
	EXPECT_NE(lines.back().find("After 1 more"), std::string::npos) << lines.back();
	// The 30th stalled round ends the battle with the attacker withdrawing.
	EXPECT_EQ(battleStalemateRule::afterFullRound(*gameHandler, *battle()), EBattleResult::ESCAPE);
	EXPECT_EQ(battle()->getStalemateState().stalledRounds, 30);
}

TEST_F(BattleStalemateTest, SaveAndLoadKeepTheStalledCount)
{
	ASSERT_NO_FATAL_FAILURE(stalledDuel());
	ASSERT_NO_FATAL_FAILURE(stalledRounds(12));
	const auto expected = battle()->getStalemateState();
	ASSERT_EQ(expected.stalledRounds, 12);
	const auto restored = CMemorySerializer::deepCopy(*battle(), gameState().get());
	EXPECT_EQ(restored->getStalemateState(), expected);

	// The replicated window travels whole, and a forged window is refused on arrival.
	BattleStalemateStateChanged sent;
	sent.battleID = BattleID(0);
	sent.state = expected;
	CMemorySerializer wire;
	wire.oser & sent;
	BattleStalemateStateChanged received;
	wire.iser & received;
	EXPECT_EQ(received.state, expected);
	sent.state.stalledRounds = battleStalemate::ROUND_LIMIT + 1;
	CMemorySerializer forged;
	forged.oser & sent;
	EXPECT_THROW(forged.iser & received, std::runtime_error);
}

TEST_F(BattleStalemateTest, ProgressInTheFlowResetsTheCount)
{
	ASSERT_NO_FATAL_FAILURE(stalledDuel(rightHex));
	ASSERT_NO_FATAL_FAILURE(stalledRounds(20));
	const auto before = battle()->getStalemateState();
	ASSERT_EQ(before.stalledRounds, 20);
	// The two Pikemen stand side by side; whichever acts first wounds the other, a new low
	// well over 1% of that side's creature health.
	const auto * pikemen = battle()->battleActiveUnit();
	ASSERT_NE(pikemen, nullptr);
	const auto * target = battle()->battleGetUnitByPos(BattleHex(pikemen->unitSide() == BattleSide::ATTACKER ? rightHex : leftHex));
	ASSERT_NE(target, nullptr);
	ASSERT_NE(target->unitSide(), pikemen->unitSide());
	const auto healthBefore = target->getAvailableHealth();
	ASSERT_NO_FATAL_FAILURE(endRoundWith([&](const battle::Unit * active)
		{
			return active->unitId() == pikemen->unitId()
				? std::optional<BattleHex>(target->getPosition()) : std::nullopt;
		}));
	ASSERT_LT(target->getAvailableHealth(), healthBefore);
	const auto side = static_cast<size_t>(target->unitSide());
	EXPECT_EQ(battle()->getStalemateState().stalledRounds, 0);
	EXPECT_EQ(battle()->getStalemateState().lowestHealth[side], before.lowestHealth[side] - (healthBefore - target->getAvailableHealth()));
	ASSERT_NO_FATAL_FAILURE(stalledRounds(3));
	EXPECT_EQ(battle()->getStalemateState().stalledRounds, 3);
}

TEST_F(BattleStalemateTest, TentsThatOutHealEveryBlowEndInTheAttackersRetreat)
{
	// The AI-only game that ran for 52,277 rounds: a lone Chaos Hydra against a lone Arch Devil,
	// each side with a First Aid Tent, trading blows that the Tents heal back every round.
	startGame();
	startBattle();
	const auto * hydra = addStack(BattleSide::ATTACKER, creatureByName("core:chaosHydra"), BattleHex(leftHex), 1);
	const auto * devil = addStack(BattleSide::DEFENDER, creatureByName("core:archDevil"), BattleHex(rightHex), 1);
	ASSERT_NE(hydra, nullptr);
	ASSERT_NE(devil, nullptr);
	ASSERT_NE(addStack(BattleSide::ATTACKER, CreatureID(CreatureID::FIRST_AID_TENT), BattleHex(leftHex - 3 * GameConstants::BFIELD_WIDTH), 1), nullptr);
	ASSERT_NE(addStack(BattleSide::DEFENDER, CreatureID(CreatureID::FIRST_AID_TENT), BattleHex(rightHex + 3 * GameConstants::BFIELD_WIDTH), 1), nullptr);
	beginCombat();
	auto query = std::make_shared<CBattleQuery>(gameHandler.get(), battle());
	gameHandler->queries->addQuery(query);

	const auto hydraID = hydra->unitId();
	const auto devilID = devil->unitId();
	const auto hydraHex = hydra->getPosition();
	const auto devilHex = devil->getPosition();
	int32_t lastRound = 0;
	const int64_t hydraFull = hydra->getAvailableHealth();
	const int64_t devilFull = devil->getAvailableHealth();
	int64_t lowestHydra = hydraFull;
	int64_t lowestDevil = devilFull;
	while(!query->result && battle()->getRound() < 400)
	{
		const auto * active = battle()->battleActiveUnit();
		ASSERT_NE(active, nullptr);
		lastRound = battle()->getRound();
		BattleAction action = BattleAction::makeDefend(active);
		if(active->unitId() == hydraID)
			action = BattleAction::makeMeleeAttack(active, devilHex, hydraHex);
		else if(active->unitId() == devilID)
			action = BattleAction::makeMeleeAttack(active, hydraHex, devilHex);
		else if(const auto patient = tentPatient(active))
			action = *patient;
		ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), battle()->sideToPlayer(active->unitSide()), action));
		if(query->result)
			break;
		lowestHydra = std::min(lowestHydra, battle()->battleGetUnitByID(hydraID)->getAvailableHealth());
		lowestDevil = std::min(lowestDevil, battle()->battleGetUnitByID(devilID)->getAvailableHealth());
	}
	ASSERT_TRUE(query->result) << "round " << lastRound;
	EXPECT_EQ(query->result->result, EBattleResult::ESCAPE);
	EXPECT_EQ(query->result->winner, BattleSide::DEFENDER);
	// Both stacks were wounded and both survived; the battle ended on the round limit.
	EXPECT_LT(lowestHydra, hydraFull);
	EXPECT_LT(lowestDevil, devilFull);
	EXPECT_GE(lastRound, battleStalemate::ROUND_LIMIT);
	EXPECT_LT(lastRound, 200);
	EXPECT_GE(warnings().size(), 5u);
	EXPECT_NE(server.battleLogLines.back().find("The attacker withdraws."), std::string::npos) << server.battleLogLines.back();
	for(const auto player : {PlayerColor(0), PlayerColor(1)})
		if(auto dialog = gameHandler->queries->topQuery(player); dialog && dialog->getType() == QueryType::BattleDialog)
			EXPECT_TRUE(gameHandler->queryReply(dialog->queryID, 0, player));
}
