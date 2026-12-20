/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "RevisedEstatesFixture.h"
#include "../OriginalDataRequirement.h"
#include "../../lib/entities/building/CBuilding.h"
#include "../../lib/entities/hero/NewHorizonsRevisedSpecialties.h"
#include "../../lib/mapObjects/EstatesStewardship.h"
#include "../../lib/mapObjects/GovernorHallEconomy.h"
#include "../../lib/mapObjects/TownIncomeBreakdown.h"
#include "../../lib/mapObjects/TownSpecialization.h"
#include "../../lib/nativeRules/CapturedRulePool.h"
#include "../../server/battles/NewHorizonsRaisedArmy.h"
#include "../../server/processors/TurnOrderProcessor.h"

// Owner decisions of 2026-12-07: Estates policy 3 makes stewards governor-only and
// gives the Stewardship perk a Hall bonus; Clavius's Grave Profiteer replaces Lord
// of the Crypts. Released (policy 2, Lord of the Crypts) captures keep their rules.
// Using-declarations, not a using-directive, keep the estatesTest names inside this
// namespace: a directive would expose them at global scope to the other sources of
// this file's test-build Unity batch.
namespace governorOnlyStewardsTest
{
namespace
{
using estatesTest::PLAYER;
using estatesTest::RevisedFixture;
using estatesTest::creature;
using newHorizonsGovernors::TownIncomeSource;

class GovernorOnlyStewardsFixture : public RevisedFixture
{
protected:
	std::optional<bool> governors = false;

	GovernorOnlyStewardsFixture() { estatesPolicyVersion = 3; }

	void configureWorldInitialization(StartInfo & info, GameRandomizer &) const override
	{
		info.extraOptionsInfo.governors = governors;
	}
	void mapLoaded(CMap * loaded) override
	{
		RevisedFixture::mapLoaded(loaded);
		loaded->overrideGameSetting(EGameSettings::TOWNS_GOVERNORS, JsonNode(true)); // Installed default.
	}
	void startTurn(CGameHandler & handler)
	{
		handler.turnOrder->addPlayer(PLAYER);
		handler.turnOrder->onGameStarted();
	}
	int32_t incomeRow(TownIncomeSource source) const
	{
		int32_t result = 0;
		for(const auto & row : newHorizonsGovernors::townIncomeBreakdown(*town).rows)
			if(row.source == source)
				result += row.amount[EGameResID::GOLD];
		return result;
	}
	int32_t townHallGold() const
	{
		return newHorizonsGovernors::buildingIncome(*town, BuildingID::TOWN_HALL)[EGameResID::GOLD];
	}
};
}

TEST_F(GovernorOnlyStewardsFixture, GovernorsOffHaveNoStewardsIncomeOrAssignments)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	ASSERT_FALSE(gameState()->areGovernorsEnabled());
	GameHandlerTestServer server(gameState(), PLAYER);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(startTurn(handler));
	EXPECT_FALSE(newHorizonsEstates::stewardsAvailable(*gameState()));
	EXPECT_FALSE(newHorizonsEstates::eligibleSteward(first));
	const auto before = town->dailyIncome();
	EXPECT_FALSE(handler.assignTownSteward(town->id, first->id, PLAYER));
	EXPECT_TRUE(gameState()->getPlayerState(PLAYER)->estates.stewards.empty());

	// Even a forged assignment yields no steward, Gold or income line.
	auto & stewards = const_cast<PlayerState *>(gameState()->getPlayerState(PLAYER))->estates.stewards;
	stewards.emplace(town->id, first->id);
	EXPECT_EQ(newHorizonsEstates::townSteward(*town), nullptr);
	EXPECT_EQ(newHorizonsEstates::stewardedTown(*first), nullptr);
	EXPECT_EQ(town->getStewardGoldBeforeHandicap(), 0);
	EXPECT_EQ(town->dailyIncome(), before);
	EXPECT_EQ(incomeRow(TownIncomeSource::STEWARD) + incomeRow(TownIncomeSource::GOVERNOR), 0);
	const_cast<PlayerState *>(gameState()->getPlayerState(PLAYER))->clearInvalidStewards();
	EXPECT_TRUE(stewards.empty());
}

TEST_F(GovernorOnlyStewardsFixture, GovernorsOnKeepResidentGovernorAppointments)
{
	governors = true;
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), PLAYER);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(startTurn(handler));
	EXPECT_TRUE(newHorizonsEstates::stewardsAvailable(*gameState()));
	EXPECT_TRUE(newHorizonsEstates::eligibleSteward(first));
	EXPECT_FALSE(handler.assignTownSteward(town->id, first->id, PLAYER)) << "A governor must be resident";
	town->setVisitingHero(first);
	ASSERT_TRUE(handler.assignTownSteward(town->id, first->id, PLAYER));
	EXPECT_EQ(newHorizonsEstates::townSteward(*town), first);
	EXPECT_EQ(town->getStewardGoldBeforeHandicap(), newHorizonsEstates::CORE_STEWARD_GOLD);
	ASSERT_NO_FATAL_FAILURE(select(first, "taxCollector", "stewardship"));
	EXPECT_EQ(town->getStewardGoldBeforeHandicap(), newHorizonsEstates::STEWARDSHIP_PERK_GOLD);
	EXPECT_EQ(incomeRow(TownIncomeSource::GOVERNOR), newHorizonsEstates::STEWARDSHIP_PERK_GOLD);
}

TEST_F(GovernorOnlyStewardsFixture, StewardshipRaisesVanillaHallGoldOnceWithGovernorsOff)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	town->addBuilding(BuildingID::VILLAGE_HALL);
	town->addBuilding(BuildingID::TOWN_HALL);
	ASSERT_EQ(townHallGold(), 1000);
	const auto without = town->dailyIncome()[EGameResID::GOLD];
	EXPECT_EQ(incomeRow(TownIncomeSource::STEWARDSHIP), 0);
	ASSERT_NO_FATAL_FAILURE(select(first, "taxCollector", "stewardship"));
	EXPECT_EQ(townHallGold(), 1200);
	EXPECT_EQ(incomeRow(TownIncomeSource::STEWARDSHIP), 200);
	EXPECT_EQ(town->dailyIncome()[EGameResID::GOLD], without + 200);
	ASSERT_NO_FATAL_FAILURE(select(second, "taxCollector", "stewardship"));
	EXPECT_EQ(townHallGold(), 1200) << "Holders do not stack";
	EXPECT_EQ(town->dailyIncome()[EGameResID::GOLD], without + 200);
	EXPECT_EQ(newHorizonsGovernors::buildingIncome(*town, BuildingID::TAVERN),
		town->getTown()->buildings.at(BuildingID::TAVERN)->produce) << "Only Halls gain";
	const auto & owner = *gameState()->getPlayerState(PLAYER);
	EXPECT_EQ(newHorizonsEstates::stewardshipHallGold(1004, owner), 200) << "Rounded down";
}

TEST_F(GovernorOnlyStewardsFixture, StewardshipRaisesTheHalvedHallGoldWithGovernorsOn)
{
	governors = true;
	ASSERT_NO_FATAL_FAILURE(startGame());
	ASSERT_EQ(townHallGold(), 500);
	ASSERT_NO_FATAL_FAILURE(select(first, "taxCollector", "stewardship"));
	EXPECT_EQ(townHallGold(), 600);
	EXPECT_EQ(newHorizonsGovernors::buildingIncome(*town, BuildingID::CAPITOL)[EGameResID::GOLD], 2400);
}

namespace
{
class StewardshipHandicapTest : public GovernorOnlyStewardsFixture
{
protected:
	StewardshipHandicapTest() { incomePercent = 50; }
};
}

TEST_F(StewardshipHandicapTest, HallBonusIsAddedBeforeTheIncomeHandicap)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	town->addBuilding(BuildingID::VILLAGE_HALL);
	town->addBuilding(BuildingID::TOWN_HALL);
	ASSERT_NO_FATAL_FAILURE(select(first, "taxCollector", "stewardship"));
	const auto breakdown = newHorizonsGovernors::townIncomeBreakdown(*town);
	ResourceSet beforeHandicap;
	for(const auto & row : breakdown.rows)
		if(row.source != TownIncomeSource::HANDICAP)
			beforeHandicap += row.amount;
	EXPECT_EQ(incomeRow(TownIncomeSource::STEWARDSHIP), 200);
	auto expected = beforeHandicap;
	expected.applyHandicap(50);
	EXPECT_EQ(breakdown.total, expected);
	EXPECT_LT(breakdown.total[EGameResID::GOLD], beforeHandicap[EGameResID::GOLD]);
}

namespace
{
class LegacyStewardshipTest : public GovernorOnlyStewardsFixture
{
protected:
	// A save from before the Off request: Governors disabled by the map, no request.
	LegacyStewardshipTest() { estatesPolicyVersion = 2; governors = std::nullopt; }
	void mapLoaded(CMap * loaded) override
	{
		GovernorOnlyStewardsFixture::mapLoaded(loaded);
		loaded->overrideGameSetting(EGameSettings::TOWNS_GOVERNORS, JsonNode(false));
	}
};

// A beta match from formats 1190 to 1196 started with Governors off: it captured
// policy 2, so its stewards were allowed when it was played.
class OffRequestCoreStewardsTest : public GovernorOnlyStewardsFixture
{
protected:
	OffRequestCoreStewardsTest() { estatesPolicyVersion = 2; }
};
}

TEST_F(GovernorOnlyStewardsFixture, GovernorsOffGiveEveryStewardInterfaceGateNothingToOffer)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	town->setVisitingHero(first);
	// The town window's administration button, the S hotkey, the steward list, the
	// end-of-turn reminder and its Adventure Options checkbox all ask these two.
	EXPECT_FALSE(newHorizonsEstates::stewardsAvailable(*gameState()));
	for(const auto * hero : gameState()->getPlayerState(PLAYER)->getHeroes())
		EXPECT_FALSE(newHorizonsEstates::eligibleSteward(hero)) << hero->id.getNum();
}

TEST_F(OffRequestCoreStewardsTest, AnOffMatchSavedWithAStewardDropsItAndRefusesNewOnes)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	ASSERT_FALSE(gameState()->areGovernorsEnabled());
	EXPECT_FALSE(newHorizonsEstates::stewardsAvailable(*gameState()));
	EXPECT_FALSE(newHorizonsEstates::eligibleSteward(first));
	EXPECT_FALSE(newHorizonsTowns::specialization(*town).has_value());
	const auto before = town->dailyIncome();
	auto * state = const_cast<PlayerState *>(gameState()->getPlayerState(PLAYER));
	state->estates.stewards.emplace(town->id, first->id); // Appointed by the earlier beta.

	CGameState loaded;
	loaded.preInit(LIBRARY);
	ASSERT_NO_THROW(loaded.loadFromMemory(gameState()->saveToMemory()));
	ASSERT_EQ(loaded.getStartInfo()->extraOptionsInfo.governors, std::optional<bool>(false));
	EXPECT_FALSE(newHorizonsEstates::stewardsAvailable(loaded));
	const auto * reloadedTown = loaded.getTown(town->id);
	ASSERT_TRUE(reloadedTown);
	EXPECT_EQ(newHorizonsEstates::townSteward(*reloadedTown), nullptr);
	EXPECT_EQ(reloadedTown->getStewardGoldBeforeHandicap(), 0);
	EXPECT_EQ(reloadedTown->dailyIncome(), before);

	GameHandlerTestServer server(gameState(), PLAYER);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(startTurn(handler));
	town->setVisitingHero(second);
	EXPECT_FALSE(handler.assignTownSteward(town->id, second->id, PLAYER));
	state->clearInvalidStewards();
	EXPECT_TRUE(state->estates.stewards.empty());
}

TEST_F(LegacyStewardshipTest, ReleasedPolicyKeepsCoreStewardsAndTheOldPerkAcrossSaveAndLoad)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	town->addBuilding(BuildingID::VILLAGE_HALL);
	town->addBuilding(BuildingID::TOWN_HALL);
	GameHandlerTestServer server(gameState(), PLAYER);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(startTurn(handler));
	EXPECT_TRUE(newHorizonsEstates::stewardsAvailable(*gameState()));
	ASSERT_NO_FATAL_FAILURE(select(first, "taxCollector", "stewardship"));
	EXPECT_EQ(townHallGold(), 1000) << "Policy 2 Stewardship has no Hall bonus";
	ASSERT_TRUE(handler.assignTownSteward(town->id, first->id, PLAYER)) << "Policy 2 keeps remote stewards";
	EXPECT_EQ(town->getStewardGoldBeforeHandicap(), newHorizonsEstates::STEWARDSHIP_PERK_GOLD);

	CGameState loaded;
	loaded.preInit(LIBRARY);
	ASSERT_NO_THROW(loaded.loadFromMemory(gameState()->saveToMemory()));
	EXPECT_EQ(loaded.getHeroPerkRules()["estatesPolicyVersion"].Integer(), 2);
	EXPECT_TRUE(newHorizonsEstates::stewardsAvailable(loaded));
	const auto * reloadedTown = loaded.getTown(town->id);
	ASSERT_TRUE(reloadedTown);
	EXPECT_EQ(newHorizonsEstates::townSteward(*reloadedTown), loaded.getHero(first->id));
	EXPECT_EQ(newHorizonsGovernors::buildingIncome(*reloadedTown, BuildingID::TOWN_HALL)[EGameResID::GOLD], 1000);
}

TEST(GovernorOnlyStewardFormat, OlderWritersRefuseAndOlderReadersRejectTheNewCaptures)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA(); // Interning the perk rules resolves mod identifiers.
	JsonNode perks(JsonPath::builtin("config/newHorizonsPerks"));
	JsonNode heroes(JsonPath::builtin("config/newHorizonsHeroes"));
	EXPECT_TRUE(newHorizonsHeroes::requiresGovernorOnlyStewardFormat(perks));
	EXPECT_TRUE(newHorizonsHeroes::requiresGovernorOnlyStewardFormat(heroes));
	JsonNode settings;
	settings["heroes"]["newHorizonsPerks"] = perks;
	EXPECT_TRUE(newHorizonsHeroes::requiresGovernorOnlyStewardFormat(settings));
	perks["estatesPolicyVersion"].Integer() = 2;
	heroes["revisedSpecialties"].Struct().erase("graveProfiteer");
	EXPECT_FALSE(newHorizonsHeroes::requiresGovernorOnlyStewardFormat(perks));
	EXPECT_FALSE(newHorizonsHeroes::requiresGovernorOnlyStewardFormat(heroes));

	using nativeRules::CapturedRuleKind;
	for(const auto & [kind, path] : {std::pair{CapturedRuleKind::Perks, "config/newHorizonsPerks"},
		std::pair{CapturedRuleKind::WorldDevelopment, "config/newHorizonsHeroes"}})
	{
		SCOPED_TRACE(path);
		nativeRules::CapturedRulePool pool;
		pool.intern(kind, JsonNode(JsonPath::builtin(path)));
		CMemorySerializer older;
		older.oser.version = ESerializationVersion::NEW_HORIZONS_SUPPORT_MACHINE_MARKERS;
		EXPECT_THROW(pool.serialize(older.oser), std::runtime_error);
		CMemorySerializer current;
		ASSERT_NO_THROW(pool.serialize(current.oser));
		current.iser.version = ESerializationVersion::NEW_HORIZONS_SUPPORT_MACHINE_MARKERS;
		nativeRules::CapturedRulePool forged;
		EXPECT_THROW(forged.serialize(current.iser), std::runtime_error);
	}
}

namespace
{
class GraveProfiteerTest : public GovernorOnlyStewardsFixture
{
protected:
	bool legacyCrypts = false;
	CGHeroInstance * clavius = nullptr;
	CGTownInstance * necropolis = nullptr;

	void mapLoaded(CMap * loaded) override
	{
		GovernorOnlyStewardsFixture::mapLoaded(loaded);
		if(!legacyCrypts)
			return;
		// A released capture: Lord of the Crypts and policy 2 core stewards.
		JsonNode heroes(JsonPath::builtin("config/newHorizonsHeroes"));
		heroes["revisedSpecialties"].Struct().erase("graveProfiteer");
		heroes["revisedSpecialties"]["lordOfTheCrypts"]["skeletonGrowthPerLevel"].Integer() = 1;
		heroes.setOverrideFlag(true); // Replace, rather than merge over, the installed rules.
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, std::move(heroes));
	}
	void startNecropolisGame()
	{
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36).playerActive(PLAYER)
			.town({7, 7, 0}, FactionID::NECROPOLIS, PLAYER).townGarrison({})
			.hero({30, 30, 0}, HeroTypeID(HeroTypeID::decode("core:clavius")), PLAYER)
				.heroGarrison({{creature("core:skeleton"), 1}})
			.hero({30, 26, 0}, HeroTypeID(1), PLAYER).heroGarrison({{creature("core:pikeman"), 1}});
		startWithMap(std::move(builder));
		clavius = findHeroAt({30, 30, 0});
		first = findHeroAt({30, 26, 0});
		necropolis = expectAt<CGTownInstance>({7, 7, 0});
		ASSERT_TRUE(clavius && first && necropolis);
		necropolis->creatures = {{0, {creature("core:skeleton"), creature("core:skeletonWarrior")}}};
	}
	int specialtyGold() const
	{
		int result = 0;
		for(const auto & bonus : clavius->getExportedBonusList())
			if(bonus && bonus->type == BonusType::GENERATE_RESOURCE && bonus->source == BonusSource::HERO_SPECIAL)
				result += bonus->val;
		return result;
	}
	TResource gold() const { return gameState()->getPlayerState(PLAYER)->resources[EGameResID::GOLD]; }
};

class LegacyGraveProfiteerTest : public GraveProfiteerTest
{
protected:
	LegacyGraveProfiteerTest()
	{
		legacyCrypts = true;
		estatesPolicyVersion = 2;
	}
};
}

TEST(GraveProfiteerRules, PercentGrowsByLevelUpToTheCapAndGoldRoundsDown)
{
	const auto rules = newHorizonsHeroes::graveProfiteerRules(JsonNode(JsonPath::builtin("config/newHorizonsHeroes")));
	ASSERT_TRUE(rules.has_value());
	EXPECT_EQ(rules->percentAt(1), 26);
	EXPECT_EQ(rules->percentAt(10), 35);
	EXPECT_EQ(rules->percentAt(25), 50);
	EXPECT_EQ(rules->percentAt(40), 50);
	EXPECT_EQ(newHorizonsHeroes::graveProfiteerGold(35, 30 * 60), 630); // The owner's example.
	EXPECT_EQ(newHorizonsHeroes::graveProfiteerGold(50, 30 * 60), 900);
	EXPECT_EQ(newHorizonsHeroes::graveProfiteerGold(35, 7), 2);
	EXPECT_EQ(newHorizonsHeroes::graveProfiteerGold(35, 0), 0);
	EXPECT_EQ(newHorizonsHeroes::graveProfiteerGold(0, 1800), 0);

	JsonNode invalid(JsonPath::builtin("config/newHorizonsHeroes"));
	invalid["revisedSpecialties"]["graveProfiteer"]["maximumGoldPercent"].Integer() = 10;
	EXPECT_THROW(newHorizonsHeroes::validateRevisedSpecialtiesSerialization(invalid), std::runtime_error);
}

TEST_F(GraveProfiteerTest, RaisedCreaturesPayTheLevelScaledShareOfTheirRecruitGold)
{
	ASSERT_NO_FATAL_FAILURE(startNecropolisGame());
	GameHandlerTestServer server(gameState(), PLAYER);
	CGameHandler handler(server, gameState());
	EXPECT_EQ(specialtyGold(), 0) << "Grave Profiteer retires the flat daily Gold";
	EXPECT_EQ(clavius->getSpecialtyPresentation().name, "Grave Profiteer");
	const auto skeleton = creature("core:skeleton");
	const int64_t cost = skeleton.toCreature()->getRecruitCost(EGameResID::GOLD);
	ASSERT_GT(cost, 0);

	clavius->level = 10;
	newHorizonsNecromancy::RaisedArmyPlan raised{{SlotID(1), skeleton, 30}};
	auto before = gold();
	newHorizonsNecromancy::grantGraveProfiteer(handler, *clavius, raised);
	EXPECT_EQ(gold() - before, cost * 30 * 35 / 100);

	clavius->level = 40;
	before = gold();
	newHorizonsNecromancy::grantGraveProfiteer(handler, *clavius, raised);
	EXPECT_EQ(gold() - before, cost * 30 / 2);

	before = gold();
	newHorizonsNecromancy::grantGraveProfiteer(handler, *clavius, {});
	EXPECT_EQ(gold(), before) << "Nothing raised, nothing earned";
	newHorizonsNecromancy::grantGraveProfiteer(handler, *first, raised);
	EXPECT_EQ(gold(), before) << "Only Clavius profits";
}

TEST_F(GraveProfiteerTest, WorksTheSameWithGovernorsOnAndHasNoStewardGrowth)
{
	governors = true;
	ASSERT_NO_FATAL_FAILURE(startNecropolisGame());
	clavius->level = 10;
	EXPECT_EQ(newHorizonsHeroes::graveProfiteerPercent(*clavius), 35);
	EXPECT_EQ(newHorizonsHeroes::lordOfTheCryptsGrowth(*clavius, *necropolis, 0), 0);
	EXPECT_FALSE(newHorizonsHeroes::benefitsFromStewardship(*clavius, *necropolis));
}

TEST_F(LegacyGraveProfiteerTest, ReleasedCaptureKeepsLordOfTheCryptsAcrossSaveAndLoad)
{
	governors = true;
	ASSERT_NO_FATAL_FAILURE(startNecropolisGame());
	GameHandlerTestServer server(gameState(), PLAYER);
	CGameHandler handler(server, gameState());
	clavius->level = 4;
	EXPECT_EQ(newHorizonsHeroes::graveProfiteerPercent(*clavius), 0);
	EXPECT_EQ(clavius->getSpecialtyPresentation().name, "Lord of the Crypts");
	EXPECT_EQ(newHorizonsHeroes::lordOfTheCryptsGrowth(*clavius, *necropolis, 0), 4);
	const auto before = gold();
	newHorizonsNecromancy::grantGraveProfiteer(handler, *clavius, {{SlotID(1), creature("core:skeleton"), 30}});
	EXPECT_EQ(gold(), before);

	CGameState loaded;
	loaded.preInit(LIBRARY);
	ASSERT_NO_THROW(loaded.loadFromMemory(gameState()->saveToMemory()));
	const auto * reloaded = loaded.getHero(clavius->id);
	ASSERT_TRUE(reloaded);
	EXPECT_EQ(newHorizonsHeroes::graveProfiteerPercent(*reloaded), 0);
	EXPECT_TRUE(newHorizonsHeroes::lordOfTheCryptsRules(reloaded->getPrimaryGrowthRules()).has_value());
}
} // namespace governorOnlyStewardsTest
