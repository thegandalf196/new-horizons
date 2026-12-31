/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "RevisedEstatesFixture.h"
#include "../../lib/entities/hero/NewHorizonsRevisedSpecialties.h"
#include "../../lib/entities/faction/CTownHandler.h"
#include "../../lib/mapObjects/EstatesStewardship.h"
#include "../../lib/mapObjects/GovernorResearch.h"
#include "../../server/processors/TurnOrderProcessor.h"

// The tests live in the fixture namespace instead of importing it with a using-directive,
// which would make its PLAYER and creature() ambiguous in a shared Unity batch.
namespace estatesTest
{
namespace
{

/// Estates policy 2: every owned hero may be a steward.
class CoreStewardshipTest : public RevisedFixture
{
protected:
	CoreStewardshipTest()
	{
		estatesPolicyVersion = 2;
	}
};

/// Clavius in a Necropolis town, with a released Lord of the Crypts or a historical specialty capture.
class LordOfTheCryptsTest : public RevisedFixture
{
protected:
	bool historicalSpecialties = false;
	bool governorResearch = false;
	CGHeroInstance * clavius = nullptr;
	CGHeroInstance * other = nullptr;
	CGTownInstance * necropolis = nullptr;
	CGTownInstance * castle = nullptr;

	LordOfTheCryptsTest()
	{
		estatesPolicyVersion = 2;
	}

	void mapLoaded(CMap * loaded) override
	{
		RevisedFixture::mapLoaded(loaded);
		loaded->overrideGameSetting(EGameSettings::TOWNS_GOVERNOR_RESEARCH_POC, JsonNode(governorResearch));
		JsonNode heroes(JsonPath::builtin("config/newHorizonsHeroes"));
		if(historicalSpecialties)
			heroes.Struct().erase("revisedSpecialties");
		else
		{
			// The released capture: Grave Profiteer replaced Lord of the Crypts for new matches.
			heroes["revisedSpecialties"].Struct().erase("graveProfiteer");
			heroes["revisedSpecialties"]["lordOfTheCrypts"]["skeletonGrowthPerLevel"].Integer() = 1;
		}
		heroes.setOverrideFlag(true); // Replace, rather than merge over, the installed rules.
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, std::move(heroes));
	}

	void startNecropolisGame()
	{
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36).playerActive(PLAYER)
			.town({7, 7, 0}, FactionID::NECROPOLIS, PLAYER).townGarrison({})
			.town({7, 20, 0}, FactionID::CASTLE, PLAYER).townGarrison({})
			.hero({30, 30, 0}, HeroTypeID(HeroTypeID::decode("core:clavius")), PLAYER)
				.heroGarrison({{creature("core:skeleton"), 1}})
			.hero({30, 26, 0}, HeroTypeID(1), PLAYER).heroGarrison({{creature("core:pikeman"), 1}});
		startWithMap(std::move(builder));
		clavius = findHeroAt({30, 30, 0});
		other = findHeroAt({30, 26, 0});
		necropolis = expectAt<CGTownInstance>({7, 7, 0});
		castle = expectAt<CGTownInstance>({7, 20, 0});
		ASSERT_TRUE(clavius && other && necropolis && castle);
		necropolis->creatures = {{0, {creature("core:skeleton"), creature("core:skeletonWarrior")}}};
		castle->creatures = {{0, {creature("core:pikeman"), creature("core:halberdier")}}};
	}

	int specialtyGold() const
	{
		int result = 0;
		for(const auto & bonus : clavius->getExportedBonusList())
			if(bonus && bonus->type == BonusType::GENERATE_RESOURCE && bonus->source == BonusSource::HERO_SPECIAL
				&& bonus->sid == BonusSourceID(clavius->getHeroTypeID()))
				result += bonus->val;
		return result;
	}

	int crypts(const CGTownInstance & target) const
	{
		const auto * steward = newHorizonsEstates::townSteward(target);
		return steward ? newHorizonsHeroes::lordOfTheCryptsGrowth(*steward, target, 0) : 0;
	}
};
}

TEST_F(CoreStewardshipTest, AnyOwnedHeroStewardsFor500AndTheStewardshipPerkFor1000)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), PLAYER);
	CGameHandler handler(server, gameState());
	const auto treasury = gameState()->getPlayerState(PLAYER)->resources;
	const auto ordinary = town->dailyIncome()[EGameResID::GOLD];
	EXPECT_TRUE(newHorizonsEstates::eligibleSteward(first));
	ASSERT_TRUE(handler.assignTownSteward(town->id, first->id, PLAYER));
	EXPECT_EQ(newHorizonsEstates::townSteward(*town), first);
	EXPECT_EQ(newHorizonsEstates::stewardedTown(*first), town);
	EXPECT_EQ(town->dailyIncome()[EGameResID::GOLD], ordinary + newHorizonsEstates::CORE_STEWARD_GOLD);
	EXPECT_EQ(gameState()->getPlayerState(PLAYER)->resources, treasury); // Appointment never collects income.
	ASSERT_NO_FATAL_FAILURE(select(second, "taxCollector", "stewardship"));
	ASSERT_TRUE(handler.assignTownSteward(town->id, second->id, PLAYER));
	EXPECT_EQ(newHorizonsEstates::townSteward(*town), second);
	EXPECT_EQ(newHorizonsEstates::stewardedTown(*first), nullptr);
	EXPECT_EQ(town->dailyIncome()[EGameResID::GOLD], ordinary + newHorizonsEstates::STEWARDSHIP_PERK_GOLD);
	ASSERT_TRUE(handler.assignTownSteward(town->id, ObjectInstanceID::NONE, PLAYER));
	EXPECT_EQ(town->dailyIncome()[EGameResID::GOLD], ordinary);
	EXPECT_EQ(gameState()->getPlayerState(PLAYER)->resources, treasury);
}

TEST_F(CoreStewardshipTest, OwnershipLossEndsTheAppointment)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), PLAYER);
	CGameHandler handler(server, gameState());
	ASSERT_TRUE(handler.assignTownSteward(town->id, first->id, PLAYER));
	handler.setOwner(town, PlayerColor::NEUTRAL);
	EXPECT_TRUE(gameState()->getPlayerState(PLAYER)->estates.stewards.empty());
	EXPECT_EQ(newHorizonsEstates::stewardedTown(*first), nullptr);
}

TEST_F(LordOfTheCryptsTest, StewardClaviusAddsOneSkeletonPerLevelToHisNecropolisTown)
{
	ASSERT_NO_FATAL_FAILURE(startNecropolisGame());
	GameHandlerTestServer server(gameState(), PLAYER);
	CGameHandler handler(server, gameState());
	clavius->level = 1;
	const int before = necropolis->getGrowthInfo(0).totalGrowth();
	ASSERT_TRUE(handler.assignTownSteward(necropolis->id, clavius->id, PLAYER));
	EXPECT_EQ(crypts(*necropolis), 1);
	EXPECT_GT(necropolis->getGrowthInfo(0).totalGrowth(), before);
	clavius->level = 20;
	EXPECT_EQ(crypts(*necropolis), 20);
	EXPECT_TRUE(newHorizonsHeroes::benefitsFromStewardship(*clavius, *necropolis));
	EXPECT_FALSE(newHorizonsHeroes::benefitsFromStewardship(*clavius, *castle));
	EXPECT_EQ(newHorizonsHeroes::lordOfTheCryptsGrowth(*clavius, *necropolis, 1), 0); // Only the Skeleton dwelling.
	ASSERT_TRUE(handler.assignTownSteward(castle->id, clavius->id, PLAYER));
	EXPECT_EQ(crypts(*castle), 0);
	EXPECT_EQ(crypts(*necropolis), 0);
	EXPECT_EQ(necropolis->getGrowthInfo(0).totalGrowth(), before);
}

TEST_F(LordOfTheCryptsTest, OtherStewardsAddNoSkeletonGrowth)
{
	ASSERT_NO_FATAL_FAILURE(startNecropolisGame());
	GameHandlerTestServer server(gameState(), PLAYER);
	CGameHandler handler(server, gameState());
	ASSERT_TRUE(handler.assignTownSteward(necropolis->id, other->id, PLAYER));
	EXPECT_EQ(crypts(*necropolis), 0);
	EXPECT_FALSE(newHorizonsHeroes::benefitsFromStewardship(*other, *necropolis));
}

TEST_F(LordOfTheCryptsTest, GovernorClaviusSuppliesWeeklyGrowthOnlyWhileResidentInHisTown)
{
	governorResearch = true;
	ASSERT_NO_FATAL_FAILURE(startNecropolisGame());
	GameHandlerTestServer server(gameState(), PLAYER);
	CGameHandler handler(server, gameState());
	clavius->level = 3;
	const int ordinaryGrowth = necropolis->getGrowthInfo(0).unscaledGrowth();
	const int3 entrance = necropolis->visitablePos();
	handler.changeObjPos(clavius->id, entrance, PLAYER);
	necropolis->setVisitingHero(clavius);
	ASSERT_TRUE(handler.assignTownSteward(necropolis->id, clavius->id, PLAYER));
	EXPECT_EQ(necropolis->getGrowthInfo(0).unscaledGrowth(), ordinaryGrowth + 3);

	necropolis->setVisitingHero(nullptr);
	handler.changeObjPos(clavius->id, entrance + int3(3, 0, 0), PLAYER);
	ASSERT_TRUE(newHorizonsGovernors::isInside(*necropolis, *clavius));
	EXPECT_FALSE(newHorizonsGovernors::isServing(*necropolis));
	EXPECT_EQ(necropolis->getGrowthInfo(0).unscaledGrowth(), ordinaryGrowth);
	handler.changeObjPos(clavius->id, int3(30, 30, 0), PLAYER);
	EXPECT_EQ(necropolis->getGrowthInfo(0).unscaledGrowth(), ordinaryGrowth);
	EXPECT_EQ(newHorizonsEstates::townSteward(*necropolis), clavius);
	handler.changeObjPos(clavius->id, entrance, PLAYER);
	EXPECT_EQ(necropolis->getGrowthInfo(0).unscaledGrowth(), ordinaryGrowth);
	necropolis->setGarrisonedHero(clavius);
	EXPECT_TRUE(newHorizonsGovernors::isServing(*necropolis));
	EXPECT_EQ(necropolis->getGrowthInfo(0).unscaledGrowth(), ordinaryGrowth + 3);
}

TEST_F(LordOfTheCryptsTest, RevisedClaviusNoLongerGeneratesDailyGold)
{
	ASSERT_NO_FATAL_FAILURE(startNecropolisGame());
	EXPECT_EQ(specialtyGold(), 0);
	EXPECT_EQ(clavius->getSpecialtyPresentation().name, "Lord of the Crypts");
}

namespace
{
class HistoricalClaviusTest : public LordOfTheCryptsTest
{
protected:
	HistoricalClaviusTest()
	{
		historicalSpecialties = true;
	}
};
}

TEST_F(HistoricalClaviusTest, HistoricalCaptureKeepsGoldAndAddsNoGrowth)
{
	ASSERT_NO_FATAL_FAILURE(startNecropolisGame());
	GameHandlerTestServer server(gameState(), PLAYER);
	CGameHandler handler(server, gameState());
	EXPECT_EQ(specialtyGold(), 350);
	ASSERT_TRUE(handler.assignTownSteward(necropolis->id, clavius->id, PLAYER));
	EXPECT_EQ(crypts(*necropolis), 0);
}

TEST(RevisedSpecialtyRules, LordOfTheCryptsRowIsStrict)
{
	JsonNode heroes(JsonPath::builtin("config/newHorizonsHeroes"));
	heroes["revisedSpecialties"].Struct().erase("graveProfiteer"); // A released capture.
	heroes["revisedSpecialties"]["lordOfTheCrypts"]["skeletonGrowthPerLevel"].Integer() = 1;
	const auto rules = newHorizonsHeroes::lordOfTheCryptsRules(heroes);
	ASSERT_TRUE(rules.has_value());
	EXPECT_EQ(rules->skeletonGrowthPerLevel, 1);
	auto invalid = heroes;
	invalid["revisedSpecialties"]["lordOfTheCrypts"]["skeletonGrowthPerLevel"].Integer() = 0;
	EXPECT_THROW(newHorizonsHeroes::validateRevisedSpecialtiesSerialization(invalid), std::runtime_error);
	invalid = heroes;
	invalid["revisedSpecialties"]["unknown"].Integer() = 1;
	EXPECT_THROW(newHorizonsHeroes::validateRevisedSpecialtiesSerialization(invalid), std::runtime_error);
	heroes.Struct().erase("revisedSpecialties");
	EXPECT_FALSE(newHorizonsHeroes::lordOfTheCryptsRules(heroes).has_value());
}

namespace
{
class DistrictClaviusTest : public LordOfTheCryptsTest
{
protected:
	void mapLoaded(CMap * loaded) override
	{
		LordOfTheCryptsTest::mapLoaded(loaded);
		loaded->overrideGameSetting(EGameSettings::TOWNS_GOVERNORS, JsonNode(true));
		loaded->overrideGameSetting(EGameSettings::TOWNS_GOVERNOR_RESEARCH_POC, JsonNode(false));
		JsonNode rules;
		rules["projectTrackVersion"].Integer() = 2;
		loaded->overrideGameSetting(EGameSettings::TOWNS_GOVERNOR_RULES, rules);
	}
};
}

TEST_F(DistrictClaviusTest, FreshDistrictGrowthAndGoldUseSavedClaimRatherThanDistanceOrResidence)
{
	ASSERT_NO_FATAL_FAILURE(startNecropolisGame());
	GameHandlerTestServer server(gameState(), PLAYER);
	CGameHandler handler(server, gameState());
	// Restore the full town row shape before first-day growth; higher dwellings stay unbuilt.
	necropolis->creatures.resize(necropolis->getTown()->creatures.size());
	castle->creatures.resize(castle->getTown()->creatures.size());
	handler.onNewTurn();
	handler.turnOrder->addPlayer(PLAYER);
	handler.turnOrder->onGameStarted();
	clavius->level = 3;
	const int ordinaryGrowth = necropolis->getGrowthInfo(0).unscaledGrowth();
	const auto entrance = necropolis->visitablePos();
	handler.changeObjPos(clavius->id, entrance, PLAYER);
	necropolis->setVisitingHero(clavius);
	ASSERT_TRUE(handler.assignTownSteward(necropolis->id, clavius->id, PLAYER));
	const int gold = necropolis->getStewardGoldBeforeHandicap();
	ASSERT_GT(gold, 0);
	necropolis->setVisitingHero(nullptr);
	handler.changeObjPos(clavius->id, entrance + int3(3, 0, 0), PLAYER);
	ASSERT_EQ(map()->governorJurisdictionTown(clavius->visitablePos()), necropolis->id);
	EXPECT_TRUE(newHorizonsGovernors::isServing(*necropolis));
	EXPECT_EQ(necropolis->getGrowthInfo(0).unscaledGrowth(), ordinaryGrowth + 3);
	EXPECT_EQ(necropolis->getStewardGoldBeforeHandicap(), gold);

	necropolis->addBuilding(BuildingID::CASTLE);
	map()->refreshGovernorJurisdiction(necropolis->id);
	const int castleOrdinaryGrowth = necropolis->getGrowthInfo(0).unscaledGrowth() - 3;
	handler.changeObjPos(clavius->id, castle->visitablePos() - int3(0, 4, 0), PLAYER);
	ASSERT_TRUE(newHorizonsGovernors::isInside(*necropolis, *clavius));
	ASSERT_EQ(map()->governorJurisdictionTown(clavius->visitablePos()), castle->id);
	EXPECT_FALSE(newHorizonsGovernors::isServing(*necropolis));
	EXPECT_EQ(necropolis->getGrowthInfo(0).unscaledGrowth(), castleOrdinaryGrowth);
	EXPECT_EQ(necropolis->getStewardGoldBeforeHandicap(), 0);
	EXPECT_EQ(newHorizonsEstates::townSteward(*necropolis), clavius);
	handler.changeObjPos(clavius->id, {30, 30, 0}, PLAYER);
	EXPECT_FALSE(newHorizonsGovernors::isServing(*necropolis));
	EXPECT_EQ(necropolis->getGrowthInfo(0).unscaledGrowth(), castleOrdinaryGrowth);
	EXPECT_EQ(necropolis->getStewardGoldBeforeHandicap(), 0);
}
namespace
{
/// A Vizier's Magi grow in every town of the player.
class VizierTownTest : public RevisedFixture
{
protected:
	void mapLoaded(CMap * loaded) override
	{
		RevisedFixture::mapLoaded(loaded);
		JsonNode heroes(JsonPath::builtin("config/newHorizonsHeroes"));
		heroes.setOverrideFlag(true);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, std::move(heroes));
	}
};

TEST_F(VizierTownTest, MagiGrowHalfAgainAsFast)
{
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36).playerActive(PLAYER)
		.town({7, 7, 0}, FactionID::TOWER, PLAYER).townGarrison({})
		.hero({30, 30, 0}, HeroTypeID(HeroTypeID::decode("core:solmyr")), PLAYER).heroGarrison({{creature("core:gremlin"), 1}});
	startWithMap(std::move(builder));
	auto * hero = findHeroAt({30, 30, 0});
	auto * academy = expectAt<CGTownInstance>({7, 7, 0});
	ASSERT_TRUE(hero && academy);
	for(const auto & [upgrade, percent] : {std::pair("core:mage", 50), std::pair("core:archMage", 50), std::pair("core:masterGremlin", 0)})
	{
		academy->creatures = {{0, {creature(upgrade)}}};
		hero->restoreChampionClass("");
		const auto before = academy->getGrowthInfo(0);
		ASSERT_GT(before.unscaledGrowth(), 1) << upgrade;
		hero->restoreChampionClass("new-horizons:vizier");
		const auto after = academy->getGrowthInfo(0);
		EXPECT_EQ(after.unscaledGrowth(), before.unscaledGrowth() + (before.unscaledGrowth() * percent + 99) / 100) << upgrade;
		EXPECT_EQ(after.totalGrowth() > before.totalGrowth(), percent > 0) << upgrade;
	}
}
}
} // namespace estatesTest
