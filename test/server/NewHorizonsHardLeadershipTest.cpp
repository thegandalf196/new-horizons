/*
 * NewHorizonsHardLeadershipTest.cpp, part of VCMI engine
 *
 * License: GNU General Public License v2.0 or later
 */
#include "StdInc.h"
#include "ArmyAdmissionTestFixture.h"

#include <gtest/gtest.h>
#include <array>
#include <vector>

#include "../../lib/CPlayerState.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/LeadershipMode.h"
#include "../../lib/gameState/CGameState.h"
#include "../../lib/bonuses/Bonus.h"
#include "../../lib/entities/hero/HardLeadershipAdmission.h"
#include "../../lib/entities/hero/NewHorizonsLeadership.h"
#include "../../lib/mapObjects/CGCreature.h"
#include "../../lib/mapObjects/CGDwelling.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/networkPacks/PacksForClient.h"
#include "../../lib/networkPacks/PacksForServer.h"
#include "../../server/CGameHandler.h"
#include "../../server/battles/NewHorizonsRaisedArmy.h"
#include "../mock/TinyH3MBuilder.h"

namespace newHorizonsHardLeadershipTest
{

namespace
{
namespace hard = newHorizonsHeroes::hardLeadership;
using armyAdmissionTest::LeadershipRecordingServer;

#define PIKEMAN CreatureID(CreatureID::decode("core:pikeman"))
#define HALBERDIER CreatureID(CreatureID::decode("core:halberdier"))
#define ARCHER CreatureID(CreatureID::decode("core:archer"))
#define GRIFFIN CreatureID(CreatureID::decode("core:griffin"))
#define ANGEL CreatureID(CreatureID::decode("core:angel"))
#define MONK CreatureID(CreatureID::decode("core:monk"))
#define CAVALIER CreatureID(CreatureID::decode("core:cavalier"))
#define SWORDSMAN CreatureID(CreatureID::decode("core:swordsman"))

class NewHorizonsHardLeadershipTest : public armyAdmissionTest::NewHorizonsLeadershipAdmissionTest
{
protected:
	/// The match captures Hard from the new-game request before map and hero initialization.
	void configureWorldInitialization(StartInfo & info, GameRandomizer & randomizer) const override
	{
		NewHorizonsLeadershipAdmissionTest::configureWorldInitialization(info, randomizer);
		info.extraOptionsInfo.leadershipMode = LeadershipMode::HARD;
	}

	static int64_t maximumFor(const CGHeroInstance & hero, CreatureID creature)
	{
		return hard::maximum(hero, creature, hard::slotsOf(hero));
	}

	struct Session
	{
		explicit Session(std::shared_ptr<CGameState> state)
			: server(state), handler(server, state)
		{
			state->actingPlayers.insert(PlayerColor(0));
		}

		template<typename Pack> bool submit(Pack pack)
		{
			pack.player = PlayerColor(0);
			pack.requestID = ++requestID;
			server.responses.clear();
			handler.handleReceivedPack(GameConnectionID::FIRST_CONNECTION, pack);
			return !server.responses.empty() && server.responses.back().result;
		}

		bool infoContains(const std::string & fragment) const
		{
			return std::ranges::any_of(server.infoWindows, [&fragment](const auto & window)
			{
				return window.text.find(fragment) != std::string::npos;
			});
		}

		LeadershipRecordingServer server;
		CGameHandler handler;
		uint32_t requestID = 700;
	};

	/// Two heroes of player 0 meeting in a town, plus an empty town garrison.
	void startExchangeMap()
	{
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36, false).playerActive(PlayerColor(0))
			.town({12, 12, 0}, faction("core:castle"), PlayerColor(0))
			.hero({5, 5, 0}, heroType("core:christian"), PlayerColor(0))
			.hero({6, 6, 0}, heroType("core:valeska"), PlayerColor(0))
			.playerActive(PlayerColor(1)).town({25, 25, 0}, faction("core:castle"), PlayerColor(1));
		startWithMap(std::move(builder));
		for(auto * candidate : findAll<CGTownInstance>())
			if(candidate->getOwner() == PlayerColor(0))
				town = candidate;
		auto heroes = findAll<CGHeroInstance>();
		ASSERT_NE(town, nullptr);
		ASSERT_EQ(heroes.size(), 2u);
		visiting = heroes[0];
		garrison = heroes[1];
		visiting->clearSlots();
		garrison->clearSlots();
		SetHeroesInTown setHeroes;
		setHeroes.tid = town->id;
		setHeroes.visiting = visiting->id;
		setHeroes.garrison = garrison->id;
		gameState()->apply(setHeroes);
	}

	/// startRecruitmentAdmissionMap with a rival player: a lone player would win
	/// (and stop acting) after the first state change.
	bool startTownMap()
	{
		const PlayerColor player(0);
		TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
		builder.size(36, false).playerActive(player)
			.town({12, 12, 0}, faction("core:castle"), player)
			.hero({5, 5, 0}, heroType("core:christian"), player)
			.playerActive(PlayerColor(1)).town({25, 25, 0}, faction("core:castle"), PlayerColor(1));
		startWithMap(std::move(builder));
		recruitmentTown = nullptr;
		for(auto * candidate : findAll<CGTownInstance>())
			if(candidate->getOwner() == player)
				recruitmentTown = candidate;
		recruitmentHero = findHeroByOwner(player);
		if(!recruitmentTown || !recruitmentHero)
			return false;
		recruitmentHero->clearSlots();
		recruitmentTown->addBuilding(BuildingID::getDwellingFromLevel(0, 0));
		recruitmentTown->creatures = {{10, {PIKEMAN}}};
		recruitmentTown->setVisitingHero(recruitmentHero);
		gameState()->getPlayerState(player)->resources[EGameResID::GOLD] = 100000;
		gameState()->actingPlayers.insert(player);
		return true;
	}

	CGTownInstance * town = nullptr;
	CGHeroInstance * visiting = nullptr;
	CGHeroInstance * garrison = nullptr;
};

class NewHorizonsSoftLeadershipUnchangedTest : public armyAdmissionTest::NewHorizonsLeadershipAdmissionTest {};
}

TEST_F(NewHorizonsSoftLeadershipUnchangedTest, SoftKeepsNoSlotCapacityAndAcceptsOversizedMerges)
{
	ASSERT_TRUE(startRecruitmentAdmissionMap());
	auto * hero = recruitmentHero;
	EXPECT_FALSE(hard::active(*hero));
	EXPECT_FALSE(hero->getLeadershipSlotCapacity(PIKEMAN));
	EXPECT_EQ(newHorizonsHeroes::recruitmentSlot(hero, PIKEMAN, 100000), SlotID(0));
	ASSERT_TRUE(hero->setCreature(SlotID(0), PIKEMAN, 5000));
	ASSERT_TRUE(hero->setCreature(SlotID(1), PIKEMAN, 5000));
	EXPECT_TRUE(hard::overLimitStacks(*hero).empty());
	LeadershipRecordingServer server(gameState());
	CGameHandler handler(server, gameState());
	ArrangeStacks merge(2, SlotID(1), SlotID(0), hero->id, hero->id, 0);
	merge.player = PlayerColor(0);
	merge.requestID = 690;
	handler.handleReceivedPack(GameConnectionID::FIRST_CONNECTION, merge);
	ASSERT_FALSE(server.responses.empty());
	EXPECT_TRUE(server.responses.back().result);
	EXPECT_EQ(hero->getStackCount(SlotID(0)), 10000);
}

TEST_F(NewHorizonsHardLeadershipTest, MaximumIsFloorOfLeadershipOverRequirementAndSurfacesAsSlotCapacity)
{
	ASSERT_TRUE(startTownMap());
	auto * hero = recruitmentHero;
	ASSERT_TRUE(hard::active(*hero));
	const auto readout = newHorizonsHeroes::leadershipStackReadout(hero, PIKEMAN, 0);
	ASSERT_TRUE(readout.active);
	const auto maximum = maximumFor(*hero, PIKEMAN);
	EXPECT_EQ(maximum, readout.effectiveLeadership / readout.requirement);
	EXPECT_GE(maximum, 10);
	const auto capacity = hero->getLeadershipSlotCapacity(PIKEMAN);
	ASSERT_TRUE(capacity);
	EXPECT_EQ(capacity->maximum, maximum);
	const auto angel = newHorizonsHeroes::leadershipStackReadout(hero, ANGEL, 0);
	EXPECT_EQ(maximumFor(*hero, ANGEL), angel.effectiveLeadership / angel.requirement);
}

TEST_F(NewHorizonsHardLeadershipTest, TransitionRulePreservesOverflowButRefusesIntakeAndNewOverage)
{
	ASSERT_TRUE(startTownMap());
	const auto & hero = *recruitmentHero;
	const auto maximum = maximumFor(hero, PIKEMAN);
	const hard::ArmySlots before{{SlotID(0), PIKEMAN, maximum + 10}};
	// Splitting the overflow into a legal second stack is recovery.
	EXPECT_TRUE(hard::evaluate(hero, before, hard::ArmySlots{{SlotID(0), PIKEMAN, maximum}, {SlotID(1), PIKEMAN, 10}}).accepted());
	EXPECT_TRUE(hard::evaluate(hero, before, hard::ArmySlots{{SlotID(3), PIKEMAN, maximum + 10}}).accepted());
	EXPECT_TRUE(hard::evaluate(hero, before, hard::ArmySlots{{SlotID(0), PIKEMAN, maximum + 4}}).accepted());
	const auto grown = hard::evaluate(hero, before, hard::ArmySlots{{SlotID(0), PIKEMAN, maximum + 11}});
	EXPECT_EQ(grown.reason, hard::Reason::OVER_LIMIT);
	EXPECT_EQ(grown.stack.maximum, maximum);
	// The rejection names the existing stack as it is, not the refused projection.
	EXPECT_EQ(grown.stack.slot, SlotID(0));
	EXPECT_EQ(grown.stack.count, maximum + 10);
	const auto fresh = hard::evaluate(hero, {}, hard::ArmySlots{{SlotID(2), PIKEMAN, maximum + 1}});
	EXPECT_EQ(fresh.reason, hard::Reason::STACK_LIMIT);
	EXPECT_EQ(fresh.stack.count, maximum + 1);
	// A second over-limit stack cannot be created from one preserved overflow.
	EXPECT_FALSE(hard::evaluate(hero, before, hard::ArmySlots{{SlotID(0), PIKEMAN, maximum + 5},
		{SlotID(1), PIKEMAN, maximum + 5}}).accepted());
}

TEST_F(NewHorizonsHardLeadershipTest, RecruitmentAtCapAndOneOverIsAtomicAndChargesOnlyAccepted)
{
	ASSERT_TRUE(startTownMap());
	auto * hero = recruitmentHero;
	auto * town = recruitmentTown;
	const auto maximum = maximumFor(*hero, PIKEMAN);
	town->creatures = {{static_cast<uint32_t>(maximum + 5), {PIKEMAN}}};
	// Fill every other slot so the pikemen have exactly one destination.
	const std::array<CreatureID, 6> others{ARCHER, GRIFFIN, SWORDSMAN, MONK, CAVALIER, ANGEL};
	for(size_t index = 0; index < others.size(); ++index)
		ASSERT_TRUE(hero->setCreature(SlotID(index + 1), others[index], 1));
	Session session(gameState());
	const auto price = town->getRecruitmentCost(PIKEMAN);
	auto resources = gameState()->getPlayerState(PlayerColor(0))->resources;

	// One over the cap: nothing changes and the shared reason names the cap.
	EXPECT_FALSE(session.submit(RecruitCreatures(town->id, hero->id, PIKEMAN, static_cast<int32_t>(maximum + 1), 0)));
	EXPECT_FALSE(hero->hasStackAtSlot(SlotID(0)));
	EXPECT_EQ(town->creatures.front().first, maximum + 5);
	EXPECT_EQ(gameState()->getPlayerState(PlayerColor(0))->resources, resources);
	EXPECT_TRUE(session.infoContains(std::to_string(maximum)));

	// Exactly at the cap.
	EXPECT_TRUE(session.submit(RecruitCreatures(town->id, hero->id, PIKEMAN, static_cast<int32_t>(maximum), 0)));
	EXPECT_EQ(hero->getStackCount(SlotID(0)), maximum);
	EXPECT_EQ(town->creatures.front().first, 5u);
	resources = resources - price * static_cast<int>(maximum);
	EXPECT_EQ(gameState()->getPlayerState(PlayerColor(0))->resources, resources);

	// A full army with the matching stack at its cap rejects one more.
	EXPECT_FALSE(session.submit(RecruitCreatures(town->id, hero->id, PIKEMAN, 1, 0)));
	EXPECT_EQ(hero->getStackCount(SlotID(0)), maximum);
	EXPECT_EQ(town->creatures.front().first, 5u);
	EXPECT_EQ(gameState()->getPlayerState(PlayerColor(0))->resources, resources);
}

TEST_F(NewHorizonsHardLeadershipTest, RecruitmentOpensAnEmptySlotWhenTheMatchingStackIsFull)
{
	ASSERT_TRUE(startTownMap());
	auto * hero = recruitmentHero;
	auto * town = recruitmentTown;
	const auto maximum = maximumFor(*hero, PIKEMAN);
	ASSERT_TRUE(hero->setCreature(SlotID(0), PIKEMAN, static_cast<TQuantity>(maximum - 1)));
	town->creatures = {{10, {PIKEMAN}}};
	const auto room = hard::singleDestinationRoom(*hero, hard::slotsOf(*hero), PIKEMAN);
	EXPECT_EQ(room.slot, SlotID(1)); // the empty slot can take more than the 1 left in slot 0
	EXPECT_EQ(room.maximum, maximum);
	Session session(gameState());
	EXPECT_TRUE(session.submit(RecruitCreatures(town->id, hero->id, PIKEMAN, 3, 0)));
	EXPECT_EQ(hero->getStackCount(SlotID(0)), maximum - 1);
	EXPECT_EQ(hero->getStackCount(SlotID(1)), 3);
	EXPECT_TRUE(session.submit(RecruitCreatures(town->id, hero->id, PIKEMAN, 1, 0)));
	EXPECT_EQ(hero->getStackCount(SlotID(0)), maximum);
}

TEST_F(NewHorizonsHardLeadershipTest, MergeFillsToTheCapAndLeavesTheRemainderAtTheSource)
{
	ASSERT_NO_FATAL_FAILURE(startExchangeMap());
	const auto maximum = maximumFor(*visiting, PIKEMAN);
	ASSERT_TRUE(visiting->setCreature(SlotID(0), PIKEMAN, static_cast<TQuantity>(maximum - 3)));
	ASSERT_TRUE(garrison->setCreature(SlotID(0), PIKEMAN, 10));
	ASSERT_TRUE(garrison->setCreature(SlotID(1), ARCHER, 1));
	Session session(gameState());
	EXPECT_TRUE(session.submit(ArrangeStacks(2, SlotID(0), SlotID(0), garrison->id, visiting->id, 0)));
	EXPECT_EQ(visiting->getStackCount(SlotID(0)), maximum);
	EXPECT_EQ(garrison->getStackCount(SlotID(0)), 7);
	// The full stack takes nothing more; the source is untouched.
	EXPECT_FALSE(session.submit(ArrangeStacks(2, SlotID(0), SlotID(0), garrison->id, visiting->id, 0)));
	EXPECT_EQ(visiting->getStackCount(SlotID(0)), maximum);
	EXPECT_EQ(garrison->getStackCount(SlotID(0)), 7);
	EXPECT_TRUE(session.infoContains(std::to_string(maximum)));
}

TEST_F(NewHorizonsHardLeadershipTest, WholeStackDragIntoAnEmptySlotClampsAndNumericSplitIsExact)
{
	ASSERT_NO_FATAL_FAILURE(startExchangeMap());
	const auto maximum = maximumFor(*visiting, PIKEMAN);
	ASSERT_TRUE(visiting->setCreature(SlotID(1), ARCHER, 1));
	ASSERT_TRUE(garrison->setCreature(SlotID(0), PIKEMAN, static_cast<TQuantity>(maximum + 6)));
	ASSERT_TRUE(garrison->setCreature(SlotID(1), ARCHER, 1));
	Session session(gameState());
	// A numeric split that would exceed the destination maximum is refused whole.
	EXPECT_FALSE(session.submit(ArrangeStacks(3, SlotID(0), SlotID(2), garrison->id, visiting->id,
		static_cast<si32>(maximum + 1))));
	EXPECT_FALSE(visiting->hasStackAtSlot(SlotID(2)));
	EXPECT_EQ(garrison->getStackCount(SlotID(0)), maximum + 6);
	EXPECT_TRUE(session.submit(ArrangeStacks(3, SlotID(0), SlotID(2), garrison->id, visiting->id, 4)));
	EXPECT_EQ(visiting->getStackCount(SlotID(2)), 4);
	EXPECT_EQ(garrison->getStackCount(SlotID(0)), maximum + 2);
	// A whole-stack drag into an empty slot fills it to the maximum and leaves the rest.
	EXPECT_TRUE(session.submit(ArrangeStacks(1, SlotID(0), SlotID(0), garrison->id, visiting->id, 0)));
	EXPECT_EQ(visiting->getStackCount(SlotID(0)), maximum);
	EXPECT_EQ(garrison->getStackCount(SlotID(0)), 2);
}

TEST_F(NewHorizonsHardLeadershipTest, WholeArmySwapIsJudgedForBothHeroesAtomically)
{
	ASSERT_NO_FATAL_FAILURE(startExchangeMap());
	const auto visitingMaximum = maximumFor(*visiting, PIKEMAN);
	const auto garrisonMaximum = maximumFor(*garrison, PIKEMAN);
	ASSERT_TRUE(visiting->setCreature(SlotID(0), PIKEMAN, static_cast<TQuantity>(visitingMaximum)));
	ASSERT_TRUE(garrison->setCreature(SlotID(0), ARCHER, 1));
	Session session(gameState());
	const bool garrisonCanTakeThem = garrisonMaximum >= visitingMaximum;
	EXPECT_EQ(session.submit(ArrangeStacks(1, SlotID(0), SlotID(0), visiting->id, garrison->id, 0)), garrisonCanTakeThem);
	if(garrisonCanTakeThem)
	{
		EXPECT_EQ(garrison->getStackCount(SlotID(0)), visitingMaximum);
		EXPECT_EQ(visiting->getCreature(SlotID(0))->getId(), ARCHER);
	}
	else
	{
		EXPECT_EQ(visiting->getStackCount(SlotID(0)), visitingMaximum);
		EXPECT_EQ(garrison->getCreature(SlotID(0))->getId(), ARCHER);
	}
	// A stack beyond both maxima cannot be swapped anywhere; no half swap remains.
	garrison->setCreature(SlotID(1), PIKEMAN, static_cast<TQuantity>(std::max(visitingMaximum, garrisonMaximum) + 1));
	visiting->setCreature(SlotID(1), SWORDSMAN, 1);
	const auto armies = std::make_pair(snapshotArmy(*visiting), snapshotArmy(*garrison));
	EXPECT_FALSE(session.submit(ArrangeStacks(1, SlotID(1), SlotID(1), garrison->id, visiting->id, 0)));
	EXPECT_EQ(snapshotArmy(*visiting), armies.first);
	EXPECT_EQ(snapshotArmy(*garrison), armies.second);
}

TEST_F(NewHorizonsHardLeadershipTest, BulkMoveAndBulkMergeTakeOnlyTheLegalPart)
{
	ASSERT_NO_FATAL_FAILURE(startExchangeMap());
	const auto maximum = maximumFor(*visiting, PIKEMAN);
	ASSERT_TRUE(visiting->setCreature(SlotID(0), ARCHER, 1));
	for(int slot = 2; slot < GameConstants::ARMY_SIZE; ++slot)
		ASSERT_TRUE(visiting->setCreature(SlotID(slot), ANGEL, 1));
	ASSERT_TRUE(garrison->setCreature(SlotID(0), PIKEMAN, static_cast<TQuantity>(maximum + 4)));
	ASSERT_TRUE(garrison->setCreature(SlotID(1), MONK, 1));
	Session session(gameState());
	EXPECT_TRUE(session.submit(BulkMoveArmy(garrison->id, visiting->id, SlotID(0))));
	EXPECT_EQ(visiting->getStackCount(SlotID(1)), maximum);
	EXPECT_EQ(garrison->getStackCount(SlotID(0)), 4);
	EXPECT_EQ(garrison->getCreature(SlotID(1))->getId(), MONK); // no slot was free for it

	visiting->clearSlots();
	ASSERT_TRUE(visiting->setCreature(SlotID(0), PIKEMAN, static_cast<TQuantity>(maximum - 2)));
	ASSERT_TRUE(visiting->setCreature(SlotID(1), PIKEMAN, 3));
	ASSERT_TRUE(visiting->setCreature(SlotID(2), PIKEMAN, 4));
	EXPECT_TRUE(session.submit(BulkMergeStacks(visiting->id, SlotID(0))));
	EXPECT_EQ(visiting->getStackCount(SlotID(0)), maximum);
	EXPECT_EQ(visiting->getStackCount(SlotID(1)) + visiting->getStackCount(SlotID(2)), 5);
}

TEST_F(NewHorizonsHardLeadershipTest, EqualRequirementUpgradePassesAndOverLimitUpgradeChargesNothing)
{
	ASSERT_TRUE(startTownMap());
	auto * hero = recruitmentHero;
	auto * town = recruitmentTown;
	town->addBuilding(BuildingID::getDwellingFromLevel(0, 1));
	town->creatures = {{10, {PIKEMAN, HALBERDIER}}}; // the town offers the Halberdier upgrade
	const auto maximum = maximumFor(*hero, PIKEMAN);
	ASSERT_EQ(maximumFor(*hero, HALBERDIER), maximum);
	ASSERT_TRUE(hero->setCreature(SlotID(0), PIKEMAN, static_cast<TQuantity>(maximum)));
	ASSERT_TRUE(hero->setCreature(SlotID(1), PIKEMAN, static_cast<TQuantity>(maximum + 2)));
	Session session(gameState());
	const auto resources = gameState()->getPlayerState(PlayerColor(0))->resources;
	EXPECT_FALSE(session.submit(UpgradeCreature(SlotID(1), hero->id, HALBERDIER)));
	EXPECT_EQ(hero->getCreature(SlotID(1))->getId(), PIKEMAN);
	EXPECT_EQ(gameState()->getPlayerState(PlayerColor(0))->resources, resources);
	EXPECT_TRUE(session.submit(UpgradeCreature(SlotID(0), hero->id, HALBERDIER)));
	EXPECT_EQ(hero->getCreature(SlotID(0))->getId(), HALBERDIER);
	EXPECT_EQ(hero->getStackCount(SlotID(0)), maximum);
}

TEST_F(NewHorizonsHardLeadershipTest, ImportedOverflowIsMarkedKeptAndRecoverableThroughTownStorage)
{
	ASSERT_TRUE(startTownMap());
	auto * hero = recruitmentHero;
	auto * town = recruitmentTown;
	const auto maximum = maximumFor(*hero, PIKEMAN);
	// An authored or carried-over army above the cap keeps every creature.
	ASSERT_TRUE(hero->setCreature(SlotID(0), PIKEMAN, static_cast<TQuantity>(maximum + 8)));
	const auto over = hard::overLimitStacks(*hero);
	ASSERT_EQ(over.size(), 1u);
	EXPECT_EQ(over.front().count, maximum + 8);
	EXPECT_EQ(over.front().maximum, maximum);
	ASSERT_TRUE(town->setCreature(SlotID(0), PIKEMAN, 1));
	Session session(gameState());
	// No intake into an over-limit stack.
	EXPECT_FALSE(session.submit(ArrangeStacks(2, SlotID(0), SlotID(0), town->id, hero->id, 0)));
	EXPECT_EQ(hero->getStackCount(SlotID(0)), maximum + 8);
	EXPECT_EQ(town->getStackCount(SlotID(0)), 1);
	// Recovery into uncommanded town storage stays available.
	EXPECT_TRUE(session.submit(ArrangeStacks(3, SlotID(0), SlotID(0), hero->id, town->id, 9)));
	EXPECT_EQ(hero->getStackCount(SlotID(0)), maximum);
	EXPECT_EQ(town->getStackCount(SlotID(0)), 9);
	EXPECT_TRUE(hard::overLimitStacks(*hero).empty());
}

TEST_F(NewHorizonsHardLeadershipTest, DuplicateLineSplitAndExpiredBonusKeepEveryCreature)
{
	ASSERT_TRUE(startTownMap());
	auto * hero = recruitmentHero;
	const auto baseMaximum = maximumFor(*hero, PIKEMAN);
	auto bonus = std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::LEADERSHIP, BonusSource::OTHER,
		600, BonusSourceID());
	hero->addNewBonus(bonus);
	const auto raisedMaximum = maximumFor(*hero, PIKEMAN);
	ASSERT_GT(raisedMaximum, baseMaximum);
	ASSERT_TRUE(hero->setCreature(SlotID(0), PIKEMAN, static_cast<TQuantity>(raisedMaximum)));
	EXPECT_TRUE(hard::overLimitStacks(*hero).empty());
	hero->removeBonus(bonus); // artifact removed or bonus expired
	const auto over = hard::overLimitStacks(*hero);
	ASSERT_EQ(over.size(), 1u);
	EXPECT_EQ(over.front().count, raisedMaximum);
	EXPECT_EQ(hero->getStackCount(SlotID(0)), raisedMaximum);
	Session session(gameState());
	// Splitting the same line into a duplicate legal stack is recovery.
	EXPECT_TRUE(session.submit(ArrangeStacks(3, SlotID(0), SlotID(1), hero->id, hero->id,
		static_cast<si32>(raisedMaximum - baseMaximum))));
	EXPECT_EQ(hero->getStackCount(SlotID(0)), baseMaximum);
	EXPECT_TRUE(hard::overLimitStacks(*hero).empty());
}

TEST_F(NewHorizonsHardLeadershipTest, CombinedArmsCountsOnTheCompletedArmyAndTheLastChampionCannotLeave)
{
	ASSERT_NO_FATAL_FAILURE(startExchangeMap());
	const SecondarySkill authority(SecondarySkill::decode("new-horizons:authority"));
	visiting->setSecSkillLevel(authority, 1, ChangeValueMode::ABSOLUTE);
	visiting->applyPerkSelection({"new-horizons:authority", "new-horizons:authority.massedRanks"});
	visiting->setSecSkillLevel(authority, 2, ChangeValueMode::ABSOLUTE);
	visiting->applyPerkSelection({"new-horizons:authority", "new-horizons:authority.combinedArms"});
	ASSERT_TRUE(visiting->hasActivePerk("new-horizons:authority", "new-horizons:authority.combinedArms"));
	const hard::ArmySlots withoutChampion{{SlotID(0), PIKEMAN, 1}, {SlotID(1), GRIFFIN, 1}};
	const hard::ArmySlots withChampion{{SlotID(0), PIKEMAN, 1}, {SlotID(1), GRIFFIN, 1}, {SlotID(2), ANGEL, 1}};
	const auto plain = hard::maximum(*visiting, PIKEMAN, withoutChampion);
	const auto combined = hard::maximum(*visiting, PIKEMAN, withChampion);
	ASSERT_GT(combined, plain);

	// One atomic intake that brings the Champion also admits the larger Core stack.
	ASSERT_TRUE(visiting->setCreature(SlotID(0), GRIFFIN, 1));
	const std::array<hard::IntakeRow, 2> rows{hard::IntakeRow{PIKEMAN, combined}, hard::IntakeRow{ANGEL, 1}};
	const auto plan = hard::planIntake(*visiting, hard::slotsOf(*visiting), rows,
		hard::IntakeMode::ATOMIC, hard::Distribution::SPREAD);
	EXPECT_TRUE(plan.complete());
	EXPECT_EQ(plan.total(), combined + 1);

	// With the bonus in place, moving the last Champion away would push the Core over.
	ASSERT_TRUE(visiting->setCreature(SlotID(1), PIKEMAN, static_cast<TQuantity>(combined)));
	ASSERT_TRUE(visiting->setCreature(SlotID(2), ANGEL, 1));
	ASSERT_TRUE(garrison->setCreature(SlotID(0), ARCHER, 1));
	Session session(gameState());
	EXPECT_FALSE(session.submit(ArrangeStacks(1, SlotID(2), SlotID(1), visiting->id, garrison->id, 0)));
	EXPECT_EQ(visiting->getStackCount(SlotID(2)), 1);
	// Dismissing it is a disposal: allowed, and the Core stack is kept as over limit.
	EXPECT_TRUE(session.submit(DisbandCreature(SlotID(2), visiting->id)));
	EXPECT_EQ(visiting->getStackCount(SlotID(1)), combined);
	ASSERT_EQ(hard::overLimitStacks(*visiting).size(), 1u);
}

TEST_F(NewHorizonsHardLeadershipTest, SourcelessRewardPlacesTheLegalPartAndReportsTheRest)
{
	ASSERT_TRUE(startTownMap());
	auto * hero = recruitmentHero;
	const auto maximum = maximumFor(*hero, PIKEMAN);
	for(int slot = 1; slot < GameConstants::ARMY_SIZE; ++slot)
		ASSERT_TRUE(hero->setCreature(SlotID(slot), ANGEL, 1));
	ASSERT_TRUE(hero->setCreature(SlotID(0), PIKEMAN, static_cast<TQuantity>(maximum - 2)));
	Session session(gameState());
	CCreatureSet reward;
	reward.setCreature(SlotID(0), PIKEMAN, 5);
	session.handler.giveCreatures(hero, reward);
	EXPECT_EQ(hero->getStackCount(SlotID(0)), maximum);
	EXPECT_TRUE(session.infoContains("3"));
}

TEST_F(NewHorizonsHardLeadershipTest, AnObjectsRewardTooLargeToLeadIsOfferedAndNeverLost)
{
	ASSERT_TRUE(startTownMap());
	auto * hero = recruitmentHero;
	const auto maximum = maximumFor(*hero, PIKEMAN);
	for(int slot = 1; slot < GameConstants::ARMY_SIZE; ++slot)
		ASSERT_TRUE(hero->setCreature(SlotID(slot), ANGEL, 1));
	ASSERT_TRUE(hero->setCreature(SlotID(0), PIKEMAN, static_cast<TQuantity>(maximum - 2)));
	recruitmentTown->clearSlots();
	Session session(gameState());
	CCreatureSet reward;
	reward.setCreature(SlotID(0), PIKEMAN, 5);
	session.handler.giveCreatures(recruitmentTown, hero, reward, false);
	EXPECT_EQ(hero->getStackCount(SlotID(0)) + recruitmentTown->getStackCount(SlotID(0)), maximum + 3);
	EXPECT_LE(hero->getStackCount(SlotID(0)), maximum);
	EXPECT_EQ(session.server.garrisonDialogs, 1);
}

TEST_F(NewHorizonsHardLeadershipTest, AGarrisonTooLargeToLeadIsKnownBeforeTheSwapIsSent)
{
	ASSERT_TRUE(startTownMap());
	auto * hero = recruitmentHero;
	const auto maximum = maximumFor(*hero, PIKEMAN);
	for(int slot = 1; slot < GameConstants::ARMY_SIZE; ++slot)
		ASSERT_TRUE(hero->setCreature(SlotID(slot), ANGEL, 1));
	ASSERT_TRUE(hero->setCreature(SlotID(0), PIKEMAN, static_cast<TQuantity>(maximum - 2)));
	recruitmentTown->clearSlots();
	ASSERT_TRUE(recruitmentTown->setCreature(SlotID(0), PIKEMAN, 3));
	Session session(gameState());
	EXPECT_FALSE(newHorizonsHeroes::canMergeArmies(recruitmentTown, hero));
	EXPECT_FALSE(session.submit(GarrisonHeroSwap(recruitmentTown->id)));
	recruitmentTown->setStackCount(SlotID(0), 2);
	EXPECT_TRUE(newHorizonsHeroes::canMergeArmies(recruitmentTown, hero));
	EXPECT_TRUE(session.submit(GarrisonHeroSwap(recruitmentTown->id)));
	EXPECT_EQ(hero->getStackCount(SlotID(0)), maximum);
}

TEST_F(NewHorizonsHardLeadershipTest, PlannerRespectsZeroAsCannotCommandAndNeverPlacesIntoOverflow)
{
	ASSERT_TRUE(startTownMap());
	const auto & hero = *recruitmentHero;
	const auto maximum = maximumFor(hero, PIKEMAN);
	const hard::ArmySlots army{{SlotID(0), PIKEMAN, maximum + 3}};
	const std::array<hard::IntakeRow, 1> row{hard::IntakeRow{PIKEMAN, 5}};
	const auto partial = hard::planIntake(hero, army, row, hard::IntakeMode::PARTIAL, hard::Distribution::SPREAD);
	ASSERT_EQ(partial.placements.size(), 1u);
	EXPECT_EQ(partial.placements.front().slot, SlotID(1)); // never onto the over-limit stack
	EXPECT_EQ(partial.total(), 5);
	EXPECT_TRUE(hard::evaluate(hero, army, partial.finalArmy).accepted());
	const auto room = hard::singleDestinationRoom(hero, hard::ArmySlots{{SlotID(0), PIKEMAN, maximum}}, PIKEMAN);
	EXPECT_EQ(room.slot, SlotID(1));
	EXPECT_EQ(room.room(), maximum);
}

TEST_F(NewHorizonsHardLeadershipTest, FreeDwellingCollectsTheLegalPartAndKeepsTheRestInStock)
{
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36, false).playerActive(PlayerColor(0))
		.dwelling({12, 12, 0}, MapObjectSubID(56), PlayerColor(0))
		.hero({5, 5, 0}, heroType("core:christian"), PlayerColor(0))
		.playerActive(PlayerColor(1)).town({25, 25, 0}, faction("core:castle"), PlayerColor(1));
	startWithMap(std::move(builder));
	auto * hero = findHeroByOwner(PlayerColor(0));
	auto * dwelling = findFirst<CGDwelling>();
	ASSERT_NE(hero, nullptr);
	ASSERT_NE(dwelling, nullptr);
	const CreatureID creature = dwelling->creatures.front().second.front();
	hero->clearSlots();
	const auto maximum = maximumFor(*hero, creature);
	ASSERT_TRUE(hero->setCreature(SlotID(0), creature, static_cast<TQuantity>(maximum - 1)));
	for(int slot = 1; slot < GameConstants::ARMY_SIZE; ++slot)
		ASSERT_TRUE(hero->setCreature(SlotID(slot), ANGEL, 1));
	dwelling->creatures.front().first = 3;
	Session session(gameState());
	static_cast<const IObjectInterface *>(dwelling)->blockingDialogAnswered(session.handler, hero, 1);
	EXPECT_EQ(hero->getStackCount(SlotID(0)), maximum);
	EXPECT_EQ(dwelling->creatures.front().first, 2u);
	// Nothing fits now: the stock is untouched and the reason is shown.
	static_cast<const IObjectInterface *>(dwelling)->blockingDialogAnswered(session.handler, hero, 1);
	EXPECT_EQ(hero->getStackCount(SlotID(0)), maximum);
	EXPECT_EQ(dwelling->creatures.front().first, 2u);
	EXPECT_TRUE(session.infoContains(std::to_string(maximum)));
}

TEST_F(NewHorizonsHardLeadershipTest, FreeNeutralJoinTakesTheLegalPartAndShowsTheRemainder)
{
	const CreatureID halfling(CreatureID::decode("core:halfling"));
	TinyH3M::TinyH3MBuilder builder(EMapFormat::SOD);
	builder.size(36, false).playerActive(PlayerColor(0))
		.hero({5, 5, 0}, heroType("core:christian"), PlayerColor(0))
		.monster({12, 12, 0}, halfling, 2, static_cast<int8_t>(CGCreature::Character::COMPLIANT))
		.playerActive(PlayerColor(1)).town({25, 25, 0}, faction("core:castle"), PlayerColor(1));
	startWithMap(std::move(builder));
	auto * hero = findHeroByOwner(PlayerColor(0));
	auto * followers = findFirst<CGCreature>();
	ASSERT_NE(hero, nullptr);
	ASSERT_NE(followers, nullptr);
	hero->clearSlots();
	const auto maximum = maximumFor(*hero, halfling);
	ASSERT_GT(maximum, 1);
	ASSERT_TRUE(hero->setCreature(SlotID(0), halfling, static_cast<TQuantity>(maximum - 1)));
	for(int slot = 1; slot < GameConstants::ARMY_SIZE; ++slot)
		ASSERT_TRUE(hero->setCreature(SlotID(slot), ANGEL, 1));
	Session session(gameState());
	const auto resources = gameState()->getPlayerState(PlayerColor(0))->resources;
	session.handler.objectVisited(followers, hero);
	ASSERT_NE(session.server.blockingDialogQuery, QueryID::NONE);
	ASSERT_TRUE(session.handler.queryReply(session.server.blockingDialogQuery, 1, PlayerColor(0)));
	EXPECT_EQ(hero->getStackCount(SlotID(0)), maximum);
	EXPECT_EQ(session.server.garrisonDialogs, 1); // the remainder is shown for reorganizing
	EXPECT_EQ(followers->getStackCount(SlotID(0)), 1);
	EXPECT_EQ(gameState()->getPlayerState(PlayerColor(0))->resources, resources);
}


TEST_F(NewHorizonsHardLeadershipTest, NecromancyRaisesTheCompleteBatchIntoLegalSlotsOrNothing)
{
	ASSERT_TRUE(startTownMap());
	auto * hero = recruitmentHero;
	const CreatureID skeleton(CreatureID::SKELETON);
	const auto maximum = maximumFor(*hero, skeleton);
	ASSERT_TRUE(hero->setCreature(SlotID(0), skeleton, static_cast<TQuantity>(maximum - 2)));
	const std::vector<std::pair<CreatureID, int64_t>> outputs{{skeleton, 5}};
	const auto plan = newHorizonsNecromancy::planRaisedArmy(*hero, outputs);
	ASSERT_TRUE(plan);
	int64_t total = 0;
	for(const auto & addition : *plan)
	{
		const auto existing = hero->hasStackAtSlot(addition.slot) ? hero->getStackCount(addition.slot) : 0;
		EXPECT_LE(existing + addition.count, maximum);
		total += addition.count;
	}
	EXPECT_EQ(total, 5);
	// With every other slot taken, the batch cannot be placed and nothing is raised here.
	for(int slot = 1; slot < GameConstants::ARMY_SIZE; ++slot)
		ASSERT_TRUE(hero->setCreature(SlotID(slot), ANGEL, 1));
	EXPECT_FALSE(newHorizonsNecromancy::planRaisedArmy(*hero, outputs));
}

TEST_F(NewHorizonsHardLeadershipTest, ReloadKeepsHardAndTheOverLimitStateWithoutNewSaveData)
{
	ASSERT_TRUE(startTownMap());
	ASSERT_EQ(gameState()->leadershipMode, LeadershipMode::HARD);
	auto * hero = recruitmentHero;
	const auto maximum = maximumFor(*hero, PIKEMAN);
	ASSERT_TRUE(hero->setCreature(SlotID(0), PIKEMAN, static_cast<TQuantity>(maximum + 4)));
	CGameState loaded;
	loaded.preInit(LIBRARY);
	ASSERT_NO_THROW(loaded.loadFromMemory(gameState()->saveToMemory()));
	EXPECT_EQ(loaded.leadershipMode, LeadershipMode::HARD);
	const auto * restored = loaded.getHero(hero->id);
	ASSERT_NE(restored, nullptr);
	EXPECT_TRUE(hard::active(*restored));
	const auto over = hard::overLimitStacks(*restored);
	ASSERT_EQ(over.size(), 1u);
	EXPECT_EQ(over.front().count, maximum + 4);
	EXPECT_EQ(over.front().maximum, maximum);
}

#undef PIKEMAN
#undef HALBERDIER
#undef ARCHER
#undef GRIFFIN
#undef ANGEL
#undef MONK
#undef CAVALIER
#undef SWORDSMAN
}
