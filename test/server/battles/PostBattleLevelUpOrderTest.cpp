/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HeroCommandFixture.h"
#include "../../../lib/gameState/CGameState.h"
#include "../../../lib/mapObjects/CGHeroInstance.h"
#include "../../../lib/networkPacks/PacksForClient.h"
#include "../../../server/CGameHandler.h"
#include "../../../server/battles/BattleProcessor.h"
#include "../../../server/queries/BattleQueries.h"
#include "../../../server/queries/QueriesProcessor.h"
#include "../../../server/queries/VisitQueries.h"

namespace
{
class PacketOrderServer : public RecordingGameServer
{
public:
	std::vector<std::string> order;
	size_t capturedArtifacts = 0;
	/// Reports whether a level-up choice is waiting for either player.
	std::function<bool()> levelUpOffered;

	void applyPack(CPackForClient & pack) override
	{
		// The offer may travel in any of the level-up packets; its waiting query is the common sign.
		if(levelUpOffered && levelUpOffered() && !vstd::contains(order, "level"))
			order.emplace_back("level");
		if(const auto * applied = dynamic_cast<const BattleResultsApplied *>(&pack))
		{
			order.emplace_back("results");
			for(const auto & moved : applied->movingArtifacts)
				capturedArtifacts += moved.artsPack0.size();
		}
		if(dynamic_cast<const BattleEnded *>(&pack))
			order.emplace_back("ended");
		RecordingGameServer::applyPack(pack);
	}
};

/// A hero attacks a hero of another player, wins, captures an artifact and gains a level.
class PostBattleLevelUpOrderTest : public HeroCommandFixture, public testing::WithParamInterface<bool>
{
protected:
	PacketOrderServer orderServer;

	bool levelUpOffered() const
	{
		for(const auto player : {PlayerColor(0), PlayerColor(1)})
			if(const auto top = gameHandler->queries->topQuery(player); top && top->getType() == QueryType::HeroLevelUpDialog)
				return true;
		return false;
	}

	void fightAndAccept(bool attackerWins)
	{
		startGame();
		orderServer.gameState = gameState();
		gameHandler = std::make_shared<CGameHandler>(orderServer, gameState());
		gameHandler->randomizer->setSeed(seed);
		orderServer.levelUpOffered = [this] { return levelUpOffered(); };
		// With both interfaces ready, an emptied query stack resumes pending progression at once.
		for(const auto player : {PlayerColor(0), PlayerColor(1)})
			gameHandler->onAdvInterfaceReady(player);
		auto * winner = attackerWins ? attackerSideHero : defenderSideHero;
		auto * loser = attackerWins ? defenderSideHero : attackerSideHero;
		giveArtifact(loser, ArtifactID(ArtifactID::decode("core:cloverOfFortune")), ArtifactPosition::MISC1);
		winner->exp = 999; // any battle experience reaches level 2
		ASSERT_EQ(winner->level, 1);

		// The attack is a map-object visit of the defending hero, as on the adventure map.
		gameHandler->queries->addQuery(std::make_shared<MapObjectVisitQuery>(gameHandler.get(), defenderSideHero, attackerSideHero));
		startBattle();
		beginCombat();
		auto battleQuery = std::make_shared<CBattleQuery>(gameHandler.get(), battle());
		gameHandler->queries->addQuery(battleQuery);
		gameHandler->battles->cheatBattleVictory(winner->getOwner());
		ASSERT_TRUE(battleQuery->result);
		for(const auto player : {PlayerColor(0), PlayerColor(1)})
		{
			auto dialog = gameHandler->queries->topQuery(player);
			if(dialog && dialog->getType() == QueryType::BattleDialog)
			{
				ASSERT_TRUE(gameHandler->queryReply(dialog->queryID, 0, player));
			}
		}
	}
};
}

// The client shows packets in arrival order. A level-up offered before the results
// left the captured-artifact message queued behind an unanswered query.
TEST_P(PostBattleLevelUpOrderTest, LevelUpIsOfferedAfterTheBattleResultsOfBothPlayersAreApplied)
{
	ASSERT_NO_FATAL_FAILURE(fightAndAccept(GetParam()));
	EXPECT_EQ(orderServer.capturedArtifacts, 1u);
	// No packet between the results and the end of the battle found a level-up waiting.
	ASSERT_GE(orderServer.order.size(), 2u);
	EXPECT_EQ(orderServer.order[0], "results");
	EXPECT_EQ(orderServer.order[1], "ended");
	const auto * winner = GetParam() ? attackerSideHero : defenderSideHero;
	ASSERT_TRUE(levelUpOffered()) << "the level-up is offered once both players hold the results";
	EXPECT_EQ(gameHandler->queries->topQuery(winner->getOwner())->getType(), QueryType::HeroLevelUpDialog);
}
INSTANTIATE_TEST_SUITE_P(EitherWinner, PostBattleLevelUpOrderTest, testing::Bool());
