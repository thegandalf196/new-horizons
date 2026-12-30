/*
 * ArmyFormationLeadershipTest.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of the GNU General Public License can be found in license.txt
 */
#include "StdInc.h"

#include "AI/Nullkiller2/Analyzers/ArmyManager.h"
#include "AI/Nullkiller2/Engine/Nullkiller.h"
#include "AI/Nullkiller2/Helpers/ArmyFormation.h"
#include "nullkiller2/NullkillerTest.h"
#include "hero/HistoricalCapabilityRules.h"

#include "lib/mapObjects/CGHeroInstance.h"
#include "lib/entities/hero/NewHorizonsLeadership.h"
#include "lib/networkPacks/PacksForClient.h"

#include <chrono>
#include <limits>
#include <sstream>

namespace armyFormationLeadershipTest
{

namespace
{
const PlayerColor PLAYER(0);
const int3 HERO_POS(5, 5, 0);
const int3 SOURCE_HERO_POS(8, 5, 0);

class NewHorizonsArmyFormationLeadershipTest : public NullkillerTest
{
protected:
	void mapLoaded(CMap * loaded) override
	{
		TinyMapGameTest::mapLoaded(loaded);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_CAPABILITIES,
			currentRules ? JsonNode(JsonPath::builtin("config/newHorizonsCapabilities")) : historicalCapabilityRulesV4());
	}
	// Remaining V4 cases characterize captured numerical/query projections.
	// CurrentV7 admission cases never infer permissions from historical ratings.
	bool currentRules = false;

	void startGame(std::vector<std::pair<CreatureID, uint16_t>> heroArmy)
	{
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder
			.size(36, false)
			.playerActive(PLAYER)
			.hero(HERO_POS, HeroTypeID(0), PLAYER)
			.heroGarrison(std::move(heroArmy));
		startWithMap(std::move(builder));
	}

	void startExchangeGame(
		std::vector<std::pair<CreatureID, uint16_t>> receiverArmy,
		std::vector<std::pair<CreatureID, uint16_t>> sourceArmy,
		uint32_t receiverExperience = 0)
	{
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder
			.size(36, false)
			.playerActive(PLAYER)
			.hero(HERO_POS, HeroTypeID(0), PLAYER)
			.heroGarrison(std::move(receiverArmy));
		if(receiverExperience)
			builder.heroExperience(receiverExperience);
		builder
			.hero(SOURCE_HERO_POS, HeroTypeID(1), PLAYER)
			.heroGarrison(std::move(sourceArmy));
		startWithMap(std::move(builder));
	}
};

int projectedCountAt(const std::vector<NK2AI::armyFormation::ProjectedArmyStack> & army, SlotID slot)
{
	const auto found = std::ranges::find_if(army, [slot](const auto & stack) { return stack.slot == slot; });
	return found == army.end() ? 0 : found->count;
}
}

TEST_F(NewHorizonsArmyFormationLeadershipTest, MergePreflightRejectsAnOversizedIncomingStack)
{
	const CreatureID pikeman(CreatureID::decode("core:pikeman"));
	startGame({{pikeman, 1}});

	auto * destination = findHeroAt(HERO_POS);
	ASSERT_NE(destination, nullptr);
	const auto capacity = destination->getLeadershipSlotCapacity(pikeman);
	ASSERT_TRUE(capacity);
	ASSERT_EQ(capacity->maximum, 17);
	ASSERT_TRUE(destination->setCreature(SlotID(0), pikeman, capacity->maximum));

	CGHeroInstance source(nullptr);
	ASSERT_TRUE(source.setCreature(SlotID(0), pikeman, 1));

	EXPECT_FALSE(NK2AI::armyFormation::canMergeOrSwapStacks(
		&source, destination, SlotID(0), SlotID(0)));
	EXPECT_TRUE(NK2AI::armyFormation::canReceiveStack(destination, pikeman, capacity->maximum));
	EXPECT_FALSE(NK2AI::armyFormation::canReceiveStack(destination, pikeman, capacity->maximum + 1));
}

TEST_F(NewHorizonsArmyFormationLeadershipTest, CurrentV7WholeArmyMergeAcceptsOversizedCountsButRejectsTechnicalOverflow)
{
	currentRules = true;
	const CreatureID pikeman(CreatureID::decode("core:pikeman"));
	startGame({{pikeman, 1}});
	auto * destination = findHeroAt(HERO_POS);
	ASSERT_NE(destination, nullptr);
	EXPECT_FALSE(destination->getLeadershipSlotCapacity(pikeman));
	destination->setStackCount(SlotID(0), 1000000);
	CGHeroInstance source(nullptr);
	ASSERT_TRUE(source.setCreature(SlotID(0), pikeman, 1000000));
	EXPECT_TRUE(NK2AI::armyFormation::canMergeArmies(&source, destination));
	EXPECT_EQ(destination->getStackCount(SlotID(0)), 1000000);
	EXPECT_EQ(source.getStackCount(SlotID(0)), 1000000);
	destination->setStackCount(SlotID(0), std::numeric_limits<TQuantity>::max());
	EXPECT_FALSE(NK2AI::armyFormation::canMergeArmies(&source, destination));
	EXPECT_EQ(destination->getStackCount(SlotID(0)), std::numeric_limits<TQuantity>::max());
	source.clearSlots();
	EXPECT_TRUE(NK2AI::armyFormation::canMergeArmies(&source, destination));
}

TEST_F(NewHorizonsArmyFormationLeadershipTest, CurrentV7GarrisonSwapPreflightUsesActualOversizedTownArmyWithoutMutation)
{
	currentRules = true;
	const CreatureID gog(CreatureID::decode("core:gog"));
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder
		.size(36, false)
		.playerActive(PLAYER)
		.town({9, 5, 0}, FactionID::INFERNO, PLAYER)
		.townGarrison({{gog, 1}})
		.hero({5, 5, 0}, HeroTypeID(0), PLAYER)
		.heroGarrison({});
	startWithMap(std::move(builder));

	auto * town = findFirst<CGTownInstance>();
	auto * visitingHero = findHeroByOwner(PLAYER);
	ASSERT_NE(town, nullptr);
	ASSERT_NE(visitingHero, nullptr);
	// An empty TinyH3M hero garrison selects the standard starting army. Set
	// this empty-garrison precondition explicitly after ordinary initialization.
	visitingHero->clearSlots();
	ASSERT_EQ(visitingHero->stacksCount(), 0);

	// Reproduce the state used by GarrisonHeroSwap: the visiting hero is
	// empty, while the town holds a stack far beyond its soft threshold.
	ChangeObjPos moveHero;
	moveHero.objid = visitingHero->id;
	moveHero.nPos = town->visitablePos();
	moveHero.initiator = PLAYER;
	gameState()->apply(moveHero);
	SetHeroesInTown setHeroes;
	setHeroes.tid = town->id;
	setHeroes.visiting = visitingHero->id;
	setHeroes.garrison = ObjectInstanceID::NONE;
	gameState()->apply(setHeroes);

	EXPECT_FALSE(visitingHero->getLeadershipSlotCapacity(gog));
	town->setStackCount(SlotID(0), 1000000);
	const auto before = gameState()->saveToMemory();
	EXPECT_TRUE(NK2AI::armyFormation::canSwapGarrisonHero(town));
	EXPECT_TRUE(NK2AI::armyFormation::canMergeArmies(town, visitingHero));
	EXPECT_EQ(town->getStackCount(SlotID(0)), 1000000);
	EXPECT_EQ(visitingHero->stacksCount(), 0);
	EXPECT_EQ(gameState()->saveToMemory(), before);
}

TEST_F(NewHorizonsArmyFormationLeadershipTest, CurrentV7WizardGarrisonAcceptsMageSurplusButNeedsRoomForDistinctLines)
{
	currentRules = true;
	const CreatureID mage(CreatureID::decode("core:mage"));
	const CreatureID gremlin(CreatureID::decode("core:gremlin"));
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder
		.size(36, false)
		.playerActive(PLAYER)
		.town({9, 5, 0}, FactionID::TOWER, PLAYER)
		.townGarrison({{mage, 1}})
		.hero(HERO_POS, HeroTypeID(HeroTypeID::decode("core:solmyr")), PLAYER)
		.heroExperience(0)
		.heroGarrison({{mage, 2}});
	startWithMap(std::move(builder));

	auto * town = findFirst<CGTownInstance>();
	auto * hero = findHeroByOwner(PLAYER);
	ASSERT_NE(town, nullptr);
	ASSERT_NE(hero, nullptr);
	ChangeObjPos moveHero;
	moveHero.objid = hero->id;
	moveHero.nPos = town->visitablePos();
	moveHero.initiator = PLAYER;
	gameState()->apply(moveHero);
	SetHeroesInTown setHeroes;
	setHeroes.tid = town->id;
	setHeroes.visiting = hero->id;
	setHeroes.garrison = ObjectInstanceID::NONE;
	gameState()->apply(setHeroes);

	EXPECT_FALSE(hero->getLeadershipSlotCapacity(mage));
	town->setStackCount(SlotID(0), 1000000);
	EXPECT_TRUE(newHorizonsHeroes::canMergeArmies(town, hero));
	EXPECT_TRUE(NK2AI::armyFormation::canSwapGarrisonHero(town));
	EXPECT_EQ(town->getVisitingHero(), hero);
	EXPECT_EQ(town->getGarrisonHero(), nullptr);
	EXPECT_EQ(hero->getStackCount(SlotID(0)), 2);
	EXPECT_EQ(town->getStackCount(SlotID(0)), 1000000);
	hero->clearSlots();
	int slot = 0;
	for(const auto * key : {"core:mage", "core:genie", "core:naga", "core:giant", "core:stoneGargoyle", "core:ironGolem", "core:angel"})
		ASSERT_TRUE(hero->setCreature(SlotID(slot++), CreatureID(CreatureID::decode(key)), 100000));
	town->clearSlots();
	ASSERT_TRUE(town->setCreature(SlotID(0), gremlin, 1));
	const auto before = gameState()->saveToMemory();
	EXPECT_FALSE(newHorizonsHeroes::canMergeArmies(town, hero));
	EXPECT_FALSE(NK2AI::armyFormation::canSwapGarrisonHero(town));
	EXPECT_EQ(gameState()->saveToMemory(), before);
}

TEST_F(NewHorizonsArmyFormationLeadershipTest, CurrentV7SplitPreflightUsesSourceCountsInvalidSlotsAndLastStackRules)
{
	currentRules = true;
	const CreatureID pikeman(CreatureID::decode("core:pikeman"));
	startGame({{pikeman, 1}});
	auto * destination = findHeroAt(HERO_POS);
	ASSERT_NE(destination, nullptr);
	destination->setStackCount(SlotID(0), 100000);
	CGHeroInstance source(nullptr);
	ASSERT_TRUE(source.setCreature(SlotID(0), pikeman, 500000));
	ASSERT_TRUE(source.setCreature(SlotID(1), CreatureID(CreatureID::decode("core:archer")), 1));
	EXPECT_EQ(NK2AI::armyFormation::maxLegalTransferCount(&source, destination, SlotID(0), SlotID(0)), 500000);
	EXPECT_TRUE(NK2AI::armyFormation::canSplitStack(&source, destination, SlotID(0), SlotID(0), 600000));
	EXPECT_FALSE(NK2AI::armyFormation::canSplitStack(&source, destination, SlotID(0), SlotID(0), 600001));
	EXPECT_FALSE(NK2AI::armyFormation::canSplitStack(&source, destination, SlotID(0), SlotID(7), 1));
	EXPECT_FALSE(NK2AI::armyFormation::canSplitStack(&source, destination, SlotID(0), SlotID(0), -1));
	EXPECT_EQ(source.getStackCount(SlotID(0)), 500000);
	EXPECT_EQ(destination->getStackCount(SlotID(0)), 100000);
}

TEST_F(NewHorizonsArmyFormationLeadershipTest, LegacyHeroesRemainUnrestrictedByThePreflight)
{
	const CreatureID pikeman(CreatureID::decode("core:pikeman"));
	const CreatureID archer(CreatureID::decode("core:archer"));
	CGHeroInstance destination(nullptr);
	CGHeroInstance source(nullptr);
	ASSERT_TRUE(destination.setCreature(SlotID(0), pikeman, 100));
	ASSERT_TRUE(source.setCreature(SlotID(0), pikeman, 100));
	ASSERT_TRUE(source.setCreature(SlotID(1), archer, 1));

	EXPECT_TRUE(NK2AI::armyFormation::canMergeOrSwapStacks(
		&source, &destination, SlotID(0), SlotID(0)));
	EXPECT_TRUE(newHorizonsHeroes::canMergeArmies(&source, &destination));
}

TEST_F(NewHorizonsArmyFormationLeadershipTest, ReinforcementValuationReturnsZeroWhenEverySameTypeSlotIsAtCapacity)
{
	const CreatureID pikeman(CreatureID::decode("core:pikeman"));
	startExchangeGame({}, {{pikeman, 4}});

	auto * receiver = findHeroAt(HERO_POS);
	auto * source = findHeroAt(SOURCE_HERO_POS);
	ASSERT_NE(receiver, nullptr);
	ASSERT_NE(source, nullptr);
	receiver->clearSlots();
	const auto sourceCapacity = source->getLeadershipSlotCapacity(pikeman);
	ASSERT_TRUE(sourceCapacity);
	ASSERT_GE(sourceCapacity->maximum, 4);

	for(size_t i = 0; i < GameConstants::ARMY_SIZE; ++i)
	{
		const auto capacity = receiver->getLeadershipSlotCapacity(pikeman);
		ASSERT_TRUE(capacity);
		ASSERT_GT(capacity->maximum, 0);
		ASSERT_TRUE(receiver->setCreature(SlotID(i), pikeman, capacity->maximum));
	}
	ASSERT_EQ(receiver->stacksCount(), GameConstants::ARMY_SIZE);

	const auto gateway = makeGateway(PLAYER);
	EXPECT_EQ(gateway->nullkiller->armyManager->howManyReinforcementsCanGet(receiver, source), 0);
}

TEST_F(NewHorizonsArmyFormationLeadershipTest, ReinforcementValuationPreservesPerSlotLimitsAcrossDuplicateStacks)
{
	const CreatureID pikeman(CreatureID::decode("core:pikeman"));
	startExchangeGame({}, {{pikeman, 4}});

	auto * receiver = findHeroAt(HERO_POS);
	auto * source = findHeroAt(SOURCE_HERO_POS);
	ASSERT_NE(receiver, nullptr);
	ASSERT_NE(source, nullptr);
	receiver->clearSlots();
	const auto pikemanCapacity = receiver->getLeadershipSlotCapacity(pikeman);
	ASSERT_TRUE(pikemanCapacity);
	ASSERT_GT(pikemanCapacity->maximum, 1);
	const auto sourceCapacity = source->getLeadershipSlotCapacity(pikeman);
	ASSERT_TRUE(sourceCapacity);
	ASSERT_GE(sourceCapacity->maximum, 4);

	ASSERT_TRUE(receiver->setCreature(SlotID(0), pikeman, pikemanCapacity->maximum - 1));
	for(size_t i = 1; i < GameConstants::ARMY_SIZE; ++i)
	{
		const auto capacity = receiver->getLeadershipSlotCapacity(pikeman);
		ASSERT_TRUE(capacity);
		ASSERT_GT(capacity->maximum, 0);
		ASSERT_TRUE(receiver->setCreature(SlotID(i), pikeman, capacity->maximum));
	}
	ASSERT_EQ(receiver->stacksCount(), GameConstants::ARMY_SIZE);

	const auto gateway = makeGateway(PLAYER);
	EXPECT_EQ(
		gateway->nullkiller->armyManager->howManyReinforcementsCanGet(receiver, source),
		pikeman.toCreature()->getAIValue());
}

TEST_F(NewHorizonsArmyFormationLeadershipTest, RepeatedExchangeValuationIsStableAndReadOnly)
{
	const CreatureID pikeman(CreatureID::decode("core:pikeman"));
	startExchangeGame({}, {});
	auto * receiver = findHeroAt(HERO_POS);
	auto * source = findHeroAt(SOURCE_HERO_POS);
	ASSERT_NE(receiver, nullptr);
	ASSERT_NE(source, nullptr);
	receiver->clearSlots();
	source->clearSlots();
	const auto capacity = receiver->getLeadershipSlotCapacity(pikeman);
	const auto sourceCapacity = source->getLeadershipSlotCapacity(pikeman);
	ASSERT_TRUE(capacity);
	ASSERT_TRUE(sourceCapacity);
	ASSERT_GT(capacity->maximum, 1);
	ASSERT_GE(sourceCapacity->maximum, 4);
	for(int slot = 0; slot < GameConstants::ARMY_SIZE; ++slot)
	{
		ASSERT_TRUE(receiver->setCreature(SlotID(slot), pikeman, capacity->maximum - (slot == 0 ? 1 : 0)));
		ASSERT_TRUE(source->setCreature(SlotID(slot), pikeman, 4));
	}
	const auto gateway = makeGateway(PLAYER);
	const auto stateBefore = gameState()->saveToMemory();
	std::string expectedPlan;
	std::ostringstream sampleTimes;
	constexpr int sampleCount = 3;
	for(int sample = 0; sample < sampleCount; ++sample)
	{
		NK2AI::armyFormation::ArmyExchangeProjection plan;
		const auto started = std::chrono::steady_clock::now();
		const auto army = gateway->nullkiller->armyManager->getBestArmy(
			receiver, receiver, source, TerrainId::NONE, source, &plan);
		const auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(
			std::chrono::steady_clock::now() - started).count();
		if(sample)
			sampleTimes << ',';
		sampleTimes << elapsed;
		ASSERT_EQ(army.size(), GameConstants::ARMY_SIZE);
		ASSERT_EQ(plan.transfers.size(), 1);
		EXPECT_EQ(plan.transfers.front().transferCount, 1);
		std::ostringstream signature;
		for(const auto & stack : army)
		{
			EXPECT_EQ(stack.count, capacity->maximum);
			signature << stack.creature->getId().getNum() << ':' << stack.count << ';';
		}
		for(const auto * slots : {&plan.receiverSlots, &plan.sourceSlots})
		{
			signature << '|';
			for(const auto & stack : *slots)
				signature << stack.slot.getNum() << ':' << stack.creature.getNum() << ':' << stack.count << ';';
		}
		const auto & transfer = plan.transfers.front();
		signature << static_cast<int>(transfer.sourceSide) << ':' << transfer.sourceSlot.getNum()
			<< ':' << transfer.destinationSlot.getNum() << ':' << transfer.transferCount;
		if(sample == 0)
			expectedPlan = signature.str();
		else
			EXPECT_EQ(signature.str(), expectedPlan);
		EXPECT_EQ(gameState()->saveToMemory(), stateBefore);
	}
	RecordProperty("exchangeValuationSampleCount", sampleCount);
	RecordProperty("exchangeValuationSampleMicros", sampleTimes.str());
}

TEST_F(NewHorizonsArmyFormationLeadershipTest, EmptyNewHorizonsHeroReceivesOnlyLeadershipLegalStacksFromNonHeroDonor)
{
	const CreatureID pikeman(CreatureID::decode("core:pikeman"));
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder
		.size(36, false)
		.playerActive(PLAYER)
		.hero(HERO_POS, HeroTypeID(0), PLAYER)
		.town({9, 5, 0}, FactionID::CASTLE, PLAYER)
		.townGarrison({{pikeman, 1}});
	startWithMap(std::move(builder));

	auto * receiver = findHeroAt(HERO_POS);
	auto * donor = findFirst<CGTownInstance>();
	ASSERT_NE(receiver, nullptr);
	ASSERT_NE(donor, nullptr);
	receiver->clearSlots();
	ASSERT_EQ(receiver->stacksCount(), 0);
	const auto capacity = receiver->getLeadershipSlotCapacity(pikeman);
	ASSERT_TRUE(capacity);
	ASSERT_GT(capacity->maximum, 0);
	const int availableCount = capacity->maximum * GameConstants::ARMY_SIZE + 5;
	donor->setStackCount(SlotID(0), availableCount);

	const auto gateway = makeGateway(PLAYER);
	const auto army = gateway->nullkiller->armyManager->getBestArmy(
		receiver, receiver, donor, TerrainId::NONE);

	ASSERT_EQ(army.size(), GameConstants::ARMY_SIZE);
	int projectedCount = 0;
	for(const auto & stack : army)
	{
		EXPECT_EQ(stack.creature->getId(), pikeman);
		EXPECT_LE(stack.count, capacity->maximum);
		projectedCount += stack.count;
	}
	EXPECT_EQ(projectedCount, capacity->maximum * GameConstants::ARMY_SIZE);
	EXPECT_EQ(
		gateway->nullkiller->armyManager->howManyReinforcementsCanGet(receiver, donor),
		static_cast<uint64_t>(projectedCount) * pikeman.toCreature()->getAIValue());
}

TEST_F(NewHorizonsArmyFormationLeadershipTest, ExchangeProjectionKeepsDuplicateCreatureSlotLimitsIndependent)
{
	const CreatureID pikeman(CreatureID::decode("core:pikeman"));
	startExchangeGame({}, {{pikeman, 4}});

	auto * receiver = findHeroAt(HERO_POS);
	auto * source = findHeroAt(SOURCE_HERO_POS);
	ASSERT_NE(receiver, nullptr);
	ASSERT_NE(source, nullptr);
	receiver->clearSlots();
	source->clearSlots();
	ASSERT_TRUE(source->setCreature(SlotID(0), pikeman, 4));
	const auto capacity = receiver->getLeadershipSlotCapacity(pikeman);
	ASSERT_TRUE(capacity);
	ASSERT_GT(capacity->maximum, 1);
	ASSERT_TRUE(receiver->setCreature(SlotID(0), pikeman, capacity->maximum));
	ASSERT_TRUE(receiver->setCreature(SlotID(1), pikeman, capacity->maximum - 1));

	const std::vector<NK2AI::armyFormation::DesiredArmyStack> desired = {
		{pikeman, capacity->maximum},
		{pikeman, capacity->maximum}
	};
	const auto projection = NK2AI::armyFormation::projectArmyExchange(
		receiver, source, receiver, source, desired);

	ASSERT_EQ(projection.transfers.size(), 1);
	EXPECT_EQ(projection.transfers.front().sourceSide, NK2AI::armyFormation::ArmyExchangeSide::SOURCE);
	EXPECT_EQ(projection.transfers.front().destinationSlot, SlotID(1));
	EXPECT_EQ(projection.transfers.front().transferCount, 1);
	EXPECT_EQ(projectedCountAt(projection.receiverSlots, SlotID(0)), capacity->maximum);
	EXPECT_EQ(projectedCountAt(projection.receiverSlots, SlotID(1)), capacity->maximum);
	EXPECT_EQ(projectedCountAt(projection.sourceSlots, SlotID(0)), 3);
}

TEST_F(NewHorizonsArmyFormationLeadershipTest, ExchangeProjectionRetainsTheDonorsLastStack)
{
	const CreatureID pikeman(CreatureID::decode("core:pikeman"));
	startExchangeGame({{pikeman, 1}}, {{pikeman, 2}});

	auto * receiver = findHeroAt(HERO_POS);
	auto * source = findHeroAt(SOURCE_HERO_POS);
	ASSERT_NE(receiver, nullptr);
	ASSERT_NE(source, nullptr);
	receiver->clearSlots();
	source->clearSlots();
	ASSERT_TRUE(receiver->setCreature(SlotID(0), pikeman, 1));
	ASSERT_TRUE(source->setCreature(SlotID(0), pikeman, 2));
	const std::vector<NK2AI::armyFormation::DesiredArmyStack> desired = {{pikeman, 3}};
	const auto projection = NK2AI::armyFormation::projectArmyExchange(
		receiver, source, receiver, source, desired);

	ASSERT_EQ(projection.transfers.size(), 1);
	EXPECT_EQ(projection.transfers.front().transferCount, 1);
	EXPECT_EQ(projectedCountAt(projection.receiverSlots, SlotID(0)), 2);
	EXPECT_EQ(projectedCountAt(projection.sourceSlots, SlotID(0)), 1);
}

TEST_F(NewHorizonsArmyFormationLeadershipTest, ReprojectingDuplicateResidualSlotsCanLoseTheValuedSwap)
{
	const CreatureID angel(CreatureID::decode("core:angel"));
	const CreatureID phoenix(CreatureID::decode("core:phoenix"));
	const std::array<CreatureID, 5> fillers = {
		CreatureID(CreatureID::decode("core:cavalier")),
		CreatureID(CreatureID::decode("core:blackKnight")),
		CreatureID(CreatureID::decode("core:wyvern")),
		CreatureID(CreatureID::decode("core:efreet")),
		CreatureID(CreatureID::decode("core:cyclop"))
	};
	const CreatureID largerFiller(CreatureID::decode("core:magicElemental"));

	// Coronius has 650 Leadership and Orrin has 1025. Both can command one
	// Angel/Phoenix, but Orrin can receive two of each filler while Coronius can
	// receive only one. The donor's full seven slots therefore cannot accept the
	// second Angel after the first Angel is swapped out for the Phoenix.
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder
		.size(36, false)
		.playerActive(PLAYER)
		.hero(HERO_POS, HeroTypeID(HeroTypeID::decode("core:coronius")), PLAYER)
		.hero(SOURCE_HERO_POS, HeroTypeID(HeroTypeID::decode("core:orrin")), PLAYER);
	startWithMap(std::move(builder));

	auto * receiver = findHeroAt(HERO_POS);
	auto * source = findHeroAt(SOURCE_HERO_POS);
	ASSERT_NE(receiver, nullptr);
	ASSERT_NE(source, nullptr);
	receiver->clearSlots();
	source->clearSlots();

	const auto receiverAngelCapacity = receiver->getLeadershipSlotCapacity(angel);
	const auto sourceAngelCapacity = source->getLeadershipSlotCapacity(angel);
	const auto receiverPhoenixCapacity = receiver->getLeadershipSlotCapacity(phoenix);
	const auto sourcePhoenixCapacity = source->getLeadershipSlotCapacity(phoenix);
	ASSERT_TRUE(receiverAngelCapacity);
	ASSERT_TRUE(sourceAngelCapacity);
	ASSERT_TRUE(receiverPhoenixCapacity);
	ASSERT_TRUE(sourcePhoenixCapacity);
	ASSERT_EQ(receiverAngelCapacity->maximum, 1);
	ASSERT_EQ(sourceAngelCapacity->maximum, 1);
	ASSERT_EQ(receiverPhoenixCapacity->maximum, 1);
	ASSERT_EQ(sourcePhoenixCapacity->maximum, 1);

	ASSERT_TRUE(receiver->setCreature(SlotID(0), angel, 1));
	ASSERT_TRUE(receiver->setCreature(SlotID(1), angel, 1));
	ASSERT_TRUE(source->setCreature(SlotID(0), phoenix, 1));
	std::vector<NK2AI::armyFormation::DesiredArmyStack> desired = {{phoenix, 1}};
	for(size_t i = 0; i < fillers.size(); ++i)
	{
		const auto receiverCapacity = receiver->getLeadershipSlotCapacity(fillers[i]);
		const auto sourceCapacity = source->getLeadershipSlotCapacity(fillers[i]);
		ASSERT_TRUE(receiverCapacity);
		ASSERT_TRUE(sourceCapacity);
		ASSERT_EQ(receiverCapacity->maximum, 1);
		ASSERT_EQ(sourceCapacity->maximum, 2);
		ASSERT_TRUE(receiver->setCreature(SlotID(static_cast<int>(i + 2)), fillers[i], 1));
		ASSERT_TRUE(source->setCreature(SlotID(static_cast<int>(i + 1)), fillers[i], 2));
		desired.push_back({fillers[i], 1});
	}
	const auto receiverLargerFillerCapacity = receiver->getLeadershipSlotCapacity(largerFiller);
	const auto sourceLargerFillerCapacity = source->getLeadershipSlotCapacity(largerFiller);
	ASSERT_TRUE(receiverLargerFillerCapacity);
	ASSERT_TRUE(sourceLargerFillerCapacity);
	ASSERT_EQ(receiverLargerFillerCapacity->maximum, 2);
	ASSERT_EQ(sourceLargerFillerCapacity->maximum, 3);
	ASSERT_TRUE(source->setCreature(SlotID(6), largerFiller, 3));
	ASSERT_EQ(receiver->stacksCount(), GameConstants::ARMY_SIZE);
	ASSERT_EQ(source->stacksCount(), GameConstants::ARMY_SIZE);

	const auto projection = NK2AI::armyFormation::projectArmyExchange(
		receiver, source, receiver, source, desired);
	ASSERT_EQ(projection.transfers.size(), 1);
	EXPECT_TRUE(projection.transfers.front().swapsStacks);
	EXPECT_EQ(projection.transfers.front().sourceSide, NK2AI::armyFormation::ArmyExchangeSide::SOURCE);
	EXPECT_EQ(projection.transfers.front().expectedSourceCreature, phoenix);
	EXPECT_EQ(projection.transfers.front().expectedDestinationCreature, angel);
	EXPECT_EQ(projection.transfers.front().destinationSlot, SlotID(0));
	EXPECT_EQ(projection.receiverSlots.front().creature, phoenix);
	EXPECT_EQ(projectedCountAt(projection.receiverSlots, SlotID(1)), 1);
	EXPECT_EQ(projection.receiverSlots[1].creature, angel);
	EXPECT_EQ(projection.sourceSlots.front().creature, angel);
	EXPECT_GT(phoenix.toCreature()->getAIValue(), angel.toCreature()->getAIValue());

	// ArmyManager returns physical receiver slots from this first projection.
	// Reinterpreting those slots as a new desired army loses the original swap:
	// the surviving duplicate Angel makes the other Angel stack look desired,
	// so the full donor cannot make room for the Phoenix on a second pass.
	std::vector<NK2AI::armyFormation::DesiredArmyStack> projectedDesired;
	for(const auto & stack : projection.receiverSlots)
		projectedDesired.push_back({stack.creature, stack.count});
	const auto secondProjection = NK2AI::armyFormation::projectArmyExchange(
		receiver, source, receiver, source, projectedDesired);
	EXPECT_TRUE(secondProjection.transfers.empty());
	ASSERT_EQ(secondProjection.receiverSlots.front().creature, angel);
	EXPECT_EQ(secondProjection.receiverSlots.front().count, 1);
	EXPECT_EQ(projectedCountAt(secondProjection.receiverSlots, SlotID(1)), 1);
	EXPECT_EQ(secondProjection.receiverSlots[1].creature, angel);

	// Both projected plans conserve every creature even though the second plan
	// fails to realize the higher-value incoming stack.
	EXPECT_EQ(projection.receiverSlots.size() + projection.sourceSlots.size(),
		secondProjection.receiverSlots.size() + secondProjection.sourceSlots.size());
	int firstProjectionTotal = 0;
	for(const auto & stack : projection.receiverSlots)
		firstProjectionTotal += stack.count;
	for(const auto & stack : projection.sourceSlots)
		firstProjectionTotal += stack.count;
	EXPECT_EQ(firstProjectionTotal, 21);
	int secondProjectionTotal = 0;
	for(const auto & stack : secondProjection.receiverSlots)
		secondProjectionTotal += stack.count;
	for(const auto & stack : secondProjection.sourceSlots)
		secondProjectionTotal += stack.count;
	EXPECT_EQ(secondProjectionTotal, firstProjectionTotal);
}

TEST_F(NewHorizonsArmyFormationLeadershipTest, ExchangeProjectionLeavesLegacyArmiesUnrestricted)
{
	const CreatureID pikeman(CreatureID::decode("core:pikeman"));
	CGHeroInstance receiver(nullptr);
	CGHeroInstance source(nullptr);
	ASSERT_TRUE(receiver.setCreature(SlotID(0), pikeman, 100));
	ASSERT_TRUE(source.setCreature(SlotID(0), pikeman, 100));
	EXPECT_FALSE(NK2AI::armyFormation::hasLeadershipCapacityRules(&receiver, &receiver));

	const std::vector<NK2AI::armyFormation::DesiredArmyStack> desired = {{pikeman, 200}};
	const auto projection = NK2AI::armyFormation::projectArmyExchange(
		&receiver, &source, &receiver, &source, desired);

	ASSERT_EQ(projection.transfers.size(), 1);
	EXPECT_EQ(projection.transfers.front().transferCount, 99);
	EXPECT_EQ(projectedCountAt(projection.receiverSlots, SlotID(0)), 199);
	EXPECT_EQ(projectedCountAt(projection.sourceSlots, SlotID(0)), 1);
}

TEST_F(NewHorizonsArmyFormationLeadershipTest, CurrentV7DifferingCreatureProjectionConservesBothFullArmiesWithoutHardCaps)
{
	currentRules = true;
	const CreatureID pikeman(CreatureID::decode("core:pikeman"));
	const CreatureID angel(CreatureID::decode("core:angel"));
	startExchangeGame({}, {{pikeman, 1}});
	auto * receiver = findHeroAt(HERO_POS);
	auto * source = findHeroAt(SOURCE_HERO_POS);
	ASSERT_NE(receiver, nullptr);
	ASSERT_NE(source, nullptr);
	ASSERT_EQ(receiver->level, 1);
	receiver->clearSlots(); source->clearSlots();
	for(int slot = 0; slot < GameConstants::ARMY_SIZE; ++slot)
	{
		ASSERT_TRUE(receiver->setCreature(SlotID(slot), angel, 2000));
		ASSERT_TRUE(source->setCreature(SlotID(slot), pikeman, 1000));
	}
	const auto before = gameState()->saveToMemory();
	const auto plan = NK2AI::armyFormation::projectArmyExchange(receiver, source, receiver, source, {{pikeman, 1000}});
	ASSERT_FALSE(plan.transfers.empty());
	int64_t angels = 0, pikemen = 0, received = 0;
	for(const auto * rows : {&plan.receiverSlots, &plan.sourceSlots})
		for(const auto & row : *rows)
		{
			if(row.creature == angel) angels += row.count;
			if(row.creature == pikeman) pikemen += row.count;
			EXPECT_TRUE(row.slot.validSlot());
		}
	for(const auto & row : plan.receiverSlots) if(row.creature == pikeman) received += row.count;
	EXPECT_EQ(angels, 14000);
	EXPECT_EQ(pikemen, 7000);
	EXPECT_GE(received, 1000);
	EXPECT_LE(plan.receiverSlots.size(), 7u);
	EXPECT_LE(plan.sourceSlots.size(), 7u);
	EXPECT_EQ(gameState()->saveToMemory(), before);
}

TEST_F(NewHorizonsArmyFormationLeadershipTest, CurrentV7SimulatedDonorMatchesActualCarrierValuationWithoutLiveMutation)
{
	currentRules = true;
	const CreatureID pikeman(CreatureID::decode("core:pikeman"));
	const CreatureID archangel(CreatureID::decode("core:archangel"));
	startExchangeGame({}, {});
	auto * receiver = findHeroAt(HERO_POS);
	auto * source = findHeroAt(SOURCE_HERO_POS);
	ASSERT_NE(receiver, nullptr);
	ASSERT_NE(source, nullptr);
	ASSERT_EQ(receiver->level, 1);
	receiver->clearSlots(); source->clearSlots();
	CCreatureSet simulatedSource;
	for(int slot = 0; slot < GameConstants::ARMY_SIZE; ++slot)
	{
		ASSERT_TRUE(receiver->setCreature(SlotID(slot), pikeman, 18));
		ASSERT_TRUE(source->setCreature(SlotID(slot), archangel, 1));
		ASSERT_TRUE(simulatedSource.setCreature(SlotID(slot), archangel, 1));
	}
	const auto gateway = makeGateway(PLAYER);
	const auto * manager = gateway->nullkiller->armyManager.get();
	const auto before = gameState()->saveToMemory();
	const auto actual = manager->howManyReinforcementsCanGet(receiver, receiver, source, TerrainId::NONE, source);
	const auto simulated = manager->howManyReinforcementsCanGet(receiver, receiver, &simulatedSource, TerrainId::NONE, source);
	EXPECT_GT(actual, 0u);
	EXPECT_EQ(simulated, actual);
	EXPECT_EQ(gameState()->saveToMemory(), before);
	for(int slot = 0; slot < GameConstants::ARMY_SIZE; ++slot)
		EXPECT_EQ(simulatedSource.getStackCount(SlotID(slot)), 1);
}

TEST_F(NewHorizonsArmyFormationLeadershipTest, EmptyDonorPreservesExistingPhysicalStacks)
{
	const CreatureID pikeman(CreatureID::decode("core:pikeman"));
	startExchangeGame({}, {});
	auto * receiver = findHeroAt(HERO_POS);
	auto * source = findHeroAt(SOURCE_HERO_POS);
	ASSERT_NE(receiver, nullptr);
	ASSERT_NE(source, nullptr);
	receiver->clearSlots();
	source->clearSlots();
	const auto capacity = receiver->getLeadershipSlotCapacity(pikeman);
	ASSERT_TRUE(capacity);
	ASSERT_TRUE(receiver->setCreature(SlotID(0), pikeman, capacity->maximum));
	ASSERT_TRUE(receiver->setCreature(SlotID(1), pikeman, capacity->maximum));
	const auto gateway = makeGateway(PLAYER);
	const auto army = gateway->nullkiller->armyManager->getBestArmy(
		receiver, receiver, source, TerrainId::NONE);
	ASSERT_EQ(army.size(), 2);
	EXPECT_EQ(army[0].count, capacity->maximum);
	EXPECT_EQ(army[1].count, capacity->maximum);
}

TEST_F(NewHorizonsArmyFormationLeadershipTest, SwapPreflightHandlesEmptySlotsAndLastStackProtection)
{
	const CreatureID pikeman(CreatureID::decode("core:pikeman"));
	const CreatureID archer(CreatureID::decode("core:archer"));
	startGame({{pikeman, 16}});

	const auto * destination = findHeroAt(HERO_POS);
	ASSERT_NE(destination, nullptr);
	CGHeroInstance source(nullptr);
	ASSERT_TRUE(source.setCreature(SlotID(0), pikeman, 1));
	ASSERT_TRUE(source.setCreature(SlotID(1), archer, 1));

	EXPECT_TRUE(NK2AI::armyFormation::canSwapStacks(
		&source, destination, SlotID(0), SlotID(1)));

	CGHeroInstance oversizedSource(nullptr);
	ASSERT_TRUE(oversizedSource.setCreature(SlotID(0), pikeman, 2));
	EXPECT_FALSE(NK2AI::armyFormation::canSwapStacks(
		&oversizedSource, destination, SlotID(0), SlotID(1)));

	CGHeroInstance lastStackSource(nullptr);
	ASSERT_TRUE(lastStackSource.setCreature(SlotID(0), pikeman, 1));
	EXPECT_FALSE(NK2AI::armyFormation::canSwapStacks(
		&lastStackSource, destination, SlotID(0), SlotID(1)));
}

TEST_F(NewHorizonsArmyFormationLeadershipTest, CurrentV7PreflightAllowsHugeMergeSplitAndChampionInSeventhSlot)
{
	currentRules = true;
	const CreatureID pikeman(CreatureID::decode("core:pikeman"));
	const CreatureID angel(CreatureID::decode("core:angel"));
	startExchangeGame({{pikeman, 1}}, {{pikeman, 1}, {angel, 1}});
	auto * receiver = findHeroAt(HERO_POS);
	auto * source = findHeroAt(SOURCE_HERO_POS);
	ASSERT_NE(receiver, nullptr);
	ASSERT_NE(source, nullptr);
	ASSERT_EQ(receiver->getCapabilityRules()["rulesetVersion"].Integer(), 7);
	receiver->setStackCount(SlotID(0), 100000);
	source->setStackCount(SlotID(0), 500000);
	EXPECT_FALSE(receiver->getLeadershipSlotCapacity(pikeman));
	EXPECT_TRUE(NK2AI::armyFormation::canReceiveStack(receiver, SlotID(0), pikeman, 600000));
	EXPECT_TRUE(NK2AI::armyFormation::canMergeOrSwapStacks(source, receiver, SlotID(0), SlotID(0)));
	EXPECT_TRUE(NK2AI::armyFormation::canSplitStack(source, receiver, SlotID(0), SlotID(0), 400000));
	EXPECT_TRUE(NK2AI::armyFormation::canReceiveStack(receiver, SlotID(6), angel, 1000000));
	EXPECT_TRUE(NK2AI::armyFormation::canMergeArmies(source, receiver));
	EXPECT_EQ(receiver->getStackCount(SlotID(0)), 100000);
	EXPECT_EQ(source->getStackCount(SlotID(0)), 500000);
}

TEST_F(NewHorizonsArmyFormationLeadershipTest, CurrentV7ProjectionValuesHugeLegalExchangeWithoutChangingLiveArmy)
{
	currentRules = true;
	const CreatureID pikeman(CreatureID::decode("core:pikeman"));
	const CreatureID archer(CreatureID::decode("core:archer"));
	startExchangeGame({{pikeman, 1}}, {{pikeman, 1}, {archer, 1}});
	auto * receiver = findHeroAt(HERO_POS);
	auto * source = findHeroAt(SOURCE_HERO_POS);
	ASSERT_NE(receiver, nullptr);
	ASSERT_NE(source, nullptr);
	receiver->setStackCount(SlotID(0), 100);
	source->setStackCount(SlotID(0), 500000);
	for(int repeat = 0; repeat < 2; ++repeat)
	{
		const auto plan = NK2AI::armyFormation::projectArmyExchange(receiver, source, receiver, source,
			{{pikeman, 500100}});
		EXPECT_EQ(projectedCountAt(plan.receiverSlots, SlotID(0)), 500100);
		EXPECT_EQ(projectedCountAt(plan.sourceSlots, SlotID(0)), 0);
		EXPECT_EQ(projectedCountAt(plan.sourceSlots, SlotID(1)), 1);
		EXPECT_EQ(receiver->getStackCount(SlotID(0)), 100);
		EXPECT_EQ(source->getStackCount(SlotID(0)), 500000);
		EXPECT_EQ(source->getStackCount(SlotID(1)), 1);
	}
}
}
