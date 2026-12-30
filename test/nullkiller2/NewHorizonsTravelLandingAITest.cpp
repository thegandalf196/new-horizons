/*
 * NewHorizonsTravelLandingAITest.cpp, part of VCMI engine
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#include "StdInc.h"
#include "../mock/TinyMapGameTest.h"
#include "../mock/GameHandlerTestServer.h"
#include "../SpellPointTestUtils.h"
#include "AI/Nullkiller2/AIGateway.h"
#include "lib/GameSettings.h"
#include "lib/UnlockGuard.h"
#include "lib/bonuses/Bonus.h"
#include "lib/callback/CCallback.h"
#include "lib/callback/GameRandomizer.h"
#include "lib/callback/IClient.h"
#include "lib/entities/hero/CHeroHandler.h"
#include "lib/entities/hero/NewHorizonsPerkRules.h"
#include "lib/entities/hero/NewHorizonsPerkState.h"
#include "lib/mapObjects/CGHeroInstance.h"
#include "lib/networkPacks/PacksForClient.h"
#include "lib/networkPacks/PacksForServer.h"
#include "lib/pathfinder/NewHorizonsTravelSafety.h"
#include "lib/pathfinder/CPathfinder.h"
#include "lib/pathfinder/PathfinderOptions.h"
#include "lib/pathfinder/TurnInfo.h"
#include "lib/pathfinder/NewHorizonsProtectedMobility.h"
#include "lib/serializer/CMemorySerializer.h"
#include "lib/spells/CSpell.h"
#include "server/CGameHandler.h"
#include "server/queries/CQuery.h"
#include "server/queries/QueriesProcessor.h"
#include "server/processors/TurnOrderProcessor.h"

#include <algorithm>
#include <functional>
#include <mutex>
#include <shared_mutex>
#include <stdexcept>
#include <thread>
#include <utility>
#include <vector>

namespace newHorizonsTravelLandingAITest
{

namespace
{
constexpr PlayerColor PLAYER(0);
constexpr PlayerColor OPPONENT(1);

// Probe from another thread: trying exclusive ownership on the calling thread
// would violate shared_mutex's precondition while its read lease is held.
bool writerCanAcquireGameState()
{
	bool acquired = false;
	std::thread writer([&]()
	{
		std::unique_lock lock(CGameState::mutex, std::try_to_lock);
		acquired = lock.owns_lock();
	});
	writer.join();
	return acquired;
}

void expectSynchronousRequestLease()
{
	const bool unleased = writerCanAcquireGameState();
	EXPECT_FALSE(unleased);
	// A failing regression must not itself call unlock_shared without ownership.
	if(unleased)
		return;
	{
		auto unlock = vstd::makeUnlockSharedGuard(CGameState::mutex);
		EXPECT_TRUE(writerCanAcquireGameState());
	}
	EXPECT_FALSE(writerCanAcquireGameState());
}

class FailingTurnPlanner final : public NK2AI::Nullkiller
{
public:
	int calls = 0;
	std::function<void()> failure = [] { throw std::runtime_error("Injected turn failure"); };
	void makeTurn() override
	{
		++calls;
		failure();
	}
};

class LandingServer final : public GameHandlerTestServer
{
public:
	explicit LandingServer(std::shared_ptr<CGameState> state)
		: GameHandlerTestServer(std::move(state), PLAYER) {}
	NK2AI::AIGateway * gateway = nullptr;
	bool forwardLevelUps = false;
	std::vector<bool> acknowledgements;
	void sendPack(CPackForClient & pack, GameConnectionID) override
	{
		if(auto * response = dynamic_cast<PackageApplied *>(&pack))
		{
			acknowledgements.push_back(response->result);
			if(gateway)
				gateway->requestRealized(response);
		}
	}
	void applyPack(CPackForClient & pack) override
	{
		GameHandlerTestServer::applyPack(pack); // Applied first, like the client.
		if(auto * levelUp = dynamic_cast<HeroLevelUp *>(&pack); levelUp && gateway && forwardLevelUps)
			forwardLevelUp(*levelUp);
	}
	// Same routing as ApplyClientNetPackVisitor::visitHeroLevelUp.
	void forwardLevelUp(HeroLevelUp & pack)
	{
		const auto * hero = gateway->cc->getHero(pack.heroId);
		ASSERT_NE(hero, nullptr);
		gateway->heroChoicePending(hero);
	}
};

class LandingClient final : public IClient
{
	CGameHandler & handler;
	int sequence = 0;
public:
	explicit LandingClient(CGameHandler & handler) : handler(handler) {}
	NK2AI::AIGateway * gateway = nullptr;
	std::mutex transport; // Serializes the AI query worker like one connection.
	std::vector<HeroChoiceReply> replies;
	std::vector<QueryReply> answers;
	std::vector<MoveHero> moves;
	std::vector<CastAdvSpell> casts;
	int endTurns = 0;
	std::function<void(const MoveHero &)> beforeMove;
	std::function<void()> beforeEndTurn;
	std::function<void()> afterEndTurn; // Other threads can send meanwhile.
	std::optional<BattleAction> makeSurrenderRetreatDecision(PlayerColor,
		const BattleID &, const BattleStateInfoForRetreat &) override { return std::nullopt; }
	int sendRequest(const CPackForServer & request, PlayerColor player, bool waits) override
	{
		EXPECT_TRUE(waits);
		std::unique_lock serialized(transport);
		if(const auto * move = dynamic_cast<const MoveHero *>(&request))
		{
			moves.push_back(*move);
			if(beforeMove)
				beforeMove(*move);
		}
		else if(dynamic_cast<const EndTurn *>(&request))
		{
			++endTurns;
			if(beforeEndTurn)
				beforeEndTurn();
		}
		else if(const auto * cast = dynamic_cast<const CastAdvSpell *>(&request))
			casts.push_back(*cast);
		else if(const auto * reply = dynamic_cast<const HeroChoiceReply *>(&request))
			replies.push_back(*reply);
		else if(const auto * answer = dynamic_cast<const QueryReply *>(&request))
			answers.push_back(*answer);
		else
			throw std::runtime_error("Landing fixture submitted an unsupported request");
		auto incoming = CMemorySerializer::deepCopy(request);
		incoming->player = player;
		const int id = ++sequence;
		incoming->requestID = id;
		if(gateway)
			gateway->requestSent(incoming.get(), id);
		handler.handleReceivedPack(GameConnectionID::FIRST_CONNECTION, *incoming);
		serialized.unlock();
		if(afterEndTurn && dynamic_cast<const EndTurn *>(&request))
			afterEndTurn();
		return id;
	}
};

class NewHorizonsTravelLandingAITest : public TinyMapGameTest
{
protected:
	bool flyPolicy = true;
	bool waterPolicy = true;
	bool protectedBarriers = false;
	CGHeroInstance * hero = nullptr;
	CGHeroInstance * other = nullptr;
	std::unique_ptr<LandingServer> server;
	std::unique_ptr<CGameHandler> handler;
	std::unique_ptr<LandingClient> client;
	std::shared_ptr<CCallback> callback;
	std::unique_ptr<NK2AI::AIGateway> gateway;
	Services * gameServices() override { return LIBRARY; }
	void TearDown() override
	{
		if(server)
			server->gateway = nullptr;
		if(client)
			client->gateway = nullptr;
		gateway.reset();
		callback.reset();
		client.reset();
		handler.reset();
		server.reset();
		TinyMapGameTest::TearDown();
	}
	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		auto rules = JsonNode(JsonPath::builtin("config/newHorizonsMagic"));
		if(!protectedBarriers)
			rules.Struct().erase("protectedAdventureBarriers");
		for(const auto & [name, active] : {std::pair{"core:fly", flyPolicy}, {"core:waterWalk", waterPolicy}})
		{
			auto & row = rules["adventureSpells"][name];
			row.Struct().erase("requireLegalDayEnd");
			if(active)
				row["requireLegalDayEnd"].Bool() = true;
		}
		rules.setOverrideFlag(true);
		loaded->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS, rules);
	}
	void prepare(bool paidFly = false)
	{
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36, false).playerActive(PLAYER).playerActive(OPPONENT)
			.hero({8, 8, 0}, HeroTypeID(0), PLAYER);
		if(paidFly)
			builder.heroPrimary(10, 10, 10, 20).heroSpells({SpellID::FLY})
				.heroEquipped({{ArtifactPosition::SPELLBOOK, ArtifactID::SPELLBOOK}});
		builder.hero({20, 20, 0}, HeroTypeID(1), PLAYER)
			.hero({30, 30, 0}, HeroTypeID(2), OPPONENT);
		startWithMap(std::move(builder));
		hero = findHeroAt({8, 8, 0});
		other = findHeroAt({20, 20, 0});
		ASSERT_NE(hero, nullptr);
		ASSERT_NE(other, nullptr);
		revealMap(PLAYER);
		server = std::make_unique<LandingServer>(gameState());
		handler = std::make_unique<CGameHandler>(*server, gameState());
		handler->turnOrder->addPlayer(PLAYER);
		handler->turnOrder->addPlayer(OPPONENT);
		handler->onNewTurn();
		handler->turnOrder->onGameStarted();
		ASSERT_TRUE(handler->turnOrder->isPlayerMakingTurn(PLAYER));
		client = std::make_unique<LandingClient>(*handler);
		callback = makeCallback(PLAYER, client.get());
		gateway = std::make_unique<NK2AI::AIGateway>();
		gateway->initGameInterface(std::shared_ptr<Environment>(), callback);
		gateway->status.startedTurn();
		server->gateway = gateway.get();
	}
	void interruptOverWater(CGHeroInstance * actor, EPathfindingLayer layer)
	{
		const auto source = layer == EPathfindingLayer::AIR ? SpellID::FLY : SpellID::WATER_WALK;
		const auto type = layer == EPathfindingLayer::AIR ? BonusType::FLYING_MOVEMENT : BonusType::WATER_WALKING;
		actor->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_DAY, type,
			BonusSource::SPELL_EFFECT, 0, BonusSourceID(SpellID(source))));
		const auto land = actor->visitablePos();
		map()->getTile(land).terrainType = ETerrainId::GRASS;
		const auto sea = land + int3(1, 0, 0);
		map()->getTile(sea).terrainType = ETerrainId::WATER;
		actor->setMovementPoints(30);
		ASSERT_TRUE(handler->moveHero(actor->id, actor->convertFromVisitablePos(sea),
			EMovementMode::STANDARD, true, PLAYER, layer));
		ASSERT_EQ(actor->visitablePos(), sea);
		ASSERT_EQ(actor->movementPointsRemaining(), 15);
	}
	void endTurn()
	{
		// Same ownership as makeTurn: callback realization and waitTillFree
		// temporarily release this shared game-state guard.
		std::shared_lock lock(CGameState::mutex);
		gateway->endTurn();
	}
	FailingTurnPlanner & installFailingPlanner()
	{
		auto planner = std::make_unique<FailingTurnPlanner>();
		planner->init(callback, gateway.get());
		auto & result = *planner;
		gateway->nullkiller = std::move(planner);
		return result;
	}
	void expectRecoveryFailure(const std::function<void()> & failure)
	{
		ASSERT_NO_FATAL_FAILURE(prepare());
		auto & planner = installFailingPlanner();
		client->beforeEndTurn = [&]()
		{
			expectSynchronousRequestLease();
			failure();
		};
		EXPECT_NO_THROW(gateway->makeTurn());
		EXPECT_EQ(planner.calls, 1);
		EXPECT_EQ(client->endTurns, 1);
		EXPECT_TRUE(server->acknowledgements.empty());
		EXPECT_TRUE(gateway->status.haveTurn());
		EXPECT_TRUE(handler->turnOrder->isPlayerMakingTurn(PLAYER));
		EXPECT_TRUE(writerCanAcquireGameState());
	}
	void acquireForcedMarch()
	{
		const std::string parent = "new-horizons:logistics";
		const std::string perk = parent + ".forcedMarch";
		const auto skill = SecondarySkill(SecondarySkill::decode(parent));
		ASSERT_GE(skill.getNum(), 0);
		ASSERT_EQ(hero->getPerkSkillRank(parent), 0);
		hero->setSecSkillLevel(skill, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
		ASSERT_TRUE(hero->getPerkState().canAcquirePerk(parent, perk, hero->getPerkSkillRank(parent)));
		hero->applyPerkSelection({parent, perk});
		ASSERT_TRUE(hero->hasActivePerk(parent, perk));
	}
	template<typename T> static auto bytes(T & value)
	{
		CMemorySerializer serialized;
		serialized.oser & value;
		return serialized.extractBuffer();
	}
	void expectSubmitted(const newHorizonsTravel::Plan & plan, const CGHeroInstance & actor, size_t offset)
	{
		ASSERT_GE(client->moves.size(), offset + plan.steps.size());
		for(size_t index = 0; index < plan.steps.size(); ++index)
		{
			const auto & step = plan.steps[index];
			const auto & request = client->moves[offset + index];
			EXPECT_EQ(request.hid, actor.id);
			EXPECT_EQ(request.path, std::vector<int3>{actor.convertFromVisitablePos(step.destination)});
			EXPECT_EQ(request.layer, step.layer);
			EXPECT_EQ(request.transit, step.layer != EPathfindingLayer::LAND);
		}
	}
};
}

TEST_F(NewHorizonsTravelLandingAITest, TurnExceptionRecoveryOwnsSynchronousRequestLease)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	auto & planner = installFailingPlanner();
	client->beforeEndTurn = [] { expectSynchronousRequestLease(); };
	EXPECT_NO_THROW(gateway->makeTurn());
	EXPECT_EQ(planner.calls, 1);
	EXPECT_EQ(client->endTurns, 1);
	EXPECT_EQ(server->acknowledgements, std::vector<bool>{true});
	EXPECT_FALSE(gateway->status.haveTurn());
	EXPECT_FALSE(handler->turnOrder->isPlayerMakingTurn(PLAYER));
	EXPECT_TRUE(writerCanAcquireGameState());
}

TEST_F(NewHorizonsTravelLandingAITest, TurnExceptionRecoveryOwnsLeaseDuringLandingRequests)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	ASSERT_NO_FATAL_FAILURE(interruptOverWater(hero, EPathfindingLayer::AIR));
	auto & planner = installFailingPlanner();
	client->beforeMove = [](const MoveHero &) { expectSynchronousRequestLease(); };
	client->beforeEndTurn = [] { expectSynchronousRequestLease(); };
	EXPECT_NO_THROW(gateway->makeTurn());
	EXPECT_EQ(planner.calls, 1);
	EXPECT_FALSE(client->moves.empty());
	EXPECT_EQ(client->endTurns, 1);
	EXPECT_FALSE(gateway->status.haveTurn());
	EXPECT_TRUE(std::all_of(server->acknowledgements.begin(), server->acknowledgements.end(),
		[](bool accepted) { return accepted; }));
	EXPECT_TRUE(writerCanAcquireGameState());
}

TEST_F(NewHorizonsTravelLandingAITest, InterruptedTurnDoesNotEnterExceptionRecovery)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	auto & planner = installFailingPlanner();
	planner.failure = [] { throw InterruptionRequestedException(); };
	EXPECT_NO_THROW(gateway->makeTurn());
	EXPECT_EQ(planner.calls, 1);
	EXPECT_EQ(client->endTurns, 0);
	EXPECT_TRUE(gateway->status.haveTurn());
	EXPECT_TRUE(writerCanAcquireGameState());
}

TEST_F(NewHorizonsTravelLandingAITest, TerminatedTurnDoesNotEnterExceptionRecovery)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	auto & planner = installFailingPlanner();
	planner.failure = [] { throw TerminationRequestedException(); };
	EXPECT_NO_THROW(gateway->makeTurn());
	EXPECT_EQ(planner.calls, 1);
	EXPECT_EQ(client->endTurns, 0);
	EXPECT_TRUE(gateway->status.haveTurn());
	EXPECT_TRUE(writerCanAcquireGameState());
}

TEST_F(NewHorizonsTravelLandingAITest, InterruptedExceptionRecoveryRetainsTurnWithoutRetry)
{
	ASSERT_NO_FATAL_FAILURE(expectRecoveryFailure([] { throw InterruptionRequestedException(); }));
}

TEST_F(NewHorizonsTravelLandingAITest, TerminatedExceptionRecoveryRetainsTurnWithoutRetry)
{
	ASSERT_NO_FATAL_FAILURE(expectRecoveryFailure([] { throw TerminationRequestedException(); }));
}

TEST_F(NewHorizonsTravelLandingAITest, FailedExceptionRecoveryRetainsTurnWithoutRetry)
{
	ASSERT_NO_FATAL_FAILURE(expectRecoveryFailure([] { throw std::runtime_error("Injected recovery failure"); }));
}

TEST_F(NewHorizonsTravelLandingAITest, InterruptedRoutesLandEveryOwnedTravelerBeforeAuthoritativeEndTurn)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	ASSERT_NO_FATAL_FAILURE(interruptOverWater(hero, EPathfindingLayer::AIR));
	ASSERT_NO_FATAL_FAILURE(interruptOverWater(other, EPathfindingLayer::WATER));
	const auto first = newHorizonsTravel::planRequiredLanding(*callback, *hero);
	const auto second = newHorizonsTravel::planRequiredLanding(*callback, *other);
	ASSERT_TRUE(first);
	ASSERT_TRUE(second);
	ASSERT_FALSE(first->steps.empty());
	ASSERT_FALSE(second->steps.empty());
	const auto serverRng = bytes(*handler->randomizer);
	const auto gameRng = bytes(dynamic_cast<CRandomGenerator &>(*getRNG()));
	const auto mana = hero->getManaAvailable();
	const auto day = gameState()->getCalendar().getCurrentDay();
	client->beforeEndTurn = [&]()
	{
		EXPECT_EQ(hero->movementPointsRemaining(), first->steps.back().movementRemaining);
		EXPECT_EQ(other->movementPointsRemaining(), second->steps.back().movementRemaining);
		EXPECT_TRUE(map()->getTile(hero->visitablePos()).isLand());
		EXPECT_TRUE(map()->getTile(other->visitablePos()).isLand());
		EXPECT_EQ(bytes(*handler->randomizer), serverRng);
		EXPECT_EQ(bytes(dynamic_cast<CRandomGenerator &>(*getRNG())), gameRng);
		EXPECT_EQ(hero->getManaAvailable(), mana);
		EXPECT_EQ(gameState()->getCalendar().getCurrentDay(), day);
	};
	endTurn();
	ASSERT_NO_FATAL_FAILURE(expectSubmitted(*first, *hero, 0));
	ASSERT_NO_FATAL_FAILURE(expectSubmitted(*second, *other, first->steps.size()));
	EXPECT_EQ(client->moves.size(), first->steps.size() + second->steps.size());
	EXPECT_EQ(client->endTurns, 1);
	EXPECT_FALSE(gateway->status.haveTurn());
	EXPECT_FALSE(handler->turnOrder->isPlayerMakingTurn(PLAYER));
	ASSERT_EQ(server->acknowledgements.size(), client->moves.size() + 1);
	EXPECT_TRUE(std::all_of(server->acknowledgements.begin(), server->acknowledgements.end(), [](bool accepted) { return accepted; }));
}

TEST_F(NewHorizonsTravelLandingAITest, PaidFlyRecoversAroundProtectedCornerThenRenewsOnlyOnNextDay)
{
	protectedBarriers = true;
	ASSERT_NO_FATAL_FAILURE(prepare(true));
	ASSERT_TRUE(newHorizonsProtectedMobility::enabled(hero->getMagicRules()));
	const auto fly = SpellID(SpellID::FLY);
	const auto cost = hero->getSpellCost(fly.toSpell());
	ASSERT_EQ(cost, 30);
	setTestSpellPointTotal(hero, 200);
	ASSERT_FALSE(hero->getTurnInfo(0)->hasFlyingMovement());
	ASSERT_FALSE(hero->hasNewHorizonsAdventureSpellCastToday());
	const auto land = hero->visitablePos();
	const auto sea = land + int3(1, 0, 0);
	const auto blockedShore = sea + int3(1, 1, 0);
	for(int x = -2; x <= 2; ++x)
		for(int y = -2; y <= 2; ++y)
			map()->getTile(sea + int3(x, y, 0)).terrainType = ETerrainId::WATER;
	map()->getTile(land).terrainType = ETerrainId::GRASS;
	map()->getTile(blockedShore).terrainType = ETerrainId::GRASS;
	map()->setProtectedAdventureMobilityTiles({sea + int3(0, 1, 0)});
	hero->setMovementPoints(45);
	const auto submitCast = [&]()
	{
		std::shared_lock lock(CGameState::mutex);
		callback->castSpell(hero, fly);
	};
	const auto submitMove = [&](const int3 & destination)
	{
		std::shared_lock lock(CGameState::mutex);
		callback->moveHero(hero, hero->convertFromVisitablePos(destination), true, EPathfindingLayer::AIR);
	};
	const auto mana = hero->getManaAvailable();
	submitCast();
	ASSERT_EQ(client->casts.size(), 1u);
	EXPECT_EQ(client->casts.front().hid, hero->id);
	EXPECT_EQ(client->casts.front().sid, fly);
	ASSERT_EQ(server->acknowledgements, std::vector<bool>({true}));
	ASSERT_EQ(hero->getManaAvailable(), mana - cost);
	ASSERT_TRUE(hero->hasNewHorizonsAdventureSpellCastToday());
	ASSERT_TRUE(hero->getTurnInfo(0)->hasFlyingMovement());
	submitMove(sea);
	ASSERT_EQ(hero->visitablePos(), sea);
	ASSERT_EQ(hero->movementPointsRemaining(), 30);
	ASSERT_EQ(hero->getProtectedAdventureFlightLayer(), EPathfindingLayer::AIR);
	ASSERT_FALSE(newHorizonsProtectedMobility::segmentClear(*hero, *map(), sea, blockedShore));
	const auto receipt = hero->getProtectedAdventureFlightLayer();
	submitMove(blockedShore);
	ASSERT_FALSE(server->acknowledgements.back());
	EXPECT_EQ(hero->visitablePos(), sea);
	EXPECT_EQ(hero->movementPointsRemaining(), 30);
	EXPECT_EQ(hero->getProtectedAdventureFlightLayer(), receipt);
	EXPECT_EQ(hero->getManaAvailable(), mana - cost);
	const auto plan = newHorizonsTravel::planRequiredLanding(*callback, *hero);
	ASSERT_TRUE(plan);
	ASSERT_FALSE(plan->steps.empty());
	auto previous = plan->source;
	for(const auto & step : plan->steps)
	{
		EXPECT_TRUE(newHorizonsProtectedMobility::segmentClear(*hero, *map(), previous, step.destination));
		previous = step.destination;
	}
	const auto offset = client->moves.size();
	const auto acknowledgements = server->acknowledgements.size();
	const auto day = gameState()->getCalendar().getCurrentDay();
	endTurn();
	ASSERT_NO_FATAL_FAILURE(expectSubmitted(*plan, *hero, offset));
	EXPECT_EQ(client->moves.size(), offset + plan->steps.size());
	EXPECT_EQ(client->endTurns, 1);
	EXPECT_FALSE(gateway->status.haveTurn());
	EXPECT_EQ(hero->visitablePos(), plan->steps.back().destination);
	EXPECT_EQ(hero->movementPointsRemaining(), plan->steps.back().movementRemaining);
	EXPECT_TRUE(map()->getTile(hero->visitablePos()).isLand());
	ASSERT_EQ(server->acknowledgements.size(), acknowledgements + plan->steps.size() + 1);
	EXPECT_TRUE(std::all_of(server->acknowledgements.begin() + acknowledgements,
		server->acknowledgements.end(), [](bool accepted) { return accepted; }));
	if(gameState()->getCalendar().getCurrentDay() == day)
	{
		ASSERT_TRUE(handler->turnOrder->isPlayerMakingTurn(OPPONENT));
		ASSERT_TRUE(handler->turnOrder->onPlayerEndsTurn(OPPONENT));
	}
	ASSERT_EQ(gameState()->getCalendar().getCurrentDay(), day + 1);
	ASSERT_TRUE(handler->turnOrder->isPlayerMakingTurn(PLAYER));
	EXPECT_EQ(hero->visitablePos(), plan->steps.back().destination);
	EXPECT_FALSE(hero->getTurnInfo(0)->hasFlyingMovement());
	EXPECT_FALSE(hero->hasNewHorizonsAdventureSpellCastToday());
	EXPECT_EQ(hero->getProtectedAdventureFlightLayer(), EPathfindingLayer::LAND);
	EXPECT_EQ(hero->movementPointsRemaining(), hero->movementPointsLimit());
	const auto renewedMana = hero->getManaAvailable();
	ASSERT_GE(renewedMana, cost);
	submitCast();
	ASSERT_EQ(client->casts.size(), 2u);
	ASSERT_TRUE(server->acknowledgements.back());
	EXPECT_EQ(hero->getManaAvailable(), renewedMana - cost);
	EXPECT_TRUE(hero->hasNewHorizonsAdventureSpellCastToday());
	EXPECT_TRUE(hero->getTurnInfo(0)->hasFlyingMovement());
	const auto renewedMovement = hero->movementPointsRemaining();
	submitCast();
	ASSERT_EQ(client->casts.size(), 3u);
	ASSERT_FALSE(server->acknowledgements.back());
	EXPECT_EQ(hero->getManaAvailable(), renewedMana - cost);
	EXPECT_EQ(hero->movementPointsRemaining(), renewedMovement);
	EXPECT_EQ(hero->visitablePos(), plan->steps.back().destination);
	EXPECT_EQ(hero->getProtectedAdventureFlightLayer(), EPathfindingLayer::LAND);
	EXPECT_TRUE(hero->hasNewHorizonsAdventureSpellCastToday());
	EXPECT_TRUE(hero->getTurnInfo(0)->hasFlyingMovement());
}

TEST_F(NewHorizonsTravelLandingAITest, StrandedZeroMovementRetainsTurnButOtherTravelerStillLands)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	ASSERT_NO_FATAL_FAILURE(interruptOverWater(hero, EPathfindingLayer::AIR));
	ASSERT_NO_FATAL_FAILURE(interruptOverWater(other, EPathfindingLayer::WATER));
	// Characterize an already-stranded old state, not permission for a new route
	// to spend its reserve. Consumer must neither restore MPs nor teleport it.
	hero->setMovementPoints(0);
	const auto stranded = hero->visitablePos();
	ASSERT_FALSE(newHorizonsTravel::planRequiredLanding(*callback, *hero));
	endTurn();
	EXPECT_EQ(hero->visitablePos(), stranded);
	EXPECT_EQ(hero->movementPointsRemaining(), 0);
	EXPECT_TRUE(map()->getTile(other->visitablePos()).isLand());
	EXPECT_FALSE(client->moves.empty());
	EXPECT_EQ(client->endTurns, 0);
	EXPECT_TRUE(gateway->status.haveTurn());
	EXPECT_TRUE(handler->turnOrder->isPlayerMakingTurn(PLAYER));
}

TEST_F(NewHorizonsTravelLandingAITest, AuthorityRejectsChangedStepWithoutEndTurnOrRetry)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	ASSERT_NO_FATAL_FAILURE(interruptOverWater(hero, EPathfindingLayer::AIR));
	const auto position = hero->visitablePos();
	client->beforeMove = [&](const MoveHero & request)
	{
		ASSERT_EQ(request.path.size(), 1);
		// The actual server sees a newly impassable destination after planning.
		map()->getTile(hero->convertToVisitablePos(request.path.front())).terrainType = ETerrainId::ROCK;
	};
	endTurn();
	EXPECT_EQ(client->moves.size(), 1);
	EXPECT_EQ(client->endTurns, 0);
	EXPECT_EQ(hero->visitablePos(), position);
	EXPECT_EQ(hero->movementPointsRemaining(), 15);
	ASSERT_FALSE(server->acknowledgements.empty());
	EXPECT_FALSE(server->acknowledgements.front());
	EXPECT_TRUE(gateway->status.haveTurn());
}

TEST_F(NewHorizonsTravelLandingAITest, EligibleAirOnGroundNeedsNoFictitiousLandCommand)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	ASSERT_NO_FATAL_FAILURE(interruptOverWater(hero, EPathfindingLayer::AIR));
	map()->getTile(hero->visitablePos()).terrainType = ETerrainId::GRASS;
	const auto plan = newHorizonsTravel::planRequiredLanding(*callback, *hero);
	ASSERT_TRUE(plan);
	ASSERT_TRUE(plan->steps.empty());
	EXPECT_EQ(hero->getProtectedAdventureFlightLayer(), EPathfindingLayer::AIR);
	endTurn();
	EXPECT_TRUE(client->moves.empty());
	EXPECT_EQ(client->endTurns, 1);
	EXPECT_FALSE(gateway->status.haveTurn());
}

TEST_F(NewHorizonsTravelLandingAITest, HistoricalMixedPolicyConsumesRequestedLayersWithoutInventingFlightReceipt)
{
	flyPolicy = false;
	ASSERT_NO_FATAL_FAILURE(prepare());
	ASSERT_NO_FATAL_FAILURE(interruptOverWater(hero, EPathfindingLayer::AIR));
	EXPECT_EQ(hero->getProtectedAdventureFlightLayer(), EPathfindingLayer::LAND);
	const auto plan = newHorizonsTravel::planRequiredLanding(*callback, *hero);
	ASSERT_TRUE(plan);
	ASSERT_FALSE(plan->steps.empty());
	endTurn();
	ASSERT_NO_FATAL_FAILURE(expectSubmitted(*plan, *hero, 0));
	EXPECT_EQ(client->moves.size(), plan->steps.size());
	EXPECT_EQ(client->endTurns, 1);
	EXPECT_FALSE(gateway->status.haveTurn());
}

TEST_F(NewHorizonsTravelLandingAITest, EndTurnRejectedAfterFinalReadbackIsSubmittedOnlyOnce)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	client->beforeEndTurn = [&]()
	{
		// A live authoritative eligibility change after the final consumer check.
		map()->getTile(hero->visitablePos()).terrainType = ETerrainId::WATER;
	};
	endTurn();
	EXPECT_TRUE(client->moves.empty());
	EXPECT_EQ(client->endTurns, 1);
	ASSERT_FALSE(server->acknowledgements.empty());
	EXPECT_FALSE(server->acknowledgements.back());
	EXPECT_TRUE(gateway->status.haveTurn());
	EXPECT_TRUE(handler->turnOrder->isPlayerMakingTurn(PLAYER));
}

TEST_F(NewHorizonsTravelLandingAITest, AbsentCapturedPoliciesDoNotForceHistoricalTravelerToLand)
{
	flyPolicy = false;
	waterPolicy = false;
	ASSERT_NO_FATAL_FAILURE(prepare());
	ASSERT_NO_FATAL_FAILURE(interruptOverWater(hero, EPathfindingLayer::AIR));
	const auto position = hero->visitablePos();
	const auto plan = newHorizonsTravel::planRequiredLanding(*callback, *hero);
	ASSERT_TRUE(plan);
	ASSERT_TRUE(plan->steps.empty());
	endTurn();
	EXPECT_TRUE(client->moves.empty());
	EXPECT_EQ(hero->visitablePos(), position);
	EXPECT_EQ(client->endTurns, 1);
	EXPECT_FALSE(gateway->status.haveTurn());
}

TEST_F(NewHorizonsTravelLandingAITest, TerminalForcedMarchGrantMatchesExactMovementAndEarnedReceipt)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	ASSERT_NO_FATAL_FAILURE(acquireForcedMarch());
	ASSERT_NO_FATAL_FAILURE(interruptOverWater(hero, EPathfindingLayer::AIR));
	const auto plan = newHorizonsTravel::planRequiredLanding(*callback, *hero);
	ASSERT_TRUE(plan);
	ASSERT_FALSE(plan->steps.empty());
	ASSERT_TRUE(plan->steps.back().forcedMarch);
	const auto grant = std::max(0, hero->movementPointsLimit()) / 10;
	ASSERT_GT(grant, 0);
	EXPECT_EQ(plan->steps.back().movementRemaining, grant);
	client->beforeEndTurn = [&]()
	{
		EXPECT_EQ(hero->movementPointsRemaining(), grant);
		EXPECT_EQ(hero->getNewHorizonsForcedMarchLastUseDay(), plan->day);
		EXPECT_EQ(hero->getNewHorizonsForcedMarchPenaltyDay(), plan->day);
	};
	endTurn();
	ASSERT_NO_FATAL_FAILURE(expectSubmitted(*plan, *hero, 0));
	EXPECT_EQ(client->moves.size(), plan->steps.size());
	EXPECT_EQ(client->endTurns, 1);
	EXPECT_FALSE(gateway->status.haveTurn());
	EXPECT_TRUE(std::all_of(server->acknowledgements.begin(), server->acknowledgements.end(), [](bool accepted) { return accepted; }));
}

TEST_F(NewHorizonsTravelLandingAITest, AlreadyEarnedForcedMarchDoesNotAnnotateOrGrantAgainOnLanding)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	ASSERT_NO_FATAL_FAILURE(acquireForcedMarch());
	const auto origin = hero->visitablePos();
	const auto land = origin + int3(1, 0, 0);
	map()->getTile(origin).terrainType = ETerrainId::GRASS;
	map()->getTile(land).terrainType = ETerrainId::GRASS;
	const PathfinderOptions options(*callback);
	CPathfinderHelper costs(*callback, hero, options);
	const auto cost = costs.getMovementCost(origin, land, EPathfindingLayer::LAND, hero->movementPointsLimit());
	ASSERT_GT(cost, 0);
	hero->setMovementPoints(cost);
	ASSERT_TRUE(handler->moveHero(hero->id, hero->convertFromVisitablePos(land),
		EMovementMode::STANDARD, false, PLAYER, EPathfindingLayer::LAND));
	const auto day = gameState()->getCalendar().getCurrentDay();
	ASSERT_EQ(hero->getNewHorizonsForcedMarchLastUseDay(), day);
	ASSERT_EQ(hero->getNewHorizonsForcedMarchPenaltyDay(), day);
	ASSERT_GT(hero->movementPointsRemaining(), 0);
	// Start a distinct controlled crossing on land. This is fixture setup, not
	// consumer rescue, and earns neither a second opportunity nor a new receipt.
	ASSERT_NO_FATAL_FAILURE(interruptOverWater(hero, EPathfindingLayer::AIR));
	const auto plan = newHorizonsTravel::planRequiredLanding(*callback, *hero);
	ASSERT_TRUE(plan);
	ASSERT_FALSE(plan->steps.empty());
	EXPECT_FALSE(plan->steps.back().forcedMarch);
	EXPECT_EQ(plan->steps.back().movementRemaining, 0);
	client->beforeEndTurn = [&]()
	{
		EXPECT_EQ(hero->movementPointsRemaining(), 0);
		EXPECT_EQ(hero->getNewHorizonsForcedMarchLastUseDay(), day);
		EXPECT_EQ(hero->getNewHorizonsForcedMarchPenaltyDay(), day);
	};
	endTurn();
	ASSERT_NO_FATAL_FAILURE(expectSubmitted(*plan, *hero, 0));
	EXPECT_EQ(client->moves.size(), plan->steps.size());
	EXPECT_EQ(client->endTurns, 1);
	EXPECT_FALSE(gateway->status.haveTurn());
}

TEST_F(NewHorizonsTravelLandingAITest, DialogDeliveredAfterTurnDecisionIsAnsweredBeforeEndTurnRetry)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	client->gateway = gateway.get();
	client->beforeEndTurn = [&]()
	{
		if(client->endTurns != 1)
			return;
		// A question that opens after the AI decided to end its turn: the authority reads EndTurn second.
		const auto dialog = std::make_shared<CGenericQuery>(handler.get(), PLAYER, [](std::optional<int32_t>) {});
		handler->queries->addQuery(dialog);
		gateway->showBlockingDialog("", {}, dialog->queryID, 0, false, false, false);
	};
	endTurn();
	EXPECT_EQ(client->endTurns, 2);
	EXPECT_EQ(client->answers.size(), 1u);
	EXPECT_EQ(handler->queries->topQuery(PLAYER), nullptr);
	EXPECT_EQ(gateway->status.getQueriesCount(), 0);
	EXPECT_FALSE(gateway->status.haveTurn());
	EXPECT_FALSE(handler->turnOrder->isPlayerMakingTurn(PLAYER));
	EXPECT_EQ(server->acknowledgements, (std::vector<bool>{false, true, true}));
}

TEST_F(NewHorizonsTravelLandingAITest, DialogAnsweredBeforeTheRefusalIsReadStillRetriesEndTurn)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	client->gateway = gateway.get();
	client->beforeEndTurn = [&]()
	{
		if(client->endTurns != 1)
			return;
		// A question that opens after the AI decided to end its turn: the authority reads EndTurn second.
		const auto dialog = std::make_shared<CGenericQuery>(handler.get(), PLAYER, [](std::optional<int32_t>) {});
		handler->queries->addQuery(dialog);
		gateway->showBlockingDialog("", {}, dialog->queryID, 0, false, false, false);
	};
	client->afterEndTurn = [&]()
	{
		// The refusal is on its way back while the other thread's answer is accepted.
		for(int i = 0; i < 500 && gateway->status.getQueriesCount(); ++i)
			std::this_thread::sleep_for(std::chrono::milliseconds(10));
		EXPECT_EQ(gateway->status.getQueriesCount(), 0);
	};
	endTurn();
	EXPECT_EQ(client->endTurns, 2);
	EXPECT_EQ(client->answers.size(), 1u);
	EXPECT_EQ(handler->queries->topQuery(PLAYER), nullptr);
	EXPECT_EQ(gateway->status.getQueriesCount(), 0);
	EXPECT_FALSE(gateway->status.haveTurn());
	EXPECT_FALSE(handler->turnOrder->isPlayerMakingTurn(PLAYER));
	EXPECT_EQ(server->acknowledgements, (std::vector<bool>{false, true, true}));
}

TEST_F(NewHorizonsTravelLandingAITest, LevelUpDeliveredAfterTurnDecisionNeverRefusesTheEndTurn)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	server->forwardLevelUps = true;
	client->gateway = gateway.get();
	handler->uiReadyForDialogs.insert(PLAYER);
	const auto level = hero->level;
	client->beforeEndTurn = [&]()
	{
		if(client->endTurns != 1)
			return;
		// A won battle issues its deferred level-up after BattleEnded: the AI has
		// already decided to end its turn, and the authority reads EndTurn second.
		handler->giveExperience(hero, LIBRARY->heroh->reqExp(level + 1) - hero->exp);
		EXPECT_TRUE(hero->getChoices().current);
		EXPECT_EQ(handler->queries->topQuery(PLAYER), nullptr);
	};
	endTurn();
	EXPECT_EQ(client->endTurns, 1);
	// Nothing waits for the choice, so its answer can follow the end of the turn.
	for(int i = 0; i < 500 && gateway->status.getQueriesCount(); ++i)
		std::this_thread::sleep_for(std::chrono::milliseconds(10));
	EXPECT_EQ(client->replies.size(), 1u);
	EXPECT_TRUE(hero->getChoices().empty());
	EXPECT_EQ(hero->level, level + 1);
	EXPECT_EQ(handler->queries->topQuery(PLAYER), nullptr);
	EXPECT_EQ(gateway->status.getQueriesCount(), 0);
	EXPECT_FALSE(gateway->status.haveTurn());
	EXPECT_FALSE(handler->turnOrder->isPlayerMakingTurn(PLAYER));
	EXPECT_EQ(server->acknowledgements, (std::vector<bool>{true, true}));
}
}
