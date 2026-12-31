/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HeroCommandFixture.h"
#include "../../../client/windows/MachineDamagePresentation.h"
#include "../../../lib/CCreatureHandler.h"
#include "../../../lib/CPlayerState.h"
#include "../../../lib/battle/BattleAttackInfo.h"
#include "../../../lib/bonuses/Limiters.h"
#include "../../../lib/entities/hero/NewHorizonsPrimaryGrowth.h"
#include <cmath>

/// A hero's creatures receive its Attack and Defense point for point, and nothing else of it.
class HeroAttributesOfCreaturesTest : public HeroCommandFixture
{
protected:
	static void setAttributes(CGHeroInstance * hero, int attack, int defense, int power = 0, int knowledge = 0)
	{
		hero->setPrimarySkill(PrimarySkill::ATTACK, attack, ChangeValueMode::ABSOLUTE);
		hero->setPrimarySkill(PrimarySkill::DEFENSE, defense, ChangeValueMode::ABSOLUTE);
		hero->setPrimarySkill(PrimarySkill::SPELL_POWER, power, ChangeValueMode::ABSOLUTE);
		hero->setPrimarySkill(PrimarySkill::KNOWLEDGE, knowledge, ChangeValueMode::ABSOLUTE);
	}
	static void expectAdded(const CStack & unit, int attack, int defense)
	{
		expectAdded(unit, *unit.unitType(), attack, defense);
	}
	static void expectAdded(const CStackInstance & unit, int attack, int defense)
	{
		expectAdded(unit, *unit.getType(), attack, defense);
	}
	static void expectAdded(const AFactionMember & unit, const Creature & type, int attack, int defense)
	{
		EXPECT_EQ(unit.getAttack(false), type.getBaseMeleeAttack() + attack);
		EXPECT_EQ(unit.getAttack(true), type.getBaseRangedAttack() + attack);
		EXPECT_EQ(unit.getDefense(false), type.getBaseDefense() + defense);
	}
	int64_t damage(const CStack * attacker, const CStack * defender) const
	{
		return battle()->calculateDmgRange(BattleAttackInfo(attacker, defender, 0, false)).damage.min;
	}
};

TEST_F(HeroAttributesOfCreaturesTest, AMagicHeroWithoutAttackAndDefenseChangesNothing)
{
	prepareCommands();
	ASSERT_TRUE(attackerSideHero->usesPrimaryGrowth());
	setAttributes(attackerSideHero, 0, 0, 12, 15);
	auto * shooters = addStack(BattleSide::ATTACKER, creatureByName("masterGremlin"), BattleHex(70), 100);
	expectAdded(*shooters, 0, 0);
	EXPECT_DOUBLE_EQ(attackerSideHero->getArmyAttributeStrength(), 1.0);
}

TEST_F(HeroAttributesOfCreaturesTest, AMightHeroAddsItsPointsToEveryCreatureOfTheBattle)
{
	prepareCommands();
	setAttributes(attackerSideHero, 6, 4);
	auto * shooters = addStack(BattleSide::ATTACKER, creatureByName("masterGremlin"), BattleHex(70), 100);
	auto * enemy = addStack(BattleSide::DEFENDER, creatureByName("masterGremlin"), BattleHex(71), 100);
	expectAdded(*shooters, 6, 4);
	expectAdded(*enemy, 0, 0);
	// The creatures that came with the armies stand on their native terrain, so they are compared with each other.
	const auto expectAhead = [](const AFactionMember & ours, const AFactionMember & theirs)
	{
		EXPECT_EQ(ours.getAttack(false), theirs.getAttack(false) + 6);
		EXPECT_EQ(ours.getAttack(true), theirs.getAttack(true) + 6);
		EXPECT_EQ(ours.getDefense(false), theirs.getDefense(false) + 4);
	};
	const auto fielded = [this](BattleSide side)
	{
		return battle()->battleGetStacksIf([side](const CStack * unit) { return unit->unitSide() == side && unit->unitSlot() == SlotID(0); });
	};
	const auto ours = fielded(BattleSide::ATTACKER);
	const auto theirs = fielded(BattleSide::DEFENDER);
	ASSERT_EQ(ours.size(), 1u);
	ASSERT_EQ(theirs.size(), 1u);
	expectAhead(*ours.front(), *theirs.front());
	expectAhead(*attackerSideHero->getStackPtr(SlotID(0)), *defenderSideHero->getStackPtr(SlotID(0)));

	// The hero's points work live, in the damage as in the shown numbers.
	setAttributes(attackerSideHero, 0, 0);
	const auto plainDealt = damage(shooters, enemy);
	const auto plainTaken = damage(enemy, shooters);
	setAttributes(attackerSideHero, 10, 10);
	EXPECT_GT(damage(shooters, enemy), plainDealt);
	EXPECT_LT(damage(enemy, shooters), plainTaken);
	setAttributes(defenderSideHero, 10, 10);
	EXPECT_EQ(damage(shooters, enemy), plainDealt) << "Equal heroes cancel out";
	EXPECT_EQ(damage(enemy, shooters), plainTaken);
}

TEST_F(HeroAttributesOfCreaturesTest, AnArtifactAndACreatureSpecialtyCountOnce)
{
	startGame();
	setAttributes(attackerSideHero, 3, 2);
	giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode("core:titansGladius")), ArtifactPosition::RIGHT_HAND);
	const int withBlade = attackerSideHero->getPrimSkillLevel(PrimarySkill::ATTACK);
	const int defense = attackerSideHero->getPrimSkillLevel(PrimarySkill::DEFENSE);
	ASSERT_GT(withBlade, 3);
	ASSERT_LT(defense, 2);
	expectAdded(*attackerSideHero->getStackPtr(SlotID(0)), withBlade, defense);

	auto specialty = std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::PRIMARY_SKILL, BonusSource::HERO_SPECIAL,
		5, BonusSourceID(attackerSideHero->getHeroTypeID()), BonusSubtypeID(PrimarySkill::ATTACK));
	specialty->limiter = std::make_shared<CCreatureTypeLimiter>(*CreatureID(0).toCreature(), true);
	attackerSideHero->addNewBonus(specialty);
	EXPECT_EQ(attackerSideHero->getPrimSkillLevel(PrimarySkill::ATTACK), withBlade);
	expectAdded(*attackerSideHero->getStackPtr(SlotID(0)), withBlade + 5, defense);
}

TEST_F(HeroAttributesOfCreaturesTest, TheStrengthEstimateFollowsTheSamePoints)
{
	startGame();
	setAttributes(attackerSideHero, 0, 0);
	const double plain = attackerSideHero->getFightingStrength();
	setAttributes(attackerSideHero, 8, 4);
	EXPECT_DOUBLE_EQ(attackerSideHero->getArmyAttributeStrength(), std::sqrt(1.4 * 1.2));
	EXPECT_GE(attackerSideHero->getFightingStrength(), plain * attackerSideHero->getArmyAttributeStrength() * 0.999)
		<< "Orders come on top of the creatures' share";
}

TEST_F(HeroAttributesOfCreaturesTest, AWarMachineShowsTheDamageThatItsSiegeRatingSets)
{
	prepareCommands();
	setAttributes(attackerSideHero, 6, 4);
	auto * ballista = addStack(BattleSide::ATTACKER, CreatureID(CreatureID::BALLISTA), BattleHex(70), 1);
	expectAdded(*ballista, 6, 4);
	ASSERT_TRUE(attackerSideHero->getSiegeCapabilities());
	EXPECT_EQ(machineDamagePresentation::multiplier(*ballista), 1);
}
