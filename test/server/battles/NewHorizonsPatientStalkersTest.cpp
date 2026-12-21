/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
// Patient Stalkers, an Expert perk of Handling of Hazardous Beasts: Fortress creatures Hold
// even after moving, so every Defend they make is a Holding stance.
#include "StdInc.h"
#include "HeroCommandFixture.h"
#include "../../../lib/battle/BeastAbility.h"
#include "../../../lib/battle/HoldingStance.h"
#include "../../../lib/modding/CModHandler.h"

namespace
{
class NewHorizonsPatientStalkersTest : public HeroCommandFixture
{
protected:
	void SetUp() override
	{
		HeroCommandFixture::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires curated New Horizons content";
	}

	void prepare()
	{
		startGame();
		startBattle();
		BattleUnitsChanged pack;
		pack.battleID = BattleID(0);
		for(const auto * unit : battle()->battleGetAllUnits(false))
			pack.changedStacks.emplace_back(unit->unitId(), UnitChanges::EOperation::REMOVE);
		if(!pack.changedStacks.empty())
			gameHandler->sendAndApply(pack);
		beginCombat();
	}

	CStack * place(BattleSide side, const char * key, BattleHex hex, bool stalker)
	{
		auto * stack = addStack(side, creatureByName(key), hex, 10);
		if(stack && stalker)
			stack->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::BEAST_ABILITY,
				BonusSource::OTHER, 100, BonusSourceID(),
				beastAbility::subtypeFor(beastAbility::Ability::PATIENT_STALKERS)));
		return stack;
	}

	void activate(const CStack * stack)
	{
		BattleSetActiveStack activation;
		activation.battleID = BattleID(0);
		activation.stack = stack->unitId();
		activation.reason = BattleUnitTurnReason::TURN_QUEUE;
		gameHandler->sendAndApply(activation);
	}

	bool act(const CStack * stack, const BattleAction & action)
	{
		return gameHandler->battles->makePlayerBattleAction(BattleID(0), battle()->sideToPlayer(stack->unitSide()), action);
	}
};
}

TEST_F(NewHorizonsPatientStalkersTest, TheRuleHoldsUnmovedUnitsAlwaysAndMovedOnesOnlyWithThePerk)
{
	prepare();
	auto * stalker = place(BattleSide::ATTACKER, "core:basilisk", BattleHex(2, 3), true);
	auto * plain = place(BattleSide::ATTACKER, "core:pikeman", BattleHex(2, 7), false);
	ASSERT_TRUE(stalker && plain);
	EXPECT_TRUE(holdingStance::holdsOnDefend(*stalker, false));
	EXPECT_TRUE(holdingStance::holdsOnDefend(*stalker, true));
	EXPECT_TRUE(holdingStance::holdsOnDefend(*plain, false));
	EXPECT_FALSE(holdingStance::holdsOnDefend(*plain, true));
}

TEST_F(NewHorizonsPatientStalkersTest, MovingThenDefendingHoldsForTheStalkerOnly)
{
	prepare();
	auto * stalker = place(BattleSide::ATTACKER, "core:basilisk", BattleHex(2, 3), true);
	auto * plain = place(BattleSide::ATTACKER, "core:pikeman", BattleHex(2, 7), false);
	auto * enemy = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(15, 9), false);
	ASSERT_TRUE(stalker && plain && enemy);

	activate(stalker);
	ASSERT_TRUE(act(stalker, BattleAction::makeMove(stalker, BattleHex(4, 3))));
	if(stalker->hasMovedThisActivation())
		ASSERT_TRUE(act(stalker, BattleAction::makeDefend(stalker)));
	EXPECT_TRUE(stalker->defended());
	EXPECT_TRUE(stalker->holding());

	activate(plain);
	ASSERT_TRUE(act(plain, BattleAction::makeMove(plain, BattleHex(4, 7))));
	if(plain->hasMovedThisActivation())
		ASSERT_TRUE(act(plain, BattleAction::makeDefend(plain)));
	EXPECT_TRUE(plain->defended());
	EXPECT_FALSE(plain->holding());
}

TEST_F(NewHorizonsPatientStalkersTest, AStalkerRootedAtItsStartingHexStillHolds)
{
	prepare();
	// A Dendroid Guard's attack of opportunity roots the mover where it stood; without the perk
	// that walk ends in a basic Defend (NewHorizonsOpportunityAttackTest), with it in Holding.
	// Enough Gnolls to survive the Guards' strike.
	auto * stalker = addStack(BattleSide::ATTACKER, creatureByName("core:gnoll"), BattleHex(5, 5), 100);
	ASSERT_TRUE(stalker);
	stalker->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::BEAST_ABILITY,
		BonusSource::OTHER, 100, BonusSourceID(), beastAbility::subtypeFor(beastAbility::Ability::PATIENT_STALKERS)));
	auto * dendroid = place(BattleSide::DEFENDER, "core:dendroidGuard", BattleHex(6, 5), false);
	ASSERT_TRUE(stalker && dendroid);
	const BattleHex start = stalker->getPosition();
	activate(stalker);
	ASSERT_TRUE(act(stalker, BattleAction::makeMove(stalker, BattleHex(3, 5))));
	ASSERT_TRUE(stalker->hasBonusOfType(BonusType::BIND_EFFECT));
	ASSERT_EQ(stalker->getPosition(), start);
	EXPECT_TRUE(stalker->defended());
	EXPECT_TRUE(stalker->holding());
}
