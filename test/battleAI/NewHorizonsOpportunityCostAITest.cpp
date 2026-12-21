/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
// How the combat AI treats attacks of opportunity: it prices the strikes on the way to every
// hex it considers, attacks from a hex whose way provokes nothing when the attack is otherwise
// the same, and still walks past a threat when the exchange is worth it.
#include "StdInc.h"
#include "../server/battles/HeroCommandFixture.h"
#include "../../AI/HorizonsBattleAI/OpportunityTolls.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/BattleAttackInfo.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/battle/NewHorizonsOpportunityAttack.h"
#include "../../lib/battle/ReachabilityInfo.h"
#include "../../lib/bonuses/Bonus.h"
#include "../../lib/callback/AIFactory.h"
#include "../../lib/callback/CBattleCallback.h"
#include "../../lib/callback/CBattleGameInterface.h"
#include "../../lib/networkPacks/PacksForClientBattle.h"
#include "../../server/battles/BattleProcessor.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <memory>
#include <numeric>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace
{
class TollCapture final : public CBattleCallback
{
public:
	TollCapture() : CBattleCallback(PlayerColor(0), nullptr) {}
	std::optional<BattleAction> sent;
	void battleMakeUnitAction(const BattleID &, const BattleAction & action) override { sent = action; }
	void battleMakeSpellAction(const BattleID &, const BattleAction & action) override { sent = action; }
};

class NewHorizonsOpportunityCostAITest : public HeroCommandFixture
{
protected:
	std::shared_ptr<TollCapture> callback;
	std::shared_ptr<CBattleGameInterface> controller;

	void mapLoaded(CMap * map) override
	{
		HeroCommandFixture::mapLoaded(map);
		if(!useCommands)
			captureLegacyPerkOfferPolicy(*map);
	}

	void arena()
	{
		useCommands = false;
		startGame();
		startBattle();
		clearStacks();
		beginCombat();
		callback = std::make_shared<TollCapture>();
		callback->onBattleStarted(battle());
		controller = AIFactory::createBattleAI("HorizonsBattleAI");
		ASSERT_TRUE(controller);
		controller->initBattleInterface(nullptr, callback);
	}

	void clearStacks()
	{
		BattleUnitsChanged pack;
		pack.battleID = BattleID(0);
		for(const auto * unit : battle()->battleGetAllUnits(false))
			pack.changedStacks.emplace_back(unit->unitId(), UnitChanges::EOperation::REMOVE);
		if(!pack.changedStacks.empty())
			gameHandler->sendAndApply(pack);
	}

	CStack * place(BattleSide side, const char * key, BattleHex hex, int count)
	{
		auto * stack = addStack(side, creatureByName(key), hex, count);
		if(!stack)
			return nullptr;
		stack->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::NO_MORALE, BonusSource::OTHER, 0, BonusSourceID()));
		stack->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::NO_LUCK, BonusSource::OTHER, 0, BonusSourceID()));
		return stack;
	}

	/// The unit's own choice once it may no longer Wait, and how long the choice took.
	std::optional<BattleAction> decide(CStack * unit, std::chrono::nanoseconds * spent = nullptr)
	{
		unit->waitedThisTurn = true;
		BattleSetActiveStack activation;
		activation.battleID = BattleID(0);
		activation.stack = unit->unitId();
		activation.reason = BattleUnitTurnReason::TURN_QUEUE;
		gameHandler->sendAndApply(activation);
		callback->sent.reset();
		const auto before = std::chrono::steady_clock::now();
		controller->activeStack(BattleID(0), unit);
		if(spent)
			*spent = std::chrono::steady_clock::now() - before;
		return callback->sent;
	}

	bool submit(const BattleAction & action)
	{
		return gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action);
	}

	/// The strikes the server resolves on a walker's way to the hex: its own walk over the rule.
	int strikesOnTheWay(const CStack & mover, BattleHex destination)
	{
		const auto start = mover.getPosition();
		if(destination == start)
			return 0;
		const auto reach = battle()->getReachability(&mover);
		if(reach.params.flying)
			return static_cast<int>(newHorizonsOpportunityAttack::provokersOnLeave(*battle(), mover, start, destination, {}, false).size());
		std::vector<BattleHex> steps;
		for(BattleHex hex = destination; hex.isAvailable() && hex != start; hex = reach.predecessors[hex.toInt()])
			steps.push_back(hex);
		std::reverse(steps.begin(), steps.end());
		BattleHexArray tiles;
		for(const auto hex : steps)
			tiles.insert(hex);
		const bool crosses = newHorizonsOpportunityAttack::pathCrossesOccupiedHex(*battle(), mover, tiles);
		std::set<uint32_t> struck;
		BattleHex cursor = start;
		for(const auto hex : steps)
		{
			for(const auto * provoker : newHorizonsOpportunityAttack::provokersOnLeave(*battle(), mover, cursor, hex, struck, crosses))
				struck.insert(provoker->unitId());
			cursor = hex;
		}
		return static_cast<int>(struck.size());
	}

	int strikesUsed(BattleSide side)
	{
		int used = 0;
		for(const auto * unit : battle()->battleAliveUnits(side))
			used += battle()->battleGetStackByID(unit->unitId())->opportunityAttacksUsed;
		return used;
	}

	horizonsCombat::OpportunityTolls tolls(const CStack & mover, const ReachabilityInfo & reach)
	{
		return horizonsCombat::OpportunityTolls(*callback->getBattle(BattleID(0)), mover, reach);
	}
};

struct Dice
{
	uint32_t state;
	int roll(int low, int high)
	{
		state = state * 1664525u + 1013904223u;
		return low + static_cast<int>((state >> 8) % static_cast<uint32_t>(high - low + 1));
	}
};
}

TEST_F(NewHorizonsOpportunityCostAITest, TheWayToAHexCostsTheStrikesTheServerResolvesOnIt)
{
	ASSERT_NO_FATAL_FAILURE(arena());
	auto * swords = place(BattleSide::ATTACKER, "core:swordsman", BattleHex(4, 5), 40);
	auto * pikes = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(7, 5), 60);
	ASSERT_TRUE(swords && pikes);
	const auto reach = battle()->getReachability(swords);
	auto priced = tolls(*swords, reach);

	// The hex in front of the Pikemen is entered and never left: nothing strikes.
	const BattleHex front(6, 5);
	ASSERT_EQ(strikesOnTheWay(*swords, front), 0);
	EXPECT_EQ(priced.to(front).value, 0);
	EXPECT_EQ(priced.to(front).arriving, 1);

	// Some reachable hex beside them is entered through another hex beside them.
	BattleHex around = BattleHex::INVALID;
	for(const auto hex : battle()->battleGetAvailableHexes(reach, swords, false))
		if(battle()->isMeleeAttackPossible(swords, pikes, hex) && strikesOnTheWay(*swords, hex) > 0)
			around = hex;
	ASSERT_TRUE(around.isAvailable()) << "no hex beside the Pikemen is reached past them";
	const auto toll = priced.to(around);
	EXPECT_GT(toll.value, 0);
	EXPECT_LT(toll.arriving, 1);
	EXPECT_GT(toll.arriving, 0);

	// The server agrees: that walk draws one strike, and it takes what the forecast brackets.
	BattleAttackInfo strike(pikes, swords, 0, false);
	strike.preemptiveDamagePercent = 100;
	const auto expected = battle()->battleEstimateDamage(strike).damage;
	const auto health = swords->getAvailableHealth();
	battle()->activeStack = swords->unitId();
	ASSERT_TRUE(submit(BattleAction::makeMove(swords, around)));
	EXPECT_EQ(pikes->opportunityAttacksUsed, 1);
	const auto lost = health - swords->getAvailableHealth();
	EXPECT_GE(lost, expected.min);
	EXPECT_LE(lost, expected.max);
	EXPECT_NEAR(toll.arriving, 1.0 - double(std::midpoint(expected.min, expected.max)) / health, 1e-9);
}

TEST_F(NewHorizonsOpportunityCostAITest, ExemptMoversAndSpentThreatsCostNothing)
{
	ASSERT_NO_FATAL_FAILURE(arena());
	auto * pikes = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(7, 5), 60);
	auto * swords = place(BattleSide::ATTACKER, "core:swordsman", BattleHex(6, 5), 40);
	auto * wraiths = place(BattleSide::ATTACKER, "core:wraith", BattleHex(6, 6), 40);
	auto * griffins = place(BattleSide::ATTACKER, "core:griffin", BattleHex(3, 2), 20);
	ASSERT_TRUE(pikes && swords && wraiths && griffins);
	const BattleHex away(3, 5);

	// Stepping away from an enemy in contact is struck; a creature that ignores such strikes is not.
	const auto swordReach = battle()->getReachability(swords);
	EXPECT_GT(tolls(*swords, swordReach).to(away).value, 0);
	const auto wraithReach = battle()->getReachability(wraiths);
	ASSERT_TRUE(newHorizonsOpportunityAttack::moverExempt(*battle(), *wraiths, false));
	EXPECT_EQ(tolls(*wraiths, wraithReach).to(away).value, 0);

	// A flyer that takes off out of contact is struck nowhere on its flight, even landing in contact.
	const auto flight = battle()->getReachability(griffins);
	ASSERT_TRUE(flight.params.flying);
	auto flying = tolls(*griffins, flight);
	for(const auto hex : battle()->battleGetAvailableHexes(flight, griffins, false))
		EXPECT_EQ(flying.to(hex).value, 0) << hex.toInt();

	// A threat that has used its strike this round threatens no more.
	pikes->opportunityAttacksUsed = newHorizonsOpportunityAttack::maxPerRound(*pikes);
	EXPECT_EQ(tolls(*swords, swordReach).to(away).value, 0);
	// Staying costs nothing either way.
	EXPECT_EQ(tolls(*swords, swordReach).to(swords->getPosition()).value, 0);
}

TEST_F(NewHorizonsOpportunityCostAITest, AttacksFromAHexReachedWithoutProvoking)
{
	ASSERT_NO_FATAL_FAILURE(arena());
	// Found by the survey below: the earlier choice walked past the Ogres to strike them from the far side.
	auto * cavalry = place(BattleSide::ATTACKER, "core:cavalier", BattleHex(4, 7), 12);
	auto * ogres = place(BattleSide::DEFENDER, "core:ogre", BattleHex(8, 6), 30);
	ASSERT_TRUE(cavalry && ogres);
	const auto chosen = decide(cavalry);
	ASSERT_TRUE(chosen);
	ASSERT_EQ(chosen->actionType, EActionType::WALK_AND_ATTACK);
	EXPECT_EQ(strikesOnTheWay(*cavalry, chosen->target.front().hexValue), 0);
	const auto health = cavalry->getAvailableHealth();
	ASSERT_TRUE(submit(*chosen));
	EXPECT_EQ(ogres->opportunityAttacksUsed, 0) << "the walk drew an attack of opportunity";
	EXPECT_LT(ogres->getAvailableHealth(), ogres->getMaxHealth() * 30);
	(void)health;
}

TEST_F(NewHorizonsOpportunityCostAITest, StillWalksPastAWeakThreatForAStrongBlow)
{
	ASSERT_NO_FATAL_FAILURE(arena());
	// One Peasant stands in contact; the Archers behind it are worth far more than its strike costs.
	auto * swords = place(BattleSide::ATTACKER, "core:swordsman", BattleHex(6, 5), 60);
	auto * peasant = place(BattleSide::DEFENDER, "core:peasant", BattleHex(6, 4), 400);
	auto * archers = place(BattleSide::DEFENDER, "core:archer", BattleHex(9, 5), 30);
	ASSERT_TRUE(swords && peasant && archers);
	// Weaken the Peasants to a single one after placing: one strike of one Peasant.
	peasant->damage(peasant->getAvailableHealth() - 1);
	ASSERT_EQ(peasant->getCount(), 1);
	const auto reach = battle()->getReachability(swords);
	ASSERT_GT(tolls(*swords, reach).to(BattleHex(8, 5)).value, 0);
	const auto chosen = decide(swords);
	ASSERT_TRUE(chosen);
	ASSERT_EQ(chosen->actionType, EActionType::WALK_AND_ATTACK);
	EXPECT_TRUE(archers->coversPos(chosen->target.at(1).hexValue)) << "the Archers are the blow worth a Peasant's strike";
	ASSERT_TRUE(submit(*chosen));
	EXPECT_EQ(peasant->opportunityAttacksUsed, 1);
}

TEST_F(NewHorizonsOpportunityCostAITest, StaysOnAStrongThreatRatherThanWalkAwayForASmallBlow)
{
	ASSERT_NO_FATAL_FAILURE(arena());
	// In contact with many Ogres: leaving them for a few distant Peasants costs more than it wins.
	auto * swords = place(BattleSide::ATTACKER, "core:swordsman", BattleHex(6, 5), 20);
	auto * ogres = place(BattleSide::DEFENDER, "core:ogre", BattleHex(6, 4), 40);
	auto * peasants = place(BattleSide::DEFENDER, "core:peasant", BattleHex(9, 5), 5);
	ASSERT_TRUE(swords && ogres && peasants);
	const auto chosen = decide(swords);
	ASSERT_TRUE(chosen);
	if(chosen->actionType == EActionType::WALK_AND_ATTACK || chosen->actionType == EActionType::WALK)
		EXPECT_EQ(chosen->target.front().hexValue, swords->getPosition()) << "it left the Ogres' reach";
	ASSERT_TRUE(submit(*chosen));
	EXPECT_EQ(ogres->opportunityAttacksUsed, 0);
}

// A survey rather than a rule: fixed positions, one choice each. It reports how many choices drew
// an attack of opportunity, how many of those had an attack on the same target from a hex whose
// way draws none, and what a choice costs in time.
TEST_F(NewHorizonsOpportunityCostAITest, SurveyOfProvokingChoices)
{
	ASSERT_NO_FATAL_FAILURE(arena());
	static const std::array movers{"core:swordsman", "core:cavalier", "core:crusader", "core:ogre", "core:wolfRider", "core:griffin"};
	static const std::array enemies{"core:pikeman", "core:ogre", "core:swordsman", "core:monk", "core:goblin"};
	Dice dice{20261221u};
	int scenarios = 0;
	int attacks = 0;
	int moves = 0;
	int provoking = 0;
	int strikesDrawn = 0;
	int avoidable = 0;
	int avoidableAtNoLoss = 0;
	std::vector<int64_t> micros;
	std::string examples;
	for(int index = 0; index < 240; ++index)
	{
		clearStacks();
		const char * moverKey = movers[index % movers.size()];
		auto * mover = place(BattleSide::ATTACKER, moverKey, BattleHex(dice.roll(2, 6), dice.roll(1, 9)), dice.roll(10, 40));
		std::vector<CStack *> opposition;
		std::vector<CStack *> friends;
		std::string layout;
		for(int n = 0; n < 4; ++n)
		{
			const char * key = enemies[dice.roll(0, static_cast<int>(enemies.size()) - 1)];
			const BattleHex hex(dice.roll(6, 11), dice.roll(1, 9));
			const int count = dice.roll(10, 60);
			if(battle()->battleGetUnitByPos(hex, true))
				continue;
			if(auto * enemy = place(BattleSide::DEFENDER, key, hex, count))
			{
				opposition.push_back(enemy);
				layout += std::string(" ") + key + "@" + std::to_string(hex.getX()) + "," + std::to_string(hex.getY()) + "x" + std::to_string(count);
			}
		}
		for(int n = 0; n < 3; ++n)
		{
			const BattleHex hex(dice.roll(1, 4), dice.roll(0, 10));
			if(!battle()->battleGetUnitByPos(hex, true))
				if(auto * ally = place(BattleSide::ATTACKER, "core:pikeman", hex, 20))
					friends.push_back(ally);
		}
		if(!mover || opposition.empty())
			continue;
		++scenarios;
		const auto start = mover->getPosition();
		std::chrono::nanoseconds spent{};
		const auto chosen = decide(mover, &spent);
		ASSERT_TRUE(chosen);
		micros.push_back(std::chrono::duration_cast<std::chrono::microseconds>(spent).count());
		const bool attack = chosen->actionType == EActionType::WALK_AND_ATTACK;
		if(!attack && chosen->actionType != EActionType::WALK)
			continue;
		++(attack ? attacks : moves);
		const auto destination = chosen->target.front().hexValue;
		const int strikes = strikesOnTheWay(*mover, destination);
		if(strikes == 0)
			continue;
		++provoking;
		strikesDrawn += strikes;
		if(!attack)
			continue;
		const auto * target = battle()->battleGetUnitByPos(chosen->target.at(1).hexValue, true);
		ASSERT_TRUE(target);
		const auto reach = battle()->getReachability(mover);
		auto available = battle()->battleGetAvailableHexes(reach, mover, false);
		available.insert(start);
		const auto worth = [&](BattleHex from)
		{
			const auto estimate = battle()->battleEstimateDamage(mover, target, from).damage;
			return estimate.min + estimate.max;
		};
		bool other = false;
		bool otherAtNoLoss = false;
		for(const auto from : available)
			if(battle()->isMeleeAttackPossible(mover, target, from) && strikesOnTheWay(*mover, from) == 0)
			{
				other = true;
				otherAtNoLoss = otherAtNoLoss || worth(from) >= worth(destination);
			}
		avoidable += other;
		avoidableAtNoLoss += otherAtNoLoss;
		if(other && examples.size() < 1200)
			examples += std::string("\n  ") + moverKey + "@" + std::to_string(start.getX()) + "," + std::to_string(start.getY())
				+ "x" + std::to_string(mover->getCount()) + " ->" + std::to_string(destination.getX()) + "," + std::to_string(destination.getY())
				+ " |" + layout;
	}
	std::sort(micros.begin(), micros.end());
	const auto total = std::accumulate(micros.begin(), micros.end(), int64_t(0));
	std::cout << "[opportunity survey] scenarios=" << scenarios << " attacks=" << attacks << " moves=" << moves
		<< " provoking=" << provoking << " strikesDrawn=" << strikesDrawn << " avoidable=" << avoidable
		<< " avoidableAtNoLoss=" << avoidableAtNoLoss << " decision_us mean=" << (micros.empty() ? 0 : total / int64_t(micros.size()))
		<< " median=" << (micros.empty() ? 0 : micros[micros.size() / 2])
		<< " p95=" << (micros.empty() ? 0 : micros[micros.size() * 95 / 100]) << " max=" << (micros.empty() ? 0 : micros.back())
		<< examples << std::endl;
	ASSERT_GT(scenarios, 200);
	EXPECT_EQ(avoidableAtNoLoss, 0) << "an attack drew a strike although the same blow was open from a hex reached freely";
}
