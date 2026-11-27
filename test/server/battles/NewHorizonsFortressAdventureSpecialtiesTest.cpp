/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CastleSpecialtyFixture.h"
#include "../../../lib/entities/hero/NewHorizonsFortressAdventureSpecialties.h"
#include "../../../lib/pathfinder/NewHorizonsMovementBonuses.h"
#include "../../../lib/callback/GameRandomizer.h"
#include "../../../server/battles/BattleResultProcessor.h"
namespace
{
class FortressAdventureSpecialtiesTest : public CastleSpecialtyTest {};
}
TEST_F(FortressAdventureSpecialtiesTest, WindWitchSpeedScalesAtFifteen)
{
	specialist("core:voy", 1, false);
	EXPECT_EQ(newHorizonsHeroes::windWitchSpeed(attackerSideHero), 1);
	attackerSideHero->level = 14;
	EXPECT_EQ(newHorizonsHeroes::windWitchSpeed(attackerSideHero), 1);
	attackerSideHero->level = 15;
	EXPECT_EQ(newHorizonsHeroes::windWitchSpeed(attackerSideHero), 2);
	EXPECT_EQ(newHorizonsHeroes::windWitchSeaMovementPercent(attackerSideHero), 20);
	startBattle();
	for(const auto * stack : battle()->battleGetAllStacks())
		if(stack->unitSide() == BattleSide::ATTACKER && stack->unitSlot().validSlot())
		{
			const auto held = stack->getBonusesOfType(BonusType::STACKS_SPEED);
			EXPECT_TRUE(std::ranges::any_of(*held, [](const auto & bonus)
				{ return bonus->stacking == "new-horizons:fortress-specialty:wind-witch" && bonus->val == 2; }));
		}
}
TEST_F(FortressAdventureSpecialtiesTest, WindWitchSeaBonusDoesNotEnterLandCalculation)
{
	specialist("core:voy", 1, false);
	const auto sea = newHorizonsMovement::currentDailyMovementBreakdown(attackerSideHero, true);
	const auto land = newHorizonsMovement::currentDailyMovementBreakdown(attackerSideHero, false);
	ASSERT_TRUE(sea && land);
	attackerSideHero->setHeroType(HeroTypeID(HeroTypeID::decode("core:rosic")));
	const auto controlSea = newHorizonsMovement::currentDailyMovementBreakdown(attackerSideHero, true);
	const auto controlLand = newHorizonsMovement::currentDailyMovementBreakdown(attackerSideHero, false);
	ASSERT_TRUE(controlSea && controlLand);
	EXPECT_EQ(sea->percentageToBase - controlSea->percentageToBase, 20);
	EXPECT_EQ(land->limit, controlLand->limit);
}
TEST_F(FortressAdventureSpecialtiesTest, MendingRoundsPerStackAndExcludesNonliving)
{
	specialist("core:verdish", 1, false);
	const auto gnoll = creatureByName("core:gnoll");
	EXPECT_EQ(newHorizonsHeroes::mendingRestoredCreatures(attackerSideHero, gnoll, 100, 0), 5);
	EXPECT_EQ(newHorizonsHeroes::mendingRestoredCreatures(attackerSideHero, gnoll, 19, 0), 0);
	EXPECT_EQ(newHorizonsHeroes::mendingRestoredCreatures(attackerSideHero, creatureByName("core:skeleton"), 100, 0), 0);
	EXPECT_EQ(newHorizonsHeroes::mendingRestoredCreatures(attackerSideHero, creatureByName("core:stoneGolem"), 100, 0), 0);
	attackerSideHero->level = 21;
	EXPECT_EQ(newHorizonsHeroes::mendingRestoredCreatures(attackerSideHero, gnoll, 100, 0), 15);
}
TEST_F(FortressAdventureSpecialtiesTest, MendingChangesOnlyWonCombatStrategicCasualties)
{
	specialist("core:verdish", 1, false);
	attackerSideHero->clearSlots();
	ASSERT_TRUE(attackerSideHero->setCreature(SlotID(0), creatureByName("core:gnoll"), 100));
	startBattle();
	CStack * troop = nullptr;
	for(auto * stack : battle()->getStacksIf([](const CStack *) { return true; }))
		if(stack->unitSide() == BattleSide::ATTACKER && stack->unitSlot() == SlotID(0))
			troop = const_cast<CStack *>(stack);
	ASSERT_TRUE(troop);
	injure(troop, 50LL * troop->getMaxHealth());
	const auto liveBefore = troop->save();
	CasualtiesAfterBattle ordinary(*battle(), BattleSide::ATTACKER, false);
	CasualtiesAfterBattle mending(*battle(), BattleSide::ATTACKER, true);
	ASSERT_EQ(ordinary.newStackCounts.size(), 1);
	ASSERT_EQ(mending.newStackCounts.size(), 1);
	EXPECT_EQ(ordinary.newStackCounts.front().second, 50);
	EXPECT_EQ(mending.newStackCounts.front().second, 52);
	EXPECT_EQ(troop->save(), liveBefore);
}
TEST_F(FortressAdventureSpecialtiesTest, MendingDoesNotRestoreIntoAReplacedStrategicSlot)
{
	ASSERT_NO_FATAL_FAILURE(specialist("core:verdish", 1, false));
	attackerSideHero->clearSlots();
	ASSERT_TRUE(attackerSideHero->setCreature(SlotID(0), creatureByName("core:gnoll"), 100));
	ASSERT_NO_FATAL_FAILURE(startBattle());
	CStack * troop = nullptr;
	for(auto * stack : battle()->getStacksIf([](const CStack *) { return true; }))
		if(stack->unitSide() == BattleSide::ATTACKER && stack->unitSlot() == SlotID(0))
			troop = const_cast<CStack *>(stack);
	ASSERT_TRUE(troop);
	injure(troop, 50LL * troop->getMaxHealth());
	// Retain the original allocation while replacing the slot with a different army identity.
	auto original = attackerSideHero->detachStack(SlotID(0));
	ASSERT_TRUE(original);
	ASSERT_TRUE(attackerSideHero->setCreature(SlotID(0), creatureByName("core:gnoll"), 200));
	CasualtiesAfterBattle ordinary(*battle(), BattleSide::ATTACKER, false);
	CasualtiesAfterBattle replaced(*battle(), BattleSide::ATTACKER, true);
	ASSERT_EQ(ordinary.newStackCounts.size(), 1);
	ASSERT_EQ(replaced.newStackCounts.size(), 1);
	EXPECT_EQ(replaced.newStackCounts.front().second, ordinary.newStackCounts.front().second);
	attackerSideHero->setStackType(SlotID(0), creatureByName("core:pikeman"));
	CasualtiesAfterBattle differentType(*battle(), BattleSide::ATTACKER, true);
	ASSERT_EQ(differentType.newStackCounts.size(), 1);
	EXPECT_EQ(differentType.newStackCounts.front().second, ordinary.newStackCounts.front().second);
	auto replacement = attackerSideHero->detachStack(SlotID(0));
	original->setType(creatureByName("core:pikeman"));
	attackerSideHero->putStack(SlotID(0), std::move(original));
	CasualtiesAfterBattle changedOriginalType(*battle(), BattleSide::ATTACKER, true);
	ASSERT_EQ(changedOriginalType.newStackCounts.size(), 1);
	EXPECT_EQ(changedOriginalType.newStackCounts.front().second, ordinary.newStackCounts.front().second);
}

TEST_F(FortressAdventureSpecialtiesTest, DiligentStudentAddsPermanentKnowledgeAtGainedLevelBoundary)
{
	specialist("core:tiva", 8, false);
	const auto before = attackerSideHero->getPrimaryGrowthView();
	ASSERT_TRUE(before);
	EXPECT_EQ(before->fixedSpecialtyGrowth[PrimarySkill::KNOWLEDGE], 2);
	auto gains = gameHandler->randomizer->rollPrimarySkillsForLevelup(attackerSideHero);
	EXPECT_EQ(gains[PrimarySkill::KNOWLEDGE], before->profile.growth[PrimarySkill::KNOWLEDGE] + 2);
	attackerSideHero->level = 9;
	const auto atTen = attackerSideHero->getPrimaryGrowthView();
	ASSERT_TRUE(atTen);
	EXPECT_EQ(atTen->fixedSpecialtyGrowth[PrimarySkill::KNOWLEDGE], 3);
	gains = gameHandler->randomizer->rollPrimarySkillsForLevelup(attackerSideHero);
	const auto baseKnowledge = attackerSideHero->getBasePrimarySkillValue(PrimarySkill::KNOWLEDGE);
	for(int i = 0; i < GameConstants::PRIMARY_SKILLS; ++i)
		attackerSideHero->setPrimarySkill(PrimarySkill(i), gains[i], ChangeValueMode::RELATIVE);
	attackerSideHero->levelUp(gains);
	EXPECT_EQ(attackerSideHero->getBasePrimarySkillValue(PrimarySkill::KNOWLEDGE), baseKnowledge + gains[PrimarySkill::KNOWLEDGE]);
	EXPECT_EQ(attackerSideHero->level, 10);
}
