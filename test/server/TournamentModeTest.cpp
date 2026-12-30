/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ArmyAdmissionTestFixture.h"

#include "../../lib/IGameSettings.h"
#include "../../lib/battle/BattleInfo.h"
#include "../../lib/entities/artifact/CArtifactInstance.h"
#include "../../lib/gameState/CGameState.h"
#include "../../lib/gameState/TavernHeroesPool.h"
#include "../../lib/mapping/CMap.h"
#include "../../lib/networkPacks/PacksForClient.h"
#include "../../lib/networkPacks/PacksForClientBattle.h"
#include "../../lib/networkPacks/PacksForLobby.h"
#include "../../lib/networkPacks/PacksForServer.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include "../../lib/tournament/Tournament.h"
#include "../../server/CGameHandler.h"
#include "../../server/battles/BattleProcessor.h"
#include "../../server/processors/HeroPoolProcessor.h"
#include "../../server/processors/TurnOrderProcessor.h"
#include "../../server/queries/QueriesProcessor.h"
#include "../mock/TinyH3MBuilder.h"

namespace tournamentModeTest
{

using tournament::Attempt;
using tournament::Match;
using tournament::Request;

namespace
{
const PlayerColor RED(0);
const PlayerColor BLUE(1);
const PlayerColor TAN(2);

TEST(TournamentRules, DefaultsAreTheLastDayOfEverySecondWeek)
{
	EXPECT_EQ(Request::withDefaults(3).days, (std::vector<int32_t>{14, 28, 42}));
	EXPECT_EQ(Request::withDefaults(7).days.back(), 98);
	EXPECT_THROW(Request::withDefaults(4), std::runtime_error);
}

TEST(TournamentRules, DaysStayInOrderWhateverIsMoved)
{
	auto request = Request::withDefaults(5);
	request.setDay(1, 60);
	EXPECT_EQ(request.days, (std::vector<int32_t>{14, 60, 61, 62, 70}));
	request.setDay(3, 2);
	EXPECT_EQ(request.days, (std::vector<int32_t>{2, 3, 4, 5, 70}));
	request.setDay(0, 5000);
	EXPECT_TRUE(request.valid());
	request.setFights(3);
	request.setFights(7);
	EXPECT_TRUE(request.valid());
	EXPECT_EQ(request.fights(), 7);
}

TEST(TournamentRules, RefusesSchedulesOutOfOrder)
{
	Request request;
	for(const auto & days : {std::vector<int32_t>{}, {1, 2, 3}, {5, 5, 6}, {7, 6, 8}, {2, 3}, {2, 3, 1000}})
	{
		request.days = days;
		EXPECT_THROW(request.validate(), std::runtime_error);
	}
	EXPECT_THROW(Match(RED, RED, {2, 3, 4}), std::runtime_error);
}

TEST(TournamentRules, MajorityWinsAndTheAttackerAlternates)
{
	Match match(RED, BLUE, {3, 5, 9});
	EXPECT_EQ(match.winsNeeded(), 2);
	EXPECT_EQ(match.attacker(), RED);
	EXPECT_EQ(match.daysUntilNextFight(1), 2);
	EXPECT_FALSE(match.fightDue(2));
	EXPECT_THROW(match.record({2, RED}), std::runtime_error);
	EXPECT_THROW(match.record({3, TAN}), std::runtime_error);
	match.record({3, RED});
	EXPECT_EQ(match.attacker(), BLUE);
	EXPECT_EQ(match.nextFightDay(), 5);
	match.record({5, BLUE});
	EXPECT_EQ(match.attacker(), RED);
	EXPECT_FALSE(match.winner());
	match.record({9, BLUE});
	EXPECT_EQ(match.winner(), BLUE);
	EXPECT_FALSE(match.nextFight());
	EXPECT_FALSE(match.daysUntilNextFight(9));
}

TEST(TournamentRules, ADrawIsFoughtAgainTheNextMorningWithTheSameSides)
{
	Match match(RED, BLUE, {3, 4, 9});
	match.record({3, PlayerColor::NEUTRAL});
	EXPECT_EQ(match.wins(RED) + match.wins(BLUE), 0);
	EXPECT_EQ(match.attacker(), RED);
	EXPECT_FALSE(match.fightDue(3)) << "one fight a day";
	EXPECT_EQ(match.nextFightDay(), 4);
	match.record({4, RED});
	EXPECT_EQ(match.nextFightDay(), 5) << "the second fight waits for the late first one";
}

TEST(TournamentRules, OlderWritersRefuseARequestAndOlderReadersHaveNone)
{
	ExtraOptionsInfo source;
	source.tournament = Request::withDefaults(5);
	source.tournament->rival = TAN;
	CMemorySerializer current;
	source.serialize(current.oser);
	ExtraOptionsInfo loaded;
	loaded.serialize(current.iser);
	EXPECT_EQ(loaded, source);

	CMemorySerializer older;
	older.oser.version = ESerializationVersion::NEW_HORIZONS_HERO_SIGHTINGS;
	older.iser.version = older.oser.version;
	EXPECT_THROW(source.serialize(older.oser), std::runtime_error);

	CMemorySerializer plain;
	plain.oser.version = ESerializationVersion::NEW_HORIZONS_HERO_SIGHTINGS;
	plain.iser.version = plain.oser.version;
	ExtraOptionsInfo().serialize(plain.oser);
	loaded.serialize(plain.iser);
	EXPECT_FALSE(loaded.tournament);
}

class TournamentModeTest : public TinyMapGameTest
{
protected:
	std::optional<Request> request;
	bool humanPlays = false;
	std::unique_ptr<armyAdmissionTest::LeadershipRecordingServer> server;
	std::unique_ptr<CGameHandler> handler;

	void configureWorldInitialization(StartInfo & info, GameRandomizer &) const override
	{
		info.extraOptionsInfo.tournament = request;
		info.extraOptionsInfo.governors = true; // the tournament itself turns them off
		for(auto & [color, seat] : info.playerInfos)
			if(!humanPlays || color != RED)
				seat.connectedPlayerIDs.clear();
	}

	/// Three seats; red has two heroes, blue none, tan owns a town and a hero.
	void begin(std::vector<int32_t> days, bool tournament = true)
	{
		request.reset();
		if(tournament)
		{
			request.emplace();
			request->days = std::move(days);
		}
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36, false).playerActive(RED).playerActive(BLUE).playerActive(TAN)
			.town({30, 30, 0}, FactionID::CASTLE, RED)
			.town({30, 20, 0}, FactionID::CASTLE, BLUE)
			.town({30, 10, 0}, FactionID::CASTLE, TAN)
			.hero({5, 5, 0}, HeroTypeID(HeroTypeID::decode("core:orrin")), RED).heroExperience(5000)
			.hero({9, 5, 0}, HeroTypeID(HeroTypeID::decode("core:valeska")), RED)
			.hero({9, 9, 0}, HeroTypeID(HeroTypeID::decode("core:edric")), TAN);
		startWithMap(std::move(builder));
		attachHandler(gameState());
	}

	void attachHandler(const std::shared_ptr<CGameState> & state)
	{
		handler.reset();
		server = std::make_unique<armyAdmissionTest::LeadershipRecordingServer>(state);
		handler = std::make_unique<CGameHandler>(*server, state);
	}

	void enterGame()
	{
		handler->turnOrder->addPlayer(RED);
		handler->turnOrder->addPlayer(BLUE);
		handler->start(false);
	}

	CGHeroInstance * heroOf(PlayerColor side) const { return gameState()->getPlayerState(side)->getHeroes().front(); }
	int today() const { return gameState()->getCalendar().getCurrentDay(); }

	void endDay()
	{
		for(const auto side : {RED, BLUE})
			ASSERT_TRUE(handler->turnOrder->onPlayerEndsTurn(side));
	}

	void playUntil(int day)
	{
		while(today() < day)
			ASSERT_NO_FATAL_FAILURE(endDay());
	}

	const BattleInfo * fight() const { return gameState()->currentBattles.empty() ? nullptr : gameState()->currentBattles.front().get(); }
};
}

TEST_F(TournamentModeTest, TheWorldHasTwoSidesWithOneHeroEach)
{
	ASSERT_NO_FATAL_FAILURE(begin({3, 5, 9}));
	ASSERT_TRUE(gameState()->tournamentMatch);
	EXPECT_EQ(gameState()->players.size(), 2u);
	EXPECT_EQ(gameState()->getStartInfo()->playerInfos.size(), 2u);
	ASSERT_EQ(gameState()->getPlayerState(RED)->getHeroes().size(), 1u);
	EXPECT_EQ(heroOf(RED)->getHeroTypeID(), HeroTypeID(HeroTypeID::decode("core:orrin"))) << "the most experienced one stays";
	EXPECT_EQ(gameState()->getPlayerState(BLUE)->getHeroes().size(), 1u) << "a side without a hero receives one";
	EXPECT_EQ(findHeroAt({9, 5, 0}), nullptr);
	EXPECT_EQ(findHeroAt({9, 9, 0}), nullptr);
	for(const auto * town : findAll<CGTownInstance>())
		EXPECT_TRUE(town->getOwner() == PlayerColor::NEUTRAL || gameState()->tournamentMatch->isSide(town->getOwner()));
	EXPECT_EQ(gameState()->getPlayerRelations(RED, BLUE), PlayerRelations::ENEMIES);
	EXPECT_FALSE(gameState()->areGovernorsEnabled());
	EXPECT_EQ(gameState()->getTournament(), &*gameState()->tournamentMatch);
}

TEST_F(TournamentModeTest, NobodyHiresASecondHero)
{
	ASSERT_NO_FATAL_FAILURE(begin({3, 5, 9}));
	enterGame();
	EXPECT_EQ(gameState()->getSettings().getInteger(EGameSettings::HEROES_PER_PLAYER_TOTAL_CAP), 1);
	EXPECT_EQ(gameState()->getSettings().getInteger(EGameSettings::HEROES_PER_PLAYER_ON_MAP_CAP), 1);
	grantResources(RED, GameResID::GOLD, 50000);
	const auto offers = gameState()->heroesPool->getHeroesFor(RED);
	const auto * town = gameState()->getPlayerState(RED)->getTowns().front();
	ASSERT_FALSE(offers.empty());
	EXPECT_FALSE(handler->heroPool->hireHero(town->id, offers.front()->getHeroTypeID(), RED, HeroTypeID::NONE));
	EXPECT_EQ(gameState()->getPlayerState(RED)->getHeroes().size(), 1u);

	DismissHero dismissal(heroOf(RED)->id);
	dismissal.player = RED;
	handler->handleReceivedPack(GameConnectionID::FIRST_CONNECTION, dismissal);
	EXPECT_EQ(gameState()->getPlayerState(RED)->getHeroes().size(), 1u);
}

TEST_F(TournamentModeTest, AFightLeavesBothSidesAsTheyWere)
{
	ASSERT_NO_FATAL_FAILURE(begin({3, 5, 9}));
	enterGame();
	ASSERT_NO_FATAL_FAILURE(playUntil(2));
	auto * hero = heroOf(RED);
	hero->setNormalSpellPoints(std::min<int32_t>(7, hero->manaLimit()));
	ASSERT_NO_FATAL_FAILURE(playUntil(3));
	ASSERT_NE(fight(), nullptr);
	EXPECT_TRUE(fight()->isTournamentFight());
	EXPECT_EQ(fight()->getDefendedTown(), nullptr);
	EXPECT_EQ(fight()->getSidePlayer(BattleSide::ATTACKER), RED);
	EXPECT_FALSE(fight()->battleCanFlee(RED));
	EXPECT_FALSE(fight()->battleCanSurrender(BLUE));
	EXPECT_FALSE(handler->turnOrder->isPlayerMakingTurn(RED));

	// What a battle can change outside BattleInfo.
	struct Morning { TExpType exp; int mana, movement; size_t bonuses; std::vector<TQuantity> troops; ResourceSet resources; int3 place; };
	const auto observe = [this](PlayerColor side)
	{
		const auto * observed = heroOf(side);
		Morning result{observed->exp, observed->getNormalSpellPoints(), observed->movementPointsRemaining(),
			observed->getExportedBonusList().size(), {}, gameState()->getPlayerState(side)->resources, observed->visitablePos()};
		for(const auto & [slot, stack] : observed->Slots())
			result.troops.push_back(stack->getCount());
		return result;
	};
	const auto red = observe(RED);
	const auto blue = observe(BLUE);
	hero->setNormalSpellPoints(0);
	hero->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::MORALE, BonusSource::OTHER, 1, BonusSourceID()));
	gameState()->getPlayerState(RED)->resources[GameResID::GOLD] += 1000;

	handler->battles->cheatBattleVictory(BLUE);
	EXPECT_EQ(fight(), nullptr);
	EXPECT_FALSE(gameState()->tournamentFightSnapshot);
	EXPECT_EQ(gameState()->tournamentMatch->wins(BLUE), 1);
	for(const auto & [side, before] : {std::pair(RED, red), std::pair(BLUE, blue)})
	{
		const auto after = observe(side);
		EXPECT_EQ(after.exp, before.exp);
		EXPECT_EQ(after.mana, before.mana);
		EXPECT_EQ(after.movement, before.movement);
		EXPECT_EQ(after.bonuses, before.bonuses);
		EXPECT_EQ(after.troops, before.troops);
		EXPECT_EQ(after.resources, before.resources);
		EXPECT_EQ(after.place, before.place);
	}
	EXPECT_TRUE(handler->turnOrder->isPlayerMakingTurn(RED)) << "the day goes on";
}

TEST_F(TournamentModeTest, ChargesSpentInAFightComeBack)
{
	ASSERT_NO_FATAL_FAILURE(begin({2, 4, 6}));
	enterGame();
	auto * hero = heroOf(RED);
	ASSERT_TRUE(handler->giveHeroNewArtifact(hero, ArtifactID(ArtifactID::decode("core:centaurAxe")), ArtifactPosition::RIGHT_HAND));
	auto * artifact = gameState()->getArtInstance(hero->getArt(ArtifactPosition::RIGHT_HAND)->getId());
	artifact->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::ARTIFACT_CHARGE, BonusSource::ARTIFACT_INSTANCE, 3, BonusSourceID()));
	ASSERT_EQ(artifact->getCharges(), 3);
	ASSERT_NO_FATAL_FAILURE(playUntil(2));
	ASSERT_NE(fight(), nullptr);

	DischargeArtifact spent(artifact->getId(), 3);
	spent.artLoc.emplace(hero->id, ArtifactPosition(ArtifactPosition::RIGHT_HAND));
	handler->sendAndApply(spent);
	ASSERT_EQ(artifact->getCharges(), 0);
	handler->battles->cheatBattleVictory(BLUE);
	ASSERT_NE(hero->getArt(ArtifactPosition::RIGHT_HAND), nullptr) << "the loser keeps its artifacts";
	EXPECT_EQ(hero->getArt(ArtifactPosition::RIGHT_HAND)->getId(), artifact->getId());
	EXPECT_EQ(artifact->getCharges(), 3);
}

TEST_F(TournamentModeTest, TheMajorityEndsTheMatch)
{
	ASSERT_NO_FATAL_FAILURE(begin({2, 4, 6}));
	enterGame();
	ASSERT_NO_FATAL_FAILURE(playUntil(2));
	handler->battles->cheatBattleVictory(BLUE);
	ASSERT_NO_FATAL_FAILURE(playUntil(4));
	ASSERT_NE(fight(), nullptr);
	EXPECT_EQ(fight()->getSidePlayer(BattleSide::ATTACKER), BLUE);
	handler->battles->cheatBattleVictory(BLUE);
	EXPECT_EQ(gameState()->getPlayerState(BLUE)->status, EPlayerStatus::WINNER);
	EXPECT_EQ(gameState()->getPlayerState(RED)->status, EPlayerStatus::LOSER);
	EXPECT_EQ(server->getState(), EServerState::SHUTDOWN);
	ASSERT_EQ(server->playerEndsGamePacks.size(), 2u);
	EXPECT_EQ(server->playerEndsGamePacks.back().player, RED);
	// The loser reads who won, not that the winner was vanquished.
	EXPECT_NE(server->infoWindows.back().text.find("wins the tournament"), std::string::npos);
	EXPECT_EQ(server->infoWindows.back().player, RED);
}

TEST_F(TournamentModeTest, LosingTheHeroLosesTheMatchForEitherSide)
{
	for(const auto side : {RED, BLUE})
	{
		TearDown();
		SetUp();
		ASSERT_NO_FATAL_FAILURE(begin({5, 6, 7}));
		enterGame();
		handler->removeObject(heroOf(side), PlayerColor::NEUTRAL);
		EXPECT_EQ(gameState()->getPlayerState(side)->status, EPlayerStatus::LOSER);
		EXPECT_EQ(gameState()->getPlayerState(gameState()->tournamentMatch->rivalOf(side))->status, EPlayerStatus::WINNER);
		handler.reset();
	}
}

TEST_F(TournamentModeTest, LosingTheLastTownLosesTheMatch)
{
	ASSERT_NO_FATAL_FAILURE(begin({5, 6, 7}));
	enterGame();
	handler->setOwner(gameState()->getPlayerState(BLUE)->getTowns().front(), RED);
	EXPECT_EQ(gameState()->getPlayerState(BLUE)->status, EPlayerStatus::LOSER);
}

TEST_F(TournamentModeTest, TheHumanHearsBeforeAndAfterTheFight)
{
	humanPlays = true;
	ASSERT_NO_FATAL_FAILURE(begin({2, 4, 6}));
	enterGame();
	handler->uiReadyForDialogs.erase(RED);
	ASSERT_NO_FATAL_FAILURE(endDay());
	EXPECT_EQ(server->blockingDialogQuery, QueryID::NONE) << "waits until the player can see it";
	EXPECT_EQ(fight(), nullptr);
	handler->onAdvInterfaceReady(RED);
	ASSERT_NE(server->blockingDialogQuery, QueryID::NONE);
	ASSERT_TRUE(handler->queryReply(server->blockingDialogQuery, 1, RED));
	ASSERT_NE(fight(), nullptr);
	handler->battles->cheatBattleVictory(RED);
	const auto resultQuery = handler->queries->topQuery(RED);
	ASSERT_TRUE(resultQuery);
	server->infoWindows.clear();
	ASSERT_TRUE(handler->queryReply(resultQuery->queryID, 0, RED));
	EXPECT_EQ(fight(), nullptr);
	ASSERT_FALSE(server->infoWindows.empty());
	EXPECT_NE(server->infoWindows.front().text.find("1 - 0"), std::string::npos);
	EXPECT_TRUE(handler->turnOrder->isPlayerMakingTurn(RED));
}

TEST_F(TournamentModeTest, ARetriedFightReturnsToTheSameMorning)
{
	humanPlays = true;
	ASSERT_NO_FATAL_FAILURE(begin({2, 4, 6}));
	enterGame();
	handler->onAdvInterfaceReady(RED);
	ASSERT_NO_FATAL_FAILURE(endDay());
	const int mana = heroOf(RED)->getNormalSpellPoints();
	ASSERT_TRUE(handler->queryReply(server->blockingDialogQuery, 1, RED));
	handler->battles->cheatBattleVictory(BLUE);
	ASSERT_TRUE(handler->queryReply(handler->queries->topQuery(RED)->queryID, 1, RED));
	ASSERT_NE(fight(), nullptr) << "fought again by hand";
	EXPECT_TRUE(fight()->isTournamentFight());
	handler->battles->cheatBattleVictory(RED);
	ASSERT_TRUE(handler->queryReply(handler->queries->topQuery(RED)->queryID, 0, RED));
	EXPECT_EQ(gameState()->tournamentMatch->wins(RED), 1);
	EXPECT_EQ(gameState()->tournamentMatch->getAttempts().size(), 1u);
	EXPECT_EQ(heroOf(RED)->getNormalSpellPoints(), mana);
}

TEST_F(TournamentModeTest, TheScoreSurvivesASave)
{
	ASSERT_NO_FATAL_FAILURE(begin({2, 4, 6}));
	enterGame();
	ASSERT_NO_FATAL_FAILURE(playUntil(2));
	handler->battles->cheatBattleVictory(BLUE);
	const auto bytes = gameState()->saveToMemory();
	const auto reload = [&bytes]()
	{
		auto restored = std::make_shared<CGameState>();
		restored->preInit(LIBRARY);
		restored->loadFromMemory(bytes);
		return restored;
	};
	const auto resume = [this](const std::shared_ptr<CGameState> & restored)
	{
		attachHandler(restored);
		handler->turnOrder->addPlayer(RED);
		handler->turnOrder->addPlayer(BLUE);
		handler->start(true);
	};

	// Between fights: the score is kept and the next fight comes on its day.
	const auto between = reload();
	EXPECT_EQ(between->tournamentMatch, gameState()->tournamentMatch);
	resume(between);
	EXPECT_TRUE(between->currentBattles.empty()) << "today's fight is over";
	for(int day = 2; day < 4; ++day)
		for(const auto side : {RED, BLUE})
			ASSERT_TRUE(handler->turnOrder->onPlayerEndsTurn(side));
	ASSERT_EQ(between->currentBattles.size(), 1u);
	handler->battles->cheatBattleVictory(RED);
	EXPECT_EQ(between->tournamentMatch->wins(RED), 1);
	EXPECT_EQ(between->tournamentMatch->wins(BLUE), 1);

	// A fight that is due when the game is loaded starts then.
	const auto morning = reload();
	morning->tournamentMatch.emplace(RED, BLUE, std::vector<int32_t>{2, 4, 6});
	resume(morning);
	ASSERT_EQ(morning->currentBattles.size(), 1u);
	EXPECT_TRUE(morning->currentBattles.front()->isTournamentFight());
	handler->battles->cheatBattleVictory(RED);
	handler.reset();
}

TEST_F(TournamentModeTest, AnOrdinaryMatchHasNoneOfIt)
{
	ASSERT_NO_FATAL_FAILURE(begin({2, 4, 6}, false));
	EXPECT_FALSE(gameState()->tournamentMatch);
	EXPECT_EQ(gameState()->getTournament(), nullptr);
	EXPECT_EQ(gameState()->players.size(), 3u);
	EXPECT_EQ(gameState()->getPlayerState(RED)->getHeroes().size(), 2u);
	EXPECT_TRUE(gameState()->areGovernorsEnabled());
	EXPECT_EQ(gameState()->getSettings().getInteger(EGameSettings::HEROES_PER_PLAYER_ON_MAP_CAP), 8);
}
}
