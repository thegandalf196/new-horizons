/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../mock/GameHandlerTestServer.h"
#include "../mock/TinyMapGameTest.h"
#include "battles/FullGameSnapshotTypes.h"
#include "../../lib/CCreatureHandler.h"
#include "../../lib/CPlayerState.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/GameSettings.h"
#include "../../lib/IGameSettings.h"
#include "../../lib/bonuses/Bonus.h"
#include "../../lib/entities/artifact/CArtifact.h"
#include "../../lib/entities/faction/CTownHandler.h"
#include "../../lib/gameState/ReplayPayload.h"
#include "../../lib/gameState/SThievesGuildInfo.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/GovernorFactionPrograms.h"
#include "../../lib/mapObjects/TownSpecialization.h"
#include "../../lib/mapObjects/TownSpecializationDescription.h"
#include "../../lib/modding/CModHandler.h"
#include "../../lib/networkPacks/PacksForClient.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include "../../lib/serializer/ESerializationVersion.h"
#include "../../lib/texts/CGeneralTextHandler.h"
#include "../../server/CGameHandler.h"
#include "../../server/RecruitmentCommit.h"
#include "../../server/processors/TurnOrderProcessor.h"

namespace
{
constexpr PlayerColor townNameSpecOwner(0);
constexpr PlayerColor townNameSpecOpponent(1);
const int3 townNameCastlePos{8, 10, 0};
const int3 townNameConfluxPos{18, 10, 0};
const int3 townNameNeutralPos{8, 22, 0};
const int3 townNameOpponentPos{30, 30, 0};
const int3 townNameHeroAPos{12, 14, 0};
const int3 townNameHeroBPos{14, 14, 0};

TinyH3M::TinyH3MBuilder townNameSpecMap()
{
	const CreatureID gremlin(CreatureID::decode("core:gremlin"));
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36, false).playerActive(townNameSpecOwner).playerActive(townNameSpecOpponent)
		.town(townNameCastlePos, FactionID::CASTLE, townNameSpecOwner).townGarrison({})
		.town(townNameConfluxPos, FactionID::CONFLUX, townNameSpecOwner).townGarrison({})
		.town(townNameNeutralPos, FactionID::RAMPART, PlayerColor::NEUTRAL).townGarrison({})
		.town(townNameOpponentPos, FactionID::TOWER, townNameSpecOpponent).townGarrison({})
		.hero(townNameHeroAPos, HeroTypeID(HeroTypeID::decode("core:orrin")), townNameSpecOwner)
			.heroExperience(0).heroGarrison({{gremlin, 1}})
		.hero(townNameHeroBPos, HeroTypeID(HeroTypeID::decode("core:valeska")), townNameSpecOwner)
			.heroExperience(0).heroGarrison({{gremlin, 1}})
		.hero({28, 28, 0}, HeroTypeID(HeroTypeID::decode("core:solmyr")), townNameSpecOpponent)
			.heroExperience(0).heroGarrison({{gremlin, 1}});
	return builder;
}

class TownNameSpecializationsTest : public TinyMapGameTest
{
protected:
	CGTownInstance * castle = nullptr;
	CGTownInstance * conflux = nullptr;
	CGTownInstance * neutralTown = nullptr;
	CGHeroInstance * heroA = nullptr;
	CGHeroInstance * heroB = nullptr;
	bool townDevEnabled = true;
	std::string castleCustomName;
	std::string castleNameOverride;
	std::string castleSpecOverride;
	std::string confluxNameOverride;
	std::string confluxSpecOverride;
	std::string neutralCustomName;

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
		loaded->overrideGameSetting(EGameSettings::TOWNS_GOVERNORS, JsonNode(townDevEnabled));
		loaded->overrideGameSetting(EGameSettings::TOWNS_GOVERNOR_RESEARCH_POC, JsonNode(false));
		loaded->overrideGameSetting(EGameSettings::TOWNS_SPECIALIZATIONS,
			LIBRARY->settingsHandler->getValue(EGameSettings::TOWNS_SPECIALIZATIONS));
		loaded->overrideGameSetting(EGameSettings::CREATURES_ALLOW_RANDOM_SPECIAL_WEEKS, JsonNode(false));
		for(auto * town : loaded->getObjects<CGTownInstance>())
		{
			town->removeAllBuildings();
			town->addBuilding(BuildingID::VILLAGE_HALL);
			if(town->anchorPos() == townNameCastlePos)
			{
				if(!castleCustomName.empty())
					town->setCustomName(*loaded, castleCustomName);
				else if(!castleNameOverride.empty())
					town->setNameTextId(castleNameOverride);
				if(!castleSpecOverride.empty())
					town->setSpecializationId(castleSpecOverride);
			}
			else if(town->anchorPos() == townNameConfluxPos)
			{
				if(!confluxNameOverride.empty())
					town->setNameTextId(confluxNameOverride);
				if(!confluxSpecOverride.empty())
					town->setSpecializationId(confluxSpecOverride);
			}
			else if(town->anchorPos() == townNameNeutralPos && !neutralCustomName.empty())
			{
				town->setCustomName(*loaded, neutralCustomName);
			}
		}
	}

	void startMatch()
	{
		startWithMap(townNameSpecMap());
		castle = expectAt<CGTownInstance>(townNameCastlePos);
		conflux = expectAt<CGTownInstance>(townNameConfluxPos);
		neutralTown = expectAt<CGTownInstance>(townNameNeutralPos);
		heroA = findHeroAt(townNameHeroAPos);
		heroB = findHeroAt(townNameHeroBPos);
		ASSERT_TRUE(castle && conflux && neutralTown && heroA && heroB);
	}

	void startTurns(CGameHandler & handler)
	{
		handler.onNewTurn();
		handler.turnOrder->addPlayer(townNameSpecOwner);
		handler.turnOrder->addPlayer(townNameSpecOpponent);
		handler.turnOrder->onGameStarted();
		ASSERT_TRUE(handler.turnOrder->isPlayerMakingTurn(townNameSpecOwner));
		handler.onAdvInterfaceReady(townNameSpecOwner);
	}

	void advanceToDay(CGameHandler & handler, int targetDay)
	{
		while(gameState()->getCalendar().getCurrentDay() < targetDay)
		{
			handler.turnOrder->onPlayerEndsTurn(townNameSpecOwner);
			handler.turnOrder->onPlayerEndsTurn(townNameSpecOpponent);
			if(handler.turnOrder->isPlayerMakingTurn(townNameSpecOwner))
				handler.onAdvInterfaceReady(townNameSpecOwner);
		}
	}
};

TEST_F(TownNameSpecializationsTest, DataTableIntegrityAndNoRetiredTypes)
{
	const auto & rules = LIBRARY->settingsHandler->getValue(EGameSettings::TOWNS_SPECIALIZATIONS);
	ASSERT_TRUE(rules.isStruct());
	EXPECT_EQ(rules["assignment"].String(), "townName");
	EXPECT_TRUE(newHorizonsTowns::rulesRequireFormat1204(rules));
	EXPECT_NO_THROW(newHorizonsTowns::validateSpecializationRules(rules, true, true));
	EXPECT_THROW(newHorizonsTowns::validateSpecializationRules(rules, true, false), std::runtime_error);

	const auto & defs = rules["definitions"].Struct();
	const auto & names = rules["names"].Struct();
	const std::vector<std::string> factions = {
		"core:castle", "core:rampart", "core:tower", "core:inferno",
		"core:necropolis", "core:dungeon", "core:stronghold", "core:fortress", "core:conflux"
	};
	const std::set<std::string> retired = {
		"heavyTowers", "strongWalls", "garrisonDrill", "bastion",
		"hallowedGround", "fortunesFavour", "treacherousApproach", "dreadAura", "illOmen"
	};
	for(const auto & bad : retired)
		EXPECT_FALSE(defs.contains(bad)) << "Retired defense specialization present: " << bad;

	ASSERT_EQ(names.size(), factions.size());
	for(const auto & factionKey : factions)
	{
		ASSERT_TRUE(names.contains(factionKey)) << factionKey;
		const auto & list = names.at(factionKey).Vector();
		EXPECT_EQ(list.size(), 16u) << factionKey;
		std::set<std::string> seen;
		const std::string shortFaction = factionKey.substr(factionKey.find(':') + 1);
		for(size_t i = 0; i < list.size(); ++i)
		{
			const std::string & specId = list[i].String();
			EXPECT_TRUE(defs.contains(specId)) << factionKey << "#" << i << "=" << specId;
			EXPECT_FALSE(retired.contains(specId)) << factionKey << "#" << i << "=" << specId;
			EXPECT_TRUE(seen.insert(specId).second) << "Duplicate in " << factionKey << ": " << specId;
			const TextIdentifier loreId("new-horizons.town.specialization.lore." + shortFaction + "." + std::to_string(i));
			EXPECT_TRUE(LIBRARY->generaltexth->identifierExists(loreId)) << loreId.get();
			EXPECT_FALSE(LIBRARY->generaltexth->translateString(loreId).empty()) << loreId.get();
		}
	}
}

TEST_F(TownNameSpecializationsTest, AssignmentOverridesBorrowedNamesAndRename)
{
	// Authored H3M free-text case-insensitive match via map->texts ("kAnAn" -> tradeCharter) and borrowed growth slot on Conflux.
	castleCustomName = "kAnAn";
	confluxNameOverride = "faction.core.castle.randomName.10"; // Claxton = castleCore3 -> Conflux core3 = tidalSanctuary
	ASSERT_NO_FATAL_FAILURE(startMatch());
	GameHandlerTestServer server(gameState(), townNameSpecOwner);
	CGameHandler handler(server, gameState());

	const auto castleSpec = newHorizonsTowns::specialization(*castle);
	ASSERT_TRUE(castleSpec.has_value());
	EXPECT_EQ(castleSpec->id, "tradeCharter");
	EXPECT_FALSE(castleSpec->lore.empty());

	const auto confluxSpec = newHorizonsTowns::specialization(*conflux);
	ASSERT_TRUE(confluxSpec.has_value());
	EXPECT_EQ(confluxSpec->id, "tidalSanctuary");
	EXPECT_FALSE(confluxSpec->lore.empty());

	// Neutral town also got a deterministic specialization from its random name.
	const auto neutralSpec = newHorizonsTowns::specialization(*neutralTown);
	ASSERT_TRUE(neutralSpec.has_value());
	EXPECT_FALSE(neutralSpec->lore.empty());

	// Renaming keeps both specialization ID and lore line.
	const std::string savedLore = castleSpec->lore;
	ChangeTownName rename;
	rename.tid = castle->id;
	rename.name = "Renamed Haven";
	handler.sendAndApply(rename);
	const auto afterRename = newHorizonsTowns::specialization(*castle);
	ASSERT_TRUE(afterRename.has_value());
	EXPECT_EQ(afterRename->id, "tradeCharter");
	EXPECT_EQ(afterRename->lore, savedLore);
}

TEST_F(TownNameSpecializationsTest, AuthorOverrideNoneSuppressionAndTownDevOff)
{
	castleCustomName = "Kanan";
	castleSpecOverride = "capital";
	confluxNameOverride = "Solium";
	confluxSpecOverride = "none";
	neutralCustomName = "Unlisted Custom Fort";
	ASSERT_NO_FATAL_FAILURE(startMatch());

	const auto capitalSpec = newHorizonsTowns::specialization(*castle);
	ASSERT_TRUE(capitalSpec.has_value());
	EXPECT_EQ(capitalSpec->id, "capital");
	EXPECT_EQ(capitalSpec->activeDailyResource(), 300);

	// "none" suppresses name-derived specialization, and an unlisted custom name gets none.
	EXPECT_FALSE(newHorizonsTowns::specialization(*conflux).has_value());
	EXPECT_FALSE(newHorizonsTowns::specialization(*neutralTown).has_value());
}

TEST_F(TownNameSpecializationsTest, TownDevelopmentOffAssignsNothing)
{
	townDevEnabled = false;
	castleNameOverride = "Kanan";
	ASSERT_NO_FATAL_FAILURE(startMatch());

	EXPECT_TRUE(castle->getSpecializationId().empty());
	EXPECT_FALSE(newHorizonsTowns::specialization(*castle).has_value());
	EXPECT_TRUE(neutralTown->getSpecializationId().empty());
}

TEST(TownSpecializationDescriptionTest, DailyAndWeeklyResourcesKeepTheirSiloConditions)
{
	const auto check = [](int weekly, bool required, bool built, const char * key, const char * fallback)
	{
		SCOPED_TRACE(key);
		newHorizonsTowns::Specialization source;
		source.effect = newHorizonsTowns::SpecializationEffect::RESOURCES;
		source.dailyResource = 3;
		source.weeklyResource = weekly;
		source.requiresResourceSilo = required;
		source.resourceSiloBuilt = built;

		MetaString actual;
		newHorizonsTowns::specializationText::describeResource(actual, source, [key](const char * selected, const char * pattern)
		{
			EXPECT_STREQ(selected, key);
			return MetaString::createFromRawString(pattern);
		});
		auto expected = MetaString::createFromRawString(fallback);
		expected.replaceNumber(weekly > 0 ? 7 : 3);
		EXPECT_EQ(actual, expected);
	};

	for(bool built : {false, true})
	{
		check(0, false, built, "resource", "This town produces +%d %s per day for its owner before income modifiers.");
		check(7, false, built, "weeklyResource", "This town produces +%d %s each week on day 1 before income modifiers.");
		check(7, true, built, "weeklyResourceSilo", "This town produces +%d %s on day 1 of each week while its Resource Silo is built.");
	}
	check(0, true, false, "resourceSiloInactive", "Produces +%d %s per day once this town builds its Resource Silo.");
	check(0, true, true, "resourceSilo", "This town produces +%d %s per day while its Resource Silo is built.");
}

TEST_F(TownNameSpecializationsTest, EconomyAndKingdomHooks)
{
	castleSpecOverride = "woodYard";
	confluxSpecOverride = "gemsWealth";
	ASSERT_NO_FATAL_FAILURE(startMatch());
	GameHandlerTestServer server(gameState(), townNameSpecOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(startTurns(handler));

	// E2: no Wood without Resource Silo.
	EXPECT_EQ(castle->dailyIncome()[EGameResID::WOOD], 0);
	EXPECT_NE(newHorizonsTowns::specialization(*castle)->description().find("Resource Silo"), std::string::npos);
	ASSERT_TRUE(handler.buildStructure(castle->id, BuildingID::RESOURCE_SILO, true));
	EXPECT_GE(castle->dailyIncome()[EGameResID::WOOD], 1);

	// E4: Gems Wealth grants +2 Gems on new week day 1 (Day 8).
	const int gemsBefore = gameState()->players.at(townNameSpecOwner).resources[EGameResID::GEMS];
	advanceToDay(handler, 8);
	const int gemsAfter = gameState()->players.at(townNameSpecOwner).resources[EGameResID::GEMS];
	EXPECT_EQ(gemsAfter - gemsBefore, 2);

	// E5: Merchant's Fair adds +1 virtual Marketplace only when Marketplace is built, kingdom-wide.
	castle->setSpecializationId("merchantsFair");
	ASSERT_TRUE(handler.buildStructure(conflux->id, BuildingID::MARKETPLACE, true));
	EXPECT_EQ(conflux->getMarketEfficiency(), 1);
	ASSERT_TRUE(handler.buildStructure(castle->id, BuildingID::MARKETPLACE, true));
	EXPECT_EQ(castle->getMarketEfficiency(), 3); // 2 physical + 1 Fair
	EXPECT_EQ(conflux->getMarketEfficiency(), 3);

	// E6: Heroes' Hiring Place discounts 10% in that town's Tavern only (1000->900, 2500->2250).
	castle->setSpecializationId("heroesHiringPlace");
	ASSERT_TRUE(handler.buildStructure(castle->id, BuildingID::TAVERN, true));
	ASSERT_TRUE(handler.buildStructure(conflux->id, BuildingID::TAVERN, true));
	EXPECT_EQ(gameState()->getHeroRecruitmentGoldCost(townNameSpecOwner, castle), 900);
	EXPECT_EQ(gameState()->getHeroRecruitmentGoldCost(townNameSpecOwner, conflux), 1000);
	gameState()->players.at(townNameSpecOwner).firstTavernHireAvailable = false;
	EXPECT_EQ(gameState()->getHeroRecruitmentGoldCost(townNameSpecOwner, castle), 2250);
	EXPECT_EQ(gameState()->getHeroRecruitmentGoldCost(townNameSpecOwner, conflux), 2500);

	// E7: Information Center counts as +1 Tavern for Thieves' Guild when Tavern is built.
	castle->setSpecializationId("informationCenter");
	SThievesGuildInfo infoWith;
	gameState()->obtainPlayersStats(infoWith, 3);
	EXPECT_GE(gameState()->players.at(townNameSpecOwner).valOfBonuses(BonusType::THIEVES_GUILD_ACCESS), 2);
	ASSERT_TRUE(handler.razeStructure(castle->id, BuildingID::TAVERN));
	EXPECT_EQ(gameState()->players.at(townNameSpecOwner).valOfBonuses(BonusType::THIEVES_GUILD_ACCESS), 1);

	// E10: Masons' Guild discounts Gold by 10% at the end of getBuildingCost (Wood/Ore unchanged).
	castle->setSpecializationId("none");
	const auto baseCost = castle->getBuildingCost(BuildingID::MAGES_GUILD_1);
	castle->setSpecializationId("masonsGuild");
	const auto masonsCost = castle->getBuildingCost(BuildingID::MAGES_GUILD_1);
	EXPECT_EQ(masonsCost[EGameResID::GOLD], (baseCost[EGameResID::GOLD] * 90 + 99) / 100);
	EXPECT_EQ(masonsCost[EGameResID::WOOD], baseCost[EGameResID::WOOD]);
	EXPECT_EQ(masonsCost[EGameResID::ORE], baseCost[EGameResID::ORE]);
}

TEST_F(TownNameSpecializationsTest, RecruitmentAndBlacksmithHooks)
{
	castleSpecOverride = "none";
	ASSERT_NO_FATAL_FAILURE(startMatch());
	GameHandlerTestServer server(gameState(), townNameSpecOwner);
	CGameHandler handler(server, gameState());

	// G5: Recruiting Office gives 10% Gold-only discount on creatures, excludes War Machines & rare resources.
	const CreatureID angel(CreatureID::decode("core:angel"));
	const auto baseRecruit = castle->getTotalRecruitmentCost(angel, 2, heroA);
	castle->setSpecializationId("recruitingOffice");
	const auto discountedRecruit = castle->getTotalRecruitmentCost(angel, 2, heroA);
	EXPECT_EQ(discountedRecruit[EGameResID::GOLD], (baseRecruit[EGameResID::GOLD] * 90 + 99) / 100);
	EXPECT_EQ(discountedRecruit[EGameResID::GEMS], baseRecruit[EGameResID::GEMS]);
	EXPECT_EQ(castle->getRecruitmentAmount(angel, discountedRecruit, 5, heroA), 2);
	const auto prepared = recruitmentCommit::prepare(*castle, *heroA, heroA, angel, 2);
	EXPECT_EQ(prepared.cost, discountedRecruit);

	const CreatureID ballista(CreatureID::decode("core:ballista"));
	castle->setSpecializationId("none");
	const auto baseBallista = castle->getTotalRecruitmentCost(ballista, 1, heroA);
	castle->setSpecializationId("recruitingOffice");
	EXPECT_EQ(castle->getTotalRecruitmentCost(ballista, 1, heroA), baseBallista);

	// W1: Ballista Works / Field Hospital / Munitions Depot halve matching war machine family in Blacksmith
	// and display the town's actual local faction machine name and prerequisite status.
	castle->setSpecializationId("fieldHospital");
	{
		const auto unbuiltSpec = newHorizonsTowns::specialization(*castle);
		ASSERT_TRUE(unbuiltSpec.has_value());
		EXPECT_FALSE(unbuiltSpec->prerequisiteBuilt);
		EXPECT_NE(unbuiltSpec->description().find("Requires Blacksmith"), std::string::npos);
		EXPECT_NE(unbuiltSpec->machineDisplayArtifact, ArtifactID::NONE);
	}
	ASSERT_TRUE(handler.buildStructure(castle->id, BuildingID::BLACKSMITH, true));
	const auto tentOffers = castle->getWarMachineShopOffers();
	bool sawHalfTent = false;
	for(const auto & offer : tentOffers)
		if(offer.artifact.toArtifact()->getWarMachine() == CreatureID::FIRST_AID_TENT)
		{
			EXPECT_EQ(offer.price, offer.artifact.toArtifact()->getPrice() / 2);
			EXPECT_EQ(newHorizonsTowns::specialization(*castle)->machineDisplayArtifact, offer.artifact);
			sawHalfTent = true;
		}
	EXPECT_TRUE(sawHalfTent);

	castle->setSpecializationId("munitionsDepot");
	const auto cartOffers = castle->getWarMachineShopOffers();
	bool sawHalfCart = false;
	for(const auto & offer : cartOffers)
		if(offer.artifact.toArtifact()->getWarMachine() == CreatureID::AMMO_CART)
		{
			EXPECT_EQ(offer.price, offer.artifact.toArtifact()->getPrice() / 2);
			sawHalfCart = true;
		}
	EXPECT_TRUE(sawHalfCart);
}

TEST_F(TownNameSpecializationsTest, CoachingInnVeteransHallAndFormat1204Serialization)
{
	castleSpecOverride = "coachingInn";
	confluxSpecOverride = "veteransHall";
	ASSERT_NO_FATAL_FAILURE(startMatch());
	GameHandlerTestServer server(gameState(), townNameSpecOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(startTurns(handler));

	// H1: Coaching Inn grants +10% land movement for the week and raises visit-day movement by the limit delta.
	const int limitBefore = heroA->movementPointsLimit();
	handler.setMovePoints(heroA->id, limitBefore - 300);
	const int remainingBefore = heroA->movementPointsRemaining();
	handler.heroVisitCastle(castle, heroA);
	const int limitAfter = heroA->movementPointsLimit();
	EXPECT_GT(limitAfter, limitBefore);
	EXPECT_EQ(heroA->movementPointsRemaining(), remainingBefore + (limitAfter - limitBefore));

	// Revisit in the same week neither stacks nor refills.
	handler.stopHeroVisitCastle(castle, heroA);
	handler.setMovePoints(heroA->id, 200);
	handler.heroVisitCastle(castle, heroA);
	EXPECT_EQ(heroA->movementPointsLimit(), limitAfter);
	EXPECT_EQ(heroA->movementPointsRemaining(), 200);

	// Stables (+20%) with same stacking key wins over Coaching Inn (+10%) without stacking to +30%.
	Bonus stables(BonusDuration::ONE_WEEK, BonusType::MOVEMENT, BonusSource::OBJECT_INSTANCE, 20, BonusSourceID(castle->id));
	stables.subtype = BonusCustomSubtype::heroMovementLand;
	stables.valType = BonusValueType::PERCENT_TO_BASE;
	stables.stacking = newHorizonsGovernors::stablesMovementStacking();
	GiveBonus grantStables(GiveBonus::ETarget::OBJECT, heroB->id, stables);
	handler.giveHeroBonus(&grantStables);
	const int stablesLimit = heroB->movementPointsLimit();
	handler.setMovePoints(heroB->id, 300);
	handler.heroVisitCastle(castle, heroB);
	EXPECT_EQ(heroB->movementPointsLimit(), stablesLimit);
	EXPECT_EQ(heroB->movementPointsRemaining(), 300);

	// H2: Veterans' Hall awards 750 XP (with Learning) once per week on arrival only.
	handler.stopHeroVisitCastle(castle, heroA);
	EXPECT_NE(newHorizonsTowns::specialization(*conflux)->description().find("Available this week"), std::string::npos);
	const TExpType expBefore = heroA->exp;
	const TExpType expectedGain = heroA->calculateXp(750);
	handler.heroVisitCastle(conflux, heroA);
	EXPECT_EQ(heroA->exp, expBefore + expectedGain);
	EXPECT_EQ(conflux->getSpecializationVisitLastWeek(), 0);
	EXPECT_NE(newHorizonsTowns::specialization(*conflux)->description().find("Already claimed this week"), std::string::npos);

	// Second arriving owner hero in the same week does not claim.
	handler.stopHeroVisitCastle(conflux, heroA);
	handler.stopHeroVisitCastle(castle, heroB);
	const TExpType heroBExpBefore = heroB->exp;
	handler.heroVisitCastle(conflux, heroB);
	EXPECT_EQ(heroB->exp, heroBExpBefore);

	// Hero staying inside across the week boundary does not claim on Day 8.
	advanceToDay(handler, 8);
	EXPECT_EQ(heroB->exp, heroBExpBefore);
	EXPECT_EQ(conflux->getSpecializationVisitLastWeek(), 0);

	// A new arriving owner hero in Week 2 claims 750 XP.
	handler.stopHeroVisitCastle(conflux, heroB);
	const TExpType heroAWeek2Before = heroA->exp;
	handler.heroVisitCastle(conflux, heroA);
	EXPECT_EQ(heroA->exp, heroAWeek2Before + heroA->calculateXp(750));
	EXPECT_EQ(conflux->getSpecializationVisitLastWeek(), 1);

	// Format 1204 round-trip preserves town-name rules and specializationVisitLastWeek.
	{
		CMemorySerializer current;
		ASSERT_NO_THROW(current.oser & *gameState());
		auto restored = std::make_shared<CGameState>();
		restored->preInit(LIBRARY);
		ASSERT_NO_THROW(restored->loadReplaySnapshot(ReplayPayload(current.extractBuffer(), ESerializationVersion::CURRENT)));
		const auto * restoredConflux = restored->getTown(conflux->id);
		ASSERT_NE(restoredConflux, nullptr);
		EXPECT_EQ(restoredConflux->getSpecializationId(), "veteransHall");
		EXPECT_EQ(restoredConflux->getSpecializationVisitLastWeek(), 1);
	}

	// Older format (< 1204) refuses to save town-name rules / visit-week state.
	{
		constexpr auto older = static_cast<ESerializationVersion>(
			static_cast<int>(ESerializationVersion::NEW_HORIZONS_TOWN_NAME_SPECIALIZATIONS) - 1);
		CMemorySerializer legacy;
		legacy.oser.version = older;
		EXPECT_THROW(legacy.oser & *gameState(), std::runtime_error);
	}
}
}
