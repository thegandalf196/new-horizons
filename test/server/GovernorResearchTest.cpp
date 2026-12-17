/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../mock/TinyMapGameTest.h"
#include "../ReleasedEstatesCaptures.h"
#include "../mock/GameHandlerTestServer.h"
#include "battles/FullGameSnapshotTypes.h"
#include "../../lib/CPlayerState.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/GameSettings.h"
#include "../../lib/entities/hero/CHeroHandler.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/EstatesStewardship.h"
#include "../../lib/mapObjects/GovernorResearch.h"
#include "../../lib/modding/CModHandler.h"
#include "../../lib/networkPacks/GovernorResearchPacks.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include "../../lib/spells/CSpell.h"
#include "../../lib/spells/NewHorizonsMagic.h"
#include "../../server/CGameHandler.h"
#include "../../server/processors/NewTurnProcessor.h"
#include "../../server/processors/TurnOrderProcessor.h"

namespace
{
const PlayerColor OWNER(0);
const PlayerColor OPPONENT(1);

class GovernorResearchTest : public TinyMapGameTest
{
protected:
	/// The world's random starting skills, artifacts and town specializations
	/// are pinned, so the exact rates and costs below do not depend on the clock.
	void configureWorldInitialization(StartInfo &, GameRandomizer & rng) const override { rng.setSeed(1337); }
	CGTownInstance * town = nullptr;
	CGHeroInstance * governor = nullptr;
	CGHeroInstance * visitor = nullptr;
	bool optIn = true;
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
		JsonNode enabled;
		enabled.Bool() = optIn;
		loaded->overrideGameSetting(EGameSettings::TOWNS_GOVERNOR_RESEARCH_POC, enabled);
		loaded->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS,
			JsonNode(JsonPath::builtin("config/newHorizonsMagic")));
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS,
			JsonNode(JsonPath::builtin("config/newHorizonsHeroes")));
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS,
			JsonNode(JsonPath::builtin("config/newHorizonsPerks")));
		if(!optIn) // A historical save without Governors keeps remote stewards.
			testReleasedCaptures::useReleasedEstatesAndSpecialties(*loaded);
	}

	void startGame()
	{
		const CreatureID gremlin(CreatureID::decode("core:gremlin"));
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36).playerActive(OWNER).playerActive(OPPONENT)
			.town({8, 10, 0}, FactionID::TOWER, OWNER).townGarrison({})
			.town({31, 31, 0}, FactionID::CASTLE, OPPONENT).townGarrison({})
			.hero({25, 25, 0}, HeroTypeID(HeroTypeID::decode("core:solmyr")), OWNER)
				.heroExperience(0).heroGarrison({{gremlin, 1}}).heroSpells({})
				.heroEquipped({{ArtifactPosition::SPELLBOOK, ArtifactID::SPELLBOOK}})
			.hero({25, 28, 0}, HeroTypeID(HeroTypeID::decode("core:neela")), OWNER)
				.heroExperience(0).heroGarrison({{gremlin, 1}}).heroSpells({})
				.heroEquipped({{ArtifactPosition::SPELLBOOK, ArtifactID::SPELLBOOK}})
			.hero({30, 28, 0}, HeroTypeID(0), OPPONENT).heroGarrison({{gremlin, 1}});
		startWithMap(std::move(builder));
		town = expectAt<CGTownInstance>({8, 10, 0});
		governor = findHeroAt({25, 25, 0});
		visitor = findHeroAt({25, 28, 0});
		ASSERT_TRUE(town && governor && visitor);
		town->addBuilding(BuildingID::MAGES_GUILD_1);
		ChangeObjPos placement;
		placement.objid = governor->id;
		placement.nPos = town->visitablePos();
		placement.initiator = OWNER;
		gameState()->apply(placement);
		town->setVisitingHero(governor);
	}

	void startOwnerTurn(CGameHandler & handler)
	{
		handler.turnOrder->addPlayer(OWNER);
		handler.turnOrder->addPlayer(OPPONENT);
		handler.turnOrder->onGameStarted();
		ASSERT_EQ(gameState()->getPlayerState(OWNER)->status, EPlayerStatus::INGAME);
		ASSERT_TRUE(handler.turnOrder->isPlayerMakingTurn(OWNER));
	}

	void fund(CGameHandler & handler, int gold = 20000, int gems = 100)
	{
		ResourceSet resources;
		resources[EGameResID::GOLD] = gold;
		resources[EGameResID::GEMS] = gems;
		handler.giveResources(OWNER, resources - gameState()->getPlayerState(OWNER)->resources);
	}

	void moveGovernor(CGameHandler & handler, const int3 & position)
	{
		town->setVisitingHero(nullptr);
		if(town->getGarrisonHero() == governor)
			town->setGarrisonedHero(nullptr);
		handler.changeObjPos(governor->id, position, OWNER);
	}

	SpellID firstCandidate() const
	{
		const auto available = newHorizonsGovernors::candidates(*town);
		EXPECT_FALSE(available.empty());
		return available.empty() ? SpellID::NONE : available.front();
	}
};

class DisabledGovernorResearchTest : public GovernorResearchTest
{
protected:
	DisabledGovernorResearchTest() { optIn = false; }
};
}

TEST_F(GovernorResearchTest, TwoCompletionsTeachAdditivelyAndKeepOrdinaryGuildRows)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), OWNER);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(startOwnerTurn(handler));
	fund(handler);
	ASSERT_TRUE(handler.assignTownSteward(town->id, governor->id, OWNER));
	handler.newTurnProcessor->onNewTurn(); // Initial map dawn does not work a project.
	const auto ordinaryRows = town->spells;
	const auto ordinaryCounts = town->newHorizonsMageGuildVisibleSpells;
	const auto ordinarySchools = town->newHorizonsMageGuildVisibleSpellSchools;
	std::set<SpellID> completed;
	for(int project = 0; project < 2; ++project)
	{
		const auto spell = firstCandidate();
		ASSERT_NE(spell, SpellID::NONE);
		ASSERT_EQ(gameState()->getSpellLevel(spell), 1);
		ASSERT_TRUE(governor->canLearnSpell(spell.toSpell()));
		ASSERT_TRUE(handler.commissionGovernorResearch(town->id, spell, OWNER));
		const auto quote = newHorizonsGovernors::quote(1);
		for(int day = 0; day < quote.days; ++day)
			handler.newTurnProcessor->onNewTurn();
		completed.insert(spell);
		EXPECT_EQ(town->governorResearch.activeSpell, SpellID::NONE);
		EXPECT_EQ(town->governorResearch.completed, completed);
		EXPECT_TRUE(governor->spellbookContainsSpell(spell));
		EXPECT_EQ(town->spells, ordinaryRows);
		EXPECT_EQ(town->newHorizonsMageGuildVisibleSpells, ordinaryCounts);
		EXPECT_EQ(town->newHorizonsMageGuildVisibleSpellSchools, ordinarySchools);
	}
	town->setVisitingHero(visitor);
	for(const auto spell : completed)
		EXPECT_FALSE(visitor->spellbookContainsSpell(spell));
	handler.giveSpells(town, visitor);
	for(const auto spell : completed)
		EXPECT_TRUE(visitor->spellbookContainsSpell(spell));
}

TEST_F(GovernorResearchTest, DawnRequiresTownResidenceWhileOfficeAndMovementRemainFree)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), OWNER);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(startOwnerTurn(handler));
	fund(handler);
	ASSERT_TRUE(handler.assignTownSteward(town->id, governor->id, OWNER));
	const auto spell = firstCandidate();
	ASSERT_NE(spell, SpellID::NONE);
	ASSERT_TRUE(handler.commissionGovernorResearch(town->id, spell, OWNER));
	const auto xpBefore = governor->exp;
	handler.newTurnProcessor->onNewTurn();
	EXPECT_EQ(governor->exp, xpBefore);
	EXPECT_EQ(town->governorResearch.daysCompleted, 0);
	const auto entrance = town->visitablePos();
	const int reach = newHorizonsGovernors::radius(*town);
	ASSERT_TRUE(newHorizonsGovernors::containsTile(*town, entrance + int3(reach, 0, 0)));
	EXPECT_FALSE(newHorizonsGovernors::containsTile(*town, entrance + int3(reach, 1, 0)));
	EXPECT_FALSE(newHorizonsGovernors::containsTile(*town, entrance + int3(0, 0, 1)));
	moveGovernor(handler, entrance + int3(reach + 1, 0, 0));
	ASSERT_FALSE(newHorizonsGovernors::isServing(*town));
	const auto paused = town->governorResearch;
	const int ordinaryIncome = town->dailyIncome()[EGameResID::GOLD];
	EXPECT_EQ(town->getStewardGoldBeforeHandicap(), 0);
	const int goldBefore = gameState()->getPlayerState(OWNER)->resources[EGameResID::GOLD];
	handler.newTurnProcessor->onNewTurn();
	EXPECT_EQ(governor->exp, xpBefore);
	EXPECT_EQ(town->governorResearch, paused);
	EXPECT_EQ(gameState()->getPlayerState(OWNER)->resources[EGameResID::GOLD], goldBefore + ordinaryIncome);
	EXPECT_EQ(newHorizonsEstates::townSteward(*town), governor);
	moveGovernor(handler, entrance + int3(reach, 0, 0));
	ASSERT_TRUE(newHorizonsGovernors::isInside(*town, *governor));
	ASSERT_FALSE(newHorizonsGovernors::isServing(*town));
	EXPECT_EQ(town->getStewardGoldBeforeHandicap(), 0);
	handler.newTurnProcessor->onNewTurn();
	EXPECT_EQ(governor->exp, xpBefore);
	EXPECT_EQ(town->governorResearch, paused);
	EXPECT_EQ(newHorizonsEstates::townSteward(*town), governor);
	const int3 outside = entrance + int3(reach + 1, 0, 0);
	ASSERT_TRUE(handler.moveHero(governor->id, governor->convertFromVisitablePos(outside),
		EMovementMode::STANDARD, false, OWNER, EPathfindingLayer::LAND));
	EXPECT_EQ(governor->visitablePos(), outside);
	EXPECT_EQ(newHorizonsEstates::townSteward(*town), governor);
	moveGovernor(handler, entrance);
	EXPECT_FALSE(newHorizonsGovernors::isServing(*town)); // Entrance proximity does not establish residency.
	town->setVisitingHero(governor);
	ASSERT_TRUE(newHorizonsGovernors::isServing(*town));
	EXPECT_EQ(town->getStewardGoldBeforeHandicap(), 500);
	const auto serviceXp = governor->calculateXp(150);
	handler.newTurnProcessor->onNewTurn();
	EXPECT_EQ(governor->exp, xpBefore + serviceXp);
	EXPECT_EQ(town->governorResearch.daysCompleted, 1);
	EXPECT_EQ(town->governorResearch.activeSpell, spell);
	EXPECT_EQ(gameState()->getPlayerState(OWNER)->resources[EGameResID::GOLD], goldBefore + 3 * ordinaryIncome + 500);
}

TEST_F(GovernorResearchTest, FortificationExpansionUsesTheSameEligibilityGeometry)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	const auto entrance = town->visitablePos();
	const int originalRadius = newHorizonsGovernors::radius(*town);
	town->addBuilding(BuildingID::CITADEL);
	EXPECT_EQ(newHorizonsGovernors::radius(*town), 9);
	EXPECT_GT(newHorizonsGovernors::radius(*town), originalRadius);
	EXPECT_TRUE(newHorizonsGovernors::containsTile(*town, entrance + int3(9, 0, 0)));
	EXPECT_FALSE(newHorizonsGovernors::containsTile(*town, entrance + int3(10, 0, 0)));
	town->addBuilding(BuildingID::CASTLE);
	EXPECT_EQ(newHorizonsGovernors::radius(*town), 11);
	EXPECT_TRUE(newHorizonsGovernors::containsTile(*town, entrance + int3(11, 0, 0)));
}

TEST_F(GovernorResearchTest, CommissionWhileGovernorAwayPaysOnceAndWaitsForTownResidence)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), OWNER);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(startOwnerTurn(handler));
	fund(handler);
	const auto spell = firstCandidate();
	ASSERT_NE(spell, SpellID::NONE);
	EXPECT_FALSE(handler.commissionGovernorResearch(town->id, spell, OWNER));
	ASSERT_TRUE(handler.assignTownSteward(town->id, governor->id, OWNER));
	handler.newTurnProcessor->onNewTurn();
	moveGovernor(handler, {25, 25, 0});
	ASSERT_FALSE(newHorizonsGovernors::isServing(*town));
	ASSERT_EQ(newHorizonsEstates::townSteward(*town), governor);
	const auto treasury = gameState()->getPlayerState(OWNER)->resources;
	const auto xp = governor->exp;
	ASSERT_TRUE(handler.commissionGovernorResearch(town->id, spell, OWNER));
	EXPECT_EQ(gameState()->getPlayerState(OWNER)->resources,
		treasury - newHorizonsGovernors::quote(gameState()->getSpellLevel(spell)).cost);
	const auto commissioned = town->governorResearch;
	handler.newTurnProcessor->onNewTurn();
	EXPECT_EQ(town->governorResearch, commissioned);
	EXPECT_EQ(governor->exp, xp);
	moveGovernor(handler, town->visitablePos());
	town->setVisitingHero(governor);
	handler.newTurnProcessor->onNewTurn();
	EXPECT_EQ(town->governorResearch.daysCompleted, 1);
	EXPECT_GT(governor->exp, xp);
}

TEST_F(GovernorResearchTest, GarrisonResidencyQualifiesButAnotherFriendlyTownDoesNot)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), OWNER);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(startOwnerTurn(handler));
	ASSERT_TRUE(handler.assignTownSteward(town->id, governor->id, OWNER));
	town->setVisitingHero(nullptr);
	town->setGarrisonedHero(governor);
	ASSERT_TRUE(newHorizonsGovernors::isServing(*town));
	EXPECT_EQ(town->getStewardGoldBeforeHandicap(), 500);
	const auto xp = governor->exp;
	handler.newTurnProcessor->onNewTurn();
	handler.newTurnProcessor->onNewTurn();
	EXPECT_EQ(governor->exp, xp + governor->calculateXp(150));
	auto * otherTown = expectAt<CGTownInstance>({31, 31, 0});
	ASSERT_NE(otherTown, nullptr);
	handler.setOwner(otherTown, OWNER);
	moveGovernor(handler, otherTown->visitablePos());
	otherTown->setVisitingHero(governor);
	EXPECT_FALSE(newHorizonsGovernors::isServing(*town));
	EXPECT_EQ(town->getStewardGoldBeforeHandicap(), 0);
	EXPECT_EQ(newHorizonsEstates::townSteward(*town), governor);
	const auto awayXp = governor->exp;
	handler.newTurnProcessor->onNewTurn();
	EXPECT_EQ(governor->exp, awayXp);
}

TEST_F(GovernorResearchTest, UnaffordableDuplicateAndIneligibleRequestsPreservePaymentAndState)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), OWNER);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(startOwnerTurn(handler));
	ASSERT_TRUE(handler.assignTownSteward(town->id, governor->id, OWNER));
	const auto spell = firstCandidate();
	ASSERT_NE(spell, SpellID::NONE);
	fund(handler, 999, 100);
	const auto insufficient = gameState()->getPlayerState(OWNER)->resources;
	const auto emptyProject = town->governorResearch;
	EXPECT_FALSE(handler.commissionGovernorResearch(town->id, spell, OWNER));
	EXPECT_EQ(gameState()->getPlayerState(OWNER)->resources, insufficient);
	EXPECT_EQ(town->governorResearch, emptyProject);
	fund(handler);
	const auto funded = gameState()->getPlayerState(OWNER)->resources;
	EXPECT_FALSE(handler.commissionGovernorResearch(town->id, SpellID::NONE, OWNER));
	EXPECT_EQ(gameState()->getPlayerState(OWNER)->resources, funded);
	ASSERT_TRUE(handler.commissionGovernorResearch(town->id, spell, OWNER));
	const auto paid = funded - newHorizonsGovernors::quote(gameState()->getSpellLevel(spell)).cost;
	EXPECT_EQ(gameState()->getPlayerState(OWNER)->resources, paid);
	const auto project = town->governorResearch;
	EXPECT_FALSE(handler.commissionGovernorResearch(town->id, spell, OWNER));
	EXPECT_EQ(gameState()->getPlayerState(OWNER)->resources, paid);
	EXPECT_EQ(town->governorResearch, project);
}

TEST_F(GovernorResearchTest, CaptureCancelsPaidActiveWorkAndRetainsCompletedTeaching)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), OWNER);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(startOwnerTurn(handler));
	fund(handler);
	ASSERT_TRUE(handler.assignTownSteward(town->id, governor->id, OWNER));
	handler.newTurnProcessor->onNewTurn();
	const auto first = firstCandidate();
	ASSERT_NE(first, SpellID::NONE);
	ASSERT_TRUE(handler.commissionGovernorResearch(town->id, first, OWNER));
	for(int day = 0; day < newHorizonsGovernors::quote(gameState()->getSpellLevel(first)).days; ++day)
		handler.newTurnProcessor->onNewTurn();
	const auto second = firstCandidate();
	ASSERT_NE(second, SpellID::NONE);
	ASSERT_TRUE(handler.commissionGovernorResearch(town->id, second, OWNER));
	handler.newTurnProcessor->onNewTurn();
	ASSERT_EQ(town->governorResearch.daysCompleted, 1);
	handler.setOwner(town, PlayerColor::NEUTRAL);
	EXPECT_EQ(town->governorResearch.activeSpell, SpellID::NONE);
	EXPECT_EQ(town->governorResearch.daysCompleted, 0);
	EXPECT_EQ(town->governorResearch.completed, std::set<SpellID>{first});
	EXPECT_EQ(newHorizonsEstates::townSteward(*town), nullptr);
	handler.setOwner(town, OWNER);
	EXPECT_EQ(newHorizonsEstates::townSteward(*town), nullptr);
	EXPECT_EQ(town->governorResearch.activeSpell, SpellID::NONE);
	EXPECT_EQ(town->governorResearch.completed, std::set<SpellID>{first});
}

TEST_F(GovernorResearchTest, SageRevealDuringCommissionCompletesWithoutAnotherPayment)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), OWNER);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(startOwnerTurn(handler));
	fund(handler);
	ASSERT_TRUE(handler.assignTownSteward(town->id, governor->id, OWNER));
	handler.newTurnProcessor->onNewTurn();
	const auto spell = firstCandidate();
	ASSERT_NE(spell, SpellID::NONE);
	ASSERT_TRUE(handler.commissionGovernorResearch(town->id, spell, OWNER));
	const auto paid = gameState()->getPlayerState(OWNER)->resources;
	town->revealNewHorizonsSageSpell(gameState()->getSpellLevel(spell), spell);
	const auto rowsAfterReveal = town->spells;
	ASSERT_FALSE(newHorizonsGovernors::eligibleResearchSpell(*town, spell));
	ASSERT_TRUE(newHorizonsGovernors::canCompleteResearch(*town, spell));
	const int income = town->dailyIncome()[EGameResID::GOLD];
	handler.newTurnProcessor->onNewTurn();
	EXPECT_EQ(town->governorResearch.activeSpell, SpellID::NONE);
	EXPECT_EQ(town->governorResearch.completed, std::set<SpellID>{spell});
	EXPECT_EQ(town->spells, rowsAfterReveal);
	EXPECT_TRUE(governor->spellbookContainsSpell(spell));
	ResourceSet expected = paid;
	expected[EGameResID::GOLD] += income;
	EXPECT_EQ(gameState()->getPlayerState(OWNER)->resources, expected);
	EXPECT_NO_THROW(town->validateNewHorizonsSageSerialization());
}

TEST_F(GovernorResearchTest, CompletedResearchStillRequiresTheNormalSchoolLearningRank)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	town->addBuilding(BuildingID::MAGES_GUILD_2);
	town->addBuilding(BuildingID::MAGES_GUILD_3);
	for(const auto skill : newHorizonsMagic::schoolSkills(gameState()->getMagicRules()))
	{
		governor->setSecSkillLevel(skill, MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
		visitor->setSecSkillLevel(skill, MasteryLevel::NONE, ChangeValueMode::ABSOLUTE);
	}
	const auto candidates = newHorizonsGovernors::candidates(*town);
	const auto candidate = std::find_if(candidates.begin(), candidates.end(), [this](SpellID spell)
		{ return gameState()->getSpellLevel(spell) == 3; });
	ASSERT_NE(candidate, candidates.end());
	const auto spell = *candidate;
	GameHandlerTestServer server(gameState(), OWNER);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(startOwnerTurn(handler));
	fund(handler);
	ASSERT_TRUE(handler.assignTownSteward(town->id, governor->id, OWNER));
	handler.newTurnProcessor->onNewTurn();
	ASSERT_TRUE(handler.commissionGovernorResearch(town->id, spell, OWNER));
	for(int day = 0; day < newHorizonsGovernors::quote(3).days; ++day)
		handler.newTurnProcessor->onNewTurn();
	ASSERT_TRUE(town->governorResearch.completed.contains(spell));
	EXPECT_TRUE(governor->spellbookContainsSpell(spell));
	town->setVisitingHero(visitor);
	handler.giveSpells(town, visitor);
	EXPECT_FALSE(visitor->spellbookContainsSpell(spell));
	const auto schools = newHorizonsMagic::spellSchoolSkills(gameState()->getMagicRules(), spell);
	ASSERT_FALSE(schools.empty());
	visitor->setSecSkillLevel(schools.front(), MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	handler.giveSpells(town, visitor);
	EXPECT_TRUE(visitor->spellbookContainsSpell(spell));
}

TEST_F(GovernorResearchTest, LevelCapPreventsRepeatedServiceXpAwards)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	map()->levelLimit = 1;
	GameHandlerTestServer server(gameState(), OWNER);
	CGameHandler handler(server, gameState());
	ASSERT_TRUE(handler.assignTownSteward(town->id, governor->id, OWNER));
	const auto xp = governor->exp;
	for(int day = 0; day < 4; ++day)
		handler.newTurnProcessor->onNewTurn();
	EXPECT_EQ(governor->exp, xp);
}

TEST_F(DisabledGovernorResearchTest, HistoricalRemoteStewardshipKeepsItsIncomeAndHasNoServiceXp)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), OWNER);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(startOwnerTurn(handler));
	EXPECT_FALSE(newHorizonsGovernors::enabled(*gameState()));
	moveGovernor(handler, {25, 25, 0});
	ASSERT_TRUE(handler.assignTownSteward(town->id, governor->id, OWNER));
	ASSERT_FALSE(newHorizonsGovernors::isInside(*town, *governor));
	EXPECT_EQ(town->getStewardGoldBeforeHandicap(), 500);
	EXPECT_TRUE(newHorizonsGovernors::candidates(*town).empty());
	const auto xp = governor->exp;
	handler.newTurnProcessor->onNewTurn();
	handler.newTurnProcessor->onNewTurn();
	EXPECT_EQ(governor->exp, xp);
	EXPECT_TRUE(town->governorResearch.empty());
}

TEST_F(DisabledGovernorResearchTest, Beta13MapSnapshotLoadsWithoutGovernorResearchState)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	// Model a historical capture without the later Hall or town development rules.
	JsonNode historicalRules;
	historicalRules.Struct();
	map()->overrideGameSetting(EGameSettings::TOWNS_GOVERNOR_RULES, historicalRules);
	map()->overrideGameSetting(EGameSettings::TOWNS_DEVELOPMENT_PREREQUISITES, JsonNode(false));
	CMemorySerializer wire;
	wire.oser.version = wire.iser.version = ESerializationVersion::NEW_HORIZONS_CARAVANS;
	wire.iser.cb = gameState().get();
	ASSERT_NO_THROW(wire.oser & *map());
	CMap restored(gameState().get());
	ASSERT_NO_THROW(wire.iser & restored);
	EXPECT_FALSE(restored.getSettings().getBoolean(EGameSettings::TOWNS_GOVERNOR_RESEARCH_POC));
	const auto * restoredTown = dynamic_cast<const CGTownInstance *>(restored.getObject(town->id));
	ASSERT_NE(restoredTown, nullptr);
	EXPECT_TRUE(restoredTown->governorResearch.empty());
}

TEST_F(GovernorResearchTest, EnabledPreviewRejectsBeta13DownsaveBeforeWriting)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	CMemorySerializer mapWire;
	mapWire.oser.version = ESerializationVersion::NEW_HORIZONS_CARAVANS;
	EXPECT_THROW(mapWire.oser & *map(), std::runtime_error);
	EXPECT_TRUE(mapWire.extractBuffer().empty());
	CMemorySerializer worldWire;
	worldWire.oser.version = ESerializationVersion::NEW_HORIZONS_CARAVANS;
	EXPECT_THROW(worldWire.oser & *gameState(), std::runtime_error);
	EXPECT_TRUE(worldWire.extractBuffer().empty());
}

TEST_F(GovernorResearchTest, WorldAndMapSnapshotsPreservePaidPausedAndCompletedResearch)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), OWNER);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(startOwnerTurn(handler));
	fund(handler);
	ASSERT_TRUE(handler.assignTownSteward(town->id, governor->id, OWNER));
	handler.newTurnProcessor->onNewTurn();
	const auto spell = firstCandidate();
	ASSERT_NE(spell, SpellID::NONE);
	ASSERT_TRUE(handler.commissionGovernorResearch(town->id, spell, OWNER));
	const auto originalRows = town->spells;
	const auto checkSnapshot = [this, &originalRows](bool shouldServe)
	{
		const auto expectedProject = town->governorResearch;
		const auto expectedResources = gameState()->getPlayerState(OWNER)->resources;
		const auto expectedXp = governor->exp;
		auto restored = std::make_shared<CGameState>();
		restored->preInit(LIBRARY);
		restored->loadFromMemory(gameState()->saveToMemory());
		const auto * copiedTown = restored->getTown(town->id);
		const auto * copiedGovernor = restored->getHero(governor->id);
		ASSERT_TRUE(copiedTown && copiedGovernor);
		EXPECT_TRUE(newHorizonsGovernors::enabled(*restored));
		EXPECT_EQ(copiedTown->governorResearch, expectedProject);
		EXPECT_EQ(copiedTown->spells, originalRows);
		EXPECT_EQ(copiedGovernor->exp, expectedXp);
		EXPECT_EQ(restored->getPlayerState(OWNER)->resources, expectedResources);
		EXPECT_EQ(newHorizonsGovernors::isServing(*copiedTown), shouldServe);
		CMemorySerializer stateWire;
		stateWire.oser & expectedProject;
		newHorizonsGovernors::ResearchState copiedState;
		stateWire.iser & copiedState;
		EXPECT_EQ(copiedState, expectedProject);
		CMemorySerializer mapWire;
		mapWire.iser.cb = gameState().get();
		mapWire.oser & *map();
		CMap copiedMap(gameState().get());
		mapWire.iser & copiedMap;
		EXPECT_TRUE(copiedMap.getSettings().getBoolean(EGameSettings::TOWNS_GOVERNOR_RESEARCH_POC));
		const auto * mapTown = dynamic_cast<const CGTownInstance *>(copiedMap.getObject(town->id));
		ASSERT_NE(mapTown, nullptr);
		EXPECT_EQ(mapTown->governorResearch, expectedProject);
		GameHandlerTestServer restoredServer(restored, OWNER);
		CGameHandler restoredHandler(restoredServer, restored);
		const int income = copiedTown->getOwner() == OWNER ? copiedTown->dailyIncome()[EGameResID::GOLD] : 0;
		restoredHandler.newTurnProcessor->onNewTurn();
		EXPECT_EQ(restored->getPlayerState(OWNER)->resources[EGameResID::GEMS], expectedResources[EGameResID::GEMS]);
		EXPECT_EQ(restored->getPlayerState(OWNER)->resources[EGameResID::GOLD], expectedResources[EGameResID::GOLD] + income);
		if(!shouldServe)
		{
			EXPECT_EQ(copiedTown->governorResearch, expectedProject);
			EXPECT_EQ(copiedGovernor->exp, expectedXp);
		}
	};
	ASSERT_NO_FATAL_FAILURE(checkSnapshot(true));
	handler.newTurnProcessor->onNewTurn();
	ASSERT_EQ(town->governorResearch.daysCompleted, 1);
	moveGovernor(handler, town->visitablePos() + int3(3, 0, 0));
	ASSERT_TRUE(newHorizonsGovernors::isInside(*town, *governor));
	ASSERT_FALSE(newHorizonsGovernors::isServing(*town));
	ASSERT_NO_FATAL_FAILURE(checkSnapshot(false));
	moveGovernor(handler, town->visitablePos());
	town->setVisitingHero(governor);
	handler.newTurnProcessor->onNewTurn();
	ASSERT_TRUE(town->governorResearch.completed.contains(spell));
	ASSERT_NO_FATAL_FAILURE(checkSnapshot(true));
	handler.setOwner(town, PlayerColor::NEUTRAL);
	ASSERT_NO_FATAL_FAILURE(checkSnapshot(false));
}

TEST_F(GovernorResearchTest, MapAndWorldAdmissionRejectInvalidSpellIdsAdventureSpellsAndExcessiveProgress)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	const auto candidate = firstCandidate();
	ASSERT_NE(candidate, SpellID::NONE);
	const auto rejectsBeforeWriting = [this]()
	{
		CMemorySerializer mapWire;
		EXPECT_THROW(mapWire.oser & *map(), std::runtime_error);
		EXPECT_TRUE(mapWire.extractBuffer().empty());
		CMemorySerializer worldWire;
		EXPECT_THROW(worldWire.oser & *gameState(), std::runtime_error);
		EXPECT_TRUE(worldWire.extractBuffer().empty());
	};
	town->governorResearch.activeSpell = SpellID(1000000);
	ASSERT_NO_FATAL_FAILURE(rejectsBeforeWriting());
	town->governorResearch = {};
	town->governorResearch.completed.insert(SpellID(1000000));
	ASSERT_NO_FATAL_FAILURE(rejectsBeforeWriting());
	const auto adventure = newHorizonsMagic::adventureSpellForGuildLevel(gameState()->getMagicRules(), 1);
	ASSERT_NE(adventure, SpellID::NONE);
	town->governorResearch = {};
	town->governorResearch.activeSpell = adventure;
	ASSERT_NO_FATAL_FAILURE(rejectsBeforeWriting());
	town->governorResearch = {};
	town->governorResearch.completed.insert(adventure);
	ASSERT_NO_FATAL_FAILURE(rejectsBeforeWriting());
	town->governorResearch = {};
	town->governorResearch.activeSpell = candidate;
	town->governorResearch.daysCompleted = newHorizonsGovernors::quote(GameConstants::SPELL_LEVELS).days;
	ASSERT_NO_FATAL_FAILURE(rejectsBeforeWriting());
	town->governorResearch.daysCompleted = newHorizonsGovernors::quote(gameState()->getSpellLevel(candidate)).days;
	EXPECT_THROW(gameState()->validateGovernorResearchSerialization(true), std::runtime_error);
	town->governorResearch = {};
}
