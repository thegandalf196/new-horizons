/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
// The slot that a town Artifact Merchant keeps each week for a combination artifact of its owner.
#include "StdInc.h"
#include "RevisedEstatesFixture.h"
#include "../serializer/UndeadArmyMarks.h"

#include "../../lib/callback/CCallback.h"
#include "../../lib/entities/artifact/ArtifactCollections.h"
#include "../../lib/entities/artifact/CArtHandler.h"
#include "../../lib/mapObjects/MerchantReservation.h"
#include "../../lib/mapping/CMap.h"
#include "../../lib/serializer/CMemorySerializer.h"

namespace estatesTest
{
namespace
{
const PlayerColor RIVAL(1);

class MerchantReservationTest : public RevisedFixture
{
protected:
	CGTownInstance * secondTown = nullptr;
	bool ruleOn = true;
	std::unique_ptr<GameHandlerTestServer> server;
	std::unique_ptr<CGameHandler> handler;

	void mapLoaded(CMap * loaded) override
	{
		RevisedFixture::mapLoaded(loaded);
		JsonNode rule;
		rule.Bool() = ruleOn;
		loaded->overrideGameSetting(EGameSettings::ARTIFACTS_MERCHANTS_STOCK_COLLECTIONS, rule);
	}

	void startTowns()
	{
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36).playerActive(PLAYER).playerActive(RIVAL)
			.town({7, 7, 0}, FactionID::DUNGEON, PLAYER).townGarrison({})
			.town({17, 7, 0}, FactionID::DUNGEON, RIVAL).townGarrison({})
			.hero({30, 30, 0}, HeroTypeID(0), PLAYER).heroGarrison({{creature("core:pikeman"), 1}})
			.hero({30, 26, 0}, HeroTypeID(1), PLAYER).heroGarrison({{creature("core:pikeman"), 1}});
		startWithMap(std::move(builder));
		first = findHeroAt({30, 30, 0});
		second = findHeroAt({30, 26, 0});
		town = expectAt<CGTownInstance>({7, 7, 0});
		secondTown = expectAt<CGTownInstance>({17, 7, 0});
		ASSERT_TRUE(first && second && town && secondTown);
		for(auto * merchant : {town, secondTown})
		{
			merchant->addBuilding(BuildingID::SPECIAL_1);
			ASSERT_TRUE(merchant->availableModes().contains(EMarketMode::RESOURCE_ARTIFACT));
		}
		server = std::make_unique<GameHandlerTestServer>(gameState(), PLAYER);
		handler = std::make_unique<CGameHandler>(*server, gameState());
		handler->onNewTurn(); // day 1, when the shared stock is rolled
		stock({"core:centaurAxe", "core:blackshardOfTheDeadKnight", "core:shieldOfTheDwarvenLords", "core:targOfTheRampagingOgre",
			"core:breastplateOfPetrifiedWood", "core:ribCage", "core:scalesOfTheGreaterBasilisk"});
		ASSERT_TRUE(artifactCollections::started({first, second}).empty());
	}

	static ArtifactID item(const std::string & name)
	{
		return ArtifactID(ArtifactID::decode(name));
	}

	void stock(const std::vector<std::string> & names)
	{
		auto & arts = gameState()->getMap().townMerchantArtifacts;
		arts.clear();
		for(const auto & name : names)
		{
			arts.push_back(item(name));
			ASSERT_TRUE(arts.back().hasValue()) << name;
		}
	}

	void give(CGHeroInstance * hero, const std::string & name)
	{
		ASSERT_TRUE(handler->giveHeroNewArtifact(hero, item(name), ArtifactPosition::BACKPACK_START)) << name;
	}

	/// Goes to the first day of the next week.
	void nextWeek()
	{
		gameState()->day += 7 - gameState()->getCalendar().getDayOfWeek();
		handler->onNewTurn();
		ASSERT_EQ(gameState()->getCalendar().getDayOfWeek(), 1);
	}

	std::vector<ArtifactID> offers(const CGTownInstance * merchant) const
	{
		std::vector<ArtifactID> result;
		for(const auto & entry : merchant->availableItemsIds(EMarketMode::RESOURCE_ARTIFACT))
			result.push_back(entry.as<ArtifactID>());
		return result;
	}

	void expectOrdinary(const CGTownInstance * merchant) const
	{
		EXPECT_FALSE(merchant->getMerchantReservation().isActive());
		EXPECT_EQ(offers(merchant), gameState()->getMap().townMerchantArtifacts);
	}

	void expectKept(const CGTownInstance * merchant, const std::string & part, const std::string & combination, int slot = 0) const
	{
		const auto & kept = merchant->getMerchantReservation();
		EXPECT_EQ(kept.slot, slot);
		EXPECT_EQ(kept.artifact, item(part));
		EXPECT_EQ(kept.combination, item(combination));
		auto expected = gameState()->getMap().townMerchantArtifacts;
		expected.at(slot) = item(part);
		EXPECT_EQ(offers(merchant), expected);
	}
};
}

TEST_F(MerchantReservationTest, NothingStartedLeavesEverySlotOrdinary)
{
	ASSERT_NO_FATAL_FAILURE(startTowns());
	ASSERT_NO_FATAL_FAILURE(nextWeek());
	expectOrdinary(town);
	expectOrdinary(secondTown);
}

TEST_F(MerchantReservationTest, KeepsAPartOfTheClosestCombinationForItsOwner)
{
	ASSERT_NO_FATAL_FAILURE(startTowns());
	give(first, "core:lionsShieldOfCourage"); // one of six
	give(first, "core:ringOfVitality");
	give(second, "core:vialOfLifeblood"); // two of three, on two heroes
	const auto started = artifactCollections::started({first, second});
	ASSERT_EQ(started.size(), 2u);
	EXPECT_EQ(started[0].combination, item("core:elixirOfLife"));
	EXPECT_EQ(started[0].held.size(), 2u);
	EXPECT_EQ(started[0].missing, std::vector<ArtifactID>{item("core:ringOfLife")});
	EXPECT_EQ(started[1].combination, item("core:angelicAlliance"));
	EXPECT_EQ(started[1].missing.size(), 5u);

	expectOrdinary(town);
	ASSERT_NO_FATAL_FAILURE(nextWeek());
	expectKept(town, "core:ringOfLife", "core:elixirOfLife");
	expectOrdinary(secondTown); // the rival has started nothing
}

TEST_F(MerchantReservationTest, TiesAndPartsFollowTheOrderOfTheIds)
{
	ASSERT_NO_FATAL_FAILURE(startTowns());
	give(first, "core:charmOfMana");
	give(first, "core:ringOfVitality");
	ASSERT_NO_FATAL_FAILURE(nextWeek());
	const auto started = artifactCollections::started({first, second});
	ASSERT_EQ(started.size(), 2u);
	EXPECT_LT(started[0].combination, started[1].combination);
	EXPECT_EQ(started[0].combination, item("core:elixirOfLife"));
	EXPECT_EQ(town->getMerchantReservation().artifact, std::min(item("core:ringOfLife"), item("core:vialOfLifeblood")));
}

TEST_F(MerchantReservationTest, SkipsPartsThatTheMapForbids)
{
	ASSERT_NO_FATAL_FAILURE(startTowns());
	give(first, "core:ringOfVitality");
	gameState()->getMap().allowedArtifact.erase(item("core:ringOfLife"));
	ASSERT_NO_FATAL_FAILURE(nextWeek());
	expectKept(town, "core:vialOfLifeblood", "core:elixirOfLife");
	gameState()->getMap().allowedArtifact.erase(item("core:vialOfLifeblood"));
	ASSERT_NO_FATAL_FAILURE(nextWeek());
	expectOrdinary(town);
}

TEST_F(MerchantReservationTest, PassesOverCombinationsWithoutAPartForSale)
{
	ASSERT_NO_FATAL_FAILURE(startTowns());
	give(first, "core:ringOfVitality");
	give(first, "core:vialOfLifeblood"); // one part missing
	give(second, "core:charmOfMana"); // two parts missing
	give(second, "core:skullHelmet"); // three parts missing
	auto & allowed = gameState()->getMap().allowedArtifact;
	allowed.erase(item("core:ringOfLife"));
	ASSERT_NO_FATAL_FAILURE(nextWeek());
	const auto mana = std::min(item("core:talismanOfMana"), item("core:mysticOrbOfMana"));
	EXPECT_EQ(town->getMerchantReservation().artifact, mana);
	EXPECT_EQ(town->getMerchantReservation().combination, item("core:wizardsWell"));

	allowed.erase(item("core:talismanOfMana"));
	allowed.erase(item("core:mysticOrbOfMana"));
	ASSERT_NO_FATAL_FAILURE(nextWeek());
	EXPECT_EQ(town->getMerchantReservation().artifact, item("core:blackshardOfTheDeadKnight"));
	EXPECT_EQ(town->getMerchantReservation().combination, item("core:armorOfTheDamned"));

	for(const auto * part : {"core:blackshardOfTheDeadKnight", "core:shieldOfTheYawningDead", "core:ribCage"})
		allowed.erase(item(part));
	ASSERT_NO_FATAL_FAILURE(nextWeek());
	expectOrdinary(town);
}

TEST_F(MerchantReservationTest, AnAssembledItemStartsNothing)
{
	ASSERT_NO_FATAL_FAILURE(startTowns());
	give(first, "core:elixirOfLife");
	EXPECT_TRUE(artifactCollections::started({first, second}).empty());
	ASSERT_NO_FATAL_FAILURE(nextWeek());
	expectOrdinary(town);
}

TEST_F(MerchantReservationTest, APartInTheSharedStockKeepsItsPlace)
{
	ASSERT_NO_FATAL_FAILURE(startTowns());
	give(first, "core:skullHelmet");
	ASSERT_NO_FATAL_FAILURE(nextWeek());
	expectKept(town, "core:blackshardOfTheDeadKnight", "core:armorOfTheDamned", 1);
}

TEST_F(MerchantReservationTest, TheChoiceStaysForTheWeekThroughMovesReloadsAndConquest)
{
	ASSERT_NO_FATAL_FAILURE(startTowns());
	give(first, "core:ringOfVitality");
	give(first, "core:vialOfLifeblood");
	ASSERT_NO_FATAL_FAILURE(nextWeek());
	expectKept(town, "core:ringOfLife", "core:elixirOfLife");

	// The kingdom finds and loses parts in the middle of the week.
	give(second, "core:ringOfLife");
	handler->removeArtifact(ArtifactLocation(first->id, first->getArtPos(item("core:ringOfVitality"), false)));
	handler->onNewTurn();
	expectKept(town, "core:ringOfLife", "core:elixirOfLife");

	CGameState restored;
	restored.preInit(LIBRARY);
	restored.loadFromMemory(gameState()->saveToMemory());
	EXPECT_EQ(restored.getTown(town->id)->getMerchantReservation(), town->getMerchantReservation());

	handler->setOwner(town, RIVAL);
	expectKept(town, "core:ringOfLife", "core:elixirOfLife");
	ASSERT_NO_FATAL_FAILURE(nextWeek());
	expectOrdinary(town);
}

TEST_F(MerchantReservationTest, ASaleEmptiesOnlyTheKeptSlotOfThatTown)
{
	ASSERT_NO_FATAL_FAILURE(startTowns());
	give(first, "core:ringOfVitality");
	give(first, "core:vialOfLifeblood");
	ASSERT_NO_FATAL_FAILURE(nextWeek());
	const auto shared = gameState()->getMap().townMerchantArtifacts;

	CCallback view(gameState(), PLAYER, nullptr);
	auto forSale = view.getArtifactMerchantOffers(town, first);
	ASSERT_EQ(forSale.size(), shared.size());
	EXPECT_EQ(forSale[0].artifact, item("core:ringOfLife"));
	EXPECT_TRUE(forSale[0].reserved);
	EXPECT_FALSE(forSale[1].reserved);
	EXPECT_TRUE(view.getArtifactMerchantOffers(secondTown, first).empty());
	ASSERT_EQ(view.getStartedCollections().size(), 1u);

	ResourceSet price;
	price[EGameResID::GOLD] = forSale[0].goldPrice;
	setResources(*handler, price);
	EXPECT_FALSE(handler->buyArtifact(town, first, GameResID(EGameResID::GOLD), shared[0])) << "the kept slot covers it";
	ASSERT_TRUE(handler->buyArtifact(town, first, GameResID(EGameResID::GOLD), item("core:ringOfLife")));
	EXPECT_TRUE(gameState()->getPlayerState(PLAYER)->resources.empty());
	EXPECT_TRUE(first->hasArt(item("core:ringOfLife")));
	EXPECT_EQ(gameState()->getMap().townMerchantArtifacts, shared);
	EXPECT_FALSE(offers(town)[0].hasValue());
	EXPECT_EQ(view.getArtifactMerchantOffers(town, first).size(), shared.size() - 1);
	setResources(*handler, price);
	EXPECT_FALSE(handler->buyArtifact(town, first, GameResID(EGameResID::GOLD), item("core:ringOfLife")));

	// The collection is complete now, so the next week brings the ordinary slot back.
	ASSERT_NO_FATAL_FAILURE(nextWeek());
	expectOrdinary(town);
}

TEST_F(MerchantReservationTest, TheRuleCanBeSwitchedOff)
{
	ruleOn = false;
	ASSERT_NO_FATAL_FAILURE(startTowns());
	give(first, "core:ringOfVitality");
	ASSERT_NO_FATAL_FAILURE(nextWeek());
	expectOrdinary(town);
}

TEST_F(MerchantReservationTest, AnOlderSaveHasOrdinarySlotsUntilTheNextWeek)
{
	ASSERT_NO_FATAL_FAILURE(startTowns());
	give(first, "core:ringOfVitality");
	ASSERT_NO_FATAL_FAILURE(nextWeek());
	ASSERT_TRUE(town->getMerchantReservation().isActive());
	historicalWorldTest::dropUndeadArmyMarks(*gameState());
	const auto older = ESerializationVersion::NEW_HORIZONS_TOURNAMENT;
	CMemorySerializer memory;
	memory.oser.version = older;
	memory.oser & *gameState();
	CGameState restored;
	restored.preInit(LIBRARY);
	restored.loadReplaySnapshot(ReplayPayload{memory.extractBuffer(), older});
	const auto * loaded = restored.getTown(town->id);
	ASSERT_NE(loaded, nullptr);
	EXPECT_FALSE(loaded->getMerchantReservation().isActive());
}
}
