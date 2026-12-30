/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "RevisedEstatesFixture.h"

#include "../../lib/entities/hero/NewHorizonsDungeonAdventureSpecialties.h"
#include "../../lib/mapObjects/CRewardableObject.h"
#include "../../lib/serializer/CLoadFile.h"
#include "../../lib/serializer/CSaveFile.h"
#include "../../lib/texts/CGeneralTextHandler.h"

namespace estatesTest::weeklyStructuresTest
{
namespace
{
const PlayerColor RIVAL(1);

/// Keeps what the simulation tells and pays the players.
class RecordingServer : public GameHandlerTestServer
{
public:
	std::vector<InfoWindow> windows;
	std::vector<std::pair<PlayerColor, ResourceSet>> payments;

	using GameHandlerTestServer::GameHandlerTestServer;

	void applyPack(CPackForClient & pack) override
	{
		if(const auto * window = dynamic_cast<const InfoWindow *>(&pack))
			windows.push_back(*window);
		if(const auto * change = dynamic_cast<const SetResources *>(&pack); change && change->mode == ChangeValueMode::RELATIVE)
			payments.emplace_back(change->player, change->res);
		GameHandlerTestServer::applyPack(pack);
	}

	int paid(PlayerColor player, const ResourceSet & amount) const
	{
		return static_cast<int>(std::ranges::count(payments, std::make_pair(player, amount)));
	}
};

class WeeklyStructuresTest : public RevisedFixture
{
protected:
	CGHeroInstance * damacon = nullptr;
	CGHeroInstance * rival = nullptr;
	CRewardableObject * wheel = nullptr;
	CRewardableObject * mill = nullptr;
	CRewardableObject * garden = nullptr;
	EMapDifficulty difficulty = EMapDifficulty::NORMAL;
	std::unique_ptr<RecordingServer> server;
	std::unique_ptr<CGameHandler> handler;

	Services * gameServices() override { return LIBRARY; }

	void configurePlayer(PlayerSettings & settings) const override
	{
		RevisedFixture::configurePlayer(settings);
		if(settings.color == RIVAL)
			settings.connectedPlayerIDs.clear(); // A computer player.
	}

	void begin()
	{
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36).playerActive(PLAYER).playerActive(RIVAL)
			.town({7, 7, 0}, FactionID::CASTLE, PLAYER).townGarrison({})
			.town({7, 31, 0}, FactionID::CASTLE, RIVAL).townGarrison({})
			.hero({30, 30, 0}, HeroTypeID(0), PLAYER).heroGarrison({{creature("core:pikeman"), 1}})
			.hero({30, 26, 0}, HeroTypeID(HeroTypeID::decode("core:damacon")), PLAYER).heroGarrison({{creature("core:pikeman"), 1}})
			.hero({30, 22, 0}, HeroTypeID(1), RIVAL).heroGarrison({{creature("core:pikeman"), 1}})
			.plainObject({16, 10, 0}, Obj::WATER_WHEEL)
			.plainObject({16, 16, 0}, Obj::WINDMILL)
			.plainObject({16, 22, 0}, Obj::MYSTICAL_GARDEN);
		startWithMap(std::move(builder), difficulty);
		first = findHeroAt({30, 30, 0});
		damacon = findHeroAt({30, 26, 0});
		rival = findHeroAt({30, 22, 0});
		for(auto * object : findAll<CRewardableObject>())
		{
			if(object->ID == Obj::WATER_WHEEL)
				wheel = object;
			if(object->ID == Obj::WINDMILL)
				mill = object;
			if(object->ID == Obj::MYSTICAL_GARDEN)
				garden = object;
		}
		ASSERT_TRUE(first && damacon && rival && wheel && mill && garden);
		// Damacon starts with Tax Collector. The tests give it to whom they want.
		const_cast<newHorizonsHeroes::PerkState &>(damacon->getPerkState()).replaceSelected({});
		server = std::make_unique<RecordingServer>(gameState(), PLAYER);
		handler = std::make_unique<CGameHandler>(*server, gameState());
		handler->onNewTurn(); // day 1
		ASSERT_EQ(gameState()->getCalendar().getCurrentDay(), 1);
	}

	/// Resources that the visit gives to the player of the hero.
	ResourceSet visit(const CRewardableObject * structure, const CGHeroInstance * hero)
	{
		const auto before = gameState()->getPlayerState(hero->getOwner())->resources;
		handler->objectVisited(structure, hero);
		return gameState()->getPlayerState(hero->getOwner())->resources - before;
	}

	void nextWeek()
	{
		do
			handler->onNewTurn();
		while(gameState()->getCalendar().getDayOfWeek() != 1);
	}

	static ResourceSet gold(int amount)
	{
		ResourceSet result;
		result[EGameResID::GOLD] = amount;
		return result;
	}
};
}

TEST_F(WeeklyStructuresTest, StartNeutralAndTheFirstVisitRaisesTheFlagAndPays)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	for(auto * structure : {wheel, mill, garden})
	{
		EXPECT_EQ(structure->getOwner(), PlayerColor::NEUTRAL);
		EXPECT_NE(structure->asOwnable(), nullptr);
		EXPECT_FALSE(structure->wasVisited(PLAYER));
		const auto expected = structure->configuration.info.at(structure == wheel ? 1 : 0).reward.resources;
		EXPECT_EQ(visit(structure, first), expected);
		EXPECT_EQ(structure->getOwner(), PLAYER);
		EXPECT_EQ(structure->getPaidThisWeek(), expected);
		EXPECT_TRUE(structure->wasVisited(PLAYER));
		EXPECT_FALSE(structure->wasVisited(RIVAL));
		EXPECT_TRUE(visit(structure, first).empty());
	}
	EXPECT_EQ(wheel->getPaidThisWeek(), gold(500));
}

TEST_F(WeeklyStructuresTest, EveryWeekPaysTheOwnerOnceWithoutTheIncomeHandicap)
{
	incomePercent = 50;
	ASSERT_NO_FATAL_FAILURE(begin());
	visit(wheel, first);
	visit(mill, first);
	for(int week = 0; week < 2; ++week)
	{
		server->payments.clear();
		nextWeek();
		EXPECT_EQ(server->paid(PLAYER, gold(1000)), 1);
		EXPECT_EQ(server->paid(PLAYER, mill->getPaidThisWeek()), 1);
		EXPECT_EQ(wheel->getPaidThisWeek(), gold(1000));
		EXPECT_TRUE(visit(wheel, first).empty());
	}
	EXPECT_TRUE(garden->getPaidThisWeek().empty()); // Nobody owns it.
	EXPECT_EQ(garden->getOwner(), PlayerColor::NEUTRAL);
}

TEST_F(WeeklyStructuresTest, ARetakenStructurePaysNobodyTwiceInAWeek)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	visit(wheel, first);
	EXPECT_TRUE(visit(wheel, rival).empty());
	EXPECT_EQ(wheel->getOwner(), RIVAL);
	EXPECT_TRUE(visit(wheel, first).empty());
	EXPECT_TRUE(visit(wheel, rival).empty());
	server->payments.clear();
	nextWeek();
	EXPECT_EQ(server->paid(RIVAL, gold(1000)), 1);
	EXPECT_EQ(server->paid(PLAYER, gold(1000)), 0);
	EXPECT_TRUE(visit(wheel, first).empty());
	EXPECT_EQ(wheel->getOwner(), PLAYER);
}

TEST_F(WeeklyStructuresTest, AFlagLostToNobodyLeavesThePaymentForTheNextVisitor)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	visit(wheel, first);
	handler->setOwner(wheel, PlayerColor::NEUTRAL);
	EXPECT_TRUE(visit(wheel, rival).empty()); // Already paid this week.
	handler->setOwner(wheel, PlayerColor::NEUTRAL);
	nextWeek();
	EXPECT_EQ(visit(wheel, rival), gold(1000));
}

TEST_F(WeeklyStructuresTest, AnEliminatedOwnerLeavesItUnownedAndNothingIsDelivered)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	visit(wheel, rival);
	ASSERT_EQ(wheel->getOwner(), RIVAL);
	handler->setOwner(expectAt<CGTownInstance>({7, 31, 0}), PLAYER);
	handler->removeObject(rival, PLAYER); // The last thing the rival had.
	ASSERT_EQ(gameState()->getPlayerState(RIVAL)->status, EPlayerStatus::LOSER);
	EXPECT_EQ(wheel->getOwner(), PlayerColor::NEUTRAL);
	server->payments.clear();
	nextWeek();
	EXPECT_EQ(server->paid(RIVAL, gold(1000)), 0);
	EXPECT_EQ(server->paid(PLAYER, gold(1000)), 0);
	EXPECT_TRUE(wheel->getPaidThisWeek().empty());
	EXPECT_EQ(visit(wheel, first), gold(1000));
}

TEST_F(WeeklyStructuresTest, AComputerPlayerGetsNoMultiplierOfDifficultyOrHandicap)
{
	incomePercent = 150;
	difficulty = EMapDifficulty::IMPOSSIBLE;
	ASSERT_NO_FATAL_FAILURE(begin());
	ASSERT_FALSE(gameState()->getPlayerState(RIVAL)->isHuman());
	visit(wheel, rival);
	visit(mill, rival);
	server->payments.clear();
	nextWeek();
	EXPECT_EQ(server->paid(RIVAL, gold(1000)), 1);
	const auto rolled = mill->configuration.info.front().reward.resources;
	EXPECT_EQ(server->paid(RIVAL, rolled), 1);
}

TEST_F(WeeklyStructuresTest, TaxCollectorTakesTheDifferenceOncePerWeek)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	select(first, "taxCollector");
	EXPECT_EQ(visit(wheel, first), gold(750)); // The visit that raises the flag has the full bonus.
	EXPECT_TRUE(visit(wheel, first).empty());
	nextWeek();
	EXPECT_EQ(wheel->getPaidThisWeek(), gold(1000));
	EXPECT_EQ(visit(wheel, first), gold(500));
	EXPECT_TRUE(visit(wheel, first).empty());
	EXPECT_EQ(wheel->getPaidThisWeek(), gold(1000));

	const auto delivered = mill->getPaidThisWeek();
	EXPECT_TRUE(delivered.empty());
	visit(mill, damacon);
	const auto paid = mill->getPaidThisWeek();
	EXPECT_EQ(visit(mill, first), newHorizonsEstates::visitReward(paid, first) - paid);
}

TEST_F(WeeklyStructuresTest, GoldSnifferFollowsTheSameRuleAndBothStack)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	visit(wheel, first);
	nextWeek();
	const auto sniffed = newHorizonsHeroes::goldSnifferBonus(gold(1000), damacon, Obj::WATER_WHEEL);
	ASSERT_TRUE(sniffed.nonZero());
	EXPECT_EQ(visit(wheel, damacon), sniffed);
	EXPECT_TRUE(visit(wheel, damacon).empty());

	// Another hero may still take the other bonus of the week.
	select(first, "taxCollector");
	EXPECT_EQ(visit(wheel, first), gold(500));

	nextWeek();
	select(damacon, "taxCollector");
	EXPECT_EQ(visit(wheel, damacon), sniffed + gold(500));
	EXPECT_TRUE(visit(wheel, damacon).empty());
	EXPECT_TRUE(visit(wheel, first).empty());
}

TEST_F(WeeklyStructuresTest, TheOwnerReadsWhatWasDeliveredAndARivalDoesNot)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	EXPECT_NE(wheel->getHoverText(PLAYER).toString(LIBRARY->generaltexth.get()).find("Unowned"), std::string::npos);
	visit(wheel, first);
	server->windows.clear();
	nextWeek();
	EXPECT_NE(wheel->getHoverText(PLAYER).toString(LIBRARY->generaltexth.get()).find("1000"), std::string::npos);
	EXPECT_EQ(wheel->getHoverText(RIVAL).toString(LIBRARY->generaltexth.get()).find("1000"), std::string::npos);
	EXPECT_NE(wheel->getPopupText(RIVAL).toString(LIBRARY->generaltexth.get()).find("already paid"), std::string::npos);
	EXPECT_NE(mill->getPopupText(RIVAL).toString(LIBRARY->generaltexth.get()).find("not paid yet"), std::string::npos);
}

TEST_F(WeeklyStructuresTest, ASaveInTheMiddleOfAWeekKeepsTheFlagAndThePayment)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	visit(wheel, first);
	nextWeek();
	select(first, "taxCollector");
	visit(wheel, first);
	auto copy = CMemorySerializer::deepCopyShared(*wheel, gameState().get());
	EXPECT_EQ(copy->getOwner(), PLAYER);
	EXPECT_EQ(copy->getPaidThisWeek(), gold(1000));
	EXPECT_TRUE(copy->isWeeklyStructure());
	EXPECT_NE(copy->asOwnable(), nullptr);
}

TEST_F(WeeklyStructuresTest, AnOlderSaveHoldsThemUnowned)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	visit(wheel, first);
	wheel->setOwner(PlayerColor::UNFLAGGABLE); // As an older game stored it.
	CMemorySerializer wire;
	wire.oser.version = ESerializationVersion::NEW_HORIZONS_OUTFITS;
	wire.iser.version = ESerializationVersion::NEW_HORIZONS_OUTFITS;
	wire.iser.cb = gameState().get();
	wire.oser & *wheel;
	CRewardableObject restored(gameState().get());
	wire.iser & restored;
	EXPECT_TRUE(restored.isWeeklyStructure());
	EXPECT_EQ(restored.getOwner(), PlayerColor::NEUTRAL);
	EXPECT_TRUE(restored.getPaidThisWeek().empty());
}

TEST_F(WeeklyStructuresTest, TheOwnerWatchesTwoTilesAround)
{
	ASSERT_NO_FATAL_FAILURE(begin());
	auto & watch = gameState()->sightWatch;
	watch.start(*gameState(), SightWatch::Stage::COUNT);
	const auto team = [this](PlayerColor player) { return gameState()->players.at(player).team; };
	const auto place = wheel->visitablePos();
	const int3 edge = place + int3(2, 0, 0);
	const int3 outside = place + int3(3, 0, 0);
	EXPECT_EQ(wheel->getSightRadius(), 2);
	EXPECT_EQ(watch.watchers(team(PLAYER), place), 0);

	visit(wheel, first);
	EXPECT_EQ(watch.watchers(team(PLAYER), edge), 1);
	EXPECT_EQ(watch.watchers(team(PLAYER), outside), 0);
	visit(wheel, rival);
	EXPECT_EQ(watch.watchers(team(PLAYER), edge), 0);
	EXPECT_EQ(watch.watchers(team(RIVAL), edge), 1);
	visit(wheel, first);
	EXPECT_EQ(watch.watchers(team(PLAYER), edge), 1);
	EXPECT_EQ(watch.rebuild(*gameState()), 0);
}
}
