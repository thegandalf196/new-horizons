/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../mock/TinyMapGameTest.h"
#include "../mock/GameHandlerTestServer.h"
#include "battles/FullGameSnapshotTypes.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/IGameSettings.h"
#include "../../lib/callback/GameRandomizer.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/GovernorFactionProjects.h"
#include "../../lib/mapObjects/GovernorFactionFocus.h"
#include "../../lib/mapObjects/EstatesStewardship.h"
#include "../../lib/mapObjects/HouseOfWisdomStock.h"
#include "../../lib/mapObjects/TownBuildingInstance.h"
#include "../../lib/modding/CModHandler.h"
#include "../../lib/networkPacks/GovernorProjectPacks.h"
#include "../../lib/spells/NewHorizonsMagic.h"
#include "../../lib/spells/CSpellHandler.h"
#include "../../lib/spells/CSpell.h"
#include "../../server/CGameHandler.h"
#include "../../server/GovernorFactionProjectService.h"
#include "../../server/processors/TurnOrderProcessor.h"

namespace
{
using namespace newHorizonsGovernors;
const PlayerColor owner(0);
const PlayerColor opponent(1);

class GovernorFactionProjectsTest : public TinyMapGameTest
{
protected:
	CGTownInstance * town = nullptr;
	CGHeroInstance * governor = nullptr;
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
		JsonNode rules;
		rules["projectTrackVersion"].Integer() = 2;
		loaded->overrideGameSetting(EGameSettings::TOWNS_GOVERNOR_RULES, rules);
	}

	void startGame(FactionID faction, BuildingID building)
	{
		const CreatureID gremlin(CreatureID::decode("core:gremlin"));
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36).playerActive(owner).playerActive(opponent)
			.town({8, 10, 0}, faction, owner).townGarrison({})
			.town({31, 31, 0}, FactionID::CASTLE, opponent).townGarrison({})
			.hero({25, 25, 0}, HeroTypeID(HeroTypeID::decode("core:solmyr")), owner)
				.heroExperience(0).heroGarrison({{gremlin, 1}}).heroSpells({})
			.hero({30, 28, 0}, HeroTypeID(0), opponent).heroGarrison({{gremlin, 1}})
			.dwelling({11, 10, 0}, MapObjectSubID(56), owner)
			.dwelling({11, 14, 0}, MapObjectSubID(56), owner);
		startWithMap(std::move(builder));
		town = expectAt<CGTownInstance>({8, 10, 0});
		governor = findHeroAt({25, 25, 0});
		ASSERT_TRUE(town && governor);
		town->addBuilding(building);
	}

	void appoint(CGameHandler & handler)
	{
		handler.onNewTurn();
		handler.turnOrder->addPlayer(owner);
		handler.turnOrder->addPlayer(opponent);
		handler.turnOrder->onGameStarted();
		handler.changeObjPos(governor->id, town->visitablePos(), owner);
		town->setVisitingHero(governor);
		ASSERT_TRUE(handler.assignTownSteward(town->id, governor->id, owner));
		ASSERT_TRUE(canWorkOnProject(*town));
	}

	void depart(CGameHandler & handler)
	{
		town->setVisitingHero(nullptr);
		handler.changeObjPos(governor->id, {25, 25, 0}, owner);
		ASSERT_FALSE(canWorkOnProject(*town));
	}
};
}

TEST_F(GovernorFactionProjectsTest, LibraryResearchAndReservoirPauseWhenGovernorLeavesDistrict)
{
	ASSERT_NO_FATAL_FAILURE(startGame(FactionID::TOWER, BuildingID::SPECIAL_3));
	town->addBuilding(BuildingID::SPECIAL_4);
	GameHandlerTestServer server(gameState(), owner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(appoint(handler));
	for(int rank = 1; rank <= 5; ++rank)
	{
		map()->storeGovernorProjectRank(ProjectType::LIBRARY_OBSERVATORY, town->id, rank);
		map()->storeGovernorProjectRank(ProjectType::ARCANE_RESERVOIR, town->id, rank);
		EXPECT_EQ(factionResearchWorkBonusPercent(*town), 10 * rank);
		EXPECT_EQ(factionReservoirBuffer(*town), 50 + 10 * rank);
	}
	EXPECT_FALSE(factionProjectQuote(*town, ProjectType::ARCANE_RESERVOIR));
	EXPECT_FALSE(factionProjectQuote(*town, ProjectType::MYSTIC_POND));
	ASSERT_NO_FATAL_FAILURE(depart(handler));
	EXPECT_EQ(factionResearchWorkBonusPercent(*town), 0);
	EXPECT_EQ(factionReservoirBuffer(*town), 50);
}

TEST_F(GovernorFactionProjectsTest, PondRanksAddRealWeeklyResourcesAndPreserveBaselineOutsideClaim)
{
	ASSERT_NO_FATAL_FAILURE(startGame(FactionID::RAMPART, BuildingID::SPECIAL_1));
	GameHandlerTestServer server(gameState(), owner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(appoint(handler));
	map()->storeGovernorProjectRank(ProjectType::MYSTIC_POND, town->id, 5);
	gameState()->day = 7;
	const auto before = gameState()->getPlayerState(owner)->resources;
	const auto daily = gameState()->getPlayerState(owner)->dailyResourceIncome();
	handler.onNewTurn();
	EXPECT_EQ(town->newHorizonsMysticPondResources.size(), 7u);
	const auto after = gameState()->getPlayerState(owner)->resources;
	int gained = 0;
	for(const auto resource : {GameResID::MERCURY, GameResID::SULFUR, GameResID::CRYSTAL, GameResID::GEMS})
		gained += after[resource] - before[resource] - daily[resource];
	EXPECT_EQ(gained, 7);
	ASSERT_NO_FATAL_FAILURE(depart(handler));
	EXPECT_EQ(factionMysticPondPicks(*town), 2);
}

TEST_F(GovernorFactionProjectsTest, ReservoirAwardAndDisplayUseOneExistingWeeklyVisitorReceipt)
{
	ASSERT_NO_FATAL_FAILURE(startGame(FactionID::TOWER, BuildingID::SPECIAL_4));
	GameHandlerTestServer server(gameState(), owner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(appoint(handler));
	map()->storeGovernorProjectRank(ProjectType::ARCANE_RESERVOIR, town->id, 5);
	auto building = std::make_unique<TownRewardableBuildingInstance>(town, BuildingID::SPECIAL_4, *handler.randomizer);
	auto * reservoir = building.get();
	town->rewardableBuildings[BuildingID::SPECIAL_4] = std::move(building);
	ASSERT_TRUE(newHorizonsMagic::spellPointRulesActive(governor->getMagicRules()));
	const int before = governor->getBufferSpellPoints();
	const int normalBefore = governor->getNormalSpellPoints();
	ASSERT_TRUE(handler.visitTownBuilding(town->id, BuildingID::SPECIAL_4));
	EXPECT_EQ(governor->getBufferSpellPoints(), before + 100);
	EXPECT_EQ(governor->getNormalSpellPoints(), normalBefore);
	EXPECT_TRUE(reservoir->wasVisited(governor));
	ASSERT_FALSE(reservoir->configuration.info.empty());
	EXPECT_EQ(reservoir->configuration.info.front().reward.manaBuffer, 100);
	ASSERT_TRUE(handler.visitTownBuilding(town->id, BuildingID::SPECIAL_4));
	EXPECT_EQ(governor->getBufferSpellPoints(), before + 100);
}

TEST_F(GovernorFactionProjectsTest, ReservoirRetainsOrdinaryWeeklyGrantWithoutAnAppointedGovernor)
{
	ASSERT_NO_FATAL_FAILURE(startGame(FactionID::TOWER, BuildingID::SPECIAL_4));
	GameHandlerTestServer server(gameState(), owner);
	CGameHandler handler(server, gameState());
	handler.onNewTurn();
	handler.changeObjPos(governor->id, town->visitablePos(), owner);
	town->setVisitingHero(governor);
	ASSERT_EQ(newHorizonsEstates::townSteward(*town), nullptr);
	map()->storeGovernorProjectRank(ProjectType::ARCANE_RESERVOIR, town->id, 5);
	auto building = std::make_unique<TownRewardableBuildingInstance>(town, BuildingID::SPECIAL_4, *handler.randomizer);
	auto * reservoir = building.get();
	town->rewardableBuildings[BuildingID::SPECIAL_4] = std::move(building);
	const int before = governor->getBufferSpellPoints();
	ASSERT_TRUE(handler.visitTownBuilding(town->id, BuildingID::SPECIAL_4));
	EXPECT_EQ(governor->getBufferSpellPoints(), before + 50);
	EXPECT_TRUE(reservoir->wasVisited(governor));
	ASSERT_TRUE(handler.visitTownBuilding(town->id, BuildingID::SPECIAL_4));
	EXPECT_EQ(governor->getBufferSpellPoints(), before + 50);
}

TEST_F(GovernorFactionProjectsTest, DeepPortalQuotasPersistWithoutDuplicatingExternalStock)
{
	ASSERT_NO_FATAL_FAILURE(startGame(FactionID::DUNGEON, BuildingID::SPECIAL_3));
	GameHandlerTestServer server(gameState(), owner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(appoint(handler));
	map()->storeGovernorProjectRank(ProjectType::DEEP_PORTAL, town->id, 2);
	const auto * first = expectAt<CGDwelling>({11, 10, 0});
	const auto * second = expectAt<CGDwelling>({11, 14, 0});
	ASSERT_TRUE(first && second);
	const auto firstStock = first->creatures;
	const auto secondStock = second->creatures;
	ASSERT_TRUE(handler.selectPortalDwelling(town->id, first->id, owner));
	ASSERT_TRUE(handler.selectPortalDwelling(town->id, second->id, owner));
	ASSERT_TRUE(handler.selectPortalDwelling(town->id, first->id, owner));
	EXPECT_EQ(town->portalSelectionsThisWeek, 3);
	EXPECT_FALSE(handler.selectPortalDwelling(town->id, second->id, owner));
	EXPECT_EQ(first->creatures, firstStock);
	EXPECT_EQ(second->creatures, secondStock);
	const auto saved = gameState()->saveToMemory();
	CGameState restored;
	restored.preInit(LIBRARY);
	restored.loadFromMemory(saved);
	EXPECT_EQ(restored.getTown(town->id)->portalSelectionsThisWeek, 3);
	EXPECT_FALSE(canSelectFactionPortalSource(*restored.getTown(town->id), 0));
	EXPECT_TRUE(canSelectFactionPortalSource(*restored.getTown(town->id), 1));
	ASSERT_NO_FATAL_FAILURE(depart(handler));
	EXPECT_EQ(factionPortalWeeklyChoices(*town), 1);
}

TEST_F(GovernorFactionProjectsTest, VisitingFellowsEarnOnePaidOfferAndNeverRefillPurchasedOffersAtDawn)
{
	ASSERT_NO_FATAL_FAILURE(startGame(FactionID::CONFLUX, BuildingID::SPECIAL_2));
	GameHandlerTestServer server(gameState(), owner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(appoint(handler));
	ASSERT_EQ(town->getHouseOfWisdomScrolls().size(), newHorizonsHouseOfWisdom::INITIAL_STOCK_SIZE);
	ProjectState completed;
	completed.type = ProjectType::VISITING_FELLOWS;
	completed.target = town->id;
	completed.targetLevel = 1;
	map()->storeGovernorProjectRank(completed.type, town->id, 1);
	completeFactionProject(handler, *town, completed);
	EXPECT_EQ(town->getHouseOfWisdomScrolls().size(), 7u);
	auto stock = town->getHouseOfWisdomScrolls();
	std::set<SpellID> unique(stock.begin(), stock.end());
	EXPECT_EQ(unique.size(), stock.size());
	stock.pop_back();
	town->setHouseOfWisdomScrolls(stock);
	handler.onNewTurn();
	EXPECT_EQ(town->getHouseOfWisdomScrolls(), stock);
}

TEST_F(GovernorFactionProjectsTest, StormcloudIncomeAndGrowthTracksQuoteTheirExactAdditionalOutput)
{
	ASSERT_NO_FATAL_FAILURE(startGame(FactionID::INFERNO, BuildingID::SPECIAL_2));
	GameHandlerTestServer server(gameState(), owner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(appoint(handler));
	const auto before = town->dailyIncome();
	const auto quote = factionProjectQuote(*town, ProjectType::STORMCLOUDS);
	ASSERT_TRUE(quote);
	map()->storeGovernorProjectRank(ProjectType::STORMCLOUDS, town->id, 1);
	EXPECT_EQ(town->dailyIncome()[GameResID::SULFUR], before[GameResID::SULFUR] + quote->dailyIncomeIncrease[GameResID::SULFUR]);
	EXPECT_EQ(factionBrimstoneSpellPowerBonus(*town), 2);
	ASSERT_NO_FATAL_FAILURE(depart(handler));
	EXPECT_EQ(town->dailyIncome()[GameResID::SULFUR], before[GameResID::SULFUR]);
}

TEST_F(GovernorFactionProjectsTest, MessHallAddsOnlyGoblinGrowthAndStopsOutsideDistrict)
{
	ASSERT_NO_FATAL_FAILURE(startGame(FactionID::STRONGHOLD, BuildingID::HORDE_1));
	GameHandlerTestServer server(gameState(), owner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(appoint(handler));
	const CreatureID goblin(CreatureID::decode("core:goblin"));
	map()->storeGovernorProjectRank(ProjectType::MESS_HALL, town->id, 5);
	EXPECT_EQ(factionCreatureGrowthBonus(*town, goblin), 5);
	EXPECT_EQ(factionCreatureGrowthBonus(*town, CreatureID(CreatureID::decode("core:orc"))), 0);
	ASSERT_NO_FATAL_FAILURE(depart(handler));
	EXPECT_EQ(factionCreatureGrowthBonus(*town, goblin), 0);
}

TEST_F(GovernorFactionProjectsTest, CaptainsQuartersTrackSupportsBothGnollRecruitmentForms)
{
	ASSERT_NO_FATAL_FAILURE(startGame(FactionID::FORTRESS, BuildingID::HORDE_1));
	GameHandlerTestServer server(gameState(), owner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(appoint(handler));
	map()->storeGovernorProjectRank(ProjectType::CAPTAINS_QUARTERS, town->id, 3);
	EXPECT_EQ(factionCreatureGrowthBonus(*town, CreatureID(CreatureID::decode("core:gnoll"))), 6);
	EXPECT_EQ(factionCreatureGrowthBonus(*town, CreatureID(CreatureID::decode("core:gnollMarauder"))), 6);
	const auto quote = factionProjectQuote(*town, ProjectType::CAPTAINS_QUARTERS);
	ASSERT_TRUE(quote);
	ASSERT_EQ(quote->weeklyGrowthIncrease.size(), 1u);
	EXPECT_EQ(quote->weeklyGrowthIncrease.front().second, 2);
}

TEST_F(GovernorFactionProjectsTest, PondFocusDirectsOneSavedWeeklyDrawAndRetuningPreservesRank)
{
	ASSERT_NO_FATAL_FAILURE(startGame(FactionID::RAMPART, BuildingID::SPECIAL_1));
	GameHandlerTestServer server(gameState(), owner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(appoint(handler));
	map()->storeGovernorProjectRank(ProjectType::MYSTIC_POND, town->id, 2);
	const auto third = factionProjectQuote(*town, ProjectType::MYSTIC_POND, ProjectFocus::GEMS);
	ASSERT_TRUE(third);
	EXPECT_EQ(third->targetLevel, 3);
	EXPECT_EQ(third->focusChoices.size(), 5u);
	map()->storeGovernorProjectRank(ProjectType::MYSTIC_POND, town->id, 3);
	map()->storeGovernorProjectFocus(ProjectType::MYSTIC_POND, town->id, ProjectFocus::GEMS);
	gameState()->day = 7;
	handler.onNewTurn();
	ASSERT_EQ(town->newHorizonsMysticPondResources.size(), 5u);
	EXPECT_EQ(town->newHorizonsMysticPondResources.front(), GameResID::GEMS);
	const auto retune = factionProjectQuote(*town, ProjectType::CHANGE_POND_FOCUS, ProjectFocus::MERCURY);
	ASSERT_TRUE(retune);
	EXPECT_EQ(retune->targetLevel, 3);
	EXPECT_EQ(retune->cost[GameResID::GOLD], 500);
	EXPECT_FALSE(factionProjectQuote(*town, ProjectType::CHANGE_POND_FOCUS, ProjectFocus::SORCERY));
	const auto saved = gameState()->saveToMemory();
	CGameState restored;
	restored.preInit(LIBRARY);
	restored.loadFromMemory(saved);
	EXPECT_EQ(restored.getMap().governorProjectFocus(ProjectType::MYSTIC_POND, town->id), ProjectFocus::GEMS);
	ASSERT_NO_FATAL_FAILURE(depart(handler));
	EXPECT_EQ(factionMysticPondDirectedResource(*town), GameResID::NONE);
}

TEST_F(GovernorFactionProjectsTest, LibraryFocusChangesOnlyMatchingSchoolResearchAndRequiresThirdRank)
{
	ASSERT_NO_FATAL_FAILURE(startGame(FactionID::TOWER, BuildingID::SPECIAL_3));
	town->addBuilding(BuildingID::MAGES_GUILD_5);
	GameHandlerTestServer server(gameState(), owner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(appoint(handler));
	EXPECT_FALSE(factionProjectQuote(*town, ProjectType::LIBRARY_OBSERVATORY, ProjectFocus::SORCERY));
	map()->storeGovernorProjectRank(ProjectType::LIBRARY_OBSERVATORY, town->id, 3);
	map()->storeGovernorProjectFocus(ProjectType::LIBRARY_OBSERVATORY, town->id, ProjectFocus::SORCERY);
	const SpellSchool sorcery(SpellSchool::decode("new-horizons:sorcery"));
	SpellID matching = SpellID::NONE;
	SpellID other = SpellID::NONE;
	for(const auto & spell : LIBRARY->spellh->objects)
	{
		if(!spell)
			continue;
		const auto schools = newHorizonsMagic::spellSchools(town->cb->getMagicRules(), spell->getId());
		if(vstd::contains(schools, sorcery))
			matching = spell->getId();
		else if(!schools.empty())
			other = spell->getId();
	}
	ASSERT_TRUE(matching.hasValue() && other.hasValue());
	EXPECT_EQ(factionResearchWorkBonusPercent(*town, matching), 40);
	EXPECT_EQ(factionResearchWorkBonusPercent(*town, other), 30);
	const auto retune = factionProjectQuote(*town, ProjectType::CHANGE_LIBRARY_FOCUS, ProjectFocus::HAVOC);
	ASSERT_TRUE(retune);
	EXPECT_TRUE(vstd::contains(retune->focusChoices, ProjectFocus::SORCERY));
	EXPECT_TRUE(vstd::contains(retune->focusChoices, ProjectFocus::HAVOC));
	EXPECT_FALSE(vstd::contains(retune->focusChoices, ProjectFocus::LIGHT));
	ASSERT_NO_FATAL_FAILURE(depart(handler));
	EXPECT_EQ(factionResearchWorkBonusPercent(*town, matching), 0);
}
