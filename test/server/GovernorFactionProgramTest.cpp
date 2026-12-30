/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../mock/GameHandlerTestServer.h"
#include "../mock/TinyMapGameTest.h"
#include "battles/FullGameSnapshotTypes.h"
#include "../../lib/CPlayerState.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/GameSettings.h"
#include "../../lib/IGameSettings.h"
#include "../../lib/bonuses/Bonus.h"
#include "../../lib/bonuses/BonusSelector.h"
#include "../../lib/callback/GameRandomizer.h"
#include "../../lib/entities/hero/CHeroHandler.h"
#include "../../lib/entities/hero/NewHorizonsNecromancy.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/GovernorFactionProjects.h"
#include "../../lib/mapObjects/GovernorFactionPrograms.h"
#include "../../lib/mapObjects/GovernorFactionVisits.h"
#include "../../lib/mapObjects/GovernorFoundry.h"
#include "../../lib/mapObjects/GovernorProjectExpansion.h"
#include "../../lib/mapObjects/GovernorTerrainEconomy.h"
#include "../../lib/mapObjects/TownBuildingInstance.h"
#include "../../lib/modding/CModHandler.h"
#include "../../lib/pathfinder/CGPathNode.h"
#include "../../lib/pathfinder/CPathfinder.h"
#include "../../lib/pathfinder/PathfinderOptions.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include "../../server/CGameHandler.h"
#include "../../server/GovernorFactionService.h"
#include "../../server/processors/TurnOrderProcessor.h"

namespace governorFactionProgramTest
{

namespace
{
using namespace newHorizonsGovernors;

constexpr PlayerColor programOwner(0);
constexpr PlayerColor programEnemy(1);
const int3 programTownPosition{10, 10, 0};
const int3 programGovernorPosition{24, 24, 0};
const int3 programVisitorPosition{24, 27, 0};
const int3 programSecondTownPosition{28, 4, 0};

constexpr auto expansionOnlyFormat = ESerializationVersion::NEW_HORIZONS_GOVERNOR_PROJECT_EXPANSION;

class GovernorFactionProgramTest : public TinyMapGameTest
{
protected:
	CGTownInstance * town = nullptr;
	CGHeroInstance * governor = nullptr;
	CGHeroInstance * visitor = nullptr;
	int version = 2;
	bool portalMap = false; ///< Enables the New Horizons Portal rules and adds a second owned town.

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
		rules["projectExpansionVersion"].Integer() = version;
		loaded->overrideGameSetting(EGameSettings::TOWNS_GOVERNOR_RULES, rules);
		if(portalMap)
			loaded->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS, JsonNode(JsonPath::builtin("config/newHorizonsMagic")));
	}

	void startGame(FactionID faction, BuildingID building)
	{
		const CreatureID troops(CreatureID::decode("core:gremlin"));
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36, false).playerActive(programOwner).playerActive(programEnemy)
			.town(programTownPosition, faction, programOwner).townGarrison({})
			.town({31, 31, 0}, FactionID::CASTLE, programEnemy).townGarrison({})
			.hero(programGovernorPosition, HeroTypeID(HeroTypeID::decode("core:solmyr")), programOwner)
				.heroExperience(0).heroGarrison({{troops, 1}})
			.hero(programVisitorPosition, HeroTypeID(HeroTypeID::decode("core:nagash")), programOwner)
				.heroExperience(0).heroGarrison({{troops, 5}});
		if(portalMap)
			builder.town(programSecondTownPosition, faction, programOwner).townGarrison({});
		startWithMap(std::move(builder));
		town = expectAt<CGTownInstance>(programTownPosition);
		governor = findHeroAt(programGovernorPosition);
		visitor = findHeroAt(programVisitorPosition);
		ASSERT_TRUE(town && governor && visitor);
		town->addBuilding(building);
		ASSERT_EQ(factionProgramsEnabled(*town->cb), version >= 2);
	}

	void appoint(CGameHandler & handler)
	{
		handler.onNewTurn();
		handler.turnOrder->addPlayer(programOwner);
		handler.turnOrder->addPlayer(programEnemy);
		handler.turnOrder->onGameStarted();
		handler.changeObjPos(governor->id, town->visitablePos(), programOwner);
		town->setVisitingHero(governor);
		ASSERT_TRUE(handler.assignTownSteward(town->id, governor->id, programOwner));
	}

	/// Moves the governor to a claimed tile outside the town; returns that tile.
	int3 campInside(CGameHandler & handler, CGHeroInstance & hero)
	{
		for(const auto & position : map()->governorJurisdictionTiles(town->id))
			if(isFertileGovernorTile(*town, position) && position != programTownPosition)
			{
				if(town->getVisitingHero() == &hero)
					town->setVisitingHero(nullptr);
				handler.changeObjPos(hero.id, position, programOwner);
				return position;
			}
		ADD_FAILURE() << "No open claimed tile";
		return int3();
	}

	TownRewardableBuildingInstance & rewardable(CGameHandler & handler, BuildingID building)
	{
		auto instance = std::make_unique<TownRewardableBuildingInstance>(town, building, *handler.randomizer);
		auto & result = *instance;
		town->rewardableBuildings[building] = std::move(instance);
		return result;
	}

	void advanceToNextWeek(CGameHandler & handler)
	{
		const auto week = foundryWeek(gameState()->getCalendar());
		while(foundryWeek(gameState()->getCalendar()) == week)
			handler.onNewTurn();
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

TEST_F(GovernorFactionProgramTest, ProgramsNeedTheirBuildingAndRetireTheCaravanEraProjects)
{
	ASSERT_NO_FATAL_FAILURE(startGame(FactionID::CASTLE, BuildingID::SPECIAL_2));
	const auto horses = projectQuote(*town, ProjectType::POST_HORSES, town->id);
	ASSERT_TRUE(horses);
	EXPECT_EQ(horses->targetLevel, 1);
	EXPECT_EQ(horses->cost[GameResID::GOLD], 1500);
	EXPECT_EQ(horses->cost[GameResID::WOOD], 3);
	EXPECT_EQ(horses->cost[GameResID::ORE], 3);
	EXPECT_EQ(horses->requiredWork, 600 * WORK_SCALE);
	EXPECT_TRUE(projectQuote(*town, ProjectType::ROYAL_STABLES, town->id));
	map()->storeGovernorProjectRank(ProjectType::ROYAL_STABLES, town->id, 2);
	EXPECT_FALSE(projectQuote(*town, ProjectType::ROYAL_STABLES, town->id));
	EXPECT_EQ(maximumLevel(*town, ProjectType::ROYAL_STABLES), 2);
	// Other factions' programs and the retired projects are not offered.
	EXPECT_FALSE(projectQuote(*town, ProjectType::BLOOD_RITES, town->id));
	EXPECT_FALSE(projectQuote(*town, ProjectType::RELAY_STABLES, town->id));
	EXPECT_TRUE(retiredProjectType(*town->cb, ProjectType::DEEP_PORTAL));
	EXPECT_TRUE(retiredProjectType(*town->cb, ProjectType::STORMCLOUDS));
	town->removeBuilding(BuildingID::SPECIAL_2);
	EXPECT_FALSE(projectQuote(*town, ProjectType::POST_HORSES, town->id));
}

TEST_F(GovernorFactionProgramTest, ExpansionOnlyRulesOfferNoProgramsAndKeepTheOlderProjects)
{
	version = 1;
	ASSERT_NO_FATAL_FAILURE(startGame(FactionID::CASTLE, BuildingID::SPECIAL_2));
	EXPECT_FALSE(projectQuote(*town, ProjectType::POST_HORSES, town->id));
	EXPECT_FALSE(retiredProjectType(*town->cb, ProjectType::RELAY_STABLES));
	EXPECT_TRUE(projectQuote(*town, ProjectType::RELAY_STABLES, town->id));
	EXPECT_EQ(maximumLevel(*town, ProjectType::POST_HORSES), 0);
}

TEST_F(GovernorFactionProgramTest, OrderOfFireAdeptsScaleTheAuthoredTrainingWithoutCompounding)
{
	ASSERT_NO_FATAL_FAILURE(startGame(FactionID::INFERNO, BuildingID::SPECIAL_4));
	GameHandlerTestServer server(gameState(), programOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(appoint(handler));
	auto & order = rewardable(handler, BuildingID::SPECIAL_4);
	const auto skill = PrimarySkill::SPELL_POWER.getNum();
	ASSERT_FALSE(order.configuration.info.empty());
	const int authored = order.configuration.info.front().reward.primary.at(skill);
	EXPECT_FALSE(factionVisitConfiguration(order, order.configuration));
	map()->storeGovernorProjectRank(ProjectType::FIRE_ADEPTS, town->id, 3);
	const auto scaled = factionVisitConfiguration(order, order.configuration);
	ASSERT_TRUE(scaled);
	EXPECT_EQ(scaled->info.front().reward.primary.at(skill), authored + 1);
	EXPECT_FALSE(factionVisitConfiguration(order, *scaled));
	const int before = governor->getPrimSkillLevel(PrimarySkill::SPELL_POWER);
	handler.visitCastleObjects(town, governor);
	EXPECT_EQ(governor->getPrimSkillLevel(PrimarySkill::SPELL_POWER), before + authored + 1);
	// The rank pauses when the governor leaves the district: the authored value returns.
	map()->storeGovernorProjectRank(ProjectType::FIRE_ADEPTS, town->id, 0);
	const auto restored = factionVisitConfiguration(order, order.configuration);
	ASSERT_TRUE(restored);
	EXPECT_EQ(restored->info.front().reward.primary.at(skill), authored);
}

TEST_F(GovernorFactionProgramTest, BloodRitesRaiseTheObeliskBlessing)
{
	ASSERT_NO_FATAL_FAILURE(startGame(FactionID::FORTRESS, BuildingID::SPECIAL_2));
	GameHandlerTestServer server(gameState(), programOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(appoint(handler));
	auto & obelisk = rewardable(handler, BuildingID::SPECIAL_2);
	map()->storeGovernorProjectRank(ProjectType::BLOOD_RITES, town->id, 5);
	const auto scaled = factionVisitConfiguration(obelisk, obelisk.configuration);
	ASSERT_TRUE(scaled);
	for(const auto & bonus : scaled->info.front().reward.heroBonuses)
		if(bonus->type == BonusType::PERCENTAGE_DAMAGE_BOOST)
			EXPECT_EQ(bonus->val, 20);
	// Configurations share bonuses: the original keeps its authored value.
	for(const auto & bonus : obelisk.configuration.info.front().reward.heroBonuses)
		EXPECT_EQ(bonus->val, 10);
}

TEST_F(GovernorFactionProgramTest, FountainPilgrimageCarriesTheBlessingThroughExtraCombats)
{
	ASSERT_NO_FATAL_FAILURE(startGame(FactionID::RAMPART, BuildingID::SPECIAL_2));
	GameHandlerTestServer server(gameState(), programOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(appoint(handler));
	auto & fountain = rewardable(handler, BuildingID::SPECIAL_2);
	map()->storeGovernorProjectRank(ProjectType::FOUNTAIN_PILGRIMAGE, town->id, 3);
	const auto scaled = factionVisitConfiguration(fountain, fountain.configuration);
	ASSERT_TRUE(scaled);
	const auto & luck = scaled->info.front().reward.heroBonuses.front();
	EXPECT_EQ(luck->type, BonusType::LUCK);
	EXPECT_EQ(luck->val, 3);
	EXPECT_EQ(luck->turnsRemain, 2);

	auto blessing = std::make_shared<Bonus>(*luck);
	blessing->source = BonusSource::TOWN_STRUCTURE;
	visitor->addNewBonus(blessing);
	const auto luckNow = [this]() { return visitor->valOfBonuses(BonusType::LUCK); };
	const int withBlessing = luckNow();
	carryPilgrimageBlessing(*visitor);
	EXPECT_EQ(luckNow(), withBlessing);
	carryPilgrimageBlessing(*visitor);
	EXPECT_EQ(luckNow(), withBlessing);
	carryPilgrimageBlessing(*visitor);
	EXPECT_EQ(luckNow(), withBlessing - 3);
}

TEST_F(GovernorFactionProgramTest, WarSeminarsHoldOneSeminarPerWeek)
{
	ASSERT_NO_FATAL_FAILURE(startGame(FactionID::DUNGEON, BuildingID::SPECIAL_4));
	GameHandlerTestServer server(gameState(), programOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(appoint(handler));
	map()->storeGovernorProjectRank(ProjectType::WAR_SEMINARS, town->id, 5);
	const auto missing = LIBRARY->heroh->reqExp(visitor->level + 1) - visitor->exp;
	const auto before = visitor->exp;
	holdWarSeminar(handler, *town, *visitor, false);
	EXPECT_EQ(visitor->exp - before, visitor->calculateXp(missing / 5));
	const auto afterFirst = visitor->exp;
	holdWarSeminar(handler, *town, *governor, false);
	holdWarSeminar(handler, *town, *visitor, false);
	EXPECT_EQ(visitor->exp, afterFirst);
	EXPECT_EQ(weeklyAllowanceRemaining(*town, ProjectType::WAR_SEMINARS), 0);
	const auto governorBefore = governor->exp;
	advanceToNextWeek(handler);
	// The new week's seminar is held at dawn for the governor in residence.
	EXPECT_EQ(weeklyAllowanceRemaining(*town, ProjectType::WAR_SEMINARS), 0);
	EXPECT_GT(governor->exp, governorBefore);
	EXPECT_EQ(visitor->exp, afterFirst);
}

TEST_F(GovernorFactionProgramTest, PostHorsesGiveClaimedLandMovementWithoutStackingWithTheStables)
{
	ASSERT_NO_FATAL_FAILURE(startGame(FactionID::CASTLE, BuildingID::SPECIAL_2));
	GameHandlerTestServer server(gameState(), programOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(appoint(handler));
	map()->storeGovernorProjectRank(ProjectType::POST_HORSES, town->id, 5);
	campInside(handler, *visitor);
	const int base = visitor->movementPointsLimit();
	grantPostHorsesAtDawn(handler, *town);
	const int withHorses = visitor->movementPointsLimit();
	EXPECT_GT(withHorses, base);
	EXPECT_EQ(visitor->movementPointsRemaining(), withHorses);

	// A Stables bonus of the same size under the shared key leaves the limit unchanged.
	Bonus stables(BonusDuration::ONE_WEEK, BonusType::MOVEMENT, BonusSource::TOWN_STRUCTURE, 20, BonusSourceID());
	stables.subtype = BonusCustomSubtype::heroMovementLand;
	stables.valType = BonusValueType::PERCENT_TO_BASE;
	stables.stacking = stablesMovementStacking();
	visitor->addNewBonus(std::make_shared<Bonus>(stables));
	EXPECT_EQ(visitor->movementPointsLimit(), withHorses);
}

TEST_F(GovernorFactionProgramTest, PhoenixRookeryAddsFirebirdGrowth)
{
	ASSERT_NO_FATAL_FAILURE(startGame(FactionID::CONFLUX, BuildingID::DWELL_LVL_7));
	GameHandlerTestServer server(gameState(), programOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(appoint(handler));
	const auto quote = projectQuote(*town, ProjectType::PHOENIX_ROOKERY, town->id);
	ASSERT_TRUE(quote);
	ASSERT_EQ(quote->weeklyGrowthIncrease.size(), 1u);
	map()->storeGovernorProjectRank(ProjectType::PHOENIX_ROOKERY, town->id, 2);
	EXPECT_EQ(factionCreatureGrowthBonus(*town, CreatureID(CreatureID::decode("core:firebird"))), 2);
	EXPECT_EQ(factionCreatureGrowthBonus(*town, CreatureID(CreatureID::decode("core:phoenix"))), 2);
	EXPECT_EQ(factionCreatureGrowthBonus(*town, CreatureID(CreatureID::decode("core:pixie"))), 0);
}

TEST_F(GovernorFactionProgramTest, ProgramStateSurvivesReloadAndOlderWritersRefuseIt)
{
	ASSERT_NO_FATAL_FAILURE(startGame(FactionID::DUNGEON, BuildingID::SPECIAL_4));
	GameHandlerTestServer server(gameState(), programOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(appoint(handler));
	map()->storeGovernorProjectRank(ProjectType::WAR_SEMINARS, town->id, 3);
	holdWarSeminar(handler, *town, *visitor, false);
	const auto week = foundryWeek(gameState()->getCalendar());

	auto restored = reload();
	const auto * restoredTown = restored->getTown(town->id);
	ASSERT_NE(restoredTown, nullptr);
	EXPECT_TRUE(factionProgramsEnabled(*restoredTown->cb));
	EXPECT_EQ(currentLevel(*restoredTown, ProjectType::WAR_SEMINARS), 3);
	EXPECT_EQ(restored->getMap().governorWeeklyAllowanceUsed(ProjectType::WAR_SEMINARS, town->id, week), 1);

	CMemorySerializer older;
	older.oser.version = expansionOnlyFormat;
	EXPECT_THROW(older.oser & *gameState(), std::runtime_error);
	EXPECT_TRUE(older.extractBuffer().empty());
}

TEST_F(GovernorFactionProgramTest, ExpansionOnlyWritersRefuseTheCapturedProgramPolicyEvenWithoutRanks)
{
	ASSERT_NO_FATAL_FAILURE(startGame(FactionID::CASTLE, BuildingID::SPECIAL_2));
	CMemorySerializer older;
	older.oser.version = expansionOnlyFormat;
	EXPECT_THROW(older.oser & *gameState(), std::runtime_error);
	EXPECT_TRUE(older.extractBuffer().empty());
}

TEST_F(GovernorFactionProgramTest, RoyalStablesAddMoraleToTheStablesVisitAndShareTheMovementKey)
{
	ASSERT_NO_FATAL_FAILURE(startGame(FactionID::CASTLE, BuildingID::SPECIAL_2));
	GameHandlerTestServer server(gameState(), programOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(appoint(handler));
	auto & stables = rewardable(handler, BuildingID::SPECIAL_2);
	const size_t authored = stables.configuration.info.front().reward.heroBonuses.size();
	// Every program match keys the Stables Movement like Post Horses, so the two never stack.
	const auto keyed = factionVisitConfiguration(stables, stables.configuration);
	ASSERT_TRUE(keyed);
	EXPECT_EQ(keyed->info.front().reward.heroBonuses.front()->stacking, stablesMovementStacking());
	EXPECT_EQ(keyed->info.front().reward.heroBonuses.size(), authored);
	EXPECT_TRUE(stables.configuration.info.front().reward.heroBonuses.front()->stacking.empty());

	map()->storeGovernorProjectRank(ProjectType::ROYAL_STABLES, town->id, 2);
	const int morale = governor->moraleVal();
	handler.visitCastleObjects(town, governor);
	EXPECT_EQ(governor->moraleVal(), morale + 2);
	const auto royal = governor->getBonuses(Selector::type()(BonusType::MORALE).And(Selector::sourceTypeSel(BonusSource::TOWN_STRUCTURE)));
	ASSERT_EQ(royal->size(), 1u);
	EXPECT_EQ(royal->front()->duration, BonusDuration::ONE_WEEK);
}

TEST_F(GovernorFactionProgramTest, InfernalPactDeepensDevilishPresence)
{
	ASSERT_NO_FATAL_FAILURE(startGame(FactionID::INFERNO, BuildingID::SPECIAL_3));
	GameHandlerTestServer server(gameState(), programOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(appoint(handler));
	auto & gates = rewardable(handler, BuildingID::SPECIAL_3);
	EXPECT_FALSE(factionVisitConfiguration(gates, gates.configuration));
	map()->storeGovernorProjectRank(ProjectType::INFERNAL_PACT, town->id, 2);
	const auto scaled = factionVisitConfiguration(gates, gates.configuration);
	ASSERT_TRUE(scaled);
	const auto & presence = scaled->info.front().reward.heroBonuses.front();
	EXPECT_EQ(presence->type, BonusType::LUCK);
	EXPECT_EQ(presence->val, -5);
	EXPECT_EQ(presence->stacking, "newHorizonsDevilishPresence");
	EXPECT_EQ(presence->duration, BonusDuration::ONE_WEEK);
	EXPECT_EQ(gates.configuration.info.front().reward.heroBonuses.front()->val, -3);
}

TEST_F(GovernorFactionProgramTest, BallistaCrewsRaiseTheYardTrainingForLaterVisits)
{
	ASSERT_NO_FATAL_FAILURE(startGame(FactionID::STRONGHOLD, BuildingID::SPECIAL_3));
	GameHandlerTestServer server(gameState(), programOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(appoint(handler));
	rewardable(handler, BuildingID::SPECIAL_3);
	map()->storeGovernorProjectRank(ProjectType::BALLISTA_CREWS, town->id, 5);
	const int siege = governor->valOfBonuses(BonusType::SIEGE_RATING);
	handler.visitCastleObjects(town, governor);
	EXPECT_EQ(governor->valOfBonuses(BonusType::SIEGE_RATING), siege + 45);
}

TEST_F(GovernorFactionProgramTest, AmplifierAttunementRaisesTheKingdomAmplifier)
{
	ASSERT_NO_FATAL_FAILURE(startGame(FactionID::NECROPOLIS, BuildingID::VILLAGE_HALL));
	GameHandlerTestServer server(gameState(), programOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(appoint(handler));
	const int necromancyIndex = SecondarySkill::decode(newHorizonsNecromancy::SKILL_ID);
	ASSERT_GE(necromancyIndex, 0);
	const SecondarySkill necromancy(necromancyIndex);
	visitor->setSecSkillLevel(necromancy, MasteryLevel::NONE, ChangeValueMode::ABSOLUTE);
	handler.levelUpHero(visitor, necromancy);
	ASSERT_TRUE(visitor->usesNewHorizonsNecromancy());
	map()->storeGovernorProjectRank(ProjectType::AMPLIFIER_ATTUNEMENT, town->id, 5);
	// Without an Amplifier the program has nothing to raise.
	EXPECT_EQ(amplifierAttunementPoints(*town->cb, programOwner), 0);
	EXPECT_EQ(visitor->getNewHorizonsNecromancyAmplifierBonusPercent(), 0);
	ASSERT_TRUE(handler.buildStructure(town->id, BuildingID::SPECIAL_2, true));
	EXPECT_EQ(amplifierAttunementPoints(*town->cb, programOwner), 10);
	EXPECT_EQ(visitor->getNewHorizonsNecromancyAmplifierBonusPercent(), 20);
}

TEST_F(GovernorFactionProgramTest, PortalAttunementKeepsMovementForTheServerAndThePathfinder)
{
	portalMap = true;
	ASSERT_NO_FATAL_FAILURE(startGame(FactionID::DUNGEON, BuildingID::SPECIAL_3));
	auto * destination = expectAt<CGTownInstance>(programSecondTownPosition);
	ASSERT_NE(destination, nullptr);
	destination->setSpecializationId(""); // The town draws one at random, and a Coaching Inn adds Movement on arrival.
	destination->addBuilding(BuildingID::SPECIAL_3);
	GameHandlerTestServer server(gameState(), programOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(appoint(handler));
	ASSERT_TRUE(newHorizonsTownGate::connects(*town) && newHorizonsTownGate::connects(*destination));
	map()->storeGovernorProjectRank(ProjectType::PORTAL_ATTUNEMENT, town->id, 3);
	// The governor keeps working from the district while the traveller uses the Portal.
	campInside(handler, *governor);
	ASSERT_TRUE(canWorkOnProject(*town));
	handler.changeObjPos(visitor->id, town->visitablePos(), programOwner);
	town->setVisitingHero(visitor);
	handler.setMovePoints(visitor->id, 1000);
	EXPECT_EQ(portalKeptMovement(*visitor), 300);

	CPathsInfo paths(gameState()->getMapSize(), visitor);
	auto config = std::make_shared<SingleHeroPathfinderConfig>(paths, *gameState(), visitor);
	config->options.turnLimit = 0;
	config->options.useCastleGate = true;
	CPathfinder(*gameState(), config).calculatePaths();
	const auto * planned = paths.getPathInfo(destination->visitablePos(), EPathfindingLayer::AUTO);
	ASSERT_TRUE(planned && planned->reachable());
	EXPECT_EQ(planned->moveRemains, 300);

	ASSERT_TRUE(handler.teleportHero(visitor->id, destination->id, 1));
	EXPECT_EQ(visitor->getVisitedTown(), destination);
	EXPECT_EQ(visitor->movementPointsRemaining(), 300);
}
}
