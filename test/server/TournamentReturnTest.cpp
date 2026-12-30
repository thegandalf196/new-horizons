/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ArmyAdmissionTestFixture.h"

#include "../../lib/CPlayerState.h"
#include "../../lib/battle/BattleAction.h"
#include "../../lib/battle/BattleInfo.h"
#include "../../lib/entities/artifact/CArtifactInstance.h"
#include "../../lib/gameState/CGameState.h"
#include "../../lib/mapObjects/CGCreature.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapping/CMap.h"
#include "../../lib/networkPacks/StackLocation.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include "../../lib/tournament/FightSchedule.h"
#include "../../server/CGameHandler.h"
#include "../../server/battles/BattleProcessor.h"
#include "../../server/processors/TurnOrderProcessor.h"
#include "../../server/queries/QueriesProcessor.h"
#include "../mock/TinyH3MBuilder.h"

namespace tournamentReturnTest
{

using tournament::Match;
using tournament::Request;

namespace
{
const PlayerColor RED(0);
const PlayerColor BLUE(1);
const PlayerColor TAN(2);
const int3 GUARD_PLACE(8, 5, 0);
const int3 GARDEN_PLACE(8, 4, 0);

CreatureID creature(const std::string & name) { return CreatureID(CreatureID::decode("core:" + name)); }

/// Red's hero stands two tiles from a garden that Titans guard. The third seat leaves a neutral town.
class TournamentReturnTest : public TinyMapGameTest
{
protected:
	Request request;
	std::unique_ptr<armyAdmissionTest::LeadershipRecordingServer> server;
	std::unique_ptr<CGameHandler> handler;

	void configureWorldInitialization(StartInfo & info, GameRandomizer &) const override
	{
		info.extraOptionsInfo.tournament = request;
		for(auto & [color, seat] : info.playerInfos)
			seat.connectedPlayerIDs.clear();
	}

	void begin(bool heroReturns = true, std::vector<int32_t> days = {5, 6, 7})
	{
		request.days = std::move(days);
		request.heroReturns = heroReturns;
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36, false).playerActive(RED).playerActive(BLUE).playerActive(TAN)
			.town({30, 30, 0}, FactionID::CASTLE, RED)
			.town({30, 20, 0}, FactionID::CASTLE, BLUE)
			.town({30, 10, 0}, FactionID::CASTLE, TAN)
			.hero({5, 5, 0}, HeroTypeID(HeroTypeID::decode("core:orrin")), RED).heroExperience(5000)
				.heroGarrison({{creature("pikeman"), 1}})
			.monster(GUARD_PLACE, creature("titan"), 500, static_cast<int8_t>(CGCreature::Character::HOSTILE))
			.plainObject(GARDEN_PLACE, Obj::MYSTICAL_GARDEN);
		startWithMap(std::move(builder));
		server = std::make_unique<armyAdmissionTest::LeadershipRecordingServer>(gameState());
		handler = std::make_unique<CGameHandler>(*server, gameState());
		handler->turnOrder->addPlayer(RED);
		handler->turnOrder->addPlayer(BLUE);
		handler->start(false);
	}

	void TearDown() override
	{
		handler.reset();
		TinyMapGameTest::TearDown();
	}

	CGHeroInstance * heroOf(PlayerColor side) const
	{
		const auto heroes = gameState()->getPlayerState(side)->getHeroes();
		return heroes.empty() ? nullptr : heroes.front();
	}
	CGTownInstance * townAt(int row) const
	{
		for(auto * town : findAll<CGTownInstance>())
			if(town->anchorPos().y == row)
				return town;
		return nullptr;
	}
	CGCreature * guard() const { return findFirst<CGCreature>(); }
	const BattleInfo * fight() const { return gameState()->currentBattles.empty() ? nullptr : gameState()->currentBattles.front().get(); }
	EPlayerStatus statusOf(PlayerColor side) const { return gameState()->getPlayerState(side)->status; }

	void takeArmy(const CArmedInstance * army)
	{
		while(!army->Slots().empty())
			handler->eraseStack(StackLocation(army->id, army->Slots().begin()->first), true);
	}

	/// All troops defend until one of red's may act.
	void waitForRed()
	{
		for(int action = 0; fight() && action < 20; ++action)
		{
			const auto * active = fight()->battleActiveUnit();
			ASSERT_NE(active, nullptr);
			const auto side = fight()->getSidePlayer(active->unitSide());
			if(side == RED)
				return;
			ASSERT_TRUE(handler->battles->makePlayerBattleAction(fight()->getBattleID(), side, BattleAction::makeDefend(active)));
		}
		FAIL() << "red never acts";
	}

	void attackTheGuard(PlayerColor side)
	{
		handler->battles->startBattle(heroOf(side), guard());
	}

	/// Without troops the hero is beaten as soon as the battle starts.
	void loseToTheGuard(PlayerColor side)
	{
		takeArmy(heroOf(side));
		attackTheGuard(side);
		ASSERT_EQ(fight(), nullptr);
	}

	void endDay()
	{
		for(const auto side : {RED, BLUE})
			ASSERT_TRUE(handler->turnOrder->onPlayerEndsTurn(side));
	}

	void expectReturned(PlayerColor side, const CGTownInstance * town)
	{
		auto * hero = heroOf(side);
		ASSERT_NE(hero, nullptr);
		EXPECT_EQ(town->getVisitingHero(), hero);
		EXPECT_EQ(hero->visitablePos(), town->visitablePos());
		EXPECT_EQ(hero->getOwner(), side);
		EXPECT_EQ(hero->stacksCount(), 0);
		EXPECT_EQ(hero->movementPointsRemaining(), 0);
		EXPECT_EQ(hero->battle, nullptr);
		EXPECT_EQ(statusOf(RED), EPlayerStatus::INGAME);
		EXPECT_EQ(statusOf(BLUE), EPlayerStatus::INGAME);
		EXPECT_EQ(handler->queries->topQuery(side), nullptr);
	}
};
}

TEST(TournamentReturnOption, IsOnByDefaultAndTravelsWithTheRequest)
{
	tournament::FightSchedule schedule(Request::withDefaults());
	EXPECT_TRUE(schedule.getRequest().heroReturns);
	schedule.setHeroReturns(false);
	schedule.setInterval(7);
	EXPECT_FALSE(schedule.getRequest().heroReturns);

	CMemorySerializer current;
	auto sent = schedule.getRequest();
	Request received;
	sent.serialize(current.oser);
	received.serialize(current.iser);
	EXPECT_EQ(received, sent);
}

TEST(TournamentReturnOption, ATournamentOfAnOlderFormatKeepsItsOldRule)
{
	const auto olderFormat = [](CMemorySerializer & memory)
	{
		memory.oser.version = ESerializationVersion::NEW_HORIZONS_MERCHANT_RESERVATIONS;
		memory.iser.version = memory.oser.version;
	};
	CMemorySerializer refusing;
	olderFormat(refusing);
	Match returning(RED, BLUE, {3, 5, 9}, true);
	EXPECT_THROW(returning.serialize(refusing.oser), std::runtime_error);

	CMemorySerializer older;
	olderFormat(older);
	Match plain(RED, BLUE, {3, 5, 9}, false);
	plain.serialize(older.oser);
	Match loaded(RED, BLUE, {3, 5, 9}, true);
	loaded.serialize(older.iser);
	EXPECT_FALSE(loaded.heroesReturn());
	EXPECT_EQ(loaded, plain);
}

TEST_F(TournamentReturnTest, AHeroBeatenByNeutralTroopsKeepsAllButArmyAndMovement)
{
	for(const auto side : {RED, BLUE})
	{
		SCOPED_TRACE(side.toString());
		TearDown();
		SetUp();
		ASSERT_NO_FATAL_FAILURE(begin());
		auto * hero = heroOf(side);
		ASSERT_TRUE(handler->giveHeroNewArtifact(hero, ArtifactID(ArtifactID::decode("core:centaurAxe")), ArtifactPosition::RIGHT_HAND));
		const auto id = hero->id;
		const auto type = hero->getHeroTypeID();
		const auto experience = hero->exp;
		const auto skills = hero->secSkills;
		const auto spells = hero->getSpellsInSpellbook();
		const auto artifacts = hero->artifactsWorn.size();
		const auto gold = gameState()->getPlayerState(side)->resources[GameResID::GOLD];
		server->infoWindows.clear();

		ASSERT_NO_FATAL_FAILURE(loseToTheGuard(side));
		ASSERT_NO_FATAL_FAILURE(expectReturned(side, townAt(side == RED ? 30 : 20)));
		EXPECT_EQ(heroOf(side)->id, id);
		EXPECT_EQ(heroOf(side)->getHeroTypeID(), type);
		EXPECT_EQ(heroOf(side)->exp, experience);
		EXPECT_EQ(heroOf(side)->secSkills, skills);
		for(const auto & spell : spells)
			EXPECT_TRUE(heroOf(side)->getSpellsInSpellbook().contains(spell));
		EXPECT_EQ(heroOf(side)->artifactsWorn.size(), artifacts);
		EXPECT_EQ(gameState()->getPlayerState(side)->resources[GameResID::GOLD], gold);
		EXPECT_NE(guard(), nullptr) << "the guard stays";
		const auto told = std::ranges::count_if(server->infoWindows, [side](const auto & window)
		{
			return window.player == side && window.text.find("has returned to") != std::string::npos;
		});
		EXPECT_EQ(told, 1);
		ASSERT_NO_FATAL_FAILURE(endDay());
		EXPECT_GT(heroOf(side)->movementPointsRemaining(), 0) << "the next day is an ordinary one";
	}
}

TEST_F(TournamentReturnTest, AWalkThatEndsInDefeatDoesNotVisitItsGoal)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	auto * hero = heroOf(RED);
	const auto treasury = gameState()->getPlayerState(RED)->resources;
	const auto * garden = findObjectAt(GARDEN_PLACE);
	ASSERT_EQ(garden->ID, Obj::MYSTICAL_GARDEN);
	const auto goal = garden->visitablePos();
	ASSERT_FALSE(gameState()->guardingCreatures(goal).empty()) << goal.toString() << " is guarded from " << guard()->visitablePos().toString();
	takeArmy(hero);
	const auto stepTo = [&](const int3 & tile)
	{
		handler->moveHero(hero->id, hero->convertFromVisitablePos(tile), EMovementMode::STANDARD, false, RED, EPathfindingLayer::LAND);
	};
	const auto beside = goal + int3(-1, 1, 0);
	stepTo(beside + int3(-1, 0, 0));
	stepTo(beside);
	ASSERT_EQ(hero->visitablePos(), beside);
	stepTo(goal);
	ASSERT_EQ(fight(), nullptr);
	ASSERT_NO_FATAL_FAILURE(expectReturned(RED, townAt(30)));
	EXPECT_EQ(gameState()->getPlayerState(RED)->resources, treasury) << "the garden was not harvested";
	EXPECT_NE(guard(), nullptr);
}

TEST_F(TournamentReturnTest, TheNearestTownOfTheSideReceivesTheHero)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	handler->setOwner(townAt(10), RED);
	ASSERT_NO_FATAL_FAILURE(loseToTheGuard(RED));
	expectReturned(RED, townAt(10));
}

TEST_F(TournamentReturnTest, RetreatAndDrawLeadHomeToo)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	attackTheGuard(RED);
	ASSERT_NO_FATAL_FAILURE(waitForRed());
	ASSERT_TRUE(handler->battles->makePlayerBattleAction(fight()->getBattleID(), RED, BattleAction::makeRetreat(BattleSide::ATTACKER)));
	ASSERT_NO_FATAL_FAILURE(expectReturned(RED, townAt(30)));

	// Nobody left on either side is a draw.
	takeArmy(guard());
	attackTheGuard(RED);
	EXPECT_EQ(fight(), nullptr);
	expectReturned(RED, townAt(30));
}

TEST_F(TournamentReturnTest, WithoutTheOptionTheMatchIsLost)
{
	ASSERT_NO_FATAL_FAILURE(begin(false));
	const auto id = heroOf(RED)->id;
	ASSERT_NO_FATAL_FAILURE(loseToTheGuard(RED));
	EXPECT_EQ(statusOf(RED), EPlayerStatus::LOSER);
	EXPECT_EQ(statusOf(BLUE), EPlayerStatus::WINNER);
	EXPECT_FALSE(gameState()->getMap().isHeroOnMap(id));
}

TEST_F(TournamentReturnTest, TheRivalStillEndsTheMatchOnTheMap)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	handler->battles->startBattle(heroOf(RED), heroOf(BLUE));
	ASSERT_NE(fight(), nullptr);
	EXPECT_FALSE(fight()->isTournamentFight());
	handler->battles->cheatBattleVictory(BLUE);
	EXPECT_EQ(statusOf(RED), EPlayerStatus::LOSER);
	EXPECT_EQ(statusOf(BLUE), EPlayerStatus::WINNER);
}

TEST_F(TournamentReturnTest, AHeroWithoutAnArmyLosesTheScheduledFightAndGoesOn)
{
	ASSERT_NO_FATAL_FAILURE(begin(true, {2, 4, 6}));
	ASSERT_NO_FATAL_FAILURE(loseToTheGuard(RED));
	ASSERT_NO_FATAL_FAILURE(expectReturned(RED, townAt(30)));
	ASSERT_NO_FATAL_FAILURE(endDay());
	EXPECT_EQ(fight(), nullptr) << "nobody defends, so the fight is over at once";
	EXPECT_EQ(gameState()->tournamentMatch->wins(BLUE), 1);
	EXPECT_EQ(statusOf(RED), EPlayerStatus::INGAME);
	EXPECT_NE(heroOf(RED), nullptr);
	EXPECT_TRUE(handler->turnOrder->isPlayerMakingTurn(RED));

	// Two heroes without troops draw and meet again the next morning.
	takeArmy(heroOf(RED));
	takeArmy(heroOf(BLUE));
	ASSERT_NO_FATAL_FAILURE(endDay());
	ASSERT_NO_FATAL_FAILURE(endDay());
	EXPECT_EQ(fight(), nullptr);
	EXPECT_EQ(gameState()->tournamentMatch->getAttempts().size(), 2u);
	EXPECT_EQ(gameState()->tournamentMatch->nextFightDay(), 5);
	EXPECT_TRUE(handler->turnOrder->isPlayerMakingTurn(RED));
}

TEST_F(TournamentReturnTest, AReturnedHeroSurvivesASave)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	ASSERT_NO_FATAL_FAILURE(loseToTheGuard(RED));
	const auto bytes = gameState()->saveToMemory();
	CGameState restored;
	restored.preInit(LIBRARY);
	restored.loadFromMemory(bytes);
	ASSERT_TRUE(restored.tournamentMatch);
	EXPECT_TRUE(restored.tournamentMatch->heroesReturn());
	const auto heroes = restored.getPlayerState(RED)->getHeroes();
	ASSERT_EQ(heroes.size(), 1u);
	EXPECT_EQ(heroes.front()->stacksCount(), 0);
	EXPECT_NE(heroes.front()->getVisitedTown(), nullptr);
}
}
