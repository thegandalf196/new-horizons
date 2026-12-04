/* Part of VCMI engine; GNU General Public License v2.0 or later. */
#include "StdInc.h"
#include "../mock/TinyMapGameTest.h"
#include "../mock/GameHandlerTestServer.h"
#include "battles/FullGameSnapshotTypes.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/GovernorProjects.h"
#include "../../lib/mapObjects/EstatesStewardship.h"
#include "../../lib/modding/CModHandler.h"
#include "../../lib/networkPacks/StackLocation.h"
#include "../../lib/serializer/CMemorySerializer.h"
#include "../../server/CGameHandler.h"
#include "../../server/processors/TurnOrderProcessor.h"

namespace
{
using namespace newHorizonsGovernors;
const PlayerColor guardOwner(0);
const PlayerColor guardEnemy(1);

class GovernorMineGuardsTest : public TinyMapGameTest
{
protected:
	CGTownInstance * town = nullptr;
	CGHeroInstance * governor = nullptr;
	CGMine * mine = nullptr;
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
		rules["rankBonusPercent"].Integer() = 0;
		loaded->overrideGameSetting(EGameSettings::TOWNS_GOVERNOR_RULES, rules);
	}
	void startGame()
	{
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36).playerActive(guardOwner).playerActive(guardEnemy)
			.town({8, 10, 0}, FactionID::TOWER, guardOwner).townGarrison({})
			.town({31, 31, 0}, FactionID::CASTLE, guardEnemy).townGarrison({})
			.mine({11, 10, 0}, MapObjectSubID(2), guardOwner)
			.hero({25, 25, 0}, HeroTypeID(HeroTypeID::decode("core:solmyr")), guardOwner)
				.heroExperience(0).heroGarrison({{CreatureID(0), 1}});
		startWithMap(std::move(builder));
		town = expectAt<CGTownInstance>({8, 10, 0});
		mine = expectAt<CGMine>({11, 10, 0});
		governor = findHeroAt({25, 25, 0});
		ASSERT_TRUE(town && mine && governor);
		ASSERT_EQ(map()->governorJurisdictionTown(mine->visitablePos()), town->id);
	}
	void prepare(CGameHandler & handler)
	{
		handler.onNewTurn();
		handler.turnOrder->addPlayer(guardOwner);
		handler.turnOrder->addPlayer(guardEnemy);
		handler.turnOrder->onGameStarted();
		handler.giveResource(guardOwner, GameResID::GOLD, 50000);
		handler.changeObjPos(governor->id, town->visitablePos(), guardOwner);
		town->setVisitingHero(governor);
		ASSERT_TRUE(handler.assignTownSteward(town->id, governor->id, guardOwner));
	}
	bool commission(CGameHandler & handler)
	{
		return handler.commissionGovernorProject(town->id, ProjectType::MINE_GUARDS, mine->id, SpellID::NONE, guardOwner);
	}
	void finish(CGameHandler & handler)
	{
		for(int day = 0; day < 4; ++day)
			handler.onNewTurn();
		ASSERT_TRUE(map()->governorProject(town->id).empty());
	}
};
}

TEST_F(GovernorMineGuardsTest, PaidCompletionAddsFiveProtectedGuardsAndRepeatQuoteReflectsLosses)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), guardOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(prepare(handler));
	const auto quote = projectQuote(*town, ProjectType::MINE_GUARDS, mine->id);
	ASSERT_TRUE(quote);
	EXPECT_EQ(quote->targetLevel, 5);
	EXPECT_EQ(quote->mineGuardsIncrease, 5);
	EXPECT_EQ(quote->cost[GameResID::GOLD], 1000);
	EXPECT_EQ(quote->requiredWork, 400 * WORK_SCALE);
	const int before = gameState()->getPlayerState(guardOwner)->resources[GameResID::GOLD];
	ASSERT_TRUE(commission(handler));
	EXPECT_EQ(gameState()->getPlayerState(guardOwner)->resources[GameResID::GOLD], before - 1000);
	ASSERT_NO_FATAL_FAILURE(finish(handler));
	EXPECT_EQ(mine->companyDefenderCount(), 5);
	EXPECT_EQ(mine->getCompanyDefenseLastWeek(), -1);
	ASSERT_TRUE(mine->isCompanySlot(SlotID(0)));
	EXPECT_FALSE(handler.moveStack(StackLocation(mine->id, SlotID(0)), StackLocation(governor->id, SlotID(1)), 1));
	EXPECT_FALSE(handler.disbandCreature(mine->id, SlotID(0)));
	EXPECT_FALSE(projectQuote(*town, ProjectType::MINE_GUARDS, mine->id));
	mine->setStackCount(SlotID(0), 2); // Simulate survivors after a battle.
	const auto replacement = projectQuote(*town, ProjectType::MINE_GUARDS, mine->id);
	ASSERT_TRUE(replacement);
	EXPECT_EQ(replacement->mineGuardsIncrease, 3);
	ASSERT_TRUE(commission(handler));
	ASSERT_NO_FATAL_FAILURE(finish(handler));
	EXPECT_EQ(mine->companyDefenderCount(), 5);
}

TEST_F(GovernorMineGuardsTest, IndependentCompanyGrowthMayMeetTargetWithoutExtraAwardOrReceiptChange)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), guardOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(prepare(handler));
	mine->grantWeeklyCompanyDefenders(handler, 0, 2);
	ASSERT_EQ(mine->companyDefenderCount(), 2);
	const auto quote = projectQuote(*town, ProjectType::MINE_GUARDS, mine->id);
	ASSERT_TRUE(quote);
	EXPECT_EQ(quote->mineGuardsIncrease, 3);
	ASSERT_TRUE(commission(handler));
	mine->grantWeeklyCompanyDefenders(handler, 1, 2);
	mine->grantWeeklyCompanyDefenders(handler, 2, 2);
	ASSERT_EQ(mine->companyDefenderCount(), 6);
	ASSERT_NO_FATAL_FAILURE(finish(handler));
	EXPECT_EQ(mine->companyDefenderCount(), 6);
	EXPECT_EQ(mine->getCompanyDefenseLastWeek(), 2);
	mine->grantWeeklyCompanyDefenders(handler, 2, 10);
	EXPECT_EQ(mine->companyDefenderCount(), 6);
}

TEST_F(GovernorMineGuardsTest, FilledArmyPausesPaidWorkAndResumesWithoutReplacingAuthoredGuards)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), guardOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(prepare(handler));
	ASSERT_TRUE(commission(handler));
	handler.onNewTurn();
	const auto progress = map()->governorProject(town->id);
	ASSERT_GT(progress.completedWork, 0);
	for(int slot = 0; slot < 7; ++slot)
		ASSERT_TRUE(mine->setCreature(SlotID(slot), CreatureID(0), slot + 1));
	const auto xp = governor->exp;
	handler.onNewTurn();
	EXPECT_EQ(map()->governorProject(town->id), progress);
	EXPECT_GT(governor->exp, xp);
	EXPECT_EQ(mine->companyDefenderCount(), 0);
	for(int slot = 0; slot < 7; ++slot)
		EXPECT_EQ(mine->getStackCount(SlotID(slot)), slot + 1);
	ASSERT_TRUE(handler.eraseStack(StackLocation(mine->id, SlotID(6))));
	ASSERT_NO_FATAL_FAILURE(finish(handler));
	EXPECT_EQ(mine->companyDefenderCount(), 5);
	for(int slot = 0; slot < 6; ++slot)
		EXPECT_EQ(mine->getStackCount(SlotID(slot)), slot + 1);
}

TEST_F(GovernorMineGuardsTest, FullOrForeignMinesRejectAdmissionAndCaptureClearsOnlyProtectedGuards)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), guardOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(prepare(handler));
	for(int slot = 0; slot < 7; ++slot)
		ASSERT_TRUE(mine->setCreature(SlotID(slot), CreatureID(0), 1));
	EXPECT_FALSE(projectQuote(*town, ProjectType::MINE_GUARDS, mine->id));
	EXPECT_FALSE(commission(handler));
	for(int slot = 0; slot < 7; ++slot)
		ASSERT_TRUE(handler.eraseStack(StackLocation(mine->id, SlotID(slot))));
	const CreatureID rogue(CreatureID::decode("core:rogue"));
	ASSERT_TRUE(mine->setCreature(SlotID(0), rogue, 2));
	ASSERT_TRUE(commission(handler));
	ASSERT_NO_FATAL_FAILURE(finish(handler));
	ASSERT_EQ(mine->companyDefenderCount(), 5);
	EXPECT_EQ(mine->getStackCount(SlotID(0)), 2);
	handler.setOwner(mine, guardEnemy);
	EXPECT_FALSE(mine->hasCompanyDefenders());
	EXPECT_EQ(mine->stacksCount(), 1u);
	EXPECT_EQ(mine->getStackCount(SlotID(0)), 2);
	EXPECT_FALSE(projectQuote(*town, ProjectType::MINE_GUARDS, mine->id));
}

TEST_F(GovernorMineGuardsTest, SavePreservesProtectedProvenanceAndOlderMineWriterRefusesItBeforePrefix)
{
	ASSERT_NO_FATAL_FAILURE(startGame());
	GameHandlerTestServer server(gameState(), guardOwner);
	CGameHandler handler(server, gameState());
	ASSERT_NO_FATAL_FAILURE(prepare(handler));
	ASSERT_TRUE(commission(handler));
	ASSERT_NO_FATAL_FAILURE(finish(handler));
	auto restored = std::make_shared<CGameState>();
	restored->preInit(LIBRARY);
	restored->loadFromMemory(gameState()->saveToMemory());
	const auto * copy = dynamic_cast<const CGMine *>(restored->getObj(mine->id));
	ASSERT_NE(copy, nullptr);
	EXPECT_EQ(copy->companyDefenderCount(), 5);
	EXPECT_EQ(copy->getCompanyDefenseLastWeek(), -1);
	CMemorySerializer wire;
	wire.oser.version = ESerializationVersion::NEW_HORIZONS_GOVERNOR_RESEARCH;
	EXPECT_THROW(wire.oser & *mine, std::runtime_error);
	EXPECT_TRUE(wire.extractBuffer().empty());
}
