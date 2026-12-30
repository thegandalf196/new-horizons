/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ArmyAdmissionTestFixture.h"

#include "../../lib/CPlayerState.h"
#include "../../lib/battle/BattleAction.h"
#include "../../lib/battle/BattleInfo.h"
#include "../../lib/battle/CUnitState.h"
#include "../../lib/battle/SupportMachineMarkers.h"
#include "../../lib/gameState/CGameState.h"
#include "../../lib/gameState/TavernHeroesPool.h"
#include "../../lib/mapObjects/CGCreature.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapping/CMap.h"
#include "../../lib/networkPacks/PacksForClientBattle.h"
#include "../../lib/tournament/Tournament.h"
#include "../../server/CGameHandler.h"
#include "../../server/battles/BattleProcessor.h"
#include "../../server/processors/TurnOrderProcessor.h"
#include "../../server/queries/QueriesProcessor.h"
#include "../mock/TinyH3MBuilder.h"

namespace summonedSurvivorsTest
{

namespace
{
const PlayerColor RED(0);
const PlayerColor BLUE(1);
const PlayerColor TAN(2);
const int3 GUARD_PLACE(9, 5, 0);

CreatureID creature(const std::string & name) { return CreatureID(CreatureID::decode("core:" + name)); }

/// A battle ends with only summoned creatures alive.
class SummonedSurvivorsTest : public TinyMapGameTest
{
protected:
	std::optional<tournament::Request> request;
	std::unique_ptr<armyAdmissionTest::LeadershipRecordingServer> server;
	std::unique_ptr<CGameHandler> handler;

	void configureWorldInitialization(StartInfo & info, GameRandomizer &) const override
	{
		info.extraOptionsInfo.tournament = request;
		for(auto & [color, seat] : info.playerInfos)
			seat.connectedPlayerIDs.clear();
	}

	void begin(std::vector<int32_t> fightDays = {}, bool heroReturns = true)
	{
		if(!fightDays.empty())
		{
			request.emplace();
			request->days = std::move(fightDays);
			request->heroReturns = heroReturns;
		}
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36, false).playerActive(RED).playerActive(BLUE).playerActive(TAN)
			.town({30, 30, 0}, FactionID::CASTLE, RED)
			.town({8, 12, 0}, FactionID::CASTLE, BLUE).townGarrison({{creature("pikeman"), 2}})
			.town({30, 10, 0}, FactionID::CASTLE, TAN)
			.hero({5, 5, 0}, HeroTypeID(HeroTypeID::decode("core:orrin")), RED).heroExperience(5000)
				.heroGarrison({{creature("pikeman"), 1}})
			.monster(GUARD_PLACE, creature("titan"), 1, static_cast<int8_t>(CGCreature::Character::HOSTILE));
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
	CGCreature * guard() const { return findFirst<CGCreature>(); }
	CGTownInstance * blueTown() const
	{
		for(auto * town : findAll<CGTownInstance>())
			if(town->anchorPos().y == 12)
				return town;
		return nullptr;
	}
	const BattleInfo * fight() const { return gameState()->currentBattles.empty() ? nullptr : gameState()->currentBattles.front().get(); }

	/// Red attacks the place, so its visit waits below the battle.
	void walkInto(const CGObjectInstance & place)
	{
		auto * hero = heroOf(RED);
		handler->objectVisited(&place, hero);
		ASSERT_NE(fight(), nullptr);
	}

	/// Both armies fall. Only the summoned creatures of the given side still stand.
	void endWithOnlySummoned(BattleSide side)
	{
		const auto id = fight()->getBattleID();
		battle::UnitInfo info;
		info.id = fight()->battleNextUnitId();
		info.count = 4;
		info.type = creature("troll");
		info.side = side;
		info.position = BattleHex(8, 3);
		info.summoned = true;
		BattleUnitsChanged arrival;
		arrival.battleID = id;
		arrival.changedStacks.emplace_back(info.id, UnitChanges::EOperation::ADD);
		info.save(arrival.changedStacks.back().data);
		handler->sendAndApply(arrival);

		BattleUnitsChanged fallen;
		fallen.battleID = id;
		for(const auto * stack : fight()->battleGetAllStacks(false))
		{
			if(!stack->alive() || stack->unitId() == info.id)
				continue;
			auto state = stack->acquireState();
			const auto damage = supportMachineMarkers::destroy(*state);
			UnitChanges change(stack->unitId(), UnitChanges::EOperation::UPDATE);
			change.data = state->save();
			change.healthDelta = -damage;
			fallen.changedStacks.push_back(std::move(change));
		}
		handler->sendAndApply(fallen);
		BattleSetActiveStack turn;
		turn.battleID = id;
		turn.stack = info.id;
		handler->sendAndApply(turn);
		const auto * active = fight()->battleActiveUnit();
		ASSERT_NE(active, nullptr);
		ASSERT_TRUE(handler->battles->makePlayerBattleAction(id, fight()->getSidePlayer(active->unitSide()), BattleAction::makeDefend(active)));
		EXPECT_EQ(fight(), nullptr) << "nobody is left to fight";
	}

	void playUntil(int day)
	{
		while(gameState()->getCalendar().getCurrentDay() < day)
			for(const auto side : {RED, BLUE})
				ASSERT_TRUE(handler->turnOrder->onPlayerEndsTurn(side));
	}

	bool waitsInTavern(PlayerColor side, HeroTypeID hero) const
	{
		return std::ranges::any_of(gameState()->heroesPool->getHeroesFor(side), [hero](const CGHeroInstance * each)
		{
			return each->getHeroTypeID() == hero;
		});
	}
};
}

TEST_F(SummonedSurvivorsTest, AHeroWhoseSummonedCreaturesBeatTheGuardGoesToTheTavern)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	const auto * hero = heroOf(RED);
	const auto id = hero->id;
	const auto type = hero->getHeroTypeID();
	const auto before = hero->exp;
	ASSERT_NO_FATAL_FAILURE(walkInto(*guard()));
	ASSERT_NO_FATAL_FAILURE(endWithOnlySummoned(BattleSide::ATTACKER));

	EXPECT_EQ(guard(), nullptr) << "the beaten guard is gone";
	EXPECT_FALSE(gameState()->getMap().isHeroOnMap(id)) << "the summoned creatures did not join the army";
	ASSERT_TRUE(waitsInTavern(RED, type));
	for(const auto * each : gameState()->heroesPool->getHeroesFor(RED))
		if(each->getHeroTypeID() == type)
			EXPECT_GT(each->exp, before) << "a won battle teaches";
	EXPECT_EQ(handler->queries->topQuery(RED), nullptr);
}

TEST_F(SummonedSurvivorsTest, AGuardThatWinsWithOnlySummonedCreaturesIsGoneToo)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	const auto id = heroOf(RED)->id;
	const auto type = heroOf(RED)->getHeroTypeID();
	ASSERT_NO_FATAL_FAILURE(walkInto(*guard()));
	ASSERT_NO_FATAL_FAILURE(endWithOnlySummoned(BattleSide::DEFENDER));

	EXPECT_EQ(guard(), nullptr);
	EXPECT_FALSE(gameState()->getMap().isHeroOnMap(id));
	EXPECT_FALSE(waitsInTavern(RED, type)) << "the hero lost the battle";
	EXPECT_EQ(handler->queries->topQuery(RED), nullptr);
}

TEST_F(SummonedSurvivorsTest, NobodyIsLeftToTakeTheTown)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	auto * town = blueTown();
	ASSERT_NE(town, nullptr);
	const auto type = heroOf(RED)->getHeroTypeID();
	ASSERT_NO_FATAL_FAILURE(walkInto(*town));
	ASSERT_NO_FATAL_FAILURE(endWithOnlySummoned(BattleSide::ATTACKER));

	EXPECT_EQ(town->getOwner(), BLUE);
	EXPECT_EQ(town->stacksCount(), 0);
	EXPECT_TRUE(waitsInTavern(RED, type));
	EXPECT_EQ(handler->queries->topQuery(RED), nullptr);
	EXPECT_EQ(handler->queries->topQuery(BLUE), nullptr);
}

TEST_F(SummonedSurvivorsTest, TheTournamentHeroReturnsHomeAndTheGuardIsGone)
{
	ASSERT_NO_FATAL_FAILURE(begin({5, 6, 7}));
	const auto treasury = gameState()->getPlayerState(RED)->resources;
	ASSERT_NO_FATAL_FAILURE(walkInto(*guard()));
	ASSERT_NO_FATAL_FAILURE(endWithOnlySummoned(BattleSide::ATTACKER));

	EXPECT_EQ(guard(), nullptr);
	const auto * hero = heroOf(RED);
	ASSERT_NE(hero, nullptr);
	EXPECT_NE(hero->getVisitedTown(), nullptr);
	EXPECT_EQ(hero->stacksCount(), 0);
	EXPECT_EQ(gameState()->getPlayerState(RED)->resources, treasury);
	EXPECT_EQ(gameState()->getPlayerState(RED)->status, EPlayerStatus::INGAME);
}

TEST_F(SummonedSurvivorsTest, SummonedCreaturesDecideAScheduledFight)
{
	for(const auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
	{
		TearDown();
		SetUp();
		ASSERT_NO_FATAL_FAILURE(begin({2, 4, 6}));
		ASSERT_NO_FATAL_FAILURE(playUntil(2));
		ASSERT_NE(fight(), nullptr);
		ASSERT_TRUE(fight()->isTournamentFight());
		const auto winner = fight()->getSidePlayer(side);
		const auto troops = heroOf(winner)->stacksCount();
		ASSERT_NO_FATAL_FAILURE(endWithOnlySummoned(side));

		const auto & match = *gameState()->tournamentMatch;
		EXPECT_EQ(match.wins(winner), 1);
		EXPECT_EQ(match.wins(winner == RED ? BLUE : RED), 0);
		EXPECT_EQ(match.nextFightDay(), 4);
		EXPECT_EQ(heroOf(winner)->stacksCount(), troops) << "the fight restores both armies";
	}
}

TEST_F(SummonedSurvivorsTest, TheRivalBeatenOnTheMapLosesTheMatchThoughBothHeroesAreGone)
{
	for(const bool heroReturns : {true, false})
		for(const auto attacker : {RED, BLUE})
			for(const auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
			{
				SCOPED_TRACE(attacker.toString() + (side == BattleSide::ATTACKER ? " attacks and wins" : " attacks and loses")
					+ (heroReturns ? ", heroes return" : ", heroes do not return"));
				TearDown();
				SetUp();
				ASSERT_NO_FATAL_FAILURE(begin({5, 6, 7}, heroReturns));
				const auto rival = attacker == RED ? BLUE : RED;
				handler->battles->startBattle(heroOf(attacker), heroOf(rival));
				ASSERT_NE(fight(), nullptr);
				ASSERT_FALSE(fight()->isTournamentFight());
				const auto winner = side == BattleSide::ATTACKER ? attacker : rival;
				ASSERT_NO_FATAL_FAILURE(endWithOnlySummoned(side));

				EXPECT_EQ(gameState()->getPlayerState(winner)->status, EPlayerStatus::WINNER);
				EXPECT_EQ(gameState()->getPlayerState(winner == RED ? BLUE : RED)->status, EPlayerStatus::LOSER);
				EXPECT_EQ(heroOf(RED), nullptr);
				EXPECT_EQ(heroOf(BLUE), nullptr);
				EXPECT_EQ(gameState()->tournamentMatch->getAttempts().size(), 0u) << "only scheduled fights score";
			}
}
}
