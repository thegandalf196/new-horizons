/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../mock/TinyMapGameTest.h"
#include "../mock/GameHandlerTestServer.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/entities/hero/NewHorizonsLeadership.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/networkPacks/PacksForClient.h"
#include "../../lib/networkPacks/PacksForServer.h"
#include "../../server/ArmySlotPlans.h"
#include "../../server/CGameHandler.h"
#include <limits>
#include <map>
#include <tuple>

namespace
{
// The V4 admission suite remains visible historical debt. These regressions use
// the current captured profile: coordination thresholds never restrict armies.
class LeadershipRecordingServer final : public GameHandlerTestServer
{
public:
	explicit LeadershipRecordingServer(std::shared_ptr<CGameState> state)
		: GameHandlerTestServer(std::move(state), PlayerColor(0)) {}
	void applyPack(CPackForClient & pack) override
	{
		if(dynamic_cast<RebalanceStacks *>(&pack)) ++rebalancePacks;
		if(dynamic_cast<BulkRebalanceStacks *>(&pack)) ++bulkPackets;
		if(dynamic_cast<SystemMessage *>(&pack)) ++systemMessages;
		GameHandlerTestServer::applyPack(pack);
	}
	void sendPack(CPackForClient & pack, GameConnectionID connection) override
	{
		if(const auto * applied = dynamic_cast<PackageApplied *>(&pack)) responses.push_back(*applied);
		GameHandlerTestServer::sendPack(pack, connection);
	}
	std::vector<PackageApplied> responses;
	int rebalancePacks = 0;
	int bulkPackets = 0;
	int systemMessages = 0;
};

class CurrentArmyArrangementTest : public TinyMapGameTest
{
protected:
	Services * gameServices() override { return LIBRARY; }
	void mapLoaded(CMap * map) override
	{
		TinyMapGameTest::mapLoaded(map);
		map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS,
			JsonNode(JsonPath::builtin("config/newHorizonsHeroes")));
		map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_CAPABILITIES,
			JsonNode(JsonPath::builtin("config/newHorizonsCapabilities")));
	}
	static HeroTypeID heroType(const char * id) { return HeroTypeID(HeroTypeID::decode(id)); }
	static FactionID faction(const char * id) { return FactionID(FactionID::decode(id)); }
};
}

TEST_F(CurrentArmyArrangementTest, NumericSplitRejectsNegativeDeltaAndUnavailableUnitsButAllowsOversizedStacks)
{
	const CreatureID pikeman(CreatureID::decode("core:pikeman"));
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36, false).playerActive(PlayerColor(0))
		.hero({5, 5, 0}, heroType("core:christian"), PlayerColor(0))
		.heroGarrison({{pikeman, 17}, {pikeman, 2}})
		.playerActive(PlayerColor(1)).town({25, 25, 0}, faction("core:castle"), PlayerColor(1));
	startWithMap(std::move(builder));

	auto * hero = findHeroByOwner(PlayerColor(0));
	ASSERT_NE(hero, nullptr);
	const auto capacity = newHorizonsHeroes::leadershipStackReadout(hero, pikeman, 0);
	ASSERT_TRUE(capacity.active);
	ASSERT_EQ(hero->getCapabilityRules()["rulesetVersion"].Integer(), 7);
	hero->setStackCount(SlotID(0), static_cast<TQuantity>(capacity.capacity));

	LeadershipRecordingServer server(gameState());
	CGameHandler gameHandler(server, gameState());
	gameState()->actingPlayers.insert(PlayerColor(0));

	// An explicit numeric request that lowers the destination's current count
	// is malformed/stale, not a reverse transfer.
	ArrangeStacks negativeDelta(3, SlotID(1), SlotID(0), hero->id, hero->id, capacity.capacity - 1);
	negativeDelta.player = PlayerColor(0);
	negativeDelta.requestID = 44;
	gameHandler.handleReceivedPack(GameConnectionID::FIRST_CONNECTION, negativeDelta);
	EXPECT_EQ(hero->getStackCount(SlotID(0)), capacity.capacity);
	EXPECT_EQ(hero->getStackCount(SlotID(1)), 2);
	ASSERT_EQ(server.responses.size(), 1u);
	EXPECT_FALSE(server.responses.back().result);
	EXPECT_EQ(server.rebalancePacks, 0);

	// A zero-delta request is a successful no-op and emits no state pack.
	server.responses.clear();
	server.systemMessages = 0;
	ArrangeStacks zeroDelta(3, SlotID(1), SlotID(0), hero->id, hero->id, capacity.capacity);
	zeroDelta.player = PlayerColor(0);
	zeroDelta.requestID = 45;
	gameHandler.handleReceivedPack(GameConnectionID::FIRST_CONNECTION, zeroDelta);
	EXPECT_EQ(hero->getStackCount(SlotID(0)), capacity.capacity);
	EXPECT_EQ(hero->getStackCount(SlotID(1)), 2);
	ASSERT_EQ(server.responses.size(), 1u);
	EXPECT_TRUE(server.responses.back().result);
	EXPECT_EQ(server.rebalancePacks, 0);
	EXPECT_EQ(server.systemMessages, 0);

	// Numeric requests remain exact. An unavailable third creature is rejected
	// without mutation; an available pair may exceed the coordination threshold.
	hero->setStackCount(SlotID(0), capacity.capacity - 1);
	server.responses.clear();
	server.systemMessages = 0;
	ArrangeStacks unavailable(3, SlotID(1), SlotID(0), hero->id, hero->id, capacity.capacity + 2);
	unavailable.player = PlayerColor(0);
	unavailable.requestID = 46;
	gameHandler.handleReceivedPack(GameConnectionID::FIRST_CONNECTION, unavailable);
	EXPECT_EQ(hero->getStackCount(SlotID(0)), capacity.capacity - 1);
	EXPECT_EQ(hero->getStackCount(SlotID(1)), 2);
	ASSERT_EQ(server.responses.size(), 1u);
	EXPECT_FALSE(server.responses.back().result);
	EXPECT_EQ(server.rebalancePacks, 0);
	server.responses.clear();
	server.systemMessages = 0;
	ArrangeStacks overCapacity(3, SlotID(1), SlotID(0), hero->id, hero->id, capacity.capacity + 1);
	overCapacity.player = PlayerColor(0);
	overCapacity.requestID = 47;
	gameHandler.handleReceivedPack(GameConnectionID::FIRST_CONNECTION, overCapacity);
	EXPECT_EQ(hero->getStackCount(SlotID(0)), capacity.capacity + 1);
	EXPECT_FALSE(hero->hasStackAtSlot(SlotID(1)));
	ASSERT_EQ(server.responses.size(), 1u);
	EXPECT_TRUE(server.responses.back().result);
	EXPECT_EQ(server.rebalancePacks, 1);
	EXPECT_EQ(server.systemMessages, 0);
	// Leadership is not a count cap, but the engine's integer limit remains.
	ASSERT_TRUE(gameState()->actingPlayers.contains(PlayerColor(0)));
	hero->setStackCount(SlotID(0), std::numeric_limits<TQuantity>::max());
	ASSERT_TRUE(hero->setCreature(SlotID(1), pikeman, 1));
	server.responses.clear();
	ArrangeStacks overflow(2, SlotID(1), SlotID(0), hero->id, hero->id, 0);
	overflow.player = PlayerColor(0);
	overflow.requestID = 48;
	gameHandler.handleReceivedPack(GameConnectionID::FIRST_CONNECTION, overflow);
	ASSERT_EQ(server.responses.size(), 1u);
	EXPECT_FALSE(server.responses.back().result);
	EXPECT_EQ(hero->getStackCount(SlotID(0)), std::numeric_limits<TQuantity>::max());
	EXPECT_EQ(hero->getStackCount(SlotID(1)), 1);
	EXPECT_EQ(server.rebalancePacks, 1);

}

TEST_F(CurrentArmyArrangementTest, StaleNumericSplitDoesNotMutateArmy)
{
	const CreatureID pikeman(CreatureID::decode("core:pikeman"));
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36, false).playerActive(PlayerColor(0))
		.hero({5, 5, 0}, heroType("core:christian"), PlayerColor(0))
		.heroGarrison({{pikeman, 10}, {pikeman, 2}})
		.playerActive(PlayerColor(1)).town({25, 25, 0}, faction("core:castle"), PlayerColor(1));
	startWithMap(std::move(builder));

	auto * hero = findHeroByOwner(PlayerColor(0));
	ASSERT_NE(hero, nullptr);
	const TQuantity destinationBefore = hero->getStackCount(SlotID(0));
	hero->eraseStack(SlotID(1)); // the client request was built before this state change

	LeadershipRecordingServer server(gameState());
	CGameHandler gameHandler(server, gameState());
	gameState()->actingPlayers.insert(PlayerColor(0));
	ArrangeStacks stale(3, SlotID(1), SlotID(0), hero->id, hero->id, destinationBefore + 1);
	stale.player = PlayerColor(0);
	stale.requestID = 47;
	gameHandler.handleReceivedPack(GameConnectionID::FIRST_CONNECTION, stale);

	EXPECT_EQ(hero->getStackCount(SlotID(0)), destinationBefore);
	EXPECT_FALSE(hero->hasStackAtSlot(SlotID(1)));
	ASSERT_EQ(server.responses.size(), 1u);
	EXPECT_FALSE(server.responses.back().result);
	EXPECT_EQ(server.rebalancePacks, 0);
}

TEST_F(CurrentArmyArrangementTest, CrossHeroMergeKeepsRequiredLastCreatureWhileExceedingCoordinationThreshold)
{
	const CreatureID pikeman(CreatureID::decode("core:pikeman"));
	const PlayerColor player(0);
	const int3 townPosition(12, 12, 0);
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36, false).playerActive(player)
		.town(townPosition, faction("core:castle"), player)
		.hero({5, 5, 0}, heroType("core:christian"), player)
		.hero({6, 6, 0}, heroType("core:valeska"), player)
		.playerActive(PlayerColor(1)).town({25, 25, 0}, faction("core:castle"), PlayerColor(1));
	startWithMap(std::move(builder));

	auto * town = findFirst<CGTownInstance>();
	auto heroes = findAll<CGHeroInstance>();
	ASSERT_NE(town, nullptr);
	ASSERT_EQ(heroes.size(), 2u);
	auto * destination = heroes[0];
	auto * source = heroes[1];
	destination->clearSlots();
	source->clearSlots();
	const auto capacity = newHorizonsHeroes::leadershipStackReadout(destination, pikeman, 0);
	ASSERT_TRUE(capacity.active);
	ASSERT_EQ(destination->getCapabilityRules()["rulesetVersion"].Integer(), 7);
	ASSERT_GT(capacity.capacity, 1);
	ASSERT_TRUE(destination->setCreature(SlotID(0), pikeman, static_cast<TQuantity>(capacity.capacity + 5)));
	ASSERT_TRUE(source->setCreature(SlotID(0), pikeman, 2));
	SetHeroesInTown setHeroes;
	setHeroes.tid = town->id;
	setHeroes.visiting = destination->id;
	setHeroes.garrison = source->id;
	gameState()->apply(setHeroes);

	LeadershipRecordingServer server(gameState());
	CGameHandler gameHandler(server, gameState());
	gameState()->actingPlayers.insert(player);
	ArrangeStacks merge(2, SlotID(0), SlotID(0), source->id, destination->id, 0);
	merge.player = player;
	merge.requestID = 48;
	gameHandler.handleReceivedPack(GameConnectionID::FIRST_CONNECTION, merge);

	EXPECT_EQ(destination->getStackCount(SlotID(0)), capacity.capacity + 6);
	EXPECT_EQ(source->getStackCount(SlotID(0)), 1);
	ASSERT_EQ(server.responses.size(), 1u);
	EXPECT_TRUE(server.responses.back().result);
	EXPECT_EQ(server.systemMessages, 0);
}

TEST(ArmySlotPlanTest, PartialCopiesLeaveTheChosenStackIntactAndCompleteCopiesReserveOne)
{
	CArmedInstance source(nullptr);
	source.id = ObjectInstanceID(12);
	for(const int count : {1, 6})
	{
		const auto slot = SlotID(2);
		source.stacks[slot] = std::make_unique<CStackInstance>(nullptr);
		source.stacks[slot]->setCount(count);
		BulkRebalanceStacks packet;
		for(int index : {0, 2, 5})
		{
			RebalanceStacks move;
			move.srcArmy = source.id;
			move.dstArmy = ObjectInstanceID(14);
			move.srcSlot = SlotID(index);
			move.dstSlot = SlotID(index + 1);
			move.count = index == 2 ? count : 8;
			packet.moves.push_back(move);
		}
		armySlotPlans::retainLastUnit(&source, slot, false, packet);
		ASSERT_EQ(packet.moves.size(), 3u);
		EXPECT_EQ(packet.moves[1].count, count);
		armySlotPlans::retainLastUnit(&source, slot, true, packet);
		ASSERT_EQ(packet.moves.size(), count == 1 ? 2u : 3u);
		EXPECT_EQ(packet.moves.front().srcSlot, SlotID(0));
		EXPECT_EQ(packet.moves.back().srcSlot, SlotID(5));
		EXPECT_EQ(packet.moves.front().count, 8);
		EXPECT_EQ(packet.moves.back().count, 8);
		if(count > 1)
			EXPECT_EQ(packet.moves[1].count, count - 1);
		EXPECT_EQ(source.getStackCount(slot), count);
	}
}

TEST(ArmySlotPlanTest, GatherAndSplitKeepPacketOrderAndRoundUpFromRemainingUnits)
{
	CArmedInstance army(nullptr);
	army.id = ObjectInstanceID(23);
	for(const auto & [slot, count] : std::map<int, int>{{0, 6}, {3, 3}, {5, 4}})
	{
		auto stack = std::make_unique<CStackInstance>(nullptr);
		stack->setCount(count);
		army.stacks[SlotID(slot)] = std::move(stack);
	}
	BulkRebalanceStacks packet;
	std::vector<SlotID> slots{SlotID(3), SlotID(5)};
	armySlotPlans::gatherForSplit(&army, army, SlotID(0), SlotID(1), slots, packet);
	ASSERT_EQ(packet.moves.size(), 3u);
	ASSERT_EQ(slots, (std::vector<SlotID>{SlotID(3), SlotID(5), SlotID(1)}));
	armySlotPlans::distributeBalance(&army, SlotID(0), slots, 4, 9, packet);
	using Move = std::tuple<SlotID, SlotID, TQuantity>;
	std::vector<Move> observed;
	for(const auto & move : packet.moves)
	{
		EXPECT_EQ(move.srcArmy, army.id);
		EXPECT_EQ(move.dstArmy, army.id);
		observed.emplace_back(move.srcSlot, move.dstSlot, move.count);
	}
	const std::vector<Move> expected{
		{SlotID(3), SlotID(0), 2}, {SlotID(5), SlotID(0), 3}, {SlotID(0), SlotID(1), 1},
		{SlotID(0), SlotID(3), 3}, {SlotID(0), SlotID(5), 2}, {SlotID(0), SlotID(1), 2}};
	EXPECT_EQ(observed, expected);
	EXPECT_EQ(army.getStackCount(SlotID(0)), 6);
	EXPECT_EQ(army.getStackCount(SlotID(3)), 3);
	EXPECT_EQ(army.getStackCount(SlotID(5)), 4);
	EXPECT_FALSE(army.hasStackAtSlot(SlotID(1)));
}

TEST(ArmySlotPlanTest, WholeArmyPrefersTheMatchingSlotThenTheFirstVacancy)
{
	armySlotPlans::Projection projected{};
	CStackInstance incoming(nullptr);
	projected[0] = {CreatureID(3), 2, true};
	projected[4] = {incoming.getCreatureID(), 5, true};
	int target = -1;
	armySlotPlans::chooseTransferTarget(projected, &incoming, target);
	EXPECT_EQ(target, 4);
	projected[4] = {};
	target = -1;
	armySlotPlans::chooseTransferTarget(projected, &incoming, target);
	EXPECT_EQ(target, 1);
	for(auto & row : projected)
		row = {CreatureID(3), 5, true};
	target = -1;
	armySlotPlans::chooseTransferTarget(projected, &incoming, target);
	EXPECT_EQ(target, -1);
}

TEST(ArmySlotPlanTest, MergePrefersTheSourceSlotThenTheFirstPairAndRefusesDistinctStacks)
{
	armySlotPlans::Projection projected{};
	for(int i = 0; i < GameConstants::ARMY_SIZE; ++i)
		projected[i] = {CreatureID(i), i + 1, true};
	int from = -1;
	int to = -1;
	armySlotPlans::chooseMerge(projected, SlotID(5), from, to);
	EXPECT_EQ(from, -1);
	EXPECT_EQ(to, -1);
	projected[3].creature = projected[0].creature;
	projected[5].creature = projected[2].creature;
	armySlotPlans::chooseMerge(projected, SlotID(5), from, to);
	EXPECT_EQ(from, 5);
	EXPECT_EQ(to, 2);
	from = to = -1;
	armySlotPlans::chooseMerge(projected, SlotID(4), from, to);
	EXPECT_EQ(from, 0);
	EXPECT_EQ(to, 3);
	for(int i = 0; i < GameConstants::ARMY_SIZE; ++i)
		EXPECT_EQ(projected[i].count, i + 1);
}

TEST_F(CurrentArmyArrangementTest, FullDestinationStillAcceptsLaterMatchingStacksWithoutReservingAnExtraUnit)
{
	const CreatureID pikeman(CreatureID::decode("core:pikeman"));
	const CreatureID archer(CreatureID::decode("core:archer"));
	CArmedInstance source(nullptr);
	CArmedInstance destination(nullptr);
	source.id = ObjectInstanceID(9);
	destination.id = ObjectInstanceID(12);
	source.stacks[SlotID(0)] = std::make_unique<CStackInstance>(nullptr, archer, 4);
	source.stacks[SlotID(3)] = std::make_unique<CStackInstance>(nullptr, pikeman, 7);
	for(int i = 0; i < GameConstants::ARMY_SIZE; ++i)
		destination.stacks[SlotID(i)] = std::make_unique<CStackInstance>(nullptr, pikeman, 2);

	auto slots = destination.getFreeSlots();
	ASSERT_TRUE(slots.empty());
	bool allMoved = true;
	BulkRebalanceStacks packet;
	armySlotPlans::chooseBulkTargets(&source, &destination, slots, allMoved, packet);
	EXPECT_FALSE(allMoved);
	armySlotPlans::retainLastUnit(&source, SlotID(3), allMoved, packet);
	ASSERT_EQ(packet.moves.size(), 1u);
	const auto & move = packet.moves.front();
	EXPECT_EQ(move.srcArmy, source.id);
	EXPECT_EQ(move.dstArmy, destination.id);
	EXPECT_EQ(move.srcSlot, SlotID(3));
	EXPECT_EQ(move.dstSlot, SlotID(0));
	EXPECT_EQ(move.count, 7);
	EXPECT_EQ(source.getStackCount(SlotID(0)), 4);
	EXPECT_EQ(source.getStackCount(SlotID(3)), 7);
	EXPECT_EQ(destination.getStackCount(SlotID(0)), 2);
}

TEST_F(CurrentArmyArrangementTest, SmartSplitOverflowRejectsBeforeMovingAnyStack)
{
	const CreatureID pikeman(CreatureID::decode("core:pikeman"));
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36, false).playerActive(PlayerColor(0))
		.hero({5, 5, 0}, heroType("core:christian"), PlayerColor(0))
		.heroGarrison({{pikeman, 10}, {pikeman, 2}})
		.playerActive(PlayerColor(1)).town({25, 25, 0}, faction("core:castle"), PlayerColor(1));
	startWithMap(std::move(builder));

	auto * hero = findHeroByOwner(PlayerColor(0));
	ASSERT_NE(hero, nullptr);
	const auto full = std::numeric_limits<TQuantity>::max();
	hero->setStackCount(SlotID(0), full);
	LeadershipRecordingServer server(gameState());
	CGameHandler handler(server, gameState());
	EXPECT_FALSE(handler.bulkSplitAndRebalanceStack(SlotID(0), hero->id));
	EXPECT_EQ(hero->getStackCount(SlotID(0)), full);
	EXPECT_EQ(hero->getStackCount(SlotID(1)), 2);
	EXPECT_EQ(hero->stacksCount(), 2);
	EXPECT_EQ(server.bulkPackets, 0);
}
