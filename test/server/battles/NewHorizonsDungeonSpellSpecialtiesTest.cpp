/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CastleSpecialtyFixture.h"
#include "../../../lib/entities/hero/NewHorizonsDungeonSpecialties.h"
#include "../../../lib/entities/hero/NewHorizonsSchoolSpellcraft.h"
#include "../../../lib/battle/NewHorizonsPlague.h"
#include "../../../lib/battle/NewHorizonsSoulChain.h"
#include "../../../lib/battle/NewHorizonsIronAndShadow.h"
#include "../../../lib/battle/BattleAttackInfo.h"
#include "../../../lib/spells/NewHorizonsMindtap.h"
#include "../../../lib/spells/ISpellMechanics.h"
#include "../../../lib/spells/CSpell.h"
namespace
{
class DungeonSpellSpecialtiesTest : public CastleSpecialtyTest
{
protected:
	void arena(const char * hero, int level)
	{
		ASSERT_NO_FATAL_FAILURE(specialist(hero, level, false));
		ASSERT_NO_FATAL_FAILURE(emptyField());
		active = place(BattleSide::ATTACKER, "core:pikeman", BattleHex(4, 5), 100, 1000);
		enemy = place(BattleSide::DEFENDER, "core:halberdier", BattleHex(9, 5), 1000, 100);
		ASSERT_TRUE(active && enemy);
		ASSERT_NO_FATAL_FAILURE(beginCombat());
		ASSERT_NO_FATAL_FAILURE(activate(active));
	}
	CStack * active = nullptr;
	CStack * enemy = nullptr;
};
}
TEST_F(DungeonSpellSpecialtiesTest, AlamarSpreadNeverSelectsHisOwnTroops)
{
	arena("core:alamar", 10);
	EXPECT_FALSE(newHorizonsPlague::isSpreadRecipientReceptive(*battle(), BattleSide::ATTACKER, active));
	EXPECT_TRUE(newHorizonsPlague::isSpreadRecipientReceptive(*battle(), BattleSide::ATTACKER, enemy));
	EXPECT_EQ(newHorizonsHeroes::plaguebearerDamagePercent(attackerSideHero), 30);
	attackerSideHero->level = 30;
	EXPECT_EQ(newHorizonsHeroes::plaguebearerDamagePercent(attackerSideHero), 60);
}
TEST_F(DungeonSpellSpecialtiesTest, JedditeAddsVictimsAndCapsEchoGrowth)
{
	arena("core:jeddite", 1);
	EXPECT_EQ(newHorizonsSoulChain::maximumTargets(*battle(), BattleSide::ATTACKER), 3);
	attackerSideHero->level = 5;
	EXPECT_EQ(newHorizonsSoulChain::maximumTargets(*battle(), BattleSide::ATTACKER), 4);
	attackerSideHero->level = 20;
	EXPECT_EQ(newHorizonsSoulChain::maximumTargets(*battle(), BattleSide::ATTACKER), 7);
	EXPECT_EQ(newHorizonsHeroes::soulBinderEchoPercent(attackerSideHero), 60);
}
TEST_F(DungeonSpellSpecialtiesTest, DeemerLearnsMeteorShowerAtTenAndSpellPolicyIsCaptured)
{
	specialist("core:deemer", 9, false);
	newHorizonsHeroes::learnStonefallSpells(*attackerSideHero);
	EXPECT_FALSE(attackerSideHero->spellbookContainsSpell(SpellID::METEOR_SHOWER));
	EXPECT_FALSE(newHorizonsHeroes::stonefallAllowsSpell(*attackerSideHero, SpellID::METEOR_SHOWER));
	attackerSideHero->level = 10;
	newHorizonsHeroes::learnStonefallSpells(*attackerSideHero);
	EXPECT_TRUE(attackerSideHero->spellbookContainsSpell(SpellID::METEOR_SHOWER));
	EXPECT_TRUE(newHorizonsHeroes::stonefallAllowsSpell(*attackerSideHero, SpellID::METEOR_SHOWER));
	EXPECT_EQ(newHorizonsHeroes::stonefallDamagePercent(attackerSideHero), 30);
}
TEST_F(DungeonSpellSpecialtiesTest, SephinrothThresholdPreservesHalfManaAndCombatCap)
{
	specialist("core:sephinroth", 2, false);
	EXPECT_EQ(newHorizonsHeroes::crystallizedManaCrystal(attackerSideHero, 19), 0);
	EXPECT_EQ(newHorizonsHeroes::crystallizedManaCrystal(attackerSideHero, 20), 1);
	EXPECT_EQ(newHorizonsHeroes::crystallizedManaCrystal(attackerSideHero, 39), 2);
	EXPECT_EQ(newHorizonsHeroes::crystallizedManaCrystal(attackerSideHero, std::numeric_limits<int64_t>::max()), 5);
	attackerSideHero->level = 30;
	EXPECT_EQ(newHorizonsHeroes::crystallizedManaCrystal(attackerSideHero, 49), 4);
	EXPECT_EQ(newHorizonsHeroes::crystallizedManaCrystal(attackerSideHero, 50), 5);
}
TEST_F(DungeonSpellSpecialtiesTest, MindtapRequiresKnownSpellAndUsesPaidCostWithoutChangingCaster)
{
	arena("core:geon", 1);
	attackerSideHero->addSpellToSpellbook(SpellID::FIREBALL);
	attackerSideHero->setNormalSpellPoints(0);
	const auto enemyMana = defenderSideHero->getManaAvailable();
	newHorizonsMindtap::apply(*gameHandler->spellcastEnvironment(), *battle(), BattleSide::DEFENDER, SpellID::FIREBALL, 7);
	EXPECT_EQ(attackerSideHero->getNormalSpellPoints(), 1);
	EXPECT_EQ(defenderSideHero->getManaAvailable(), enemyMana);
	newHorizonsMindtap::apply(*gameHandler->spellcastEnvironment(), *battle(), BattleSide::DEFENDER, SpellID::FIREBALL, 0);
	EXPECT_EQ(attackerSideHero->getNormalSpellPoints(), 1);
}
TEST_F(DungeonSpellSpecialtiesTest, DarkstornMarksOnlyEnemyPhysicalDamageUntilRoundEnd)
{
	arena("core:darkstorn", 10);
	ASSERT_NO_FATAL_FAILURE(book(attackerSideHero, SpellID::CURSE, "new-horizons:shadowMagic"));
	BattleAttackInfo attack(active, enemy, 0, false);
	EXPECT_DOUBLE_EQ(newHorizonsIronAndShadow::attackDamageMultiplier(*battle(), attack), 1.0);
	ASSERT_TRUE(submit(spellAt(BattleSide::ATTACKER, SpellID::CURSE, enemy)));
	EXPECT_DOUBLE_EQ(newHorizonsIronAndShadow::attackDamageMultiplier(*battle(), attack), 1.19);
	attack.physicalDamage = false;
	EXPECT_DOUBLE_EQ(newHorizonsIronAndShadow::attackDamageMultiplier(*battle(), attack), 1.0);
}
