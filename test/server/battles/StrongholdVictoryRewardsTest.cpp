/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CastleSpecialtyFixture.h"
#include "../../../lib/CPlayerState.h"
#include "../../../lib/battle/StrongholdArmyCasualties.h"
#include "../../../lib/entities/hero/NewHorizonsStrongholdSpecialties.h"
#include "../../../server/battles/StrongholdVictoryRewards.h"
#include "../../../lib/serializer/CMemorySerializer.h"

class StrongholdVictoryRewardsTest : public CastleSpecialtyTest
{
protected:
	void prepareSaurug()
	{
		ASSERT_NO_FATAL_FAILURE(specialist("core:saurug", 1, false));
		ASSERT_NO_FATAL_FAILURE(startBattle());
		for(const auto * unit : battle()->battleGetAllStacks())
		{
			if(unit->unitSide() == BattleSide::ATTACKER && unit->base)
				source = const_cast<CStack *>(unit);
			if(unit->unitSide() == BattleSide::DEFENDER && unit->base)
				target = const_cast<CStack *>(unit);
		}
		ASSERT_TRUE(source && target);
		beginCombat();
	}
	void destroy(CStack & victim, bool rebirth = false)
	{
		if(rebirth)
		{
			victim.addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::REBIRTH, BonusSource::OTHER, 100, BonusSourceID()));
			victim.addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::CASTS, BonusSource::OTHER, 1, BonusSourceID()));
		}
		BattleStackAttacked hit;
		hit.attackerID = source->unitId();
		hit.stackAttacked = victim.unitId();
		hit.damageAmount = victim.getAvailableHealth();
		auto state = victim.acquireState();
		CStack::prepareAttacked(hit, gameHandler->getRandomGenerator(), state, battle::DamageKind::UNCLASSIFIED, false, false);
		if(rebirth)
			ASSERT_TRUE(hit.willRebirth());
		StacksInjured pack;
		pack.battleID = battle()->getBattleID();
		pack.stacks.push_back(hit);
		gameHandler->sendAndApply(pack);
	}
	CStack * source = nullptr;
	CStack * target = nullptr;
};

TEST_F(StrongholdVictoryRewardsTest, SaurugCountsActualOriginalArmyKillsAndRewardsOnlyUpToLevelLimit)
{
	ASSERT_NO_FATAL_FAILURE(prepareSaurug());
	ASSERT_NO_FATAL_FAILURE(destroy(*target));
	EXPECT_EQ(newHorizonsStrongholdCombat::spoilsOfRageDestroyedStacks(*battle(), BattleSide::ATTACKER), 1);
	const auto before = gameState()->getPlayerState(PlayerColor(0))->resources[EGameResID::GEMS];
	newHorizonsStrongholdCombat::grantVictoryRewards(*gameHandler, attackerSideHero, 100);
	EXPECT_EQ(gameState()->getPlayerState(PlayerColor(0))->resources[EGameResID::GEMS], before + 2);
}

TEST_F(StrongholdVictoryRewardsTest, SummonsRebirthAndRemovalWithoutADamageReceiptGiveNoSpoils)
{
	ASSERT_NO_FATAL_FAILURE(prepareSaurug());
	EXPECT_EQ(newHorizonsStrongholdCombat::spoilsOfRageDestroyedStacks(*battle(), BattleSide::ATTACKER), 0);
	target->summoned = true;
	ASSERT_NO_FATAL_FAILURE(destroy(*target));
	EXPECT_EQ(newHorizonsStrongholdCombat::spoilsOfRageDestroyedStacks(*battle(), BattleSide::ATTACKER), 0);
	auto * reborn = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(15, 7), 1, 600);
	ASSERT_NE(reborn, nullptr);
	ASSERT_NO_FATAL_FAILURE(destroy(*reborn, true));
	EXPECT_EQ(newHorizonsStrongholdCombat::spoilsOfRageDestroyedStacks(*battle(), BattleSide::ATTACKER), 0);
	auto * withdrawn = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(15, 9), 1, 600);
	ASSERT_NE(withdrawn, nullptr);
	BattleUnitsChanged remove;
	remove.battleID = battle()->getBattleID();
	remove.changedStacks.emplace_back(withdrawn->unitId(), UnitChanges::EOperation::REMOVE);
	gameHandler->sendAndApply(remove);
	EXPECT_EQ(newHorizonsStrongholdCombat::spoilsOfRageDestroyedStacks(*battle(), BattleSide::ATTACKER), 0);
}

TEST_F(StrongholdVictoryRewardsTest, NativeRebirthCountsOnlyTheFinalDestructionOfAnOriginalStack)
{
	ASSERT_NO_FATAL_FAILURE(prepareSaurug());
	ASSERT_NO_FATAL_FAILURE(destroy(*target, true));
	ASSERT_TRUE(target->alive());
	EXPECT_EQ(newHorizonsStrongholdCombat::spoilsOfRageDestroyedStacks(*battle(), BattleSide::ATTACKER), 0);
	ASSERT_NO_FATAL_FAILURE(destroy(*target));
	ASSERT_FALSE(target->alive());
	EXPECT_EQ(newHorizonsStrongholdCombat::spoilsOfRageDestroyedStacks(*battle(), BattleSide::ATTACKER), 1);
}

TEST_F(StrongholdVictoryRewardsTest, MomentumKeepsHalfPercentAndSaveThenClearsOnTheNextCombatResult)
{
	ASSERT_NO_FATAL_FAILURE(specialist("core:gundula", 2, false));
	ASSERT_EQ(newHorizonsHeroes::victorsMomentumDamagePermille(attackerSideHero), 55);
	newHorizonsStrongholdCombat::grantVictoryRewards(*gameHandler, attackerSideHero, 0);
	EXPECT_EQ(attackerSideHero->valOfBonuses(BonusType::GENERAL_DAMAGE_PREMY_PERMILLE), 55);
	newHorizonsStrongholdCombat::grantVictoryRewards(*gameHandler, attackerSideHero, 0);
	EXPECT_EQ(attackerSideHero->valOfBonuses(BonusType::GENERAL_DAMAGE_PREMY_PERMILLE), 55);
	CGameState restored;
	restored.preInit(LIBRARY);
	restored.loadFromMemory(gameState()->saveToMemory());
	EXPECT_EQ(restored.getHero(attackerSideHero->id)->valOfBonuses(BonusType::GENERAL_DAMAGE_PREMY_PERMILLE), 55);
	startBattle();
	BattleResultAccepted accepted;
	accepted.battleID = battle()->getBattleID();
	accepted.heroResult[BattleSide::ATTACKER].heroID = attackerSideHero->id;
	accepted.heroResult[BattleSide::DEFENDER].heroID = defenderSideHero->id;
	accepted.heroResult[BattleSide::ATTACKER].armyID = attackerSideHero->id;
	accepted.heroResult[BattleSide::DEFENDER].armyID = defenderSideHero->id;
	accepted.winnerSide = BattleSide::DEFENDER;
	gameHandler->sendAndApply(accepted);
	EXPECT_EQ(attackerSideHero->valOfBonuses(BonusType::GENERAL_DAMAGE_PREMY_PERMILLE), 0);
}
