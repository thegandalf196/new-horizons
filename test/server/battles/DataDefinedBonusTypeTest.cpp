/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "BattleTestFixture.h"

#include "../../../lib/CBonusTypeHandler.h"
#include "../../../lib/GameSettings.h"
#include "../../../lib/battle/BattleInfo.h"
#include "../../../lib/bonuses/Bonus.h"
#include "../../../lib/bonuses/BonusList.h"
#include "../../../lib/gameState/CGameState.h"
#include "../../../lib/serializer/CMemorySerializer.h"

// A bonus type defined in data (GARGOYLE) has no fixed number: it follows the
// last builtin type, so its number moves whenever a builtin type is appended.
// A save writes a bonus type as a number, so such a bonus must never be
// written. It is not: it lives on the creature type, which no save holds.
// This pins that for a battle with Gargoyles on both sides.

class DataDefinedBonusTypeTest : public BattleTestFixture
{
protected:
	static bool dataDefined(BonusType type)
	{
		return type >= BonusType::BUILTIN_BONUSES_COUNT;
	}
};

TEST_F(DataDefinedBonusTypeTest, ABattleWithGargoylesWritesNoBonusOfADataDefinedType)
{
	startGame();
	// Gargoyles in the hero's own army too: an army stack is what a save of the adventure map holds.
	attackerSideHero->setCreature(SlotID(5), creatureByName("core:stoneGargoyle"), 20);
	startBattle();
	const auto * stone = addStack(BattleSide::ATTACKER, creatureByName("core:stoneGargoyle"), BattleHex(leftHex), 10);
	const auto * obsidian = addStack(BattleSide::DEFENDER, creatureByName("core:obsidianGargoyle"), BattleHex(rightHex), 10);
	ASSERT_NE(stone, nullptr);
	ASSERT_NE(obsidian, nullptr);

	// The type exists, is data-defined, and both stacks carry it through their creature.
	BonusType gargoyle = BonusType::NONE;
	const auto carried = stone->getBonuses(Selector::all);
	for(const auto & bonus : *carried)
		if(dataDefined(bonus->type))
			gargoyle = bonus->type;
	ASSERT_NE(gargoyle, BonusType::NONE) << "no data-defined bonus type reaches a Gargoyle; the pin below would prove nothing";
	EXPECT_EQ(LIBRARY->bth->bonusToString(gargoyle), "GARGOYLE");
	EXPECT_TRUE(obsidian->hasBonusOfType(gargoyle));

	// What a save writes for a stack is its own list, and the Gargoyle nature is not in it.
	for(const auto * stack : {stone, obsidian})
		for(const auto & bonus : stack->getExportedBonusList())
			EXPECT_FALSE(dataDefined(bonus->type)) << LIBRARY->bth->bonusToString(bonus->type);

	const auto * armyStack = attackerSideHero->getStackPtr(SlotID(5));
	ASSERT_NE(armyStack, nullptr);
	EXPECT_TRUE(armyStack->hasBonusOfType(gargoyle));
	for(const auto & bonus : armyStack->getExportedBonusList())
		EXPECT_FALSE(dataDefined(bonus->type));
	// The whole game, as a save writes it. Nothing in it may throw or carry the type.
	CMemorySerializer whole;
	EXPECT_NO_THROW(whole.oser & *gameState());

	CMemorySerializer stream;
	stream.oser & *battle();
	BattleInfo restored(gameState().get());
	stream.iser & restored;
	for(const auto * original : {stone, obsidian})
	{
		const auto * stack = restored.getStack(static_cast<int>(original->unitId()), false);
		ASSERT_NE(stack, nullptr);
		for(const auto & bonus : stack->getExportedBonusList())
			EXPECT_FALSE(dataDefined(bonus->type));
	}
}
