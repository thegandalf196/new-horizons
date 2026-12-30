/*
 * GatherArmyBehaviorTest.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 */
#include "StdInc.h"

#include "AI/Nullkiller2/AIGateway.h"
#include "AI/Nullkiller2/Behaviors/GatherArmyBehavior.h"
#include "AI/Nullkiller2/Engine/Nullkiller.h"
#include "AI/Nullkiller2/Helpers/ArmyFormation.h"
#include "AI/Nullkiller2/Pathfinding/AIPathfinder.h"
#include "AI/Nullkiller2/Pathfinding/Actions/BuyArmyAction.h"

#include "mock/GameHandlerTestServer.h"
#include "mock/TinyH3MBuilder.h"
#include "nullkiller2/NullkillerTest.h"
#include "lib/LeadershipMode.h"
#include "lib/StartInfo.h"

#include "server/CGameHandler.h"

#include "lib/callback/CCallback.h"
#include "lib/callback/IClient.h"
#include "lib/gameState/CGameState.h"
#include "lib/mapObjects/CGHeroInstance.h"
#include "lib/mapObjects/CGTownInstance.h"
#include "lib/networkPacks/PacksForClient.h"
#include "lib/networkPacks/PacksForServer.h"
#include "lib/serializer/CMemorySerializer.h"

namespace gatherArmyBehaviorTest
{

namespace
{
const PlayerColor PLAYER(0);
const PlayerColor ENEMY(1);
const int3 EXCHANGE_RECEIVER_POS(5, 5, 0);
const int3 EXCHANGE_SOURCE_POS(6, 5, 0);

class GameHandlerClient : public IClient
{
public:
	GameHandlerClient(const std::shared_ptr<CGameState> & gameState, PlayerColor player)
		: server(gameState, player)
		, gameHandler(server, gameState)
	{
		gameState->actingPlayers.insert(player);
	}

	std::optional<BattleAction> makeSurrenderRetreatDecision(
		PlayerColor,
		const BattleID &,
		const BattleStateInfoForRetreat &) override
	{
		return std::nullopt;
	}

	int sendRequest(const CPackForServer & request, PlayerColor player, bool) override
	{
		request.player = player;
		request.requestID = ++lastRequestID;
		auto serverRequest = CMemorySerializer::deepCopy(request);
		gameHandler.handleReceivedPack(
			GameConnectionID::FIRST_CONNECTION,
			*serverRequest);
		return lastRequestID;
	}

	int requestCount() const
	{
		return lastRequestID;
	}

	void openHeroExchange(ObjectInstanceID first, ObjectInstanceID second)
	{
		gameHandler.heroExchange(first, second);
	}

private:
	GameHandlerTestServer server;
	CGameHandler gameHandler;
	int lastRequestID = 0;
};

TinyH3M::TinyH3MBuilder makeGarrisonUpgradeMap()
{
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder
		.size(36, false)
		.name("NK2GarrisonUpgrade")
		.playerActive(PLAYER)
		.playerActive(ENEMY)
		.town({9, 5, 0}, FactionID::CASTLE, PLAYER)
		.hero({5, 5, 0}, HeroTypeID(HeroTypeID::decode("orrin")), PLAYER)
		.town({30, 30, 0}, FactionID::CASTLE, ENEMY);

	return builder;
}

TinyH3M::TinyH3MBuilder makeLeadershipExchangeMap(CreatureID creature, uint16_t sourceCount)
{
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder
		.size(36, false)
		.name("NK2LeadershipExchange")
		.playerActive(PLAYER)
		.town({30, 30, 0}, FactionID::CASTLE, PLAYER)
		.hero(EXCHANGE_RECEIVER_POS,
			HeroTypeID(HeroTypeID::decode("core:orrin")), PLAYER)
		.hero(EXCHANGE_SOURCE_POS,
			HeroTypeID(HeroTypeID::decode("core:valeska")), PLAYER)
		.heroGarrison({{creature, sourceCount}});

	return builder;
}

TinyH3M::TinyH3MBuilder makeLeadershipTownPurchaseMap()
{
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder
		.size(36, false)
		.name("NK2LeadershipTownPurchase")
		.playerActive(PLAYER)
		.town({9, 5, 0}, FactionID::CASTLE, PLAYER)
		.hero(EXCHANGE_RECEIVER_POS,
			HeroTypeID(HeroTypeID::decode("core:orrin")), PLAYER);

	return builder;
}

int totalCreatures(const CCreatureSet & army)
{
	int result = 0;
	for(const auto & [slot, stack] : army.Slots())
		result += stack->getCount();
	return result;
}

void updateHeroPaths(NK2AI::Nullkiller * ai)
{
	ai->heroManager->update();
	NK2AI::PathfinderSettings settings;
	settings.useHeroChain = true;
	ai->pathfinder->updatePaths(ai->getHeroesForPathfinding(), settings);
}

class Nullkiller2_Behaviors_GatherArmyBehavior : public NullkillerTest
{
protected:
	enum class CapabilityRules
	{
		INHERIT,
		LEGACY,
		NEW_HORIZONS
	};

	CapabilityRules capabilityRules = CapabilityRules::INHERIT;

	void configureWorldInitialization(StartInfo & info, GameRandomizer &) const override
	{
		if(capabilityRules == CapabilityRules::NEW_HORIZONS)
			info.extraOptionsInfo.leadershipMode = LeadershipMode::HARD;
	}

	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		if(capabilityRules == CapabilityRules::LEGACY)
			loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_CAPABILITIES, JsonNode());
		else if(capabilityRules == CapabilityRules::NEW_HORIZONS)
			loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_CAPABILITIES,
				JsonNode(JsonPath::builtin("config/newHorizonsCapabilities")));
	}

	void startLegacyMap(TinyH3M::TinyH3MBuilder builder)
	{
		capabilityRules = CapabilityRules::LEGACY;
		startWithMap(std::move(builder));
		capabilityRules = CapabilityRules::INHERIT;
	}

	void startNewHorizonsMap(TinyH3M::TinyH3MBuilder builder)
	{
		capabilityRules = CapabilityRules::NEW_HORIZONS;
		ASSERT_NO_FATAL_FAILURE(startWithMap(std::move(builder)));
		ASSERT_EQ(gameState()->leadershipMode, LeadershipMode::HARD);
		capabilityRules = CapabilityRules::INHERIT;
	}

	void putHeroInGarrison(const CGHeroInstance & hero, const CGTownInstance & town) const
	{
		ChangeObjPos moveHero;
		moveHero.objid = hero.id;
		moveHero.nPos = town.visitablePos();
		moveHero.initiator = PLAYER;
		gameState()->apply(moveHero);

		SetHeroesInTown setHeroes;
		setHeroes.tid = town.id;
		setHeroes.visiting = ObjectInstanceID::NONE;
		setHeroes.garrison = hero.id;
		gameState()->apply(setHeroes);
	}
};
}

TEST_F(Nullkiller2_Behaviors_GatherArmyBehavior, upgradesPikemenCarriedByGarrisonHero)
{
	startLegacyMap(makeGarrisonUpgradeMap());

	auto * hero = findHeroByOwner(PLAYER);
	auto * town = findFirst<CGTownInstance>();
	ASSERT_NE(hero, nullptr);
	ASSERT_NE(town, nullptr);
	ASSERT_EQ(town->getFactionID(), FactionID::CASTLE);

	const CreatureID pikeman(CreatureID::decode("pikeman"));
	const CreatureID halberdier(CreatureID::decode("halberdier"));
	town->addBuilding(BuildingID::DWELL_LVL_1_UP);
	town->creatures.at(0).second.push_back(halberdier);
	hero->clearSlots();
	ASSERT_TRUE(hero->setCreature(SlotID(0), pikeman, 1000));
	putHeroInGarrison(*hero, *town);
	grantResources(PLAYER, GameResID(GameResID::GOLD), 1000000);

	GameHandlerClient client(gameState(), PLAYER);
	const auto gateway = makeGateway(PLAYER, &client);
	gateway->nullkiller->makeTurn();

	ASSERT_NE(hero->getStackPtr(SlotID(0)), nullptr);
	EXPECT_EQ(hero->getStackPtr(SlotID(0))->getCreatureID(), halberdier);
}

TEST_F(Nullkiller2_Behaviors_GatherArmyBehavior, DoesNotGenerateGatherTaskWhenExchangeHasNoLeadershipCapacity)
{
	const CreatureID blackKnight(CreatureID::decode("core:blackKnight"));
	startNewHorizonsMap(makeLeadershipExchangeMap(blackKnight, 2));

	auto * receiver = findHeroAt(EXCHANGE_RECEIVER_POS);
	auto * source = findHeroAt(EXCHANGE_SOURCE_POS);
	ASSERT_NE(receiver, nullptr);
	ASSERT_NE(source, nullptr);
	receiver->clearSlots();
	source->clearSlots();
	ASSERT_TRUE(source->setCreature(SlotID(0), blackKnight, 2));
	const auto capacity = receiver->getLeadershipSlotCapacity(blackKnight);
	ASSERT_TRUE(capacity);
	ASSERT_GT(capacity->maximum, 0);
	const auto sourceCapacity = source->getLeadershipSlotCapacity(blackKnight);
	ASSERT_TRUE(sourceCapacity);
	ASSERT_GE(sourceCapacity->maximum, 2);
	for(size_t i = 0; i < GameConstants::ARMY_SIZE - 1; ++i)
		ASSERT_TRUE(receiver->setCreature(SlotID(i), blackKnight, 1));

	const auto gateway = makeGateway(PLAYER);
	const auto * ai = gateway->nullkiller.get();
	updateHeroPaths(gateway->nullkiller.get());

	const auto paths = ai->pathfinder->getPathInfo(receiver->visitablePos(), ai->isObjectGraphAllowed());
	const auto isSourcePath = [source](const NK2AI::AIPath & path)
	{
		return path.targetHero == source;
	};
	ASSERT_TRUE(std::ranges::any_of(paths, isSourcePath));

	NK2AI::Goals::GatherArmyBehavior gatherArmy;
	ASSERT_GT(blackKnight.toCreature()->getAIValue(), 500);
	EXPECT_EQ(
		ai->armyManager->howManyReinforcementsCanGet(receiver, source),
		blackKnight.toCreature()->getAIValue());
	EXPECT_FALSE(gatherArmy.decompose(ai).empty());

	for(size_t i = 0; i < GameConstants::ARMY_SIZE; ++i)
		ASSERT_TRUE(receiver->setCreature(SlotID(i), blackKnight, capacity->maximum));
	ASSERT_EQ(receiver->stacksCount(), GameConstants::ARMY_SIZE);

	const auto cappedGateway = makeGateway(PLAYER);
	const auto * cappedAi = cappedGateway->nullkiller.get();
	updateHeroPaths(cappedGateway->nullkiller.get());
	const auto cappedPaths = cappedAi->pathfinder->getPathInfo(receiver->visitablePos(), cappedAi->isObjectGraphAllowed());
	ASSERT_TRUE(std::ranges::any_of(cappedPaths, isSourcePath));
	EXPECT_EQ(cappedAi->armyManager->howManyReinforcementsCanGet(receiver, source), 0);
	EXPECT_TRUE(gatherArmy.decompose(cappedAi).empty());
}

TEST_F(Nullkiller2_Behaviors_GatherArmyBehavior, PickBestCreaturesAppliesProjectedTransferAndIsIdempotent)
{
	const CreatureID pikeman(CreatureID::decode("core:pikeman"));
	startNewHorizonsMap(makeLeadershipExchangeMap(pikeman, 4));

	auto * receiver = findHeroAt(EXCHANGE_RECEIVER_POS);
	auto * source = findHeroAt(EXCHANGE_SOURCE_POS);
	ASSERT_NE(receiver, nullptr);
	ASSERT_NE(source, nullptr);
	receiver->clearSlots();
	source->clearSlots();
	ASSERT_TRUE(source->setCreature(SlotID(0), pikeman, 4));
	const auto capacity = receiver->getLeadershipSlotCapacity(pikeman);
	ASSERT_TRUE(capacity);
	ASSERT_GT(capacity->maximum, 1);
	const auto sourceCapacity = source->getLeadershipSlotCapacity(pikeman);
	ASSERT_TRUE(sourceCapacity);
	ASSERT_GE(sourceCapacity->maximum, 4);
	for(size_t i = 0; i < GameConstants::ARMY_SIZE; ++i)
		ASSERT_TRUE(receiver->setCreature(
			SlotID(i), pikeman, capacity->maximum - (i + 1 == GameConstants::ARMY_SIZE ? 1 : 0)));
	ASSERT_EQ(receiver->stacksCount(), GameConstants::ARMY_SIZE);

	const int initialCreatures = totalCreatures(*receiver) + totalCreatures(*source);
	GameHandlerClient client(gameState(), PLAYER);
	const auto gateway = makeGateway(PLAYER, &client);
	client.openHeroExchange(receiver->id, source->id);
	NK2AI::armyFormation::ArmyExchangeProjection valuedPlan;
	const auto valuedArmy = gateway->nullkiller->armyManager->getBestArmy(
		receiver, receiver, source, TerrainId::NONE, source, &valuedPlan);
	ASSERT_EQ(valuedPlan.transfers.size(), 1);
	EXPECT_EQ(valuedPlan.transfers.front().transferCount, 1);
	EXPECT_EQ(valuedPlan.receiverSlots.back().count, capacity->maximum);
	EXPECT_EQ(valuedPlan.sourceSlots.front().count, 3);
	ASSERT_EQ(valuedArmy.size(), valuedPlan.receiverSlots.size());

	const int beforeFirstExchangeRequests = client.requestCount();
	gateway->pickBestCreatures(receiver, source);
	EXPECT_EQ(client.requestCount(), beforeFirstExchangeRequests + 1);
	EXPECT_EQ(receiver->getStackCount(SlotID(GameConstants::ARMY_SIZE - 1)), capacity->maximum);
	EXPECT_EQ(source->getStackCount(SlotID(0)), 3);
	EXPECT_EQ(totalCreatures(*receiver) + totalCreatures(*source), initialCreatures);
	for(size_t i = 0; i < GameConstants::ARMY_SIZE; ++i)
	{
		EXPECT_LE(receiver->getStackCount(SlotID(i)), capacity->maximum);
		const auto expectedReceiver = std::ranges::find_if(valuedPlan.receiverSlots,
			[i](const auto & stack) { return stack.slot == SlotID(i); });
		const auto * actualReceiver = receiver->getStackPtr(SlotID(i));
		if(expectedReceiver == valuedPlan.receiverSlots.end())
			EXPECT_EQ(actualReceiver, nullptr);
		else
		{
			ASSERT_NE(actualReceiver, nullptr);
			EXPECT_EQ(actualReceiver->getCreatureID(), expectedReceiver->creature);
			EXPECT_EQ(actualReceiver->getCount(), expectedReceiver->count);
		}

		const auto expectedSource = std::ranges::find_if(valuedPlan.sourceSlots,
			[i](const auto & stack) { return stack.slot == SlotID(i); });
		const auto * actualSource = source->getStackPtr(SlotID(i));
		if(expectedSource == valuedPlan.sourceSlots.end())
			EXPECT_EQ(actualSource, nullptr);
		else
		{
			ASSERT_NE(actualSource, nullptr);
			EXPECT_EQ(actualSource->getCreatureID(), expectedSource->creature);
			EXPECT_EQ(actualSource->getCount(), expectedSource->count);
		}
	}

	const int afterFirstExchangeRequests = client.requestCount();
	gateway->pickBestCreatures(receiver, source);
	EXPECT_EQ(client.requestCount(), afterFirstExchangeRequests);
	EXPECT_EQ(receiver->getStackCount(SlotID(GameConstants::ARMY_SIZE - 1)), capacity->maximum);
	EXPECT_EQ(source->getStackCount(SlotID(0)), 3);
	EXPECT_EQ(totalCreatures(*receiver) + totalCreatures(*source), initialCreatures);
}

TEST_F(Nullkiller2_Behaviors_GatherArmyBehavior, TownPurchasePathPreservesDuplicatePhysicalStacks)
{
	const CreatureID pikeman(CreatureID::decode("core:pikeman"));
	const CreatureID archangel(CreatureID::decode("core:archangel"));
	startNewHorizonsMap(makeLeadershipTownPurchaseMap());

	auto * hero = findHeroAt(EXCHANGE_RECEIVER_POS);
	auto * town = findFirst<CGTownInstance>();
	ASSERT_NE(hero, nullptr);
	ASSERT_NE(town, nullptr);
	hero->clearSlots();
	town->clearSlots();
	ASSERT_TRUE(town->Slots().empty());
	ASSERT_EQ(town->getGarrisonHero(), nullptr);

	const auto pikemanCapacity = hero->getLeadershipSlotCapacity(pikeman);
	const auto archangelCapacity = hero->getLeadershipSlotCapacity(archangel);
	ASSERT_TRUE(pikemanCapacity);
	ASSERT_GT(pikemanCapacity->maximum, 1);
	ASSERT_TRUE(archangelCapacity);
	ASSERT_GT(archangelCapacity->maximum, 0);
	ASSERT_TRUE(hero->setCreature(SlotID(0), pikeman, pikemanCapacity->maximum - 1));
	ASSERT_TRUE(hero->setCreature(SlotID(1), pikeman, pikemanCapacity->maximum));

	// No Pike upgrade is available. The town can recruit a sufficiently strong
	// creature to ensure the public town-actor exchange survives path filtering.
	town->creatures.clear();
	town->creatures.emplace_back(0, std::vector<CreatureID>{pikeman});
	town->creatures.emplace_back(archangelCapacity->maximum,
		std::vector<CreatureID>{archangel});
	for(int resource = 0; resource < GameConstants::RESOURCE_QUANTITY; ++resource)
		grantResources(PLAYER, GameResID(resource), 1000000);

	const auto gateway = makeGateway(PLAYER);
	const TResources freeResources = gateway->nullkiller->getFreeResources();
	ASSERT_TRUE(freeResources.canAfford(
		archangel.toCreature()->getFullRecruitCost() * archangelCapacity->maximum));
	const auto purchaseForecast = gateway->nullkiller->armyManager->getArmyAvailableToBuy(
		hero, town, freeResources, 0, hero);
	const auto archangelOffer = std::ranges::find_if(purchaseForecast, [archangel](const auto & offer)
	{
		return offer.creID == archangel;
	});
	ASSERT_NE(archangelOffer, purchaseForecast.end());
	EXPECT_EQ(archangelOffer->count, archangelCapacity->maximum);
	EXPECT_GT(archangel.toCreature()->getAIValue() * archangelOffer->count, 5000);

	const auto authoritativeState = gameState()->saveToMemory();
	updateHeroPaths(gateway->nullkiller.get());
	const auto paths = gateway->nullkiller->pathfinder->getPathInfo(
		town->visitablePos(), gateway->nullkiller->isObjectGraphAllowed());
	EXPECT_EQ(gameState()->saveToMemory(), authoritativeState);
	const auto projectedPath = std::ranges::find_if(paths, [hero, town, archangel](const NK2AI::AIPath & path)
	{
		if(path.targetHero != hero || path.targetTile() != town->visitablePos()
			|| path.heroArmy == hero || !path.heroArmy)
			return false;

		const SlotID archangelSlot = path.heroArmy->getSlotFor(archangel);
		return archangelSlot.validSlot() && path.heroArmy->hasStackAtSlot(archangelSlot)
			&& path.heroArmy->getCreature(archangelSlot)
			&& path.heroArmy->getCreature(archangelSlot)->getId() == archangel;
	});
	std::stringstream pathDiagnostics;
	for(const auto & path : paths)
	{
		const SlotID archangelSlot = path.heroArmy->getSlotFor(archangel);
		const bool hasArchangel = archangelSlot.validSlot() && path.heroArmy->hasStackAtSlot(archangelSlot);
		pathDiagnostics << path.toString()
			<< " target=" << path.targetTile().toString()
			<< " first=" << path.firstTileToGet().toString()
			<< " exchanged=" << (path.heroArmy != hero)
			<< " armyStrength=" << path.heroArmy->getArmyStrength()
			<< " hasArchangel=" << hasArchangel << "\n";
	}
	ASSERT_NE(projectedPath, paths.end()) << "Pathfinder results:\n" << pathDiagnostics.str();
	const auto purchaseNode = std::ranges::find_if(projectedPath->nodes, [](const auto & node)
	{
		return dynamic_cast<const NK2AI::AIPathfinding::BuyArmyAction *>(node.specialAction.get()) != nullptr;
	});
	ASSERT_NE(purchaseNode, projectedPath->nodes.end());
	EXPECT_EQ(purchaseNode->coord, town->visitablePos());
	const auto purchaseIndex = static_cast<int>(std::distance(projectedPath->nodes.begin(), purchaseNode));
	EXPECT_TRUE(std::ranges::any_of(projectedPath->nodes, [&](const auto & node)
	{
		return node.targetHero == hero && node.coord == town->visitablePos()
			&& node.parentIndex == purchaseIndex;
	}));

	ASSERT_NE(projectedPath->heroArmy->getCreature(SlotID(0)), nullptr);
	ASSERT_NE(projectedPath->heroArmy->getCreature(SlotID(1)), nullptr);
	EXPECT_EQ(projectedPath->heroArmy->getCreature(SlotID(0))->getId(), pikeman);
	EXPECT_EQ(projectedPath->heroArmy->getStackCount(SlotID(0)), pikemanCapacity->maximum - 1);
	EXPECT_EQ(projectedPath->heroArmy->getCreature(SlotID(1))->getId(), pikeman);
	EXPECT_EQ(projectedPath->heroArmy->getStackCount(SlotID(1)), pikemanCapacity->maximum);
	EXPECT_LE(projectedPath->heroArmy->getStackCount(SlotID(0)), pikemanCapacity->maximum);
	EXPECT_LE(projectedPath->heroArmy->getStackCount(SlotID(1)), pikemanCapacity->maximum);
	EXPECT_EQ(projectedPath->heroArmy->getStackCount(projectedPath->heroArmy->getSlotFor(archangel)),
		archangelOffer->count);
}

namespace
{
class Nullkiller2_RecruitmentLeadership : public Nullkiller2_Behaviors_GatherArmyBehavior
{
protected:
	CreatureID pikeman;
	CGHeroInstance * hero = nullptr;
	CGTownInstance * town = nullptr;
	int maximum = 0;

	void SetUp() override
	{
		Nullkiller2_Behaviors_GatherArmyBehavior::SetUp();
		pikeman = CreatureID(CreatureID::decode("core:pikeman"));
		startNewHorizonsMap(makeLeadershipTownPurchaseMap());
		hero = findHeroAt(EXCHANGE_RECEIVER_POS);
		town = findFirst<CGTownInstance>();
		ASSERT_NE(hero, nullptr);
		ASSERT_NE(town, nullptr);
		hero->clearSlots();
		town->creatures.clear();
		const auto capacity = hero->getLeadershipSlotCapacity(pikeman);
		ASSERT_TRUE(capacity);
		ASSERT_GT(capacity->maximum, 3);
		maximum = capacity->maximum;
	}

	void stockPikemen(int count, int rows = 1)
	{
		town->creatures.clear();
		for(int row = 0; row < rows; ++row)
			town->creatures.emplace_back(count, std::vector<CreatureID>{pikeman});
	}

	void fillPikemen(CCreatureSet & army)
	{
		army.clearSlots();
		for(int slot = 0; slot < GameConstants::ARMY_SIZE; ++slot)
			ASSERT_TRUE(army.setCreature(SlotID(slot), pikeman, maximum));
	}

	void expectOffers(const CCreatureSet & army, const TResources & resources,
		const std::vector<std::pair<CreatureID, int>> & expected, bool explicitCarrier = false)
	{
		std::vector<std::tuple<SlotID, CreatureID, TQuantity>> sourceBefore;
		for(const auto & [slot, stack] : army.Slots())
			sourceBefore.emplace_back(slot, stack->getCreatureID(), stack->getCount());
		const auto gateway = makeGateway(PLAYER);
		const auto stateBefore = gameState()->saveToMemory();
		const auto rulesBefore = hero->getCapabilityRules();
		const auto budgetBefore = resources;
		const auto offers = gateway->nullkiller->armyManager->getArmyAvailableToBuy(
			&army, town, resources, 0, explicitCarrier ? hero : nullptr);
		EXPECT_EQ(gameState()->saveToMemory(), stateBefore);
		EXPECT_EQ(hero->getCapabilityRules(), rulesBefore);
		EXPECT_EQ(resources, budgetBefore);
		std::vector<std::tuple<SlotID, CreatureID, TQuantity>> sourceAfter;
		for(const auto & [slot, stack] : army.Slots())
			sourceAfter.emplace_back(slot, stack->getCreatureID(), stack->getCount());
		EXPECT_EQ(sourceAfter, sourceBefore);
		ASSERT_EQ(offers.size(), expected.size());
		TResources totalCost;
		for(size_t index = 0; index < expected.size(); ++index)
		{
			EXPECT_EQ(offers[index].creID, expected[index].first);
			EXPECT_EQ(offers[index].count, expected[index].second);
			EXPECT_GT(offers[index].count, 0);
			totalCost += town->getRecruitmentCost(offers[index].creID) * offers[index].count;
		}
		EXPECT_TRUE(resources.canAfford(totalCost));
	}
};
}

TEST_F(Nullkiller2_RecruitmentLeadership, LaterMatchingSlotUsesAffordableRequestBeforeLowerPriorityRow)
{
	const CreatureID archer(CreatureID::decode("core:archer"));
	ASSERT_TRUE(hero->setCreature(SlotID(0), pikeman, maximum));
	ASSERT_TRUE(hero->setCreature(SlotID(1), pikeman, maximum - 1));
	const auto pikeCost = town->getRecruitmentCost(pikeman);
	const auto archerCost = town->getRecruitmentCost(archer);
	ASSERT_TRUE(archerCost.canAfford(pikeCost));
	ASSERT_FALSE(archerCost.canAfford(pikeCost * 2));
	ASSERT_FALSE((archerCost - pikeCost).canAfford(archerCost));
	town->creatures.emplace_back(3, std::vector<CreatureID>{archer});
	town->creatures.emplace_back(3, std::vector<CreatureID>{pikeman});
	expectOffers(*hero, archerCost, {{pikeman, 1}});
	auto insufficientBudget = pikeCost;
	ASSERT_GT(insufficientBudget[EGameResID::GOLD], 0);
	--insufficientBudget[EGameResID::GOLD];
	expectOffers(*hero, insufficientBudget, {});
}

TEST_F(Nullkiller2_RecruitmentLeadership, EmptySlotAcceptsWholeRequestInsteadOfPartialDuplicate)
{
	ASSERT_TRUE(hero->setCreature(SlotID(0), pikeman, maximum - 1));
	ASSERT_TRUE(hero->setCreature(SlotID(1), pikeman, maximum - 1));
	stockPikemen(3);
	const auto budget = town->getRecruitmentCost(pikeman) * 3;
	expectOffers(*hero, budget, {{pikeman, 3}});
	hero->setStackCount(SlotID(0), maximum);
	hero->setStackCount(SlotID(1), maximum);
	expectOffers(*hero, budget, {{pikeman, 3}});
}

TEST_F(Nullkiller2_RecruitmentLeadership, FullArmyUsesBestSingleSlotHeadroomAndRejectsNoFit)
{
	fillPikemen(*hero);
	hero->setStackCount(SlotID(1), maximum - 2);
	stockPikemen(3);
	const auto budget = town->getRecruitmentCost(pikeman) * 3;
	expectOffers(*hero, budget, {{pikeman, 2}});
	hero->setStackCount(SlotID(1), maximum);
	expectOffers(*hero, budget, {});
}

TEST_F(Nullkiller2_RecruitmentLeadership, RepeatedRowsConsumeProjectedSingleSlotHeadroom)
{
	fillPikemen(*hero);
	hero->setStackCount(SlotID(1), maximum - 2);
	hero->setStackCount(SlotID(2), maximum - 1);
	stockPikemen(3, 3);
	const auto budget = town->getRecruitmentCost(pikeman) * 9;
	expectOffers(*hero, budget, {{pikeman, 2}, {pikeman, 1}});
}

TEST_F(Nullkiller2_RecruitmentLeadership, SyntheticArmyUsesExplicitCarrierWithoutChangingLegacyFallback)
{
	CCreatureSet projected;
	fillPikemen(projected);
	projected.setStackCount(SlotID(1), maximum - 1);
	stockPikemen(3);
	const auto budget = town->getRecruitmentCost(pikeman) * 3;
	expectOffers(projected, budget, {{pikeman, 1}}, true);
	// No hero context means no captured Leadership policy, as before.
	expectOffers(projected, budget, {{pikeman, 3}});
}

TEST_F(Nullkiller2_RecruitmentLeadership, ForeignReplacementDoesNotLeaveRemovedSpeciesInProjectedSlot)
{
	const CreatureID imp(CreatureID::decode("core:imp"));
	const CreatureID archer(CreatureID::decode("core:archer"));
	fillPikemen(*hero);
	ASSERT_EQ(hero->stacksCount(), GameConstants::ARMY_SIZE);
	ASSERT_NE(imp.toCreature()->getFactionID(), town->getFactionID());
	ASSERT_EQ(pikeman.toCreature()->getFactionID(), town->getFactionID());
	const auto impCapacity = hero->getLeadershipSlotCapacity(imp);
	const auto archerCapacity = hero->getLeadershipSlotCapacity(archer);
	ASSERT_TRUE(impCapacity);
	ASSERT_TRUE(archerCapacity);
	ASSERT_GE(impCapacity->maximum, 3);
	ASSERT_GE(archerCapacity->maximum, 3);
	hero->setStackType(SlotID(0), imp);
	hero->setStackCount(SlotID(0), 3);
	const auto impCost = town->getRecruitmentCost(imp);
	const auto archerCost = town->getRecruitmentCost(archer);
	auto replacedValue = impCost * 3;
	ASSERT_EQ(replacedValue / archerCost, 1);
	ASSERT_GT((archerCost * 3).marketValue(), replacedValue.marketValue());
	const auto budget = archerCost * 3;
	ASSERT_TRUE((budget - archerCost * 2).canAfford(impCost * 2));
	town->creatures.emplace_back(3, std::vector<CreatureID>{imp});
	town->creatures.emplace_back(3, std::vector<CreatureID>{archer});
	// Existing valuation subtracts one Archer for the discarded Imp stack.
	// Its projected slot is then Archer2, not an Imp slot for the later row.
	expectOffers(*hero, budget, {{archer, 2}});
}

namespace
{
class Nullkiller2_UpgradeLeadership : public Nullkiller2_Behaviors_GatherArmyBehavior,
	public ::testing::WithParamInterface<bool>
{
protected:
	void mapLoaded(CMap * loaded) override
	{
		Nullkiller2_Behaviors_GatherArmyBehavior::mapLoaded(loaded);
		if(!GetParam())
			return;
		JsonNode rules(JsonPath::builtin("config/newHorizonsCapabilities"));
		rules["leadership"]["upgradeMultiplierPercent"].Integer() = 120;
		rules["leadership"]["upgradeRounding"].Integer() = 10;
		// Capture the historical policy, not a live mutation or current-data rebalance.
		rules.setOverrideFlag(true);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_CAPABILITIES, rules);
	}
};
}

TEST_P(Nullkiller2_UpgradeLeadership, UpgradeForecastRespectsCarrierLeadershipCapacity)
{
	const CreatureID pikeman(CreatureID::decode("core:pikeman"));
	const CreatureID halberdier(CreatureID::decode("core:halberdier"));
	startNewHorizonsMap(makeLeadershipTownPurchaseMap());

	auto * hero = findHeroAt(EXCHANGE_RECEIVER_POS);
	auto * town = findFirst<CGTownInstance>();
	ASSERT_NE(hero, nullptr);
	ASSERT_NE(town, nullptr);
	hero->clearSlots();
	const auto pikemanCapacity = hero->getLeadershipSlotCapacity(pikeman);
	const auto halberdierCapacity = hero->getLeadershipSlotCapacity(halberdier);
	ASSERT_TRUE(pikemanCapacity);
	ASSERT_TRUE(halberdierCapacity);
	ASSERT_EQ(pikemanCapacity->requirement, 60);
	ASSERT_EQ(halberdierCapacity->requirement, GetParam() ? 70 : 60);
	ASSERT_GT(halberdierCapacity->maximum, 0);
	if(GetParam())
	{
		ASSERT_LT(halberdierCapacity->maximum, pikemanCapacity->maximum);
	}
	else
	{
		ASSERT_EQ(halberdierCapacity->maximum, pikemanCapacity->maximum);
	}
	const auto & captured = hero->getCapabilityRules()["leadership"];
	ASSERT_EQ(captured["upgradeMultiplierPercent"].Integer(), GetParam() ? 120 : 100);
	ASSERT_EQ(captured["upgradeRounding"].Integer(), GetParam() ? 10 : 1);

	town->creatures.clear();
	town->creatures.emplace_back(1, std::vector<CreatureID>{halberdier});
	TResources ampleResources;
	for(auto & resource : ampleResources)
		resource = 1000000;
	const auto perCreatureCost = halberdier.toCreature()->getFullRecruitCost()
		- pikeman.toCreature()->getFullRecruitCost();
	const auto gateway = makeGateway(PLAYER);
	const auto checkForecast = [&](const CCreatureSet * army, bool explicitCarrier, int count, bool accepted)
	{
		SCOPED_TRACE(::testing::Message() << "historical=" << GetParam()
			<< " explicitCarrier=" << explicitCarrier << " count=" << count);
		const auto before = gameState()->saveToMemory();
		const auto capabilitiesBefore = hero->getCapabilityRules();
		const auto budgetBefore = ampleResources;
		const auto upgrade = gateway->nullkiller->armyManager->calculateCreaturesUpgrade(
			army, town, ampleResources, explicitCarrier ? hero : nullptr);
		EXPECT_EQ(gameState()->saveToMemory(), before);
		EXPECT_EQ(hero->getCapabilityRules(), capabilitiesBefore);
		EXPECT_EQ(ampleResources, budgetBefore);
		ASSERT_EQ(army->stacksCount(), 1);
		EXPECT_EQ(army->getCreature(SlotID(0))->getId(), pikeman);
		EXPECT_EQ(army->getStackCount(SlotID(0)), count);
		if(!accepted)
		{
			EXPECT_EQ(upgrade.upgradeValue, 0);
			EXPECT_TRUE(upgrade.resultingArmy.empty());
			EXPECT_EQ(upgrade.upgradeCost, TResources());
			return;
		}
		EXPECT_GT(upgrade.upgradeValue, 0);
		EXPECT_EQ(upgrade.upgradeCost, perCreatureCost * count);
		ASSERT_EQ(upgrade.resultingArmy.size(), 1);
		EXPECT_EQ(upgrade.resultingArmy.front().creature->getId(), halberdier);
		EXPECT_EQ(upgrade.resultingArmy.front().count, count);
	};

	const int overUpgradeCapacity = halberdierCapacity->maximum + 1;
	if(GetParam())
	{
		// Historical capture: legal base stack, but its upgrade would exceed capacity.
		ASSERT_LE(overUpgradeCapacity, pikemanCapacity->maximum);
	}
	else
	{
		// Current parity: an already oversized source cannot evade target admission.
		ASSERT_GT(overUpgradeCapacity, pikemanCapacity->maximum);
	}
	CCreatureSet projectedArmy;
	ASSERT_TRUE(projectedArmy.setCreature(SlotID(0), pikeman, overUpgradeCapacity));
	ASSERT_NO_FATAL_FAILURE(checkForecast(&projectedArmy, true, overUpgradeCapacity, false));
	ASSERT_TRUE(projectedArmy.setCreature(SlotID(0), pikeman, halberdierCapacity->maximum));
	ASSERT_NO_FATAL_FAILURE(checkForecast(&projectedArmy, true, halberdierCapacity->maximum, true));

	// Real-hero callers infer the same carrier when the optional argument is omitted.
	ASSERT_TRUE(hero->setCreature(SlotID(0), pikeman, overUpgradeCapacity));
	ASSERT_NO_FATAL_FAILURE(checkForecast(hero, false, overUpgradeCapacity, false));
	ASSERT_TRUE(hero->setCreature(SlotID(0), pikeman, halberdierCapacity->maximum));
	ASSERT_NO_FATAL_FAILURE(checkForecast(hero, false, halberdierCapacity->maximum, true));
}

INSTANTIATE_TEST_SUITE_P(CurrentAndHistorical, Nullkiller2_UpgradeLeadership, ::testing::Bool());
}
