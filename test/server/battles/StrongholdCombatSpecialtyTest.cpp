/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CastleSpecialtyFixture.h"
#include "../../../lib/battle/BattleAttackInfo.h"
#include "../../../lib/battle/NewHorizonsBloodrage.h"
#include "../../../lib/battle/NewHorizonsAttackControllers.h"
#include "../../../lib/battle/NewHorizonsStrongholdCombatSpecialties.h"
#include "../../../lib/entities/hero/NewHorizonsLearningSpecialties.h"
#include "../../../lib/entities/hero/NewHorizonsRevisedSpecialties.h"
#include "../../../lib/battle/StrongholdArmyCasualties.h"
#include "../../../lib/spells/AbilityCaster.h"
#include "../../../lib/spells/CSpell.h"
#include "../../../lib/spells/ISpellMechanics.h"
namespace
{
class StrongholdCombatSpecialtyTest : public CastleSpecialtyTest {};
}
TEST_F(StrongholdCombatSpecialtyTest, BattleHungryStartsWithEarnedChargesWithinBloodrageCap)
{
	ASSERT_NO_FATAL_FAILURE(specialist("core:cragHack", 20));
	attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode("new-horizons:bloodrage")),
		MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	EXPECT_EQ(newHorizonsStrongholdCombat::battleHungryCharges(attackerSideHero), 3);
	// Keep the original roster: arena() removes living stacks, which records
	// additional Bloodrage increments before its replacement units enter.
	ASSERT_NO_FATAL_FAILURE(startBattle());
	const auto & side = battle()->getSide(BattleSide::ATTACKER);
	EXPECT_EQ(side.bloodrageDamagePercent, 15);
	EXPECT_EQ(side.bloodrageCapPercent, 20);
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	EXPECT_EQ(side.bloodrageDamagePercent, 15);
	EXPECT_LE(side.bloodrageDamagePercent, side.bloodrageCapPercent);
}
TEST_F(StrongholdCombatSpecialtyTest, HistoricalCragHackHasNoBattleHungryCharges)
{
	stripped = {"battleHungry"};
	ASSERT_NO_FATAL_FAILURE(specialist("core:cragHack", 20));
	EXPECT_EQ(newHorizonsStrongholdCombat::battleHungryCharges(attackerSideHero), 0);
}
TEST_F(StrongholdCombatSpecialtyTest, ActualEnemyCasualtiesMarkTheirKillerForDessasArmy)
{
	ASSERT_NO_FATAL_FAILURE(specialist("core:dessa"));
	ASSERT_NO_FATAL_FAILURE(emptyField());
	auto * victim = place(BattleSide::ATTACKER, "core:pikeman", BattleHex(7, 5), 200, 100);
	auto * ally = place(BattleSide::ATTACKER, "core:goblin", BattleHex(6, 6), 100, 300);
	auto * killer = place(BattleSide::DEFENDER, "core:angel", BattleHex(8, 5), 3, 1000);
	ASSERT_TRUE(victim && ally && killer);
	effect(killer, Bonus(BonusDuration::ONE_BATTLE, BonusType::BLOCKS_RETALIATION, BonusSource::OTHER, 1, BonusSourceID()));
	ASSERT_NO_FATAL_FAILURE(beginCombat());
	ASSERT_NO_FATAL_FAILURE(activate(killer));
	const auto before = victim->getCount();
	EXPECT_DOUBLE_EQ(newHorizonsStrongholdCombat::vendettaMultiplier(*battle(), BattleAttackInfo(ally, killer, 0, false)), 1.0);
	ASSERT_TRUE(submit(BattleAction::makeMeleeAttack(killer, victim, killer->getPosition()), PlayerColor(1)));
	ASSERT_LT(victim->getCount(), before);
	EXPECT_DOUBLE_EQ(newHorizonsStrongholdCombat::vendettaMultiplier(*battle(), BattleAttackInfo(ally, killer, 0, false)), 1.1);
	EXPECT_DOUBLE_EQ(newHorizonsStrongholdCombat::vendettaMultiplier(*battle(), BattleAttackInfo(killer, ally, 0, false)), 1.0);
}
TEST_F(StrongholdCombatSpecialtyTest, SavedStrongmanIsOnePreciseCreatureFamilyDamageFactor)
{
	restored["strongman"]["basePercent"].Integer() = 15;
	restored["strongman"]["percentOfBasePerLevel"].Integer() = 3;
	ASSERT_NO_FATAL_FAILURE(specialist("core:terek", 11));
	ASSERT_NO_FATAL_FAILURE(emptyField());
	auto * behemoth = place(BattleSide::ATTACKER, "core:ancientBehemoth", BattleHex(4, 5), 4, 1000);
	auto * ogre = place(BattleSide::ATTACKER, "core:ogre", BattleHex(2, 2), 20, 500);
	auto * target = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(8, 5), 200, 100);
	ASSERT_TRUE(behemoth && ogre && target);
	EXPECT_NEAR(newHorizonsStrongholdCombat::strongmanMultiplier(*battle(), BattleAttackInfo(behemoth, target, 0, false)), 1.195, 1e-12);
	EXPECT_DOUBLE_EQ(newHorizonsStrongholdCombat::strongmanMultiplier(*battle(), BattleAttackInfo(ogre, target, 0, false)), 1.0);
}
TEST_F(StrongholdCombatSpecialtyTest, SpiritTeacherKeepsOnlyMentorAndPreservesHalfPercent)
{
	ASSERT_NO_FATAL_FAILURE(specialist("core:oris", 2));
	ASSERT_EQ(newHorizonsStrongholdCombat::spiritTeacherPermille(attackerSideHero), 275);
	const auto rule = newHorizonsHeroes::learningSpecialtyRules(attackerSideHero);
	ASSERT_TRUE(rule);
	EXPECT_EQ(rule->learning.percentPerLevel, 0);
	EXPECT_EQ(rule->learning.maximumPercent, 0);
	EXPECT_EQ(newHorizonsHeroes::mentorSpecialtyAward(attackerSideHero, 200), 255);
	EXPECT_EQ(newHorizonsStrongholdCombat::spiritTeacherAward(std::numeric_limits<int64_t>::max(), 750),
		std::numeric_limits<int64_t>::max());
}
TEST_F(StrongholdCombatSpecialtyTest, RetainedCoefficientsAndKrellionMasteryScaleWithLevel)
{
	ASSERT_NO_FATAL_FAILURE(specialist("core:krellion", 10));
	ASSERT_NO_FATAL_FAILURE(emptyField());
	auto * ogre = place(BattleSide::ATTACKER, "core:ogre", BattleHex(3, 5), 20, 1000);
	ASSERT_TRUE(ogre);
	EXPECT_EQ(newHorizonsAttackControllers::bloodlustLevel(*battle(), *ogre), 3);
	// Krellion's captured growth never enables another Stronghold hero's row.
	EXPECT_EQ(newHorizonsHeroes::levelScaledOrdinaryValue(*attackerSideHero, "goblinFrenzyDamagePercent", 50), 50);
	EXPECT_EQ(newHorizonsHeroes::levelScaledOrdinaryValue(*attackerSideHero, "heavyBatterySiegeTermBonusPercent", 25), 25);
	EXPECT_EQ(newHorizonsHeroes::levelScaledOrdinaryValue(*attackerSideHero, "stormWingsDefenseIgnorePercent", 25), 25);
}

TEST_F(StrongholdCombatSpecialtyTest, VendettaScalesAttributedCreatureSpellDamageButNotHeroSpells)
{
	ASSERT_NO_FATAL_FAILURE(specialist("core:dessa"));
	ASSERT_NO_FATAL_FAILURE(emptyField());
	auto * source = place(BattleSide::ATTACKER, "core:ogreMage", BattleHex(4, 5), 20, 1000);
	auto * target = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(8, 5), 200, 100);
	ASSERT_TRUE(source && target);
	spells::AbilityCaster ability(source, 3);
	spells::BattleCast plain(battle(), &ability, spells::Mode::PASSIVE, SpellID(SpellID::MAGIC_ARROW).toSpell());
	const auto ordinary = plain.getSpell()->battleMechanics(&plain)->adjustEffectValue(target);
	spells::BattleCast heroPlain(battle(), attackerSideHero, spells::Mode::HERO, SpellID(SpellID::MAGIC_ARROW).toSpell());
	const auto heroDamage = heroPlain.getSpell()->battleMechanics(&heroPlain)->adjustEffectValue(target);
	newHorizonsStrongholdCombat::ArmyCasualtyReceipt receipt;
	receipt.sourceSide = BattleSide::DEFENDER;
	receipt.targetSide = BattleSide::ATTACKER;
	receipt.sourceUnit = target->unitId();
	receipt.targetUnit = source->unitId();
	receipt.killedAmount = 1;
	newHorizonsStrongholdCombat::applyVendettaCasualties(*battle(), std::span(&receipt, 1));
	spells::BattleCast marked(battle(), &ability, spells::Mode::PASSIVE, SpellID(SpellID::MAGIC_ARROW).toSpell());
	EXPECT_EQ(marked.getSpell()->battleMechanics(&marked)->adjustEffectValue(target), ordinary + ordinary / 10);
	spells::BattleCast heroMarked(battle(), attackerSideHero, spells::Mode::HERO, SpellID(SpellID::MAGIC_ARROW).toSpell());
	EXPECT_EQ(heroMarked.getSpell()->battleMechanics(&heroMarked)->adjustEffectValue(target), heroDamage);
	EXPECT_EQ(newHorizonsStrongholdCombat::vendettaDamage(*battle(), *source, *target, 200), 220);
}
