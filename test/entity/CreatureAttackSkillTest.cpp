/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"

#include "../../lib/bonuses/Bonus.h"
#include "../../lib/bonuses/CBonusSystemNode.h"
#include "../../lib/entities/creature/CreatureAttackSkill.h"
#include "../../lib/json/JsonNode.h"

// Data-free: the mechanism of the two creature Attack Skills on bare bonus nodes.

namespace
{
const CreatureID someCreature(7);

std::shared_ptr<Bonus> attackBonus(int value, BonusLimitEffect range, BonusValueType valueType = BonusValueType::ADDITIVE_VALUE)
{
	auto bonus = std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::PRIMARY_SKILL, BonusSource::OTHER, value,
		BonusSourceID(), BonusSubtypeID(PrimarySkill::ATTACK), valueType);
	bonus->effectRange = range;
	return bonus;
}

int32_t unqualifiedAttack(const CBonusSystemNode & node)
{
	return node.valOfBonuses(BonusType::PRIMARY_SKILL, BonusSubtypeID(PrimarySkill::ATTACK));
}
}

TEST(CreatureAttackSkillTest, EqualBaseReadsTheSameInBothModes)
{
	CBonusSystemNode definition(BonusNodeType::CREATURE);
	creatureAttackSkill::setBase(definition, someCreature, {9, 9});

	EXPECT_EQ(creatureAttackSkill::base(definition, false), 9);
	EXPECT_EQ(creatureAttackSkill::base(definition, true), 9);
	EXPECT_EQ(creatureAttackSkill::value(definition, false), 9);
	EXPECT_EQ(creatureAttackSkill::value(definition, true), 9);
}

TEST(CreatureAttackSkillTest, AReaderWithoutAModeWouldCountBothBases)
{
	// This is the trap the mode-aware readers exist to avoid; if this value ever
	// became 9, the two bases would no longer be separate bonuses.
	CBonusSystemNode definition(BonusNodeType::CREATURE);
	creatureAttackSkill::setBase(definition, someCreature, {9, 9});
	EXPECT_EQ(unqualifiedAttack(definition), 18);
}

TEST(CreatureAttackSkillTest, BasesAreIndependent)
{
	CBonusSystemNode definition(BonusNodeType::CREATURE);
	creatureAttackSkill::setBase(definition, someCreature, {3, 6});

	EXPECT_EQ(creatureAttackSkill::base(definition, false), 3);
	EXPECT_EQ(creatureAttackSkill::base(definition, true), 6);
	EXPECT_EQ(creatureAttackSkill::value(definition, false), 3);
	EXPECT_EQ(creatureAttackSkill::value(definition, true), 6);
}

TEST(CreatureAttackSkillTest, SettingTheBaseAgainUpdatesTheSameTwoBonuses)
{
	CBonusSystemNode definition(BonusNodeType::CREATURE);
	creatureAttackSkill::setBase(definition, someCreature, {3, 6});
	creatureAttackSkill::setBase(definition, someCreature, {5, 4});

	EXPECT_EQ(definition.getExportedBonusList().size(), 2u);
	EXPECT_EQ(creatureAttackSkill::base(definition, false), 5);
	EXPECT_EQ(creatureAttackSkill::base(definition, true), 4);
	for(const auto & bonus : definition.getExportedBonusList())
	{
		EXPECT_EQ(bonus->source, BonusSource::CREATURE_ABILITY);
		EXPECT_EQ(bonus->sid, BonusSourceID(someCreature));
		EXPECT_EQ(bonus->valType, BonusValueType::BASE_NUMBER);
		EXPECT_NE(bonus->effectRange, BonusLimitEffect::NO_LIMIT);
	}
}

TEST(CreatureAttackSkillTest, UnlimitedModifiersFeedBothSkillsAndLimitedOnesFeedOne)
{
	CBonusSystemNode definition(BonusNodeType::CREATURE);
	creatureAttackSkill::setBase(definition, someCreature, {10, 20});

	definition.addNewBonus(attackBonus(2, BonusLimitEffect::NO_LIMIT));
	EXPECT_EQ(creatureAttackSkill::value(definition, false), 12);
	EXPECT_EQ(creatureAttackSkill::value(definition, true), 22);

	definition.addNewBonus(attackBonus(5, BonusLimitEffect::ONLY_MELEE_FIGHT));
	EXPECT_EQ(creatureAttackSkill::value(definition, false), 17);
	EXPECT_EQ(creatureAttackSkill::value(definition, true), 22);

	definition.addNewBonus(attackBonus(7, BonusLimitEffect::ONLY_DISTANCE_FIGHT));
	EXPECT_EQ(creatureAttackSkill::value(definition, false), 17);
	EXPECT_EQ(creatureAttackSkill::value(definition, true), 29);

	// Modifiers from other sources never change what the definition itself declares.
	EXPECT_EQ(creatureAttackSkill::base(definition, false), 10);
	EXPECT_EQ(creatureAttackSkill::base(definition, true), 20);
}

TEST(CreatureAttackSkillTest, PercentageOfBaseUsesTheBaseOfItsOwnMode)
{
	CBonusSystemNode definition(BonusNodeType::CREATURE);
	creatureAttackSkill::setBase(definition, someCreature, {10, 20});
	definition.addNewBonus(attackBonus(50, BonusLimitEffect::NO_LIMIT, BonusValueType::PERCENT_TO_BASE));

	EXPECT_EQ(creatureAttackSkill::value(definition, false), 15);
	EXPECT_EQ(creatureAttackSkill::value(definition, true), 30);
}

TEST(CreatureAttackSkillTest, OtherStatisticsAreNotSelected)
{
	CBonusSystemNode definition(BonusNodeType::CREATURE);
	creatureAttackSkill::setBase(definition, someCreature, {4, 4});
	definition.addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::PRIMARY_SKILL, BonusSource::CREATURE_ABILITY, 30,
		BonusSourceID(someCreature), BonusSubtypeID(PrimarySkill::DEFENSE), BonusValueType::BASE_NUMBER));

	EXPECT_EQ(creatureAttackSkill::value(definition, false), 4);
	EXPECT_EQ(creatureAttackSkill::value(definition, true), 4);
	EXPECT_EQ(definition.valOfBonuses(BonusType::PRIMARY_SKILL, BonusSubtypeID(PrimarySkill::DEFENSE)), 30);
}

TEST(CreatureAttackSkillTest, JsonAttackStandsForWhicheverSkillIsNotNamed)
{
	JsonNode shorthand;
	shorthand["attack"].Integer() = 8;
	EXPECT_EQ(creatureAttackSkill::baseFromJson(shorthand), (creatureAttackSkill::Base{8, 8}));

	JsonNode rangedNamed = shorthand;
	rangedNamed["rangedAttack"].Integer() = 11;
	EXPECT_EQ(creatureAttackSkill::baseFromJson(rangedNamed), (creatureAttackSkill::Base{8, 11}));

	JsonNode meleeNamed = shorthand;
	meleeNamed["meleeAttack"].Integer() = 3;
	EXPECT_EQ(creatureAttackSkill::baseFromJson(meleeNamed), (creatureAttackSkill::Base{3, 8}));

	JsonNode bothNamed;
	bothNamed["meleeAttack"].Integer() = 3;
	bothNamed["rangedAttack"].Integer() = 6;
	EXPECT_EQ(creatureAttackSkill::baseFromJson(bothNamed), (creatureAttackSkill::Base{3, 6}));

	bothNamed["attack"].Integer() = 99;
	EXPECT_EQ(creatureAttackSkill::baseFromJson(bothNamed), (creatureAttackSkill::Base{3, 6}));

	// A named zero is a value, not an omission.
	JsonNode zero = shorthand;
	zero["rangedAttack"].Integer() = 0;
	EXPECT_EQ(creatureAttackSkill::baseFromJson(zero), (creatureAttackSkill::Base{8, 0}));
}
