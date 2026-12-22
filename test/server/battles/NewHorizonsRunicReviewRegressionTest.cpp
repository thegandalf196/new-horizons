/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "RunicReflectionFixture.h"

TEST_F(NewHorizonsRunicReflectionCombatTest, HandOfFatePrimaryReturnsItsOwnShareOnceBesideTheSpill)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const SpellID spell(SpellID::decode("new-horizons:handOfFate"));
	attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode("new-horizons:chaosMagic")), 3, ChangeValueMode::ABSOLUTE);
	attackerSideHero->addSpellToSpellbook(spell);
	const auto ownHealth = casterArmy->getAvailableHealth(), nativeHealth = dwarf->getAvailableHealth();
	const auto mana = attackerSideHero->getManaAvailable();
	BattleAction action; action.actionType = EActionType::HERO_SPELL;
	action.side = BattleSide::ATTACKER; action.spell = spell; action.aimToUnit(dwarf);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action));
	constexpr int dealt = 45; // 70 less 35% Magic Resistance.
	EXPECT_EQ(dwarf->getAvailableHealth(), nativeHealth - dealt);
	// The only other stack takes the spill (half of what the primary took) and the return.
	EXPECT_EQ(casterArmy->getAvailableHealth(), ownHealth - dealt / 2 - (70 - dealt));
	EXPECT_EQ(attackerSideHero->getManaAvailable(), mana - 12);
	EXPECT_EQ(server.castsOf(spell).size(), 1u);
	EXPECT_EQ(battle()->getHeroActionAllowances(BattleSide::ATTACKER).remainingCounts(battle()->getRound()).heroActions, 0u);
}
