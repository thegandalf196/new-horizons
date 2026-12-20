/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../mock/GameHandlerTestServer.h"
#include "../mock/TinyMapGameTest.h"
#include "battles/FullGameSnapshotTypes.h"
#include "../../lib/CPlayerState.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/GameSettings.h"
#include "../../lib/IGameSettings.h"
#include "../../lib/bonuses/Bonus.h"
#include "../../lib/entities/building/CBuilding.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/GovernorFoundry.h"
#include "../../lib/mapObjects/GovernorProjectExpansion.h"
#include "../../lib/mapObjects/GovernorResearch.h"
#include "../../lib/mapObjects/GovernorTerrainEconomy.h"
#include "../../lib/mapObjects/SkeletonTransformer.h"
#include "../../lib/mapObjects/TownIncomeBreakdown.h"
#include "../../lib/modding/CModHandler.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include "../../server/CGameHandler.h"
#include "../../server/GovernorExpansionService.h"
#include "../../server/processors/TurnOrderProcessor.h"
#include "../ReleasedEstatesCaptures.h"

namespace
{
using namespace newHorizonsGovernors;

constexpr PlayerColor expansionOwner(0);
constexpr PlayerColor expansionEnemy(1);
const int3 expansionTownPosition{10, 10, 0};
const int3 expansionSecondTownPosition{10, 26, 0};
const int3 expansionGovernorPosition{24, 24, 0};
const int3 expansionVisitorPosition{24, 27, 0};

constexpr auto previousSaveFormat = static_cast<ESerializationVersion>(
	static_cast<int>(ESerializationVersion::NEW_HORIZONS_GOVERNOR_PROJECT_EXPANSION) - 1);

class GovernorProjectExpansionTest : public TinyMapGameTest
{
protected:
	CGTownInstance * town = nullptr;
	CGTownInstance * secondTown = nullptr;
	CGHeroInstance * governor = nullptr;
	CGHeroInstance * visitor = nullptr;
	bool expansion = true;
	JsonNode extraRules;

	Services * gameServices() override { return LIBRARY; }

	void SetUp() override
	{
		TinyMapGameTest::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires New Horizons content";
	}

	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		loaded->overrideGameSetting(EGameSettings::TOWNS_GOVERNORS, JsonNode(true));
		loaded->overrideGameSetting(EGameSettings::TOWNS_GOVERNOR_RESEARCH_POC, JsonNode(false));
		JsonNode rules;
		rules["projectTrackVersion"].Integer() = 2;
		rules["baseWork"].Integer() = 1000;
		rules["interregnumDays"].Integer() = 0;
		rules["terrainProvisioningVersion"].Integer() = 1;
		if(expansion)
			rules["projectExpansionVersion"].Integer() = 1;
		if(extraRules.isStruct())
			for(const auto & [key, value] : extraRules.Struct())
				rules[key] = value;
		loaded->overrideGameSetting(EGameSettings::TOWNS_GOVERNOR_RULES, rules);
		if(!expansion)
			testReleasedCaptures::useReleasedEstatesAndSpecialties(*loaded); // Released saves predate both.
	}

	void startGame(FactionID faction = FactionID::TOWER)
	{
		const CreatureID troops(CreatureID::decode("core:gremlin"));
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36, false).playerActive(expansionOwner).playerActive(expansionEnemy)
			.town(expansionTownPosition, faction, expansionOwner).townGarrison({})
			.town(expansionSecondTownPosition, FactionID::TOWER, expansionOwner).townGarrison({})
			.town({31, 31, 0}, FactionID::CASTLE, expansionEnemy).townGarrison({})
			.hero(expansionGovernorPosition, HeroTypeID(HeroTypeID::decode("core:solmyr")), expansionOwner)
				.heroExperience(0).heroGarrison({{troops, 1}})
			.hero(expansionVisitorPosition, HeroTypeID(HeroTypeID::decode("core:nagash")), expansionOwner)
				.heroExperience(0).heroGarrison({{troops, 5}, {troops, 1}});
		startWithMap(std::move(builder));
		town = expectAt<CGTownInstance>(expansionTownPosition);
		secondTown = expectAt<CGTownInstance>(expansionSecondTownPosition);
		governor = findHeroAt(expansionGovernorPosition);
		visitor = findHeroAt(expansionVisitorPosition);
		ASSERT_TRUE(town && secondTown && governor && visitor);
		ASSERT_EQ(projectExpansionEnabled(*town->cb), expansion);
	}

	void appoint(CGameHandler & handler)
	{
		handler.onNewTurn();
		handler.turnOrder->addPlayer(expansionOwner);
		handler.turnOrder->addPlayer(expansionEnemy);
		handler.turnOrder->onGameStarted();
		handler.changeObjPos(governor->id, town->visitablePos(), expansionOwner);
		town->setVisitingHero(governor);
		ASSERT_TRUE(handler.assignTownSteward(town->id, governor->id, expansionOwner));
	}

	/// Moves the governor to a claimed tile so the town's visiting slot is free for others.
	void campInside(CGameHandler & handler)
	{
		for(const auto & position : map()->governorJurisdictionTiles(town->id))
			if(isFertileGovernorTile(*town, position))
			{
				town->setVisitingHero(nullptr);
				handler.changeObjPos(governor->id, position, expansionOwner);
				return;
			}
		FAIL() << "No open claimed tile";
	}

	void advanceToNextWeek(CGameHandler & handler)
	{
		const auto week = foundryWeek(gameState()->getCalendar());
		while(foundryWeek(gameState()->getCalendar()) == week)
			handler.onNewTurn();
	}

	std::vector<int3> paintShoreline(size_t wanted)
	{
		std::vector<int3> water;
		for(const auto & position : map()->governorJurisdictionTiles(town->id))
		{
			if(!isFertileGovernorTile(*town, position) || terrainEligibleTiles(*town, ProjectType::FISHERY) >= static_cast<int>(wanted))
				continue;
			const int before = terrainEligibleTiles(*town, ProjectType::FISHERY);
			map()->getTile(position).terrainType = ETerrainId::WATER;
			if(terrainEligibleTiles(*town, ProjectType::FISHERY) <= before)
				map()->getTile(position).terrainType = ETerrainId::GRASS;
			else
				water.push_back(position);
		}
		return water;
	}

	static ResourceSet plenty()
	{
		ResourceSet result;
		for(int resource = 0; resource < 7; ++resource)
			result[GameResID(resource)] = 100000;
		return result;
	}

	std::shared_ptr<CGameState> reload()
	{
		auto restored = std::make_shared<CGameState>();
		restored->preInit(LIBRARY);
		restored->loadFromMemory(gameState()->saveToMemory());
		return restored;
	}
};
}

TEST_F(GovernorProjectExpansionTest, QuotesFollowCapturedRowsAndStopAtTheCapturedMaximumRank)
{
	extraRules["taxReformQuote"].Vector() = {JsonNode(500), JsonNode(1), JsonNode(2), JsonNode(100), JsonNode(50), JsonNode(2)};
	ASSERT_NO_FATAL_FAILURE(startGame());
	const auto tax = projectQuote(*town, ProjectType::TAX_REFORM, town->id);
	ASSERT_TRUE(tax);
	EXPECT_EQ(tax->targetLevel, 1);
	EXPECT_EQ(tax->cost[GameResID::GOLD], 500);
	EXPECT_EQ(tax->cost[GameResID::WOOD], 1);
	EXPECT_EQ(tax->cost[GameResID::ORE], 2);
	EXPECT_EQ(tax->requiredWork, 150 * WORK_SCALE);
	EXPECT_EQ(tax->dailyIncomeIncrease[GameResID::GOLD], 100);
	map()->storeGovernorProjectRank(ProjectType::TAX_REFORM, town->id, 1);
	const auto second = projectQuote(*town, ProjectType::TAX_REFORM, town->id);
	ASSERT_TRUE(second);
	EXPECT_EQ(second->cost[GameResID::GOLD], 1000);
	EXPECT_EQ(second->requiredWork, 200 * WORK_SCALE);
	map()->storeGovernorProjectRank(ProjectType::TAX_REFORM, town->id, 2);
	EXPECT_FALSE(projectQuote(*town, ProjectType::TAX_REFORM, town->id));
	EXPECT_EQ(maximumLevel(*town, ProjectType::TAX_REFORM), 2);

	const auto works = projectQuote(*town, ProjectType::PUBLIC_WORKS, town->id);
	ASSERT_TRUE(works);
	EXPECT_EQ(works->cost[GameResID::GOLD], 3000);
	map()->storeGovernorProjectRank(ProjectType::PUBLIC_WORKS, town->id, 1);
	EXPECT_FALSE(projectQuote(*town, ProjectType::PUBLIC_WORKS, town->id));

	// Site requirements: a Marketplace, a Blacksmith, a Necropolis Transformer, claimed woodland.
	town->removeBuilding(BuildingID::MARKETPLACE);
	town->removeBuilding(BuildingID::BLACKSMITH);
	EXPECT_FALSE(projectQuote(*town, ProjectType::COMMODITY_EXCHANGE, town->id));
	EXPECT_FALSE(projectQuote(*town, ProjectType::ARMORY_DRILLS, town->id));
	EXPECT_FALSE(projectQuote(*town, ProjectType::OSSUARY_RITES, town->id));
	EXPECT_FALSE(projectQuote(*town, ProjectType::FORESTRY, town->id));
	town->addBuilding(BuildingID::MARKETPLACE);
	town->addBuilding(BuildingID::BLACKSMITH);
	EXPECT_TRUE(projectQuote(*town, ProjectType::COMMODITY_EXCHANGE, town->id));
	const auto drills = projectQuote(*town, ProjectType::ARMORY_DRILLS, town->id);
	ASSERT_TRUE(drills);
	EXPECT_EQ(drills->cost[GameResID::ORE], 5);
	// A project never targets another town or carries a spell.
	EXPECT_FALSE(projectQuote(*town, ProjectType::TAX_REFORM, secondTown->id));
	EXPECT_FALSE(projectQuote(*town, ProjectType::COMMODITY_EXCHANGE, town->id, SpellID::MAGIC_ARROW));
}

TEST_F(GovernorProjectExpansionTest, TaxReformHasItsOwnIncomeLineOnlyWhileTheGovernorServes)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), expansionOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(appoint(handler));
	map()->storeGovernorProjectRank(ProjectType::TAX_REFORM, town->id, 3);
	EXPECT_EQ(taxReformDailyGold(*town), 300);
	ResourceSet taxes;
	for(const auto & row : townIncomeBreakdown(*town).rows)
		if(row.source == TownIncomeSource::TAX_REFORM)
			taxes += row.amount;
	EXPECT_EQ(taxes[GameResID::GOLD], 300);

	town->setVisitingHero(nullptr);
	handler.changeObjPos(governor->id, expansionGovernorPosition, expansionOwner);
	ASSERT_NE(map()->governorJurisdictionTown(expansionGovernorPosition), town->id);
	EXPECT_EQ(taxReformDailyGold(*town), 0);
	for(const auto & row : townIncomeBreakdown(*town).rows)
		EXPECT_NE(row.source, TownIncomeSource::TAX_REFORM);
}

TEST_F(GovernorProjectExpansionTest, PublicWorksAddsOneWeeklyOrderThatRefusedBuildsDoNotSpend)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), expansionOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(appoint(handler));
	const int ordinary = gameState()->getSettings().getInteger(EGameSettings::TOWNS_BUILDINGS_PER_TURN_CAP);
	map()->storeGovernorProjectRank(ProjectType::PUBLIC_WORKS, town->id, 1);
	EXPECT_EQ(dailyBuildingOrderCap(*town), ordinary + 1);

	town->built = ordinary;
	EXPECT_TRUE(nextBuildingUsesPublicWorks(*town));
	BuildingID target = BuildingID::NONE;
	BuildingID refused = BuildingID::NONE;
	handler.giveResources(expansionOwner, plenty());
	for(const auto & [id, building] : town->getTown()->buildings)
	{
		const auto state = gameState()->canBuildStructure(town, id);
		if(state == EBuildingState::ALLOWED && building->mode == CBuilding::BUILD_NORMAL && target == BuildingID::NONE)
			target = id;
		else if(state == EBuildingState::PREREQUIRES && refused == BuildingID::NONE)
			refused = id;
	}
	ASSERT_NE(target, BuildingID::NONE);
	ASSERT_NE(refused, BuildingID::NONE);
	// A refused order keeps the extra order.
	EXPECT_FALSE(handler.buildStructure(town->id, refused));
	const auto week = foundryWeek(gameState()->getCalendar());
	EXPECT_EQ(map()->governorWeeklyAllowanceUsed(ProjectType::PUBLIC_WORKS, town->id, week), 0);
	EXPECT_TRUE(handler.buildStructure(town->id, target));
	EXPECT_EQ(town->built, ordinary + 1);
	EXPECT_EQ(map()->governorWeeklyAllowanceUsed(ProjectType::PUBLIC_WORKS, town->id, week), 1);
	EXPECT_EQ(dailyBuildingOrderCap(*town), ordinary);
	EXPECT_THROW(map()->spendGovernorWeeklyAllowance(ProjectType::PUBLIC_WORKS, town->id, week, 1), std::runtime_error);

	handler.onNewTurn();
	EXPECT_EQ(dailyBuildingOrderCap(*town), ordinary);
	ASSERT_NO_FATAL_FAILURE(advanceToNextWeek(handler));
	// The weekly order does not accumulate.
	EXPECT_EQ(dailyBuildingOrderCap(*town), ordinary + 1);
}

TEST_F(GovernorProjectExpansionTest, CommodityExchangeImprovesOnlyThisTownsQuotesUnderTheCap)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), expansionOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(appoint(handler));
	town->addBuilding(BuildingID::MARKETPLACE);
	secondTown->addBuilding(BuildingID::MARKETPLACE);
	const double before = town->getResourceExchangeEffectiveness(GameResID::WOOD, GameResID::ORE);
	const double other = secondTown->getResourceExchangeEffectiveness(GameResID::WOOD, GameResID::ORE);
	map()->storeGovernorProjectRank(ProjectType::COMMODITY_EXCHANGE, town->id, 1);
	EXPECT_EQ(commodityExchangeMarkets(*town), 1);
	EXPECT_NEAR(town->getResourceExchangeEffectiveness(GameResID::WOOD, GameResID::ORE),
		std::min(before + 0.05, 0.5), 1e-9);
	EXPECT_NEAR(secondTown->getResourceExchangeEffectiveness(GameResID::WOOD, GameResID::ORE), other, 1e-9);
	town->removeBuilding(BuildingID::MARKETPLACE);
	EXPECT_EQ(commodityExchangeMarkets(*town), 0);
}

TEST_F(GovernorProjectExpansionTest, ForestryDiscountsWoodByClaimedTreesAndRankCappedByTheQuotedWood)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), expansionOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(appoint(handler));
	EXPECT_EQ(woodlandTiles(*town), 0);
	int planted = 0;
	for(const auto & position : map()->governorJurisdictionTiles(town->id))
	{
		if(planted == 8 || !isFertileGovernorTile(*town, position))
			continue;
		auto tree = std::make_shared<CGObjectInstance>(gameState().get());
		tree->ID = Obj::PINE_TREES;
		tree->id = ObjectInstanceID(static_cast<si32>(map()->objects.size()));
		map()->objects.push_back(tree);
		map()->getTile(position).blockingObjects.push_back(tree->id);
		++planted;
	}
	ASSERT_EQ(planted, 8);
	EXPECT_EQ(woodlandTiles(*town), 8);
	const auto quote = projectQuote(*town, ProjectType::FORESTRY, town->id);
	ASSERT_TRUE(quote);
	EXPECT_EQ(quote->constructionWoodDiscountIncrease, 1);
	EXPECT_EQ(forestryWoodDiscount(*town, 5), 2); // two steps of four tiles, below the rank
	map()->storeGovernorProjectRank(ProjectType::FORESTRY, town->id, 5);
	ResourceSet cost;
	cost[GameResID::WOOD] = 5;
	cost[GameResID::GOLD] = 1000;
	EXPECT_EQ(applyForestryConstructionDiscount(*town, cost)[GameResID::WOOD], 3);
	cost[GameResID::WOOD] = 1;
	EXPECT_EQ(applyForestryConstructionDiscount(*town, cost)[GameResID::WOOD], 0);
	EXPECT_EQ(applyForestryConstructionDiscount(*town, cost)[GameResID::GOLD], 1000);
}

TEST_F(GovernorProjectExpansionTest, RevisedFisheryGrowsCoreLinesInsteadOfEarningGold)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), expansionOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(appoint(handler));
	const auto water = paintShoreline(12);
	ASSERT_GE(terrainEligibleTiles(*town, ProjectType::FISHERY), 12);
	const auto quote = projectQuote(*town, ProjectType::FISHERY, town->id);
	ASSERT_TRUE(quote);
	EXPECT_TRUE(quote->dailyIncomeIncrease.empty());
	map()->storeGovernorProjectRank(ProjectType::FISHERY, town->id, 2);
	EXPECT_EQ(fisheryGrowthStep(*town, 2), 2);
	EXPECT_EQ(fisheryGrowthStep(*town, 1), 1);
	EXPECT_EQ(terrainDailyGold(*town), 0);
	const CreatureID gremlin(CreatureID::decode("core:gremlin"));
	const CreatureID titan(CreatureID::decode("core:titan"));
	EXPECT_EQ(fisheryCreatureGrowth(*town, gremlin), 2);
	EXPECT_EQ(fisheryCreatureGrowth(*town, titan), 0);
	for(const auto & row : townIncomeBreakdown(*town).rows)
		EXPECT_NE(row.source, TownIncomeSource::FISHERY);
}

TEST_F(GovernorProjectExpansionTest, ArmoryDrillsOneHeroPerWeekWithoutStackingAndExpireAfterBattleOrWeek)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), expansionOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(appoint(handler));
	town->addBuilding(BuildingID::BLACKSMITH);
	map()->storeGovernorProjectRank(ProjectType::ARMORY_DRILLS, town->id, 2);
	ASSERT_NO_FATAL_FAILURE(campInside(handler));
	ASSERT_TRUE(canWorkOnProject(*town));
	const int attack = visitor->getPrimSkillLevel(PrimarySkill::ATTACK);

	// The governor is never drilled.
	EXPECT_FALSE(canDrillHero(*town, *governor));
	handler.changeObjPos(visitor->id, town->visitablePos(), expansionOwner);
	handler.heroVisitCastle(town, visitor);
	EXPECT_TRUE(hasArmoryDrill(*visitor));
	EXPECT_EQ(visitor->getPrimSkillLevel(PrimarySkill::ATTACK), attack + 2);
	const auto week = foundryWeek(gameState()->getCalendar());
	EXPECT_EQ(map()->governorWeeklyAllowanceUsed(ProjectType::ARMORY_DRILLS, town->id, week), 1);
	// A repeated visit neither stacks nor spends again.
	drillHero(handler, *town, *visitor);
	EXPECT_EQ(visitor->getPrimSkillLevel(PrimarySkill::ATTACK), attack + 2);
	EXPECT_EQ(map()->governorWeeklyAllowanceUsed(ProjectType::ARMORY_DRILLS, town->id, week), 1);

	auto restored = reload();
	EXPECT_EQ(restored->getMap().governorWeeklyAllowanceUsed(ProjectType::ARMORY_DRILLS, town->id, week), 1);
	EXPECT_TRUE(hasArmoryDrill(*restored->getHero(visitor->id)));

	ASSERT_NO_FATAL_FAILURE(advanceToNextWeek(handler));
	// The week's end removed the old drill; a hero standing in town at dawn receives the new one.
	EXPECT_TRUE(hasArmoryDrill(*visitor));
	EXPECT_EQ(visitor->getPrimSkillLevel(PrimarySkill::ATTACK), attack + 2);
	EXPECT_EQ(map()->governorWeeklyAllowanceUsed(ProjectType::ARMORY_DRILLS, town->id, foundryWeek(gameState()->getCalendar())), 1);
}

TEST_F(GovernorProjectExpansionTest, ScriptoriumCopiesOnlySpellsResearchedAtAnotherOwnedGuild)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), expansionOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(appoint(handler));
	for(auto * guild : {town, secondTown})
		guild->addBuilding(BuildingID::MAGES_GUILD_1);
	const auto research = candidates(*town);
	ASSERT_FALSE(research.empty());
	EXPECT_TRUE(scriptoriumCandidates(*town).empty());
	const auto spell = research.front();
	EXPECT_FALSE(projectQuote(*town, ProjectType::SCRIPTORIUM, town->id, spell));
	secondTown->governorResearch.completed.insert(spell);
	EXPECT_TRUE(scriptoriumSource(*town, spell));
	const auto copies = scriptoriumCandidates(*town);
	EXPECT_NE(std::ranges::find(copies, spell), copies.end());
	const auto quote = projectQuote(*town, ProjectType::SCRIPTORIUM, town->id, spell);
	ASSERT_TRUE(quote);
	const int level = town->cb->getSpellLevel(spell);
	EXPECT_EQ(quote->targetLevel, level);
	EXPECT_EQ(quote->cost[GameResID::GOLD], 500 * level);
	EXPECT_EQ(quote->requiredWork, (200 + 100 * (level - 1)) * WORK_SCALE);
	EXPECT_FALSE(projectQuote(*town, ProjectType::SCRIPTORIUM, town->id, SpellID::NONE));

	handler.giveResources(expansionOwner, quote->cost);
	ASSERT_TRUE(handler.commissionGovernorProject(town->id, ProjectType::SCRIPTORIUM, town->id, spell, expansionOwner));
	for(int day = 0; day < 20 && !town->governorResearch.completed.contains(spell); ++day)
		handler.onNewTurn();
	EXPECT_TRUE(town->governorResearch.completed.contains(spell));
	EXPECT_FALSE(projectQuote(*town, ProjectType::SCRIPTORIUM, town->id, spell));
}

TEST_F(GovernorProjectExpansionTest, OssuaryRitesConvertsTheWeeklyAllowanceAtFullValue)
{
	ASSERT_NO_FATAL_FAILURE(startGame(FactionID::NECROPOLIS));
	GameHandlerTestServer server(gameState(), expansionOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(appoint(handler));
	town->addBuilding(BuildingID::SPECIAL_3);
	if(!town->allowsTrade(EMarketMode::CREATURE_UNDEAD))
		GTEST_SKIP() << "Necropolis content has no Skeleton Transformer";
	const auto quote = projectQuote(*town, ProjectType::OSSUARY_RITES, town->id);
	ASSERT_TRUE(quote);
	EXPECT_EQ(quote->nextCapacity, 120);
	map()->storeGovernorProjectRank(ProjectType::OSSUARY_RITES, town->id, 2);
	EXPECT_EQ(ossuaryRitesRemaining(*town), 240);

	const std::array slots{SlotID(0)};
	const auto ordinary = newHorizonsSkeletonTransformer::plan(*visitor, slots, *town->cb);
	const auto rites = newHorizonsSkeletonTransformer::plan(*visitor, slots, *town->cb, 240);
	ASSERT_GT(ordinary.sacrificedHitPoints, 0);
	EXPECT_EQ(rites.losslessHitPoints, std::min<int64_t>(240, ordinary.sacrificedHitPoints));
	EXPECT_GE(rites.convertedHitPoints, ordinary.convertedHitPoints);
	EXPECT_EQ(rites.convertedHitPoints, rites.losslessHitPoints
		+ (ordinary.sacrificedHitPoints - rites.losslessHitPoints) * ordinary.convertedHitPoints / ordinary.sacrificedHitPoints);

	spendOssuaryAllowance(handler, *town, 200);
	EXPECT_EQ(ossuaryRitesRemaining(*town), 40);
	EXPECT_THROW(map()->spendGovernorWeeklyAllowance(ProjectType::OSSUARY_RITES, town->id,
		foundryWeek(gameState()->getCalendar()), 41), std::runtime_error);
}

TEST_F(GovernorProjectExpansionTest, ExpansionStateSurvivesReloadAndOlderWritersRefuseIt)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), expansionOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(appoint(handler));
	map()->storeGovernorProjectRank(ProjectType::TAX_REFORM, town->id, 2);
	map()->storeGovernorProjectRank(ProjectType::PUBLIC_WORKS, town->id, 1);
	spendWeeklyAllowance(handler, *town, ProjectType::PUBLIC_WORKS, 1);
	const auto week = foundryWeek(gameState()->getCalendar());

	auto restored = reload();
	const auto * restoredTown = restored->getTown(town->id);
	ASSERT_NE(restoredTown, nullptr);
	EXPECT_TRUE(projectExpansionEnabled(*restoredTown->cb));
	EXPECT_EQ(currentLevel(*restoredTown, ProjectType::TAX_REFORM), 2);
	EXPECT_EQ(restored->getMap().governorWeeklyAllowanceUsed(ProjectType::PUBLIC_WORKS, town->id, week), 1);

	CMemorySerializer older;
	older.oser.version = previousSaveFormat;
	EXPECT_THROW(older.oser & *gameState(), std::runtime_error);
	EXPECT_TRUE(older.extractBuffer().empty());

	// Capture keeps the completed ranks with the town; they idle until the new owner's governor serves.
	town->setVisitingHero(nullptr);
	handler.changeObjPos(governor->id, expansionGovernorPosition, expansionOwner);
	handler.setOwner(town, expansionEnemy);
	EXPECT_EQ(currentLevel(*town, ProjectType::TAX_REFORM), 2);
	EXPECT_EQ(taxReformDailyGold(*town), 0);
	EXPECT_EQ(map()->governorWeeklyAllowanceUsed(ProjectType::PUBLIC_WORKS, town->id, week), 1);

	// Removing the town object drops its expansion ranks and receipts.
	map()->removeGovernorFoundry(town->id);
	EXPECT_EQ(map()->governorWeeklyAllowanceUsed(ProjectType::PUBLIC_WORKS, town->id, week), 0);
	EXPECT_EQ(currentLevel(*town, ProjectType::TAX_REFORM), 0);
}

TEST_F(GovernorProjectExpansionTest, ReleasedRulesKeepTheGoldFisheryAndOfferNoExpansionProjects)
{
	expansion = false;
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), expansionOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(appoint(handler));
	paintShoreline(6);
	map()->storeGovernorProjectRank(ProjectType::FISHERY, town->id, 1);
	EXPECT_GT(terrainDailyGold(*town), 0);
	EXPECT_EQ(fisheryCreatureGrowth(*town, CreatureID(CreatureID::decode("core:gremlin"))), 0);
	for(const auto type : {ProjectType::TAX_REFORM, ProjectType::PUBLIC_WORKS, ProjectType::COMMODITY_EXCHANGE,
		ProjectType::FORESTRY, ProjectType::ARMORY_DRILLS, ProjectType::OSSUARY_RITES})
		EXPECT_FALSE(projectQuote(*town, type, town->id)) << static_cast<int>(type);
	EXPECT_TRUE(scriptoriumCandidates(*town).empty());
	handler.giveResources(expansionOwner, plenty());
	EXPECT_FALSE(handler.commissionGovernorProject(town->id, ProjectType::TAX_REFORM, town->id, SpellID::NONE, expansionOwner));
	const int ordinary = gameState()->getSettings().getInteger(EGameSettings::TOWNS_BUILDINGS_PER_TURN_CAP);
	EXPECT_EQ(dailyBuildingOrderCap(*town), ordinary);

	// A released save format still writes and reloads this match, with the Gold Fishery intact.
	CMemorySerializer older;
	older.oser.version = previousSaveFormat;
	ASSERT_NO_THROW(older.oser & *gameState());
	auto restored = std::make_shared<CGameState>();
	restored->preInit(LIBRARY);
	ASSERT_NO_THROW(restored->loadReplaySnapshot(ReplayPayload(older.extractBuffer(), previousSaveFormat)));
	const auto * restoredTown = restored->getTown(town->id);
	ASSERT_NE(restoredTown, nullptr);
	EXPECT_FALSE(projectExpansionEnabled(*restoredTown->cb));
	EXPECT_EQ(currentLevel(*restoredTown, ProjectType::FISHERY), 1);
}

TEST_F(GovernorProjectExpansionTest, OlderWritersRefuseCapturedExpansionRulesEvenWithoutProjects)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	CMemorySerializer older;
	older.oser.version = previousSaveFormat;
	EXPECT_THROW(older.oser & *gameState(), std::runtime_error);
	EXPECT_TRUE(older.extractBuffer().empty());
}
