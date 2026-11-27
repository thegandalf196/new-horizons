/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CastleSpecialtyFixture.h"
#include "../../../lib/entities/hero/NewHorizonsConfluxSpellSpecialties.h"
#include "../../../lib/entities/hero/NewHorizonsSchoolSpellcraft.h"
#include "../../../lib/battle/NewHorizonsEarthsinger.h"
#include "../../../lib/battle/CObstacleInstance.h"
#include "../../../lib/networkPacks/SetStackEffect.h"
#include "../../../lib/serializer/CMemorySerializer.h"
#include "../../../lib/spells/CSpell.h"
#include "../../../lib/spells/ISpellMechanics.h"
namespace
{
class ConfluxSpellSpecialtiesTest : public CastleSpecialtyTest
{
protected:
	void arena(const char * hero, int level)
	{
		ASSERT_NO_FATAL_FAILURE(specialist(hero, level, false));
		ASSERT_NO_FATAL_FAILURE(emptyField());
		active = place(BattleSide::ATTACKER, "core:pikeman", BattleHex(1, 5), 100, 1000);
		enemy = place(BattleSide::DEFENDER, "core:halberdier", BattleHex(10, 5), 100, 100);
		ASSERT_TRUE(active && enemy);
		ASSERT_NO_FATAL_FAILURE(beginCombat());
		ASSERT_NO_FATAL_FAILURE(activate(active));
	}
	void wall()
	{
		ASSERT_NO_FATAL_FAILURE(book(attackerSideHero, SpellID::FIRE_WALL, "new-horizons:havocMagic"));
		BattleAction action;
		action.side = BattleSide::ATTACKER;
		action.actionType = EActionType::HERO_SPELL;
		action.spell = SpellID::FIRE_WALL;
		action.target.emplace_back(BattleHex(70));
		action.spellFireWallDirection = BattleHex::RIGHT;
		ASSERT_TRUE(submit(action));
	}
	const SpellCreatedObstacle * placedWall() const
	{
		for(const auto & obstacle : battle()->obstacles)
			if(obstacle->ID == SpellID::FIRE_WALL)
				if(const auto * result = dynamic_cast<const SpellCreatedObstacle *>(obstacle.get())) return result;
		return nullptr;
	}
	CStack * active = nullptr;
	CStack * enemy = nullptr;
};
}
TEST_F(ConfluxSpellSpecialtiesTest, LunaWallHasExtraRoundAndCapturedPowerScaling)
{
	arena("core:luna", 10);
	EXPECT_EQ(newHorizonsHeroes::confluxSpellPotencyPercent(attackerSideHero, SpellID::FIRE_WALL), 30);
	wall();
	const auto * obstacle = placedWall();
	ASSERT_TRUE(obstacle);
	EXPECT_EQ(obstacle->turnsRemaining, 4);
	EXPECT_TRUE(obstacle->damageSnapshot);
	EXPECT_GT(obstacle->minimalDamage, 0);
	attackerSideHero->level = 30;
	EXPECT_EQ(newHorizonsHeroes::confluxSpellPotencyPercent(attackerSideHero, SpellID::FIRE_WALL), 60);
}
TEST_F(ConfluxSpellSpecialtiesTest, HistoricalLunaKeepsOrdinaryWallDuration)
{
	stripped = {"wallOfFlame"};
	arena("core:luna", 10);
	EXPECT_EQ(newHorizonsHeroes::wallOfFlameExtraRounds(attackerSideHero), 0);
	wall();
	ASSERT_TRUE(placedWall());
	EXPECT_EQ(placedWall()->turnsRemaining, 3);
}
TEST_F(ConfluxSpellSpecialtiesTest, QuicksandHoldIsScopedToLabethaAndPersistsThroughTheExtraRound)
{
	arena("core:labetha", 1);
	SpellCreatedObstacle patch;
	patch.ID = SpellID::QUICKSAND;
	patch.casterSide = BattleSide::ATTACKER;
	newHorizonsEarthsinger::trap(*gameHandler->spellcastEnvironment(), *battle(), patch, *enemy);
	EXPECT_EQ(enemy->getMovementRange(), 0);
	auto local = battle()->getLocalSpellEffects(enemy->unitId());
	ASSERT_EQ(local.size(), 1);
	EXPECT_TRUE(newHorizonsEarthsinger::isQuicksandHold(&local.front()));
	EXPECT_EQ(local.front().turnsRemain, 2);
	CMemorySerializer memory;
	memory.oser & local;
	std::vector<Bonus> restored;
	memory.iser & restored;
	ASSERT_EQ(restored.size(), 1);
	EXPECT_EQ(restored.front().turnsRemain, 2);
	SetStackEffect reload;
	reload.battleID = BattleID(0);
	reload.toRemove.emplace_back(enemy->unitId(), local);
	reload.toAdd.emplace_back(enemy->unitId(), restored);
	gameHandler->sendAndApply(reload);
	BattleSetStackProperty unbind;
	unbind.battleID = BattleID(0);
	unbind.stackID = enemy->unitId();
	unbind.which = BattleSetStackProperty::UNBIND;
	gameHandler->sendAndApply(unbind);
	EXPECT_EQ(enemy->getMovementRange(), 0);
	BattleNextRound next;
	next.battleID = BattleID(0);
	gameHandler->sendAndApply(next);
	EXPECT_EQ(enemy->getMovementRange(), 0);
	gameHandler->sendAndApply(next);
	EXPECT_GT(enemy->getMovementRange(), 0);
}
TEST_F(ConfluxSpellSpecialtiesTest, ForeignQuicksandDoesNotBorrowLabethaHold)
{
	arena("core:labetha", 20);
	SpellCreatedObstacle patch;
	patch.ID = SpellID::QUICKSAND;
	patch.casterSide = BattleSide::DEFENDER;
	newHorizonsEarthsinger::trap(*gameHandler->spellcastEnvironment(), *battle(), patch, *enemy);
	EXPECT_GT(enemy->getMovementRange(), 0);
	EXPECT_EQ(newHorizonsHeroes::earthsingerQuicksandHoldRounds(attackerSideHero), 3);
	patch.casterSide = BattleSide::NONE;
	newHorizonsEarthsinger::trap(*gameHandler->spellcastEnvironment(), *battle(), patch, *enemy);
	EXPECT_GT(enemy->getMovementRange(), 0);
}
TEST_F(ConfluxSpellSpecialtiesTest, EarthsingerScalesBothSpellsButKeepsOtherSpellsOrdinary)
{
	arena("core:labetha", 10);
	EXPECT_EQ(newHorizonsHeroes::confluxSpellPotencyPercent(attackerSideHero, SpellID::EARTHQUAKE), 30);
	EXPECT_EQ(newHorizonsHeroes::confluxSpellPotencyPercent(attackerSideHero, SpellID::QUICKSAND), 30);
	EXPECT_EQ(newHorizonsHeroes::confluxSpellPotencyPercent(attackerSideHero, SpellID::FIREBALL), 0);
	EXPECT_EQ(newHorizonsHeroes::earthsingerQuicksandHoldRounds(attackerSideHero), 2);
}
