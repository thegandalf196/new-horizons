/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../OriginalDataRequirement.h"
#include "../mock/TinyMapGameTest.h"
#include "../mock/GameHandlerTestServer.h"
#include "battles/FullGameSnapshotTypes.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/GameSettings.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/GovernorProjects.h"
#include "../../lib/mapObjects/GovernorProjectRanks.h"
#include "../../lib/mapObjects/GovernorResearch.h"
#include "../../lib/mapObjects/EstatesStewardship.h"
#include "../../lib/modding/CModHandler.h"
#include "../../lib/networkPacks/GovernorProjectPacks.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include "../../lib/spells/CSpell.h"
#include "../../lib/spells/NewHorizonsMagic.h"
#include "../../server/CGameHandler.h"
#include "../../server/GovernorProjectService.h"
#include "../../server/processors/TurnOrderProcessor.h"

namespace
{
using namespace newHorizonsGovernors;
const PlayerColor governorProjectOwner(0);
const PlayerColor governorProjectOpponent(1);

class GovernorProjectTest : public TinyMapGameTest
{
protected:
	/// The world's random starting skills, artifacts and town specializations
	/// are pinned, so the exact rates and costs below do not depend on the clock.
	void configureWorldInitialization(StartInfo &, GameRandomizer & rng) const override { rng.setSeed(1337); }
	CGTownInstance * town = nullptr;
	CGHeroInstance * governor = nullptr;
	CGHeroInstance * visitor = nullptr;
	CGMine * mine = nullptr;
	CGDwelling * dwelling = nullptr;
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
		rules["baseWork"].Integer() = 100;
		rules["researchBaseWork"].Integer() = 100;
		for(const auto key : {"jurisdictionWork", "mineWork", "dwellingCoreWork", "dwellingEliteWork"})
		{
			const int size = std::string(key) == "jurisdictionWork" ? 3 : 2;
			for(int index = 0; index < size; ++index)
				rules[key].Vector().emplace_back(static_cast<int64_t>(std::string(key) == "jurisdictionWork" ? 200 + 100 * index : 100 + 100 * index));
		}
		loaded->overrideGameSetting(EGameSettings::TOWNS_GOVERNOR_RULES, rules);
	}

	void startGame()
	{
		const CreatureID gremlin(CreatureID::decode("core:gremlin"));
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36).playerActive(governorProjectOwner).playerActive(governorProjectOpponent)
			.town({8, 10, 0}, FactionID::TOWER, governorProjectOwner).townGarrison({})
			.town({31, 31, 0}, FactionID::CASTLE, governorProjectOpponent).townGarrison({})
			.mine({11, 10, 0}, MapObjectSubID(2), governorProjectOwner)
			.dwelling({11, 14, 0}, MapObjectSubID(56), governorProjectOwner)
			.hero({25, 25, 0}, HeroTypeID(HeroTypeID::decode("core:solmyr")), governorProjectOwner)
				.heroExperience(0).heroGarrison({{gremlin, 1}}).heroSpells({})
				.heroEquipped({{ArtifactPosition::SPELLBOOK, ArtifactID::SPELLBOOK}})
			.hero({25, 28, 0}, HeroTypeID(HeroTypeID::decode("core:neela")), governorProjectOwner)
				.heroExperience(0).heroGarrison({{gremlin, 1}}).heroSpells({})
				.heroEquipped({{ArtifactPosition::SPELLBOOK, ArtifactID::SPELLBOOK}})
			.hero({30, 28, 0}, HeroTypeID(0), governorProjectOpponent).heroGarrison({{gremlin, 1}});
		startWithMap(std::move(builder));
		town = expectAt<CGTownInstance>({8, 10, 0});
		mine = expectAt<CGMine>({11, 10, 0});
		dwelling = expectAt<CGDwelling>({11, 14, 0});
		governor = findHeroAt({25, 25, 0});
		visitor = findHeroAt({25, 28, 0});
		ASSERT_TRUE(town && mine && dwelling && governor && visitor);
		town->addBuilding(BuildingID::MAGES_GUILD_1);
		ChangeObjPos placement;
		placement.objid = governor->id;
		placement.nPos = town->visitablePos();
		placement.initiator = governorProjectOwner;
		gameState()->apply(placement);
		town->setVisitingHero(governor);
		ASSERT_EQ(map()->governorJurisdictionTown(mine->visitablePos()), town->id);
		ASSERT_EQ(map()->governorJurisdictionTown(dwelling->visitablePos()), town->id);
	}

	void startTurn(CGameHandler & handler)
	{
		handler.onNewTurn();
		handler.turnOrder->addPlayer(governorProjectOwner);
		handler.turnOrder->addPlayer(governorProjectOpponent);
		handler.turnOrder->onGameStarted();
		ASSERT_TRUE(handler.turnOrder->isPlayerMakingTurn(governorProjectOwner));
		ResourceSet treasury;
		for(int resource = 0; resource < 7; ++resource)
			treasury[GameResID(resource)] = 50000;
		handler.giveResources(governorProjectOwner, treasury - gameState()->getPlayerState(governorProjectOwner)->resources);
		ASSERT_TRUE(handler.assignTownSteward(town->id, governor->id, governorProjectOwner));
	}

	void leaveTown(CGameHandler & handler)
	{
		town->setVisitingHero(nullptr);
		handler.changeObjPos(governor->id, town->visitablePos() + int3(3, 0, 0), governorProjectOwner);
		ASSERT_TRUE(newHorizonsGovernors::isInside(*town, *governor));
		ASSERT_EQ(isServing(*town), projectTracksEnabled(*town->cb));
	}

	void returnToTown(CGameHandler & handler)
	{
		handler.changeObjPos(governor->id, town->visitablePos(), governorProjectOwner);
		town->setVisitingHero(governor);
	}
};
}

TEST_F(GovernorProjectTest, PaidQuoteCreatesOneFixedWorkSlotAndRejectsAnotherCharge)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), governorProjectOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(startTurn(handler));
	const auto quote = projectQuote(*town, ProjectType::JURISDICTION, town->id);
	ASSERT_TRUE(quote);
	EXPECT_EQ(quote->requiredWork, 200 * WORK_SCALE);
	EXPECT_EQ(quote->cost[GameResID::GOLD], 2500);
	const auto treasury = gameState()->getPlayerState(governorProjectOwner)->resources;
	ASSERT_TRUE(handler.commissionGovernorProject(town->id, ProjectType::JURISDICTION, town->id, SpellID::NONE, governorProjectOwner));
	const auto project = map()->governorProject(town->id);
	EXPECT_EQ(project.requiredWork, quote->requiredWork);
	EXPECT_EQ(project.completedWork, 0);
	EXPECT_EQ(project.paidCost, quote->cost);
	EXPECT_EQ(project.targetLevel, 1);
	EXPECT_EQ(gameState()->getPlayerState(governorProjectOwner)->resources, treasury - quote->cost);
	EXPECT_FALSE(handler.commissionGovernorProject(town->id, ProjectType::MINE, mine->id, SpellID::NONE, governorProjectOwner));
	EXPECT_EQ(map()->governorProject(town->id), project);
	EXPECT_EQ(gameState()->getPlayerState(governorProjectOwner)->resources, treasury - quote->cost);
}

TEST_F(GovernorProjectTest, ProjectsAdvanceInsideClaimsWhileOnlyResidenceGrantsXpAndSnapshotsCannotRepeat)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), governorProjectOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(startTurn(handler));
	ASSERT_TRUE(handler.commissionGovernorProject(town->id, ProjectType::JURISDICTION, town->id, SpellID::NONE, governorProjectOwner));
	const auto before = map()->governorProject(town->id);
	const auto xp = governor->exp;
	ASSERT_NO_FATAL_FAILURE(leaveTown(handler));
	ASSERT_EQ(map()->governorJurisdictionTown(governor->visitablePos()), town->id);
	ASSERT_TRUE(canWorkOnProject(*town));
	EXPECT_EQ(town->getStewardGoldBeforeHandicap(), 0);
	const auto snapshots = snapshotGovernorDawn(handler);
	ASSERT_EQ(snapshots.size(), 1u);
	EXPECT_EQ(snapshots.front().experience, 0);
	const auto expectedWork = workPerDawn(*town, before.type);
	EXPECT_EQ(expectedWork, 100 * WORK_SCALE);
	handler.onNewTurn();
	EXPECT_EQ(governor->exp, xp);
	EXPECT_EQ(map()->governorProject(town->id).completedWork, expectedWork);
	EXPECT_EQ(newHorizonsEstates::townSteward(*town), governor);
	const auto accepted = map()->governorProject(town->id);
	settleGovernorDawn(handler, snapshots);
	EXPECT_EQ(map()->governorProject(town->id), accepted);
	EXPECT_EQ(governor->exp, xp);
	handler.changeObjPos(governor->id, {25, 25, 0}, governorProjectOwner);
	ASSERT_NE(map()->governorJurisdictionTown(governor->visitablePos()), town->id);
	ASSERT_FALSE(canWorkOnProject(*town));
	EXPECT_TRUE(snapshotGovernorDawn(handler).empty());
	handler.onNewTurn();
	EXPECT_EQ(map()->governorProject(town->id), accepted);
	EXPECT_EQ(governor->exp, xp);
	ASSERT_NO_FATAL_FAILURE(returnToTown(handler));
	const auto residentSnapshots = snapshotGovernorDawn(handler);
	ASSERT_EQ(residentSnapshots.size(), 1u);
	const auto expectedXp = serviceExperience(*town, *governor);
	EXPECT_EQ(expectedXp, 50);
	handler.onNewTurn();
	EXPECT_TRUE(map()->governorProject(town->id).empty());
	EXPECT_EQ(map()->governorJurisdictionExpansion(town->id), 1);
	EXPECT_EQ(governor->exp, xp + expectedXp);
	settleGovernorDawn(handler, residentSnapshots);
	EXPECT_EQ(governor->exp, xp + expectedXp);
}

TEST_F(GovernorProjectTest, MineCompletionAffectsTheFollowingDawnAndPersistsAfterCapture)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), governorProjectOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(startTurn(handler));
	ASSERT_EQ(mine->producedResource, GameResID::ORE);
	const int ordinary = mine->dailyIncome()[GameResID::ORE];
	const auto quote = projectQuote(*town, ProjectType::MINE, mine->id);
	ASSERT_TRUE(quote);
	ASSERT_TRUE(handler.commissionGovernorProject(town->id, ProjectType::MINE, mine->id, SpellID::NONE, governorProjectOwner));
	const auto * owner = gameState()->getPlayerState(governorProjectOwner);
	const auto treasuryBefore = owner->resources;
	const auto dailyBefore = owner->dailyResourceIncome();
	const int futureOre = mineIncomeWithAdditionalOutput(*mine, quote->dailyIncomeIncrease[GameResID::ORE])[GameResID::ORE];
	EXPECT_EQ(futureOre, ordinary + quote->dailyIncomeIncrease[GameResID::ORE]);
	handler.onNewTurn();
	ASSERT_EQ(map()->governorDevelopmentLevel(mine->id), 1);
	EXPECT_EQ(owner->resources, treasuryBefore + dailyBefore);
	EXPECT_EQ(owner->resources[GameResID::ORE], treasuryBefore[GameResID::ORE] + ordinary);
	EXPECT_EQ(mine->dailyIncome()[GameResID::ORE], futureOre);
	const auto treasuryAfter = owner->resources;
	const auto dailyAfter = owner->dailyResourceIncome();
	handler.onNewTurn();
	EXPECT_EQ(owner->resources, treasuryAfter + dailyAfter);
	EXPECT_EQ(owner->resources[GameResID::ORE], treasuryBefore[GameResID::ORE] + ordinary + futureOre);
	handler.setOwner(mine, governorProjectOpponent);
	EXPECT_EQ(map()->governorDevelopmentLevel(mine->id), 1);
	EXPECT_EQ(mine->dailyIncome()[GameResID::ORE], ordinary + quote->dailyIncomeIncrease[GameResID::ORE]);
	EXPECT_EQ(mine->getProducedQuantity(), mine->dailyIncome()[GameResID::ORE]);
}

TEST_F(GovernorProjectTest, ActivePausedSaveRoundTripKeepsPaymentAndWorkWithoutRepeatingService)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), governorProjectOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(startTurn(handler));
	ASSERT_TRUE(handler.commissionGovernorProject(town->id, ProjectType::JURISDICTION, town->id, SpellID::NONE, governorProjectOwner));
	handler.onNewTurn();
	const auto project = map()->governorProject(town->id);
	ASSERT_GT(project.completedWork, 0);
	ASSERT_NO_FATAL_FAILURE(leaveTown(handler));
	handler.changeObjPos(governor->id, {25, 25, 0}, governorProjectOwner);
	ASSERT_FALSE(canWorkOnProject(*town));
	const auto treasury = gameState()->getPlayerState(governorProjectOwner)->resources;
	const auto xp = governor->exp;
	const int settledDay = map()->governorLastServiceDay(town->id);
	auto restored = std::make_shared<CGameState>();
	restored->preInit(LIBRARY);
	restored->loadFromMemory(gameState()->saveToMemory());
	EXPECT_EQ(restored->getMap().governorProject(town->id), project);
	EXPECT_EQ(restored->getMap().governorLastServiceDay(town->id), settledDay);
	EXPECT_EQ(restored->getPlayerState(governorProjectOwner)->resources, treasury);
	EXPECT_EQ(restored->getHero(governor->id)->exp, xp);
	GameHandlerTestServer restoredServer(restored, governorProjectOwner);
	CGameHandler restoredHandler(restoredServer, restored);
	restoredHandler.onNewTurn();
	EXPECT_EQ(restored->getMap().governorProject(town->id), project);
	EXPECT_EQ(restored->getHero(governor->id)->exp, xp);
	EXPECT_EQ(restored->getPlayerState(governorProjectOwner)->resources[GameResID::GEMS], treasury[GameResID::GEMS]);
}

TEST_F(GovernorProjectTest, ForgedWorkAndPrematureCompletionLeaveStateAndTreasuryUntouched)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), governorProjectOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(startTurn(handler));
	ASSERT_TRUE(handler.commissionGovernorProject(town->id, ProjectType::JURISDICTION, town->id, SpellID::NONE, governorProjectOwner));
	const auto before = map()->governorProject(town->id);
	const auto treasury = gameState()->getPlayerState(governorProjectOwner)->resources;
	GovernorProjectChanged forged;
	forged.town = town->id;
	forged.owner = governorProjectOwner;
	forged.before = before;
	forged.serviceDayBefore = map()->governorLastServiceDay(town->id);
	forged.serviceDayAfter = gameState()->getCalendar().getCurrentDay();
	forged.workAward = 100 * WORK_SCALE;
	forged.completed = true;
	EXPECT_THROW(gameState()->apply(forged), std::runtime_error);
	forged.completed = false;
	forged.after = before;
	forged.after.completedWork = 1;
	EXPECT_THROW(gameState()->apply(forged), std::runtime_error);
	forged.workAward = 201 * WORK_SCALE;
	EXPECT_THROW(gameState()->apply(forged), std::runtime_error);
	ASSERT_NO_FATAL_FAILURE(leaveTown(handler));
	handler.changeObjPos(governor->id, {25, 25, 0}, governorProjectOwner);
	ASSERT_FALSE(canWorkOnProject(*town));
	forged.workAward = 100 * WORK_SCALE;
	forged.after.completedWork = forged.workAward;
	EXPECT_THROW(gameState()->apply(forged), std::runtime_error);
	EXPECT_EQ(map()->governorProject(town->id), before);
	EXPECT_EQ(map()->governorLastServiceDay(town->id), forged.serviceDayBefore);
	EXPECT_EQ(gameState()->getPlayerState(governorProjectOwner)->resources, treasury);
}

TEST_F(GovernorProjectTest, CapturingOnlyTheTargetCancelsOnlyItsUnfinishedWork)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), governorProjectOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(startTurn(handler));
	ASSERT_TRUE(handler.commissionGovernorProject(town->id, ProjectType::MINE, mine->id, SpellID::NONE, governorProjectOwner));
	const auto paid = gameState()->getPlayerState(governorProjectOwner)->resources;
	handler.setOwner(mine, governorProjectOpponent);
	EXPECT_TRUE(map()->governorProject(town->id).empty());
	EXPECT_EQ(map()->governorDevelopmentLevel(mine->id), 0);
	EXPECT_EQ(gameState()->getPlayerState(governorProjectOwner)->resources, paid);
	EXPECT_EQ(newHorizonsEstates::townSteward(*town), governor);
	EXPECT_EQ(map()->governorJurisdictionTown(mine->visitablePos()), town->id);
}

TEST_F(GovernorProjectTest, TownCaptureCancelsJurisdictionWorkAndInvalidatesItsFrozenSnapshot)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), governorProjectOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(startTurn(handler));
	ASSERT_TRUE(handler.commissionGovernorProject(town->id, ProjectType::JURISDICTION, town->id,
		SpellID::NONE, governorProjectOwner));
	ASSERT_NO_FATAL_FAILURE(leaveTown(handler));
	const auto snapshots = snapshotGovernorDawn(handler);
	ASSERT_EQ(snapshots.size(), 1u);
	const auto originalClaims = map()->governorJurisdictionTiles(town->id);
	const auto xp = governor->exp;
	handler.setOwner(town, governorProjectOpponent);
	EXPECT_TRUE(map()->governorProject(town->id).empty());
	EXPECT_EQ(newHorizonsEstates::townSteward(*town), nullptr);
	EXPECT_FALSE(canWorkOnProject(*town));
	handler.onNewTurn();
	settleGovernorDawn(handler, snapshots);
	EXPECT_EQ(governor->exp, xp);
	EXPECT_EQ(governor->getOwner(), governorProjectOwner);
	EXPECT_EQ(map()->governorJurisdictionExpansion(town->id), 0);
	EXPECT_EQ(map()->governorJurisdictionTiles(town->id), originalClaims);
	EXPECT_TRUE(map()->governorProject(town->id).empty());
}

TEST_F(GovernorProjectTest, DwellingCompletionWaitsForNextWeeklyGrowthAndDoesNotGrantTroops)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), governorProjectOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(startTurn(handler));
	const auto quote = projectQuote(*town, ProjectType::DWELLING, dwelling->id);
	ASSERT_TRUE(quote);
	ASSERT_EQ(quote->weeklyGrowthIncrease.size(), 1u);
	ASSERT_TRUE(handler.commissionGovernorProject(town->id, ProjectType::DWELLING, dwelling->id, SpellID::NONE, governorProjectOwner));
	const auto stock = dwelling->creatures.front().first;
	const auto heroTroops = governor->getStackCount(SlotID(0));
	handler.onNewTurn();
	ASSERT_EQ(map()->governorDevelopmentLevel(dwelling->id), 1);
	EXPECT_EQ(dwelling->creatures.front().first, stock);
	EXPECT_EQ(governor->getStackCount(SlotID(0)), heroTroops);
	const auto growth = dwelling->normalWeeklyGrowth(0);
	while(gameState()->getCalendar().getDayOfWeek() != 7)
		handler.onNewTurn();
	EXPECT_EQ(dwelling->creatures.front().first, stock);
	handler.onNewTurn();
	const bool accumulates = gameState()->getSettings().getBoolean(EGameSettings::DWELLINGS_ACCUMULATE_WHEN_OWNED);
	EXPECT_EQ(dwelling->creatures.front().first, (accumulates ? stock : 0) + growth);
	EXPECT_EQ(governor->getStackCount(SlotID(0)), heroTroops);
}

TEST_F(GovernorProjectTest, ResearchCompletesInTheGenericSlotAndTeachesThroughNormalGuildLearning)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), governorProjectOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(startTurn(handler));
	const auto candidates = newHorizonsGovernors::candidates(*town);
	ASSERT_FALSE(candidates.empty());
	const auto spell = candidates.front();
	ASSERT_EQ(gameState()->getSpellLevel(spell), 1);
	const auto rows = town->spells;
	ASSERT_TRUE(handler.commissionGovernorResearch(town->id, spell, governorProjectOwner));
	ASSERT_EQ(map()->governorProject(town->id).type, ProjectType::SPELL_RESEARCH);
	EXPECT_EQ(town->governorResearch.activeSpell, SpellID::NONE);
	handler.onNewTurn();
	ASSERT_TRUE(map()->governorProject(town->id).empty());
	EXPECT_TRUE(town->governorResearch.completed.contains(spell));
	EXPECT_TRUE(governor->spellbookContainsSpell(spell));
	EXPECT_EQ(town->spells, rows);
	EXPECT_FALSE(visitor->spellbookContainsSpell(spell));
	handler.giveSpells(town, visitor);
	EXPECT_TRUE(visitor->spellbookContainsSpell(spell));
}

TEST_F(GovernorProjectTest, ResearchRatesUseAdditiveRankAttributesAndScholarWhileLearningScalesHallXpOnce)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	town->addBuilding(BuildingID::MAGES_GUILD_2);
	town->addBuilding(BuildingID::MAGES_GUILD_3);
	const auto candidates = newHorizonsGovernors::candidates(*town);
	const auto selected = std::find_if(candidates.begin(), candidates.end(), [this](SpellID spell)
		{ return gameState()->getSpellLevel(spell) == 3; });
	ASSERT_NE(selected, candidates.end());
	const auto spell = *selected;
	const auto schools = newHorizonsMagic::spellSchoolSkills(gameState()->getMagicRules(), spell);
	ASSERT_FALSE(schools.empty());
	for(const auto school : schools)
		governor->setSecSkillLevel(school, MasteryLevel::ADVANCED, ChangeValueMode::ABSOLUTE);
	const SecondarySkill learning(SecondarySkill::decode("new-horizons:learning"));
	governor->setSecSkillLevel(learning, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	governor->applyPerkSelection({"new-horizons:learning", "new-horizons:learning.scholar"});
	governor->setPrimarySkill(PrimarySkill::KNOWLEDGE, 10, ChangeValueMode::ABSOLUTE);
	governor->setPrimarySkill(PrimarySkill::SPELL_POWER, 5, ChangeValueMode::ABSOLUTE);
	// Starting bonuses may raise the effective attributes above the research cap of five points.
	ASSERT_GE(governor->getPrimSkillLevel(PrimarySkill::KNOWLEDGE), 5);
	ASSERT_GE(governor->getPrimSkillLevel(PrimarySkill::SPELL_POWER), 5);
	const auto advanced = workRate(*governor, ProjectType::SPELL_RESEARCH, spell);
	EXPECT_EQ(advanced.base, 100 * WORK_SCALE);
	EXPECT_EQ(advanced.skill, 30 * WORK_SCALE);
	EXPECT_EQ(advanced.attributes, 10 * WORK_SCALE);
	EXPECT_EQ(advanced.perks, 20 * WORK_SCALE);
	EXPECT_EQ(advanced.total, 160 * WORK_SCALE);
	governor->setSecSkillLevel(schools.front(), MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
	EXPECT_EQ(workRate(*governor, ProjectType::SPELL_RESEARCH, spell).total, 175 * WORK_SCALE);
	governor->setSecSkillLevel(learning, MasteryLevel::ADVANCED, ChangeValueMode::ABSOLUTE);
	town->addBuilding(BuildingID::CITY_HALL);
	EXPECT_EQ(serviceExperience(*town, *governor), 120);
}

TEST_F(GovernorProjectTest, MalformedResearchSaveRejectsUnknownSpellBeforePrefixAndOversizedWork)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	ProjectState project;
	project.type = ProjectType::SPELL_RESEARCH;
	project.target = town->id;
	project.owner = governorProjectOwner;
	project.spell = SpellID(1000000);
	project.targetLevel = 1;
	project.requiredWork = 100 * WORK_SCALE;
	map()->storeGovernorProject(town->id, project);
	CMemorySerializer mapWire;
	mapWire.oser.version = ESerializationVersion::NEW_HORIZONS_GOVERNORS;
	EXPECT_THROW(mapWire.oser & *map(), std::runtime_error);
	EXPECT_TRUE(mapWire.extractBuffer().empty());
	CMemorySerializer worldWire;
	worldWire.oser.version = ESerializationVersion::NEW_HORIZONS_GOVERNORS;
	EXPECT_THROW(worldWire.oser & *gameState(), std::runtime_error);
	EXPECT_TRUE(worldWire.extractBuffer().empty());
	project.requiredWork = MAX_PROJECT_WORK + 1;
	EXPECT_THROW(project.validate(), std::runtime_error);
}

namespace
{
class GovernorProjectRanksTest : public GovernorProjectTest
{
protected:
	void mapLoaded(CMap * loaded) override
	{
		GovernorProjectTest::mapLoaded(loaded);
		auto rules = loaded->getSettings().getValue(EGameSettings::TOWNS_GOVERNOR_RULES);
		rules["projectTrackVersion"].Integer() = 2;
		rules["maximumExpansions"].Integer() = 5;
		for(const auto key : {"jurisdictionWork", "mineWork", "dwellingCoreWork", "dwellingEliteWork", "fortWork",
			"researchProgramWork", "guardProgramWork"})
		{
			auto & rows = rules[key].Vector();
			rows.clear();
			const std::string name(key);
			const int count = name == "mineWork" || name == "dwellingCoreWork" || name == "dwellingEliteWork" || name == "fortWork" ? 4 : 5;
			for(int rank = 0; rank < count; ++rank)
				rows.emplace_back(int64_t(100));
		}
		loaded->overrideGameSetting(EGameSettings::TOWNS_GOVERNOR_RULES, rules);
	}

	void fund(CGameHandler & handler)
	{
		ResourceSet funds;
		for(int resource = 0; resource < 7; ++resource)
			funds[GameResID(resource)] = 1000000;
		handler.giveResources(governorProjectOwner, funds);
	}
};
}

TEST_F(GovernorProjectRanksTest, MineAndDwellingReachVWhileGradeIIIRecruitmentThresholdRemainsTwo)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), governorProjectOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(startTurn(handler));
	fund(handler);
	for(const auto type : {ProjectType::MINE, ProjectType::DWELLING})
	{
		const auto target = type == ProjectType::MINE ? mine->id : dwelling->id;
		for(int rank = 1; rank <= 4; ++rank)
		{
			const auto quote = projectQuote(*town, type, target);
			ASSERT_TRUE(quote);
			EXPECT_EQ(quote->targetLevel, rank);
			ASSERT_TRUE(handler.commissionGovernorProject(town->id, type, target, SpellID::NONE, governorProjectOwner));
			handler.onNewTurn();
			ASSERT_TRUE(map()->governorProject(town->id).empty());
			EXPECT_EQ(map()->governorDevelopmentLevel(target), rank);
		}
		EXPECT_FALSE(projectQuote(*town, type, target));
	}
	EXPECT_EQ(dwellingGrowthBonus(*dwelling, 0), 8);
	auto restored = std::make_shared<CGameState>();
	restored->preInit(LIBRARY);
	restored->loadFromMemory(gameState()->saveToMemory());
	EXPECT_EQ(restored->getMap().governorDevelopmentLevel(dwelling->id), 4);
	EXPECT_EQ(restored->getMap().governorDevelopmentLevel(mine->id), 4);
}

TEST_F(GovernorProjectRanksTest, FiveGuardProgramRanksPersistAndRefillTheirProtectedCapacity)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), governorProjectOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(startTurn(handler));
	fund(handler);
	for(int rank = 1; rank <= 5; ++rank)
	{
		const auto quote = projectQuote(*town, ProjectType::GUARD_PROGRAM, mine->id);
		ASSERT_TRUE(quote);
		EXPECT_EQ(quote->nextCapacity, 5 * rank);
		ASSERT_TRUE(handler.commissionGovernorProject(town->id, ProjectType::GUARD_PROGRAM, mine->id, SpellID::NONE, governorProjectOwner));
		handler.onNewTurn();
		ASSERT_TRUE(map()->governorProject(town->id).empty());
		EXPECT_EQ(currentLevel(*town, ProjectType::GUARD_PROGRAM, mine->id), rank);
		EXPECT_GE(mine->companyDefenderCount(), 5 * rank);
	}
	EXPECT_FALSE(projectQuote(*town, ProjectType::GUARD_PROGRAM, mine->id));
	auto restored = std::make_shared<CGameState>();
	restored->preInit(LIBRARY);
	restored->loadFromMemory(gameState()->saveToMemory());
	EXPECT_EQ(restored->getMap().governorProjectRank(ProjectType::GUARD_PROGRAM, mine->id), 5);
	EXPECT_EQ(dynamic_cast<const CGMine *>(restored->getMap().getObject(mine->id))->companyDefenderCount(), mine->companyDefenderCount());
}

TEST_F(GovernorProjectRanksTest, ResearchProgramRanksAddPermanentWorkAndRejectOlderWriterBeforePrefix)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), governorProjectOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(startTurn(handler));
	fund(handler);
	for(int rank = 1; rank <= 5; ++rank)
	{
		ASSERT_TRUE(handler.commissionGovernorProject(town->id, ProjectType::RESEARCH_PROGRAM, town->id, SpellID::NONE, governorProjectOwner));
		handler.onNewTurn();
		ASSERT_TRUE(map()->governorProject(town->id).empty());
		EXPECT_EQ(currentLevel(*town, ProjectType::RESEARCH_PROGRAM), rank);
		EXPECT_EQ(researchProgramWorkBonusPercent(*town), rank * 5);
	}
	EXPECT_FALSE(projectQuote(*town, ProjectType::RESEARCH_PROGRAM, town->id));
	CMemorySerializer oldMap;
	oldMap.oser.version = ESerializationVersion::NEW_HORIZONS_GOVERNORS;
	EXPECT_THROW(oldMap.oser & *map(), std::runtime_error);
	EXPECT_TRUE(oldMap.extractBuffer().empty());
	CMemorySerializer oldWorld;
	oldWorld.oser.version = ESerializationVersion::NEW_HORIZONS_GOVERNORS;
	EXPECT_THROW(oldWorld.oser & *gameState(), std::runtime_error);
	EXPECT_TRUE(oldWorld.extractBuffer().empty());
	auto restored = std::make_shared<CGameState>();
	restored->preInit(LIBRARY);
	restored->loadFromMemory(gameState()->saveToMemory());
	EXPECT_EQ(restored->getMap().governorProjectRank(ProjectType::RESEARCH_PROGRAM, town->id), 5);
}

TEST_F(GovernorProjectRanksTest, FortReachGrowsLiveAndClaimQueryKeepsDeterministicOrder)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	const auto before = map()->governorJurisdictionTiles(town->id);
	town->addBuilding(BuildingID::CASTLE);
	map()->refreshGovernorJurisdiction(town->id);
	const auto after = map()->governorJurisdictionTiles(town->id);
	EXPECT_GT(after.size(), before.size());
	EXPECT_TRUE(std::ranges::is_sorted(after));
	for(const auto & tile : before)
		EXPECT_EQ(map()->governorJurisdictionTown(tile), town->id);
	EXPECT_EQ(map()->governorJurisdictionTiles(town->id), after);
}

TEST(GovernorProjectStateTest, TargetedTileAndFocusWireRoundTripAndDowngradeAreAtomic)
{
	VCMI_TEST_REQUIRE_ORIGINAL_DATA();
	ProjectState project;
	project.type = ProjectType::SALT_THE_EARTH;
	project.target = ObjectInstanceID(0);
	project.owner = PlayerColor(0);
	project.targetLevel = 2;
	project.requiredWork = 100 * WORK_SCALE;
	project.targetTiles = {{1, 1, 0}, {2, 1, 0}};
	ASSERT_NO_THROW(project.validate());
	CMemorySerializer current;
	current.oser.version = ESerializationVersion::NEW_HORIZONS_GOVERNOR_PROJECT_TRACKS;
	current.oser & project;
	current.iser.version = current.oser.version;
	ProjectState restored;
	current.iser & restored;
	EXPECT_EQ(restored, project);
	CMemorySerializer old;
	old.oser.version = ESerializationVersion::NEW_HORIZONS_GOVERNORS;
	EXPECT_THROW(old.oser & project, std::runtime_error);
	EXPECT_TRUE(old.extractBuffer().empty());
	project.targetTiles.push_back(project.targetTiles.back());
	EXPECT_THROW(project.validate(), std::runtime_error);
	project.targetTiles.clear();
	project.type = ProjectType::LIBRARY_OBSERVATORY;
	project.targetLevel = 3;
	project.focus = ProjectFocus::NATURE;
	EXPECT_NO_THROW(project.validate());
	project.focus = static_cast<ProjectFocus>(127);
	EXPECT_THROW(project.validate(), std::runtime_error);
}

namespace
{
class MarkerOnlyGovernorProjectTest : public GovernorProjectRanksTest
{
protected:
	void mapLoaded(CMap * loaded) override
	{
		GovernorProjectRanksTest::mapLoaded(loaded);
		auto rules = loaded->getSettings().getValue(EGameSettings::TOWNS_GOVERNOR_RULES);
		rules.Struct().erase("maximumExpansions");
		loaded->overrideGameSetting(EGameSettings::TOWNS_GOVERNOR_RULES, rules);
	}
};
}

TEST_F(MarkerOnlyGovernorProjectTest, CapturedTrackPolicyDefaultsToFiveExpansions)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	for(int rank = 1; rank <= 5; ++rank)
	{
		ASSERT_TRUE(map()->expandGovernorJurisdiction(town->id));
		EXPECT_EQ(map()->governorJurisdictionExpansion(town->id), rank);
	}
	EXPECT_FALSE(map()->canExpandGovernorJurisdiction(town->id));
	EXPECT_FALSE(map()->expandGovernorJurisdiction(town->id));
}

TEST_F(GovernorProjectRanksTest, LandSaveAdmissionRequiresExactSavedRankAndOwnClaimBeforePrefix)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	map()->storeGovernorProjectRank(ProjectType::RECLAMATION_PROGRAM, town->id, 1);
	ProjectState project;
	project.type = ProjectType::LAND_RECLAMATION;
	project.target = town->id;
	project.owner = governorProjectOwner;
	project.targetLevel = 1;
	project.requiredWork = 100 * WORK_SCALE;
	project.targetTiles = {town->visitablePos() + int3(1, 0, 0)};
	ASSERT_EQ(map()->governorJurisdictionTown(project.targetTiles.front()), town->id);
	map()->storeGovernorProject(town->id, project);
	EXPECT_NO_THROW(map()->validateGovernorAdministrationSerialization(true));
	const auto rejectsBeforePrefix = [&]()
	{
		map()->storeGovernorProject(town->id, project);
		CMemorySerializer wire;
		wire.oser.version = ESerializationVersion::NEW_HORIZONS_GOVERNOR_PROJECT_TRACKS;
		EXPECT_THROW(wire.oser & *map(), std::runtime_error);
		EXPECT_TRUE(wire.extractBuffer().empty());
	};
	project.targetLevel = 2;
	rejectsBeforePrefix();
	project.targetLevel = 1;
	project.targetTiles = {{36, 36, 0}};
	rejectsBeforePrefix();
	project.targetTiles = {{31, 31, 0}};
	ASSERT_NE(map()->governorJurisdictionTown(project.targetTiles.front()), town->id);
	rejectsBeforePrefix();
	map()->storeGovernorProject(town->id, {});
}

TEST(GovernorProjectRulesTest, StandaloneSettingsRejectNewKeysOn1183ButKeepLegacyPolicyWritable)
{
	for(const auto key : {"hallIncomePercent", "hallCostPercent", "projectTrackVersion"})
	{
		JsonNode input;
		input["towns"]["governors"].Bool() = true;
		input["towns"]["governorRules"][key].Integer() = std::string(key) == "projectTrackVersion" ? 2 : 100;
		GameSettings settings;
		ASSERT_NO_THROW(settings.loadOverrides(input));
		CMemorySerializer old;
		old.oser.version = ESerializationVersion::NEW_HORIZONS_GOVERNORS;
		EXPECT_THROW(old.oser & settings, std::runtime_error);
		EXPECT_TRUE(old.extractBuffer().empty());
	}
	JsonNode legacy;
	legacy["towns"]["governors"].Bool() = true;
	legacy["towns"]["governorRules"]["maximumExpansions"].Integer() = 3;
	GameSettings settings;
	ASSERT_NO_THROW(settings.loadOverrides(legacy));
	CMemorySerializer old;
	old.oser.version = ESerializationVersion::NEW_HORIZONS_GOVERNORS;
	EXPECT_NO_THROW(old.oser & settings);
	JsonNode malformed;
	malformed["towns"]["governorRules"]["maximumExpansions"].String() = "three";
	EXPECT_THROW(settings.loadOverrides(malformed), std::runtime_error);
	malformed["towns"]["governorRules"]["maximumExpansions"].Float() = 3.5;
	EXPECT_THROW(settings.loadOverrides(malformed), std::runtime_error);
}


TEST_F(GovernorProjectRanksTest, ActiveClaimServiceGrantsXpGoldAndWorkOnceAndOutsidePausesAll)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), governorProjectOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(startTurn(handler));
	const int gold = town->getStewardGoldBeforeHandicap();
	ASSERT_GT(gold, 0);
	ASSERT_TRUE(handler.commissionGovernorProject(town->id, ProjectType::JURISDICTION, town->id, SpellID::NONE, governorProjectOwner));
	const auto project = map()->governorProject(town->id);
	ASSERT_NO_FATAL_FAILURE(leaveTown(handler));
	ASSERT_TRUE(isServing(*town));
	ASSERT_EQ(map()->governorJurisdictionTown(governor->visitablePos()), town->id);
	EXPECT_EQ(town->getStewardGoldBeforeHandicap(), gold);
	const auto xp = governor->exp;
	const auto expectedXp = serviceExperience(*town, *governor);
	const auto snapshots = snapshotGovernorDawn(handler);
	ASSERT_EQ(snapshots.size(), 1u);
	EXPECT_EQ(snapshots.front().experience, expectedXp);
	const auto expectedWork = workPerDawn(*town, project.type);
	handler.onNewTurn();
	EXPECT_EQ(governor->exp, xp + expectedXp);
	EXPECT_TRUE(map()->governorProject(town->id).empty());
	EXPECT_EQ(map()->governorJurisdictionExpansion(town->id), 1);
	EXPECT_GE(expectedWork, project.requiredWork);
	settleGovernorDawn(handler, snapshots);
	EXPECT_EQ(governor->exp, xp + expectedXp);
	ASSERT_TRUE(handler.commissionGovernorProject(town->id, ProjectType::JURISDICTION, town->id, SpellID::NONE, governorProjectOwner));
	const auto paused = map()->governorProject(town->id);
	handler.changeObjPos(governor->id, {25, 25, 0}, governorProjectOwner);
	EXPECT_FALSE(isServing(*town));
	EXPECT_FALSE(canWorkOnProject(*town));
	EXPECT_EQ(town->getStewardGoldBeforeHandicap(), 0);
	EXPECT_EQ(newHorizonsEstates::townSteward(*town), governor);
	EXPECT_TRUE(snapshotGovernorDawn(handler).empty());
	handler.onNewTurn();
	EXPECT_EQ(governor->exp, xp + expectedXp);
	EXPECT_EQ(map()->governorJurisdictionExpansion(town->id), 1);
	EXPECT_EQ(map()->governorProject(town->id), paused);
}

TEST_F(GovernorProjectRanksTest, IdleClaimServiceGrantsNormalXpOnceWithoutRequiringTownResidence)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), governorProjectOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(startTurn(handler));
	ASSERT_NO_FATAL_FAILURE(leaveTown(handler));
	ASSERT_TRUE(isServing(*town));
	ASSERT_TRUE(map()->governorProject(town->id).empty());
	const auto xp = governor->exp;
	const auto expectedXp = serviceExperience(*town, *governor);
	const auto snapshots = snapshotGovernorDawn(handler);
	ASSERT_EQ(snapshots.size(), 1u);
	EXPECT_EQ(snapshots.front().experience, expectedXp);
	EXPECT_EQ(snapshots.front().work, 0);
	handler.onNewTurn();
	EXPECT_EQ(governor->exp, xp + expectedXp);
	const int day = map()->governorLastServiceDay(town->id);
	EXPECT_EQ(day, gameState()->getCalendar().getCurrentDay());
	settleGovernorDawn(handler, snapshots);
	EXPECT_EQ(governor->exp, xp + expectedXp);
	EXPECT_EQ(map()->governorLastServiceDay(town->id), day);
	handler.setOwner(town, governorProjectOpponent);
	EXPECT_FALSE(isServing(*town));
	EXPECT_FALSE(canWorkOnProject(*town));
	EXPECT_TRUE(snapshotGovernorDawn(handler).empty());
}
