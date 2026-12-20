/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "nullkiller2/NullkillerTest.h"
#include "AI/Nullkiller2/GovernorAdministrationAI.h"
#include "AI/Nullkiller2/GovernorProjectAI.h"
#include "AI/Nullkiller2/GovernorRecruitmentAI.h"
#include "AI/Nullkiller2/EstatesAdministration.h"
#include "AI/Nullkiller2/Goals/BuyArmy.h"
#include "AI/Nullkiller2/Engine/TaskExecution.h"
#include "AI/Nullkiller2/Engine/Nullkiller.h"
#include "lib/CPlayerState.h"
#include "lib/GameLibrary.h"
#include "lib/GameSettings.h"
#include "lib/callback/CCallback.h"
#include "lib/callback/IClient.h"
#include "lib/mapObjects/CGHeroInstance.h"
#include "lib/mapObjects/CGTownInstance.h"
#include "lib/mapObjects/EstatesStewardship.h"
#include "lib/mapObjects/GovernorResearch.h"
#include "lib/mapObjects/GovernorLandUse.h"
#include "lib/mapObjects/TownRecruitmentOffers.h"
#include "lib/mapObjects/MiscObjects.h"
#include "lib/networkPacks/GovernorProjectPacks.h"
#include "lib/networkPacks/PacksForClient.h"
#include "lib/networkPacks/PacksForServer.h"
#include "lib/serializer/CMemorySerializer.h"
#include "lib/spells/CSpell.h"
#include "lib/spells/NewHorizonsMagic.h"
#include "mock/GameHandlerTestServer.h"
#include "server/CGameHandler.h"
#include "server/processors/TurnOrderProcessor.h"

namespace
{
const PlayerColor governorOwner(0);
const PlayerColor governorOpponent(1);

class GovernorAILoopback final : public IClient
{
	CGameHandler & handler;
	int requestId = 0;
public:
	int movements = 0;
	int requests = 0;
	std::vector<CommissionGovernorProject> projects;
	std::vector<RecruitCreatures> recruits;
	explicit GovernorAILoopback(CGameHandler & handler) : handler(handler) {}
	std::optional<BattleAction> makeSurrenderRetreatDecision(PlayerColor,
		const BattleID &, const BattleStateInfoForRetreat &) override { return std::nullopt; }
	int sendRequest(const CPackForServer & request, PlayerColor owner, bool) override
	{
		++requests;
		if(dynamic_cast<const MoveHero *>(&request))
			++movements;
		if(const auto * project = dynamic_cast<const CommissionGovernorProject *>(&request))
			projects.push_back(*project);
		if(const auto * recruit = dynamic_cast<const RecruitCreatures *>(&request))
			recruits.push_back(*recruit);
		auto incoming = CMemorySerializer::deepCopy(request);
		incoming->player = owner;
		incoming->requestID = ++requestId;
		handler.handleReceivedPack(GameConnectionID::FIRST_CONNECTION, *incoming);
		return requestId;
	}
};

class GovernorAdministrationAITest : public NullkillerTest
{
protected:
	CGTownInstance * town = nullptr;
	CGHeroInstance * scout = nullptr;
	CGHeroInstance * mainHero = nullptr;
	CGMine * mine = nullptr;
	std::unique_ptr<GameHandlerTestServer> server;
	std::unique_ptr<CGameHandler> handler;
	std::unique_ptr<GovernorAILoopback> client;
	std::unique_ptr<NK2AI::AIGateway> gateway;
	bool policyEnabled = true;
	bool immediateThreat = false;
	bool newTracks = false;
	bool addDwelling = false;
	bool enemyHeroPresent = true;
	bool governorsOff = false;
	Services * gameServices() override { return LIBRARY; }
	void configureWorldInitialization(StartInfo & info, GameRandomizer &) const override
	{
		if(governorsOff)
			info.extraOptionsInfo.governors = false;
	}
	void configurePlayer(PlayerSettings & settings) const override
	{
		settings.connectedPlayerIDs.clear();
	}
	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		JsonNode mode;
		mode.Bool() = true;
		loaded->overrideGameSetting(EGameSettings::TOWNS_GOVERNORS, mode);
		JsonNode rules;
		rules["aiAdministration"].Bool() = policyEnabled;
		if(newTracks)
			rules["projectTrackVersion"].Integer() = 2;
		loaded->overrideGameSetting(EGameSettings::TOWNS_GOVERNOR_RULES, rules);
	}
	void prepare()
	{
		const CreatureID pikeman(CreatureID::decode("core:pikeman"));
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(72, false).playerActive(governorOwner).playerActive(governorOpponent)
			.town({8, 10, 0}, FactionID::CASTLE, governorOwner).townGarrison({})
			.town({65, 65, 0}, FactionID::TOWER, governorOpponent).townGarrison({})
			.mine({10, 12, 0}, MapObjectSubID(2), governorOwner)
			.hero({15, 20, 0}, HeroTypeID(0), governorOwner).heroGarrison({{pikeman, 500}})
			.hero({15, 23, 0}, HeroTypeID(1), governorOwner).heroGarrison({{pikeman, 1}});
		if(enemyHeroPresent)
			builder.hero(immediateThreat ? int3(8, 8, 0) : int3(65, 62, 0), HeroTypeID(2), governorOpponent)
				.heroGarrison({{pikeman, 1000}});
		if(addDwelling)
			builder.dwelling({11, 14, 0}, MapObjectSubID(56), governorOwner);
		ASSERT_NO_FATAL_FAILURE(startWithMap(std::move(builder)));
		town = expectAt<CGTownInstance>({8, 10, 0});
		mainHero = findHeroAt({15, 20, 0});
		scout = findHeroAt({15, 23, 0});
		mine = expectAt<CGMine>({10, 12, 0});
		ASSERT_TRUE(town && mainHero && scout && mine);
		ChangeObjPos placement;
		placement.objid = scout->id;
		placement.nPos = town->visitablePos();
		placement.initiator = governorOwner;
		gameState()->apply(placement);
		town->setVisitingHero(scout);
		revealMap(governorOwner);
		server = std::make_unique<GameHandlerTestServer>(gameState(), governorOwner);
		handler = std::make_unique<CGameHandler>(*server, gameState());
		handler->turnOrder->addPlayer(governorOwner);
		handler->turnOrder->addPlayer(governorOpponent);
		handler->turnOrder->onGameStarted();
		ASSERT_TRUE(handler->turnOrder->isPlayerMakingTurn(governorOwner));
		client = std::make_unique<GovernorAILoopback>(*handler);
		gateway = makeGateway(governorOwner, client.get());
		gateway->nullkiller->heroManager->update();
		gateway->nullkiller->dangerHitMap->updateHitMap();
		ASSERT_EQ(NK2AI::governorAdministrationEnabled(*gateway->cc), policyEnabled && !governorsOff);
		ASSERT_EQ(newHorizonsGovernors::canAppoint(*town, *scout), !governorsOff) << "Governor-only stewards";
		ASSERT_TRUE(gateway->nullkiller->dangerHitMap->isHitMapUpToDate());
		if(!immediateThreat)
		{
			const auto peaceful = [](const NK2AI::HitMapInfo & threat)
			{
				return threat.danger == 0 || threat.turn > 1;
			};
			const auto & forecast = gateway->nullkiller->dangerHitMap->getObjectThreat(town);
			ASSERT_TRUE(peaceful(forecast.fastestDanger)) << "Arrival turn " << int(forecast.fastestDanger.turn);
			ASSERT_TRUE(peaceful(forecast.maximumDanger)) << "Arrival turn " << int(forecast.maximumDanger.turn);
			ASSERT_TRUE(std::ranges::all_of(gateway->nullkiller->dangerHitMap->getTownThreats(town), peaceful));
		}
		ASSERT_EQ(gateway->nullkiller->heroManager->getHeroRoleOrDefaultInefficient(mainHero), NK2AI::HeroRole::MAIN);
		ASSERT_EQ(gateway->nullkiller->heroManager->getHeroRoleOrDefaultInefficient(scout), NK2AI::HeroRole::SCOUT);
	}
	ResourceSet projectBudget() const
	{
		ResourceSet result;
		for(const auto resource : {GameResID::WOOD, GameResID::MERCURY, GameResID::ORE,
			GameResID::SULFUR, GameResID::CRYSTAL, GameResID::GEMS})
			result[resource] = 100;
		result[GameResID::GOLD] = 100000;
		return result;
	}
};
}

TEST_F(GovernorAdministrationAITest, AppointsAndRetainsActualResidentScoutWithoutMovingEitherHero)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto mainPosition = mainHero->visitablePos();
	const auto scoutPosition = scout->visitablePos();
	NK2AI::appointResidentGovernors(*gateway->nullkiller);
	ASSERT_EQ(newHorizonsEstates::townSteward(*town), scout);
	const auto requests = client->requests;
	NK2AI::reserveResidentGovernors(*gateway->nullkiller);
	EXPECT_EQ(gateway->nullkiller->getHeroLockedReason(scout), NK2AI::HeroLockedReason::GOVERNOR);
	EXPECT_FALSE(gateway->nullkiller->isHeroLocked(mainHero));
	EXPECT_EQ(client->requests, requests);
	EXPECT_EQ(client->movements, 0);
	EXPECT_EQ(mainHero->visitablePos(), mainPosition);
	EXPECT_EQ(scout->visitablePos(), scoutPosition);
}

TEST_F(GovernorAdministrationAITest, VisitingMainHeroIsNeverAppointed)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	town->setVisitingHero(nullptr);
	handler->changeObjPos(mainHero->id, town->visitablePos(), governorOwner);
	town->setVisitingHero(mainHero);
	NK2AI::appointResidentGovernors(*gateway->nullkiller);
	EXPECT_EQ(newHorizonsEstates::townSteward(*town), nullptr);
	EXPECT_EQ(client->requests, 0);
}

TEST_F(GovernorAdministrationAITest, LeavingTownReleasesLockAndRetainsOfficeWithoutRecall)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	NK2AI::appointResidentGovernors(*gateway->nullkiller);
	ASSERT_EQ(newHorizonsEstates::townSteward(*town), scout);
	NK2AI::reserveResidentGovernors(*gateway->nullkiller);
	town->setVisitingHero(nullptr);
	handler->changeObjPos(scout->id, town->visitablePos() + int3(1, 0, 0), governorOwner);
	const auto requests = client->requests;
	NK2AI::reserveResidentGovernors(*gateway->nullkiller);
	EXPECT_FALSE(gateway->nullkiller->isHeroLocked(scout));
	EXPECT_EQ(newHorizonsEstates::townSteward(*town), scout);
	EXPECT_EQ(client->requests, requests);
	EXPECT_EQ(client->movements, 0);
}

TEST_F(GovernorAdministrationAITest, ImminentThreatLeavesScoutAvailableForOrdinaryDefenseAndEscape)
{
	immediateThreat = true;
	ASSERT_NO_FATAL_FAILURE(prepare());
	ASSERT_TRUE(handler->assignTownSteward(town->id, scout->id, governorOwner));
	gateway->nullkiller->lockHero(scout, NK2AI::HeroLockedReason::GOVERNOR);
	NK2AI::reserveResidentGovernors(*gateway->nullkiller);
	EXPECT_FALSE(gateway->nullkiller->isHeroLocked(scout));
	EXPECT_EQ(client->movements, 0);
}

TEST_F(GovernorAdministrationAITest, PolicyComparisonDisablesDecisionsWhileKeepingGovernorMechanics)
{
	policyEnabled = false;
	ASSERT_NO_FATAL_FAILURE(prepare());
	NK2AI::appointResidentGovernors(*gateway->nullkiller);
	EXPECT_EQ(client->requests, 0);
	ASSERT_TRUE(handler->assignTownSteward(town->id, scout->id, governorOwner));
	NK2AI::reserveResidentGovernors(*gateway->nullkiller);
	EXPECT_FALSE(gateway->nullkiller->isHeroLocked(scout));
	EXPECT_EQ(newHorizonsEstates::townSteward(*town), scout);
}

TEST_F(GovernorAdministrationAITest, NoResidentOfficeReturnsBeforeScanningOwnedHoldings)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	NK2AI::GovernorAdministrationStats stats;
	EXPECT_TRUE(NK2AI::planGovernorProjects(*gateway->nullkiller, projectBudget(), stats).empty());
	EXPECT_EQ(stats.towns, 1);
	EXPECT_EQ(stats.holdings, 0);
	EXPECT_EQ(stats.quoted, 0);
	EXPECT_EQ(client->requests, 0);
}

TEST_F(GovernorAdministrationAITest, ProfitableOwnedMineUsesExactQuoteAndAcceptedCommandWithoutMovement)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	NK2AI::appointResidentGovernors(*gateway->nullkiller);
	ASSERT_EQ(newHorizonsEstates::townSteward(*town), scout);
	ASSERT_EQ(gateway->cc->getGovernorJurisdictionObject(mine->id), town->id);
	const auto budget = projectBudget();
	gameState()->getPlayerState(governorOwner)->resources = budget;
	NK2AI::GovernorAdministrationStats stats;
	const auto plans = NK2AI::planGovernorProjects(*gateway->nullkiller, budget, stats);
	ASSERT_EQ(plans.size(), 1);
	const auto & project = plans.front();
	EXPECT_EQ(project.type, newHorizonsGovernors::ProjectType::MINE);
	EXPECT_EQ(project.target, mine->id);
	EXPECT_GT(project.score, 0);
	EXPECT_LE(stats.quoted, 66);
	EXPECT_GE(gateway->cc->commissionGovernorProject(project.town, project.type, project.target), 0);
	const auto accepted = gateway->cc->getGovernorProject(town->id);
	EXPECT_EQ(accepted.type, project.type);
	EXPECT_EQ(accepted.target, mine->id);
	EXPECT_EQ(accepted.requiredWork, project.quote.requiredWork);
	EXPECT_EQ(gameState()->getPlayerState(governorOwner)->resources, budget - project.quote.cost);
	EXPECT_EQ(client->projects.size(), 1);
	EXPECT_EQ(client->movements, 0);
	NK2AI::GovernorAdministrationStats repeated;
	EXPECT_TRUE(NK2AI::planGovernorProjects(*gateway->nullkiller, budget, repeated).empty());
	EXPECT_EQ(repeated.holdings, 0);
	EXPECT_EQ(repeated.quoted, 0);
}

TEST_F(GovernorAdministrationAITest, UnaffordableProjectAndOutsideJurisdictionProduceNoCommands)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	NK2AI::appointResidentGovernors(*gateway->nullkiller);
	ASSERT_EQ(newHorizonsEstates::townSteward(*town), scout);
	NK2AI::GovernorAdministrationStats stats;
	EXPECT_TRUE(NK2AI::planGovernorProjects(*gateway->nullkiller, {}, stats).empty());
	town->setVisitingHero(nullptr);
	handler->changeObjPos(scout->id, {30, 30, 0}, governorOwner);
	ASSERT_NE(gateway->cc->getGovernorJurisdictionTown(scout->visitablePos()), town->id);
	NK2AI::GovernorAdministrationStats away;
	const auto requests = client->requests;
	EXPECT_TRUE(NK2AI::planGovernorProjects(*gateway->nullkiller, projectBudget(), away).empty());
	EXPECT_EQ(away.quoted, 0);
	EXPECT_EQ(client->requests, requests);
}

TEST_F(GovernorAdministrationAITest, InsideJurisdictionWorkQualifiesWithoutTownResidencyOrRecall)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	NK2AI::appointResidentGovernors(*gateway->nullkiller);
	ASSERT_EQ(newHorizonsEstates::townSteward(*town), scout);
	town->setVisitingHero(nullptr);
	handler->changeObjPos(scout->id, town->visitablePos() + int3(1, 0, 0), governorOwner);
	ASSERT_EQ(gateway->cc->getGovernorJurisdictionTown(scout->visitablePos()), town->id);
	ASSERT_FALSE(newHorizonsGovernors::isServing(*town));
	ASSERT_TRUE(newHorizonsGovernors::canWorkOnProject(*town));
	const auto requests = client->requests;
	NK2AI::GovernorAdministrationStats stats;
	const auto plans = NK2AI::planGovernorProjects(*gateway->nullkiller, projectBudget(), stats);
	ASSERT_EQ(plans.size(), 1);
	EXPECT_EQ(plans.front().type, newHorizonsGovernors::ProjectType::MINE);
	EXPECT_EQ(plans.front().target, mine->id);
	EXPECT_GT(stats.quoted, 0);
	EXPECT_EQ(client->requests, requests);
	EXPECT_EQ(client->movements, 0);
}

TEST_F(GovernorAdministrationAITest, ResearchRequiresAnUnlearnedSpellForAQualifiedMainHero)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	NK2AI::appointResidentGovernors(*gateway->nullkiller);
	ASSERT_EQ(newHorizonsEstates::townSteward(*town), scout);
	town->addBuilding(BuildingID::MAGES_GUILD_1);
	const auto candidates = newHorizonsGovernors::candidates(*town);
	ASSERT_FALSE(candidates.empty());
	for(const auto spell : candidates)
		for(const auto skill : newHorizonsMagic::spellSchoolSkills(gameState()->getMagicRules(), spell))
			mainHero->setSecSkillLevel(skill, MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
	ResourceSet goldOnly;
	goldOnly[GameResID::GOLD] = 100000;
	NK2AI::GovernorAdministrationStats stats;
	const auto plans = NK2AI::planGovernorProjects(*gateway->nullkiller, goldOnly, stats);
	ASSERT_EQ(plans.size(), 1);
	EXPECT_EQ(plans.front().type, newHorizonsGovernors::ProjectType::SPELL_RESEARCH);
	for(const auto spell : candidates)
	{
		ChangeSpells learned;
		learned.hid = mainHero->id;
		learned.learn = true;
		learned.spells.insert(spell);
		gameState()->apply(learned);
	}
	NK2AI::GovernorAdministrationStats known;
	EXPECT_TRUE(NK2AI::planGovernorProjects(*gateway->nullkiller, goldOnly, known).empty());
	EXPECT_EQ(client->movements, 0);
}

TEST_F(GovernorAdministrationAITest, IndependentRankQuotesRemainBoundedAndCompletedMineVIsSkipped)
{
	newTracks = true;
	enemyHeroPresent = false;
	ASSERT_NO_FATAL_FAILURE(prepare());
	NK2AI::appointResidentGovernors(*gateway->nullkiller);
	ASSERT_EQ(gateway->nullkiller->dangerHitMap->getObjectThreat(town).fastestDanger.danger, 0u);
	map()->storeGovernorDevelopment(mine->id, 4);
	NK2AI::GovernorAdministrationStats stats;
	const auto plans = NK2AI::planGovernorProjects(*gateway->nullkiller, projectBudget(), stats);
	EXPECT_GT(stats.quoted, 20u);
	EXPECT_LE(stats.quoted, 120u);
	ASSERT_EQ(plans.size(), 1u);
	EXPECT_EQ(plans.front().type, newHorizonsGovernors::ProjectType::PASTURES);
	for(const auto & plan : plans)
	{
		EXPECT_FALSE(plan.type == newHorizonsGovernors::ProjectType::MINE && plan.target == mine->id);
		EXPECT_TRUE(projectBudget().canAfford(plan.quote.cost));
		EXPECT_GT(plan.score, 0);
	}
	EXPECT_EQ(client->requests, 1);
	gameState()->getPlayerState(governorOwner)->resources = projectBudget();
	EXPECT_GE(gateway->cc->commissionGovernorProject(plans.front().town, plans.front().type,
		plans.front().target, plans.front().spell, plans.front().targetTiles), 0);
	EXPECT_EQ(gateway->cc->getGovernorProject(town->id).type, newHorizonsGovernors::ProjectType::PASTURES);
	EXPECT_EQ(gateway->cc->getResourceAmount(), projectBudget() - plans.front().quote.cost);
}

TEST_F(GovernorAdministrationAITest, SaltValueIncludesTheExactLostPastureIncomeAndRecruitmentStock)
{
	newTracks = true;
	enemyHeroPresent = false;
	ASSERT_NO_FATAL_FAILURE(prepare());
	NK2AI::appointResidentGovernors(*gateway->nullkiller);
	ASSERT_EQ(gateway->nullkiller->dangerHitMap->getObjectThreat(town).fastestDanger.danger, 0u);
	NK2AI::GovernorProjectDecision salt;
	salt.town = town->id;
	salt.target = town->id;
	salt.type = newHorizonsGovernors::ProjectType::SALT_THE_EARTH;
	salt.quote.requiredWork = 100 * newHorizonsGovernors::WORK_SCALE;
	salt.quote.weeklyGrowthIncrease.emplace_back(CreatureID(CreatureID::decode("core:skeleton")), 1);
	const auto surplus = NK2AI::governorProjectValue(*gateway->nullkiller, *town, salt, {}, 0);
	EXPECT_GT(surplus, 0);
	salt.quote.dailyIncomeIncrease[GameResID::GOLD] = -10;
	const auto productive = NK2AI::governorProjectValue(*gateway->nullkiller, *town, salt, {}, 0);
	EXPECT_EQ(surplus - productive, 550);
	EXPECT_LT(productive, surplus);
	EXPECT_EQ(client->projects.size(), 0u);
}

TEST_F(GovernorAdministrationAITest, ApproachingEnemyDefersInfrastructureBeforeSpendingItsBudget)
{
	newTracks = true;
	ASSERT_NO_FATAL_FAILURE(prepare());
	NK2AI::appointResidentGovernors(*gateway->nullkiller);
	const auto & threat = gateway->nullkiller->dangerHitMap->getObjectThreat(town).fastestDanger;
	ASSERT_GT(threat.danger, 0u);
	ASSERT_GT(threat.turn, 1);
	ASSERT_LE(threat.turn, gateway->cc->getCalendar().getDaysInWeek());
	const auto quote = newHorizonsGovernors::projectQuote(*town, newHorizonsGovernors::ProjectType::PASTURES, town->id);
	ASSERT_TRUE(quote);
	ASSERT_GT(quote->dailyIncomeIncrease[GameResID::GOLD], 0);
	NK2AI::GovernorProjectDecision pasture{town->id, newHorizonsGovernors::ProjectType::PASTURES,
		town->id, SpellID::NONE, *quote};
	EXPECT_EQ(NK2AI::governorProjectValue(*gateway->nullkiller, *town, pasture, {}, 0), 0);
	map()->storeGovernorDevelopment(mine->id, 4);
	const auto requests = client->requests;
	NK2AI::GovernorAdministrationStats stats;
	EXPECT_TRUE(NK2AI::planGovernorProjects(*gateway->nullkiller, projectBudget(), stats).empty());
	EXPECT_EQ(client->requests, requests);
	EXPECT_TRUE(client->projects.empty());
}

TEST_F(GovernorAdministrationAITest, DevelopmentIIIRecruitmentBuysFromTheActualSharedPoolThroughTheNormalGoal)
{
	addDwelling = true;
	newTracks = true;
	ASSERT_NO_FATAL_FAILURE(prepare());
	auto * source = expectAt<CGDwelling>({11, 14, 0});
	ASSERT_NE(source, nullptr);
	ASSERT_EQ(gateway->cc->getGovernorJurisdictionObject(source->id), town->id);
	EXPECT_TRUE(NK2AI::governedRecruitmentDwellings(*gateway, *town).empty());
	map()->storeGovernorDevelopment(source->id, 2);
	const CreatureID pikeman(CreatureID::decode("core:pikeman"));
	source->creatures = {{7, {pikeman}}};
	for(auto & row : town->creatures)
		row.first = 0;
	scout->clearSlots();
	const auto ownStock = town->creatures;
	gameState()->getPlayerState(governorOwner)->resources = projectBudget();
	const auto budget = gateway->cc->getResourceAmount();
	const auto sources = NK2AI::governedRecruitmentDwellings(*gateway, *town);
	ASSERT_EQ(sources.size(), 1u);
	EXPECT_EQ(sources.front(), source);
	const auto unitPrice = source->getRecruitmentCost(pikeman);
	const auto execution = NK2AI::executeTask(*gateway,
		NK2AI::Goals::taskptr(NK2AI::Goals::BuyArmy(town, std::numeric_limits<int>::max())));
	EXPECT_TRUE(execution.success);
	ASSERT_EQ(client->recruits.size(), 1u);
	EXPECT_EQ(client->recruits.front().tid, source->id);
	EXPECT_EQ(client->recruits.front().portalTownId, town->id);
	EXPECT_EQ(source->creatures.front().first, 0u);
	EXPECT_EQ(town->creatures, ownStock);
	EXPECT_EQ(scout->getStackCount(scout->getSlotFor(pikeman)), 7);
	EXPECT_EQ(gateway->cc->getResourceAmount(), budget - unitPrice * 7);
	EXPECT_FALSE(town->portalSourceDwellingId.hasValue());
}

TEST_F(GovernorAdministrationAITest, GovernedRecruitmentStopsOnOwnershipLossAndPreservesExternalStock)
{
	addDwelling = true;
	newTracks = true;
	ASSERT_NO_FATAL_FAILURE(prepare());
	auto * source = expectAt<CGDwelling>({11, 14, 0});
	ASSERT_NE(source, nullptr);
	map()->storeGovernorDevelopment(source->id, 2);
	ASSERT_EQ(NK2AI::governedRecruitmentDwellings(*gateway, *town).size(), 1u);
	const auto stock = source->creatures;
	source->tempOwner = governorOpponent;
	EXPECT_TRUE(NK2AI::governedRecruitmentDwellings(*gateway, *town).empty());
	EXPECT_EQ(source->creatures, stock);
	EXPECT_EQ(client->requests, 0);
}

TEST_F(GovernorAdministrationAITest, GovernorsOffMatchHasNoStewardsAndIssuesNoGovernorCommands)
{
	governorsOff = true;
	ASSERT_NO_FATAL_FAILURE(prepare());
	ASSERT_FALSE(gateway->cc->areGovernorsEnabled());
	gameState()->getPlayerState(governorOwner)->resources = projectBudget();
	NK2AI::appointResidentGovernors(*gateway->nullkiller);
	NK2AI::reserveResidentGovernors(*gateway->nullkiller);
	const auto stats = NK2AI::commissionAffordableGovernorProjects(*gateway->nullkiller);
	NK2AI::commissionAffordableGovernorResearch(*gateway->cc, *gateway->nullkiller);
	EXPECT_EQ(client->requests, 0);
	EXPECT_EQ(stats.commissioned, 0);
	EXPECT_TRUE(client->projects.empty());

	// Governor-only stewards (Estates policy 3): no remote steward replaces the office.
	NK2AI::appointAvailableStewards(*gateway->cc, governorOwner);
	EXPECT_EQ(newHorizonsEstates::townSteward(*town), nullptr);
	EXPECT_EQ(client->requests, 0);
	EXPECT_TRUE(client->projects.empty());
	EXPECT_EQ(client->movements, 0);
	NK2AI::reserveResidentGovernors(*gateway->nullkiller);
	EXPECT_FALSE(gateway->nullkiller->isHeroLocked(scout));
	EXPECT_FALSE(gateway->nullkiller->isHeroLocked(mainHero));
	EXPECT_TRUE(gameState()->getMap().governorProject(town->id).empty());
	EXPECT_TRUE(gameState()->governorInterregnum.empty());
}
