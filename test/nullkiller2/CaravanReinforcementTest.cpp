/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"

#include "AI/Nullkiller2/Analyzers/HeroManager.h"
#include "AI/Nullkiller2/Behaviors/BuyArmyBehavior.h"
#include "AI/Nullkiller2/Behaviors/CaravanReinforcement.h"
#include "AI/Nullkiller2/Engine/Nullkiller.h"
#include "AI/Nullkiller2/Goals/DispatchCaravan.h"
#include "lib/CPlayerState.h"
#include "lib/GameLibrary.h"
#include "lib/callback/CCallback.h"
#include "lib/callback/IClient.h"
#include "lib/mapObjects/CGHeroInstance.h"
#include "lib/mapObjects/CGTownInstance.h"
#include "lib/networkPacks/CaravanPacks.h"
#include "lib/networkPacks/PacksForClient.h"
#include "lib/serializer/CMemorySerializer.h"
#include "mock/GameHandlerTestServer.h"
#include "nullkiller2/NullkillerTest.h"
#include "server/CGameHandler.h"
#include <limits>

namespace caravanReinforcementTest
{

namespace
{
const PlayerColor player(0);
const PlayerColor opponent(1);
const CreatureID archer(CreatureID::ARCHER);
const CreatureID pikeman(0);
const int3 originPosition(8, 9, 0);
const int3 targetPosition(18, 12, 0);
const int3 sourcePosition(11, 17, 0);
const int3 spareSourcePosition(19, 17, 0);
const GameResID gold(EGameResID::GOLD);

struct MapOptions
{
	bool enabled = true;
	int dailyMovement = caravans::DEFAULT_DAILY_MOVEMENT;
	bool enemyNearOrigin = false;
	bool enemyVisible = true;
	/// NH Options Caravans request for the new match; absent keeps the installed rule.
	std::optional<bool> matchRequest;
};

class CaravanRecordingServer final : public GameHandlerTestServer
{
public:
	explicit CaravanRecordingServer(const std::shared_ptr<CGameState> & state)
		: GameHandlerTestServer(state, player) {}

	std::vector<PackageApplied> replies;

	void sendPack(CPackForClient & packet, GameConnectionID) override
	{
		if(const auto * reply = dynamic_cast<const PackageApplied *>(&packet))
			replies.push_back(*reply);
	}
};

class CaravanLoopback final : public IClient
{
	CGameHandler & handler;
	int requestID = 0;

public:
	explicit CaravanLoopback(CGameHandler & handler) : handler(handler) {}

	std::vector<CaravanCommand> orders;

	std::optional<BattleAction> makeSurrenderRetreatDecision(PlayerColor,
		const BattleID &, const BattleStateInfoForRetreat &) override { return std::nullopt; }

	int sendRequest(const CPackForServer & request, PlayerColor sender, bool waitTillRealize) override
	{
		EXPECT_TRUE(waitTillRealize);
		auto packet = CMemorySerializer::deepCopy(request);
		packet->player = sender;
		packet->requestID = static_cast<uint32_t>(++requestID);
		if(const auto * order = dynamic_cast<const CaravanCommand *>(packet.get()))
			orders.push_back(*order);
		handler.handleReceivedPack(GameConnectionID::FIRST_CONNECTION, *packet);
		return requestID;
	}
};

class CaravanReinforcementTest : public NullkillerTest
{
protected:
	MapOptions options;
	CGTownInstance * origin = nullptr;
	CGTownInstance * target = nullptr;
	CGDwelling * source = nullptr;
	CGDwelling * spareSource = nullptr;
	std::unique_ptr<CaravanRecordingServer> server;
	std::unique_ptr<CGameHandler> handler;
	std::unique_ptr<CaravanLoopback> client;
	std::unique_ptr<NK2AI::AIGateway> gateway;

	Services * gameServices() override { return LIBRARY; }

	void configurePlayer(PlayerSettings & settings) const override
	{
		if(settings.color == player)
			settings.connectedPlayerIDs.clear();
	}

	void configureWorldInitialization(StartInfo & info, GameRandomizer &) const override
	{
		info.extraOptionsInfo.caravans = options.matchRequest;
	}

	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		JsonNode rules;
		rules["enabled"].Bool() = options.enabled;
		rules["dailyMovement"].Integer() = options.dailyMovement;
		loaded->overrideGameSetting(EGameSettings::CARAVANS_RULES, rules);
	}

	void prepare(MapOptions mapOptions = MapOptions())
	{
		options = mapOptions;
		const int3 enemyPosition = options.enemyNearOrigin ? int3(4, 9, 0) : int3(32, 28, 0);
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36, false).playerActive(player).playerActive(opponent)
			.town(originPosition, FactionID::CASTLE, player).townGarrison({})
			.town(targetPosition, FactionID::CASTLE, player).townGarrison({})
			.dwelling(sourcePosition, MapObjectSubID(56), player)
			.dwelling(spareSourcePosition, MapObjectSubID(56), player)
			.hero({20, 20, 0}, HeroTypeID(0), player).heroGarrison({{pikeman, 10}})
			.hero(enemyPosition, HeroTypeID(1), opponent).heroGarrison({{pikeman, 80}});
		ASSERT_NO_FATAL_FAILURE(startWithMap(std::move(builder)));
		origin = expectAt<CGTownInstance>(originPosition);
		target = expectAt<CGTownInstance>(targetPosition);
		source = expectAt<CGDwelling>(sourcePosition);
		spareSource = expectAt<CGDwelling>(spareSourcePosition);
		ASSERT_NE(origin, nullptr);
		ASSERT_NE(target, nullptr);
		ASSERT_NE(source, nullptr);
		ASSERT_NE(spareSource, nullptr);
		origin->clearSlots();
		target->clearSlots();
		source->creatures = {{80, {archer}}};
		spareSource->creatures.clear();
		gameState()->getPlayerState(player)->resources[gold] = 50'000;
		gameState()->actingPlayers.insert(player);
		revealMap(player);
		if(!options.enemyVisible)
		{
			const auto * enemy = findHeroByOwner(opponent);
			ASSERT_NE(enemy, nullptr);
			auto & fog = gameState()->getPlayerTeam(player)->fogOfWarMap;
			for(int y = 0; y < enemy->getHeight(); ++y)
				for(int x = 0; x < enemy->getWidth(); ++x)
				{
					const auto tile = enemy->anchorPos() + int3(-x, -y, 0);
					if(enemy->coveringAt(tile))
						fog[tile] = 0;
				}
			ASSERT_FALSE(gameState()->isVisibleFor(enemy, player));
		}

		server = std::make_unique<CaravanRecordingServer>(gameState());
		handler = std::make_unique<CGameHandler>(*server, gameState());
		client = std::make_unique<CaravanLoopback>(*handler);
		gateway = makeGateway(player, client.get());
	}

	static NK2AI::HitMapInfo threat(uint64_t strength = 1'000, uint8_t arrivalTurn = 1)
	{
		NK2AI::HitMapInfo result;
		result.danger = strength;
		result.turn = arrivalTurn;
		return result;
	}

	std::optional<NK2AI::Goals::DispatchCaravan> plan(const NK2AI::HitMapInfo & enemyThreat) const
	{
		return NK2AI::planCaravanReinforcement(*gateway->nullkiller, *target, &enemyThreat);
	}

	std::vector<std::shared_ptr<NK2AI::Goals::DispatchCaravan>> caravanOrdersFromBuyArmy() const
	{
		std::vector<std::shared_ptr<NK2AI::Goals::DispatchCaravan>> result;
		for(const auto & goal : NK2AI::Goals::BuyArmyBehavior().decompose(gateway->nullkiller.get()))
			if(auto order = std::dynamic_pointer_cast<NK2AI::Goals::DispatchCaravan>(goal))
				result.push_back(std::move(order));
		return result;
	}

	void moveHeroToTarget(const CGHeroInstance & hero)
	{
		ChangeObjPos move;
		move.objid = hero.id;
		move.nPos = target->visitablePos();
		move.initiator = player;
		gameState()->apply(move);
	}

	const ResourceSet & resources() const { return gameState()->getPlayerState(player)->resources; }

	void assertAcceptedOneOrder() const
	{
		ASSERT_EQ(client->orders.size(), 1u);
		ASSERT_EQ(server->replies.size(), 1u);
		EXPECT_EQ(server->replies.front().player, player);
		EXPECT_EQ(server->replies.front().requestID, client->orders.front().requestID);
		EXPECT_TRUE(server->replies.front().result);
		ASSERT_EQ(gameState()->caravans.size(), 1u);
		EXPECT_EQ(gameState()->caravans.begin()->second.destination, target->id);
	}
};

TEST_F(CaravanReinforcementTest, TimelyDwellingOrderTravelsAndPreventsDuplicateDefenceRecruitment)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto enemyThreat = threat();
	const auto funds = resources();
	auto order = plan(enemyThreat);
	ASSERT_TRUE(order);
	EXPECT_TRUE(client->orders.empty());
	EXPECT_EQ(source->creatures.front().first, 80u);
	EXPECT_EQ(resources(), funds);

	ASSERT_NO_THROW(order->accept(gateway.get()));
	ASSERT_NO_FATAL_FAILURE(assertAcceptedOneOrder());
	const auto & request = client->orders.front();
	ASSERT_EQ(request.action, caravans::Action::Recruit);
	ASSERT_EQ(request.purchases.size(), 1u);
	const auto & purchase = request.purchases.front();
	EXPECT_EQ(purchase.dwelling, source->id);
	EXPECT_EQ(purchase.creature, archer);
	ASSERT_GT(purchase.count, 0);
	EXPECT_EQ(source->creatures.front().first, 80u - static_cast<unsigned>(purchase.count));
	EXPECT_EQ(resources(), funds - source->getTotalRecruitmentCost(archer, purchase.count));
	EXPECT_TRUE(target->Slots().empty());
	spareSource->creatures = {{80, {archer}}};
	EXPECT_FALSE(plan(enemyThreat));
	EXPECT_THROW(order->accept(gateway.get()), NK2AI::cannotFulfillGoalException);
	EXPECT_EQ(client->orders.size(), 1u);
	EXPECT_EQ(resources(), funds - source->getTotalRecruitmentCost(archer, purchase.count));
	EXPECT_EQ(spareSource->creatures.front().first, 80u);

	handler->advanceCaravans(player);
	EXPECT_TRUE(gameState()->caravans.empty());
	const auto slot = target->getSlotFor(archer);
	ASSERT_TRUE(target->hasStackAtSlot(slot));
	EXPECT_EQ(target->getStackCount(slot), purchase.count);
}

TEST_F(CaravanReinforcementTest, OpenRouteThatArrivesAfterTheThreatIsRefused)
{
	ASSERT_NO_FATAL_FAILURE(prepare({.dailyMovement = 200}));
	const auto route = gateway->cc->estimateCaravanTravel(source->visitablePos(), target);
	ASSERT_TRUE(route);
	ASSERT_GT(route->days, 1);
	EXPECT_FALSE(plan(threat()));
	EXPECT_TRUE(client->orders.empty());
	EXPECT_EQ(source->creatures.front().first, 80u);
}

TEST_F(CaravanReinforcementTest, IncomingCreatureTypeReservesTheLastGarrisonSlot)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	for(int slot = 0; slot < GameConstants::ARMY_SIZE - 1; ++slot)
		ASSERT_TRUE(target->setCreature(SlotID(slot), CreatureID(14 + slot), 1));
	const auto enemyThreat = threat(4'000);
	ASSERT_TRUE(plan(enemyThreat));
	ASSERT_TRUE(gateway->cc->canReceiveCaravanCargo(target, {{archer, 1}}));
	spareSource->creatures = {{1, {pikeman}}};
	gateway->cc->dispatchDwellingCaravans(target->id, {{spareSource->id, 0, pikeman, 1}});
	ASSERT_NO_FATAL_FAILURE(assertAcceptedOneOrder());

	EXPECT_FALSE(gateway->cc->canReceiveCaravanCargo(target, {{archer, 1}}));
	EXPECT_TRUE(gateway->cc->canReceiveCaravanCargo(target, {{pikeman, 1}}));
	EXPECT_FALSE(plan(enemyThreat));
	EXPECT_EQ(target->stacksCount(), GameConstants::ARMY_SIZE - 1);
	EXPECT_EQ(client->orders.size(), 1u);
}

TEST_F(CaravanReinforcementTest, FullMatchingGarrisonStackCannotOverflow)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	constexpr auto maxStack = std::numeric_limits<TQuantity>::max();
	ASSERT_TRUE(target->setCreature(SlotID(0), archer, maxStack - 1));
	for(int slot = 1; slot < GameConstants::ARMY_SIZE; ++slot)
		ASSERT_TRUE(target->setCreature(SlotID(slot), CreatureID(13 + slot), 1));
	EXPECT_TRUE(gateway->cc->canReceiveCaravanCargo(target, {{archer, 1}}));
	EXPECT_FALSE(gateway->cc->canReceiveCaravanCargo(target, {{archer, 2}}));
	ASSERT_TRUE(target->setCreature(SlotID(0), archer, maxStack));
	EXPECT_FALSE(gateway->cc->canReceiveCaravanCargo(target, {{archer, 1}}));
	EXPECT_EQ(target->getStackCount(SlotID(0)), maxStack);
}

TEST_F(CaravanReinforcementTest, TownOrderKeepsHalfTheOriginGarrisonAndDeliversCargo)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	source->creatures.clear();
	ASSERT_TRUE(origin->setCreature(SlotID(0), archer, 81));
	const auto funds = resources();
	auto order = plan(threat());
	ASSERT_TRUE(order);
	ASSERT_EQ(order->getArrivalDays(), 1);
	ASSERT_NO_THROW(order->accept(gateway.get()));
	ASSERT_NO_FATAL_FAILURE(assertAcceptedOneOrder());
	const auto & request = client->orders.front();
	ASSERT_EQ(request.action, caravans::Action::Transfer);
	EXPECT_EQ(request.origin, origin->id);
	ASSERT_EQ(request.transfers.size(), 1u);
	const int sent = request.transfers.front().count;
	EXPECT_GT(sent, 0);
	EXPECT_LE(sent, 40);
	EXPECT_EQ(origin->getStackCount(SlotID(0)), 81 - sent);
	EXPECT_EQ(resources(), funds);
	EXPECT_TRUE(target->Slots().empty());

	handler->advanceCaravans(player);
	EXPECT_TRUE(gameState()->caravans.empty());
	ASSERT_TRUE(target->getSlotFor(archer).validSlot());
	EXPECT_EQ(target->getStackCount(target->getSlotFor(archer)), sent);
}

TEST_F(CaravanReinforcementTest, TownUnderKnownThreatDoesNotDonateItsGarrison)
{
	ASSERT_NO_FATAL_FAILURE(prepare({.enemyNearOrigin = true}));
	source->creatures.clear();
	ASSERT_TRUE(origin->setCreature(SlotID(0), archer, 81));
	const auto * enemyHero = findHeroByOwner(opponent);
	ASSERT_NE(enemyHero, nullptr);
	handler->setMovePoints(enemyHero->id, enemyHero->movementPointsLimit());
	ASSERT_TRUE(plan(threat()));

	auto & threatMap = *gateway->nullkiller->dangerHitMap;
	threatMap.updateHitMap();
	ASSERT_FALSE(threatMap.getTownThreats(origin).empty());
	EXPECT_FALSE(plan(threat()));
	EXPECT_EQ(origin->getStackCount(SlotID(0)), 81);
	EXPECT_TRUE(client->orders.empty());
}

TEST_F(CaravanReinforcementTest, DefenceOrderIsRefusedWhenAGarrisonedHeroWouldDefend)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	auto * hero = findHeroByOwner(player);
	ASSERT_NE(hero, nullptr);
	ASSERT_TRUE(plan(threat()));
	moveHeroToTarget(*hero);
	SetHeroesInTown roles;
	roles.tid = target->id;
	roles.visiting = ObjectInstanceID::NONE;
	roles.garrison = hero->id;
	gameState()->apply(roles);
	ASSERT_EQ(target->getGarrisonHero(), hero);
	ASSERT_TRUE(gateway->cc->estimateCaravanTravel(source->visitablePos(), target));
	ASSERT_TRUE(gateway->cc->canReceiveCaravanCargo(target, {{archer, 1}}));
	EXPECT_FALSE(plan(threat()));
	EXPECT_TRUE(client->orders.empty());
}

TEST_F(CaravanReinforcementTest, PeacetimeOrderRequiresAVisitingMainHeroAndNoInboundCaravan)
{
	ASSERT_NO_FATAL_FAILURE(prepare({.enemyVisible = false}));
	auto & ai = *gateway->nullkiller;
	auto * hero = findHeroByOwner(player);
	ASSERT_NE(hero, nullptr);
	ai.heroManager->update();
	ai.dangerHitMap->updateHitMap();
	ASSERT_EQ(ai.heroManager->getHeroRoleOrDefaultInefficient(hero), NK2AI::HeroRole::MAIN);
	ASSERT_TRUE(ai.dangerHitMap->getTownThreats(target).empty());
	EXPECT_TRUE(caravanOrdersFromBuyArmy().empty());

	moveHeroToTarget(*hero);
	HeroVisitCastle visiting;
	visiting.tid = target->id;
	visiting.hid = hero->id;
	visiting.startVisit = true;
	gameState()->apply(visiting);
	ASSERT_EQ(target->getVisitingHero(), hero);

	const auto orders = caravanOrdersFromBuyArmy();
	ASSERT_EQ(orders.size(), 1u);
	EXPECT_EQ(orders.front()->getDestination(), target->id);
	ASSERT_NO_THROW(orders.front()->accept(gateway.get()));
	ASSERT_NO_FATAL_FAILURE(assertAcceptedOneOrder());
	spareSource->creatures = {{80, {archer}}};
	EXPECT_TRUE(caravanOrdersFromBuyArmy().empty());
}

TEST_F(CaravanReinforcementTest, CapturedDestinationRedirectsFromTheCaravansCurrentPosition)
{
	ASSERT_NO_FATAL_FAILURE(prepare({.dailyMovement = 350}));
	auto order = plan(threat(1'000, 8));
	ASSERT_TRUE(order);
	ASSERT_GT(order->getArrivalDays(), 1);
	ASSERT_NO_THROW(order->accept(gateway.get()));
	ASSERT_NO_FATAL_FAILURE(assertAcceptedOneOrder());
	handler->advanceCaravans(player);
	ASSERT_EQ(gameState()->caravans.size(), 1u);
	const auto & inFlight = gameState()->caravans.begin()->second;
	const auto position = inFlight.position;
	const auto id = inFlight.id;
	EXPECT_NE(position, source->visitablePos());

	handler->setObjPropertyID(target->id, ObjProperty::OWNER, opponent);
	handler->advanceCaravans(player);
	ASSERT_EQ(gameState()->caravans.size(), 1u);
	const auto & suspended = gameState()->caravans.at(id);
	ASSERT_EQ(suspended.status, caravans::Status::AwaitingRedirection);
	ASSERT_EQ(suspended.position, position);
	auto redirect = NK2AI::planCaravanRedirection(*gateway->nullkiller, suspended);
	ASSERT_TRUE(redirect);
	EXPECT_EQ(redirect->getDestination(), origin->id);
	ASSERT_NO_THROW(redirect->accept(gateway.get()));
	ASSERT_EQ(client->orders.size(), 2u);
	ASSERT_EQ(server->replies.size(), 2u);
	EXPECT_TRUE(server->replies.back().result);
	EXPECT_EQ(client->orders.back().action, caravans::Action::Redirect);
	const auto & rerouted = gameState()->caravans.at(id);
	EXPECT_EQ(rerouted.destination, origin->id);
	EXPECT_EQ(rerouted.position, position);
	EXPECT_EQ(rerouted.status, caravans::Status::Travelling);

	// A queued copy of the goal cannot send another order after the accepted redirect.
	EXPECT_THROW(redirect->accept(gateway.get()), NK2AI::cannotFulfillGoalException);
	EXPECT_EQ(client->orders.size(), 2u);
	EXPECT_EQ(server->replies.size(), 2u);
	EXPECT_EQ(gameState()->caravans.at(id).destination, origin->id);
}

TEST_F(CaravanReinforcementTest, ReservedFundsAfterPlanningRejectBeforeAnyDispatch)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	auto order = plan(threat());
	ASSERT_TRUE(order);
	const auto funds = resources();
	gateway->nullkiller->lockResources(funds);

	EXPECT_THROW(order->accept(gateway.get()), NK2AI::cannotFulfillGoalException);
	EXPECT_TRUE(client->orders.empty());
	EXPECT_TRUE(server->replies.empty());
	EXPECT_TRUE(gameState()->caravans.empty());
	EXPECT_EQ(resources(), funds);
	EXPECT_EQ(source->creatures.front().first, 80u);
}

TEST_F(CaravanReinforcementTest, CapturedDestinationAfterPlanningRejectsBeforeAnyDispatch)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	auto order = plan(threat());
	ASSERT_TRUE(order);
	const auto funds = resources();
	handler->setObjPropertyID(target->id, ObjProperty::OWNER, opponent);

	EXPECT_THROW(order->accept(gateway.get()), NK2AI::cannotFulfillGoalException);
	EXPECT_TRUE(client->orders.empty());
	EXPECT_TRUE(server->replies.empty());
	EXPECT_TRUE(gameState()->caravans.empty());
	EXPECT_EQ(resources(), funds);
	EXPECT_EQ(source->creatures.front().first, 80u);
}

TEST_F(CaravanReinforcementTest, DisabledRulesPreventPlanning)
{
	ASSERT_NO_FATAL_FAILURE(prepare({.enabled = false}));
	ASSERT_FALSE(gateway->cc->caravansEnabled());
	ASSERT_TRUE(origin->setCreature(SlotID(0), archer, 81));
	EXPECT_FALSE(plan(threat()));
	EXPECT_TRUE(client->orders.empty());
	EXPECT_TRUE(gameState()->caravans.empty());
}

TEST_F(CaravanReinforcementTest, CaravansOffMatchOptionLeavesTheAIWithoutCaravanOrders)
{
	ASSERT_NO_FATAL_FAILURE(prepare({.matchRequest = false}));
	ASSERT_FALSE(gameState()->getCaravanSettings().enabled);
	ASSERT_FALSE(gateway->cc->areCaravansEnabled());
	ASSERT_TRUE(origin->setCreature(SlotID(0), archer, 81));
	moveHeroToTarget(*findHeroByOwner(player));
	EXPECT_FALSE(plan(threat()));
	EXPECT_TRUE(caravanOrdersFromBuyArmy().empty());
	EXPECT_TRUE(client->orders.empty());
	EXPECT_TRUE(gameState()->caravans.empty());
	EXPECT_EQ(source->creatures.front().first, 80u);
}

TEST_F(CaravanReinforcementTest, CaravansOnMatchOptionKeepsTheAIPlanning)
{
	ASSERT_NO_FATAL_FAILURE(prepare({.matchRequest = true}));
	ASSERT_TRUE(gateway->cc->areCaravansEnabled());
	EXPECT_TRUE(plan(threat()));
}

TEST_F(CaravanReinforcementTest, DwellingOrdersCannotSpendGoldReservedForOtherGoals)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	ASSERT_GT(source->getTotalRecruitmentCost(archer, 1)[gold], 0);
	ASSERT_TRUE(plan(threat()));
	gateway->nullkiller->lockResources(resources());
	ASSERT_EQ(gateway->nullkiller->getFreeResources()[gold], 0);
	EXPECT_FALSE(plan(threat()));
	EXPECT_TRUE(client->orders.empty());
	EXPECT_EQ(source->creatures.front().first, 80u);
}
}
}
