/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HeroCommandFixture.h"
#include "BattleStartSnapshotFixture.h"
#include "../../PerkTestSetup.h"
#include "../../../lib/GameLibrary.h"
#include "../../../lib/gameState/GameStatePackVisitor.h"
#include "../../../lib/serializer/CMemorySerializer.h"

namespace
{
class GovernorFortificationTest : public HeroCommandFixture
{
protected:
	GovernorFortificationTest() { useRevisedOrders = true; }

	CStack * tent = nullptr;
	void mapLoaded(CMap * loaded) override
	{
		HeroCommandFixture::mapLoaded(loaded);
		loaded->overrideGameSetting(EGameSettings::TOWNS_GOVERNORS, JsonNode(true));
	}

	void chooseWorkshopPerk(const char * perk)
	{
		const std::string skill = "new-horizons:quartermaster";
		const auto rank = [this](const std::string & id) { return defenderSideHero->getPerkSkillRank(id); };
		const auto choices = perkTestSetup::forSkill(defenderSideHero->getPerkState(), skill, rank, 0);
		const auto found = std::ranges::find_if(choices,
			[perk](const auto & entry) { return entry.selection.perkId == perk; });
		ASSERT_NE(found, choices.end());
		gameHandler->levelUpHero(defenderSideHero, choices, std::distance(choices.begin(), found), 0, false);
		ASSERT_TRUE(defenderSideHero->hasActivePerk(skill, perk));
	}

	void prepare(int developmentLevel)
	{
		ASSERT_NO_FATAL_FAILURE(startGame(true));
		const SecondarySkill skill(SecondarySkill::decode("new-horizons:quartermaster"));
		defenderSideHero->setSecSkillLevel(skill, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
		ASSERT_NO_FATAL_FAILURE(chooseWorkshopPerk("new-horizons:quartermaster.surgeon"));
		defenderSideHero->setSecSkillLevel(skill, MasteryLevel::ADVANCED, ChangeValueMode::ABSOLUTE);
		ASSERT_NO_FATAL_FAILURE(chooseWorkshopPerk("new-horizons:quartermaster.fieldWorkshop"));
		giveArtifact(defenderSideHero, ArtifactID::FIRST_AID_TENT, ArtifactPosition::MACH3);
		const auto towns = gameState()->getPlayerState(PlayerColor(1))->getTowns();
		ASSERT_EQ(towns.size(), 1u);
		for(const auto building : {BuildingID::FORT, BuildingID::CITADEL, BuildingID::CASTLE})
			if(!towns.front()->hasBuilt(building))
				ASSERT_TRUE(gameHandler->buildStructure(towns.front()->id, building, true));
		gameState()->getMap().storeGovernorDevelopment(towns.front()->id, developmentLevel);
		ASSERT_NO_FATAL_FAILURE(startBattle(towns.front()));
		for(const auto & stack : battle()->stacks)
			if(stack->isFirstAidTent() && stack->unitSide() == BattleSide::DEFENDER)
				tent = stack.get();
		ASSERT_NE(tent, nullptr);
		ASSERT_NO_FATAL_FAILURE(beginCombat());
		BattleSetActiveStack activate;
		activate.battleID = battle()->getBattleID();
		activate.stack = tent->unitId();
		activate.reason = BattleUnitTurnReason::TURN_QUEUE;
		gameHandler->sendAndApply(activate);
	}
};
}

TEST_F(GovernorFortificationTest, CompletedDevelopmentReinforcesExistingWallsAndGateOnly)
{
	ASSERT_NO_FATAL_FAILURE(prepare(1));
	EXPECT_EQ(battle()->getWallStructuralMaximumHP(EWallPart::BOTTOM_WALL), 350);
	EXPECT_EQ(battle()->getWallStructuralMaximumHP(EWallPart::GATE), 500);
	EXPECT_EQ(battle()->getWallStructuralMaximumHP(EWallPart::KEEP), 350);
	EXPECT_EQ(battle()->getWallStructuralMaximumHP(EWallPart::BOTTOM_TOWER), 350);
	battle()->setWallStructuralHP(EWallPart::BOTTOM_WALL, 10000);
	EXPECT_EQ(battle()->getWallStructuralHP(EWallPart::BOTTOM_WALL), 350);
	battle()->setWallStructuralHP(EWallPart::BOTTOM_WALL, 175);
	EXPECT_EQ(battle()->getWallState(EWallPart::BOTTOM_WALL), EWallState::DAMAGED);
	battle()->setWallStructuralHP(EWallPart::BOTTOM_WALL, 176);
	EXPECT_EQ(battle()->getWallState(EWallPart::BOTTOM_WALL), EWallState::INTACT);
}

TEST_F(GovernorFortificationTest, RestoredBattleDescriptorRepairsWallAndGateToTheirSavedDevelopedMaximum)
{
	ASSERT_NO_FATAL_FAILURE(prepare(2));
	const auto tentId = tent->unitId();
	for(const auto part : {EWallPart::BOTTOM_WALL, EWallPart::GATE})
		battle()->setWallStructuralHP(part, battle()->getWallStructuralMaximumHP(part) - 25);
	auto restored = std::make_shared<CGameState>();
	restored->preInit(LIBRARY);
	restored->loadFromMemory(gameState()->saveToMemory());
	// World snapshots restore adventure state; BattleStart transports its own
	// detached battle descriptors and initializes them against that world.
	auto savedBattle = battleStartFixture::snapshot(*battle(), restored.get());
	ASSERT_NE(savedBattle, nullptr);
	ASSERT_NO_THROW(savedBattle->localInit());
	BattleStatePackVisitor visitor(*savedBattle);
	for(const auto part : {EWallPart::BOTTOM_WALL, EWallPart::GATE})
	{
		SCOPED_TRACE(static_cast<int>(part));
		const int maximum = part == EWallPart::GATE ? 550 : 400;
		EXPECT_EQ(savedBattle->getWallStructuralMaximumHP(part), maximum);
		const auto * healer = savedBattle->battleGetUnitByID(tentId);
		const auto preview = savedBattle->battleGetFirstAidStructureRepairPreview(healer, part);
		ASSERT_EQ(preview.expectedHP, maximum - 25);
		ASSERT_EQ(preview.replacementHP, maximum);
		BattleStructureRepaired repair;
		repair.battleID = savedBattle->getBattleID();
		repair.part = part;
		repair.healerID = tentId;
		repair.expectedHP = preview.expectedHP;
		repair.replacementHP = preview.replacementHP;
		EXPECT_NO_THROW(repair.visitTyped(visitor));
		EXPECT_EQ(savedBattle->getWallStructuralHP(part), maximum);
		EXPECT_EQ(savedBattle->battleGetFirstAidStructureRepairPreview(healer, part).repairedHP(), 0);
	}
	EXPECT_EQ(savedBattle->getWallStructuralMaximumHP(EWallPart::UPPER_TOWER), 350);
}

TEST(GovernorFortificationSerialization, MaximumSnapshotRoundTripsAndRejectsOlderWriterBeforePrefix)
{
	SiegeInfo source;
	source.canonicalStructuralHP = true;
	source.wallState[EWallPart::GATE] = EWallState::INTACT;
	source.wallState[EWallPart::BOTTOM_WALL] = EWallState::INTACT;
	source.initializeStructuralHP(100);
	CMemorySerializer wire;
	ASSERT_NO_THROW(source.serialize(wire.oser));
	SiegeInfo restored;
	ASSERT_NO_THROW(restored.serialize(wire.iser));
	EXPECT_EQ(restored.structuralMaximum(EWallPart::GATE), 550);
	EXPECT_EQ(restored.structuralMaximum(EWallPart::BOTTOM_WALL), 400);
	CMemorySerializer old;
	old.oser.version = ESerializationVersion::NEW_HORIZONS_GOVERNOR_RESEARCH;
	EXPECT_THROW(source.serialize(old.oser), std::runtime_error);
	EXPECT_TRUE(old.extractBuffer().empty());
	CMemorySerializer legacy;
	legacy.oser.version = legacy.iser.version = ESerializationVersion::NEW_HORIZONS_GOVERNOR_RESEARCH;
	source.structuralMaximumHP.clear();
	source.structuralHP[EWallPart::GATE] = 400;
	source.structuralHP[EWallPart::BOTTOM_WALL] = 300;
	ASSERT_NO_THROW(source.serialize(legacy.oser));
	ASSERT_NO_THROW(restored.serialize(legacy.iser));
	EXPECT_EQ(restored.structuralMaximum(EWallPart::GATE), 450);
	EXPECT_TRUE(restored.structuralMaximumHP.empty());
}

TEST(GovernorFortificationSerialization, DevelopedRepairPacketRejectsOlderWriterAndExcessiveHealth)
{
	BattleStructureRepaired repair;
	repair.battleID = BattleID(0);
	repair.part = EWallPart::GATE;
	repair.expectedHP = 525;
	repair.replacementHP = 550;
	CMemorySerializer wire;
	ASSERT_NO_THROW(repair.serialize(wire.oser));
	BattleStructureRepaired restored;
	ASSERT_NO_THROW(restored.serialize(wire.iser));
	EXPECT_EQ(restored.replacementHP, 550);
	CMemorySerializer old;
	old.oser.version = ESerializationVersion::NEW_HORIZONS_GOVERNOR_RESEARCH;
	EXPECT_THROW(repair.serialize(old.oser), std::runtime_error);
	EXPECT_TRUE(old.extractBuffer().empty());
	repair.replacementHP = SiegeInfo::MAX_GOVERNOR_STRUCTURAL_BONUS + 451;
	CMemorySerializer malformed;
	EXPECT_THROW(repair.serialize(malformed.oser), std::runtime_error);
	EXPECT_TRUE(malformed.extractBuffer().empty());
}
