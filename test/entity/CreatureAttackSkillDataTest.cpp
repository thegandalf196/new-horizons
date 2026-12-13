/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../OriginalDataRequirement.h"

#include "../../lib/CCreatureHandler.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/bonuses/Bonus.h"
#include "../../lib/entities/creature/CreatureAttackSkill.h"
#include "../../lib/mapObjects/army/CStackInstance.h"

// With data: every installed creature, after the Attack Skill was split into a
// melee and a ranged base bonus. A reader that forgot the mode would report the
// two bases added together, which no check on a single creature would notice.
// Nothing here names a creature's numbers, so balance changes do not touch this
// file; the numbers themselves are compared by AttackDamageParityTable.

namespace
{
class CreatureAttackSkillDataTest : public vcmiTestData::OriginalDataTest
{
protected:
	static int32_t ownBaseBonuses(const CCreature & creature, BonusLimitEffect range)
	{
		int32_t count = 0;
		for(const auto & bonus : creature.getExportedBonusList())
			if(bonus->type == BonusType::PRIMARY_SKILL && bonus->subtype == BonusSubtypeID(PrimarySkill::ATTACK)
				&& bonus->source == BonusSource::CREATURE_ABILITY && bonus->sid == BonusSourceID(creature.getId())
				&& bonus->valType == BonusValueType::BASE_NUMBER && bonus->effectRange == range)
				++count;
		return count;
	}

	static int32_t attackBonuses(const CCreature & creature)
	{
		int32_t count = 0;
		for(const auto & bonus : creature.getExportedBonusList())
			if(bonus->type == BonusType::PRIMARY_SKILL && bonus->subtype == BonusSubtypeID(PrimarySkill::ATTACK))
				++count;
		return count;
	}

	/// The one base bonus of that mode, read without any selector of the module under test.
	static int32_t declaredBase(const CCreature & creature, BonusLimitEffect range)
	{
		for(const auto & bonus : creature.getExportedBonusList())
			if(bonus->type == BonusType::PRIMARY_SKILL && bonus->subtype == BonusSubtypeID(PrimarySkill::ATTACK)
				&& bonus->source == BonusSource::CREATURE_ABILITY && bonus->valType == BonusValueType::BASE_NUMBER && bonus->effectRange == range)
				return bonus->val;
		return -1;
	}
};
}

TEST_F(CreatureAttackSkillDataTest, EveryCreatureDeclaresOneBasePerMode)
{
	size_t checked = 0;
	for(const auto & creature : LIBRARY->creh->objects)
	{
		if(!creature)
			continue;
		++checked;
		SCOPED_TRACE(creature->getJsonKey());
		EXPECT_EQ(ownBaseBonuses(*creature, BonusLimitEffect::ONLY_MELEE_FIGHT), 1);
		EXPECT_EQ(ownBaseBonuses(*creature, BonusLimitEffect::ONLY_DISTANCE_FIGHT), 1);
		EXPECT_EQ(ownBaseBonuses(*creature, BonusLimitEffect::NO_LIMIT), 0);
	}
	EXPECT_GT(checked, 100u);
}

TEST_F(CreatureAttackSkillDataTest, EveryReadoutOfACreatureShowsTheBaseOfItsOwnMode)
{
	size_t checked = 0;
	size_t plain = 0;
	for(const auto & creature : LIBRARY->creh->objects)
	{
		if(!creature)
			continue;
		++checked;
		SCOPED_TRACE(creature->getJsonKey());
		// What the definition contributes in each mode. For nearly every creature
		// that is the declared base; an ability of its own may change it (the
		// arrow tower's Attack is always zero).
		const int32_t melee = creature->getBaseMeleeAttack();
		const int32_t ranged = creature->getBaseRangedAttack();
		if(attackBonuses(*creature) == 2)
		{
			EXPECT_EQ(melee, declaredBase(*creature, BonusLimitEffect::ONLY_MELEE_FIGHT));
			EXPECT_EQ(ranged, declaredBase(*creature, BonusLimitEffect::ONLY_DISTANCE_FIGHT));
			++plain;
		}
		// The creature definition, as recruitment cards and the creature window read it.
		EXPECT_EQ(creature->getAttack(false), melee);
		EXPECT_EQ(creature->getAttack(true), ranged);
		// An army stack without a hero, as the army screen and the encyclopedia read it.
		const CStackInstance stack(nullptr, creature->getId(), 1, true);
		EXPECT_EQ(stack.getAttack(false), melee);
		EXPECT_EQ(stack.getAttack(true), ranged);
	}
	EXPECT_GT(checked, 100u);
	EXPECT_GT(plain, 100u);
}

TEST_F(CreatureAttackSkillDataTest, ACreatureMayNameTwoDifferentSkillsWithoutTheShorthand)
{
	const auto find = [](const std::string & key) -> const CCreature *
	{
		for(const auto & creature : LIBRARY->creh->objects)
			if(creature && creature->getJsonKey() == key)
				return creature.get();
		return nullptr;
	};
	const auto * rangedHigh = find("vcmi-test:testAttackSkillsRangedHigh");
	const auto * meleeHigh = find("vcmi-test:testAttackSkillsMeleeHigh");
	if(!rangedHigh || !meleeHigh)
		GTEST_SKIP() << "the vcmi-test mod is not installed";

	EXPECT_EQ(rangedHigh->getAttack(false), 4);
	EXPECT_EQ(rangedHigh->getAttack(true), 16);
	EXPECT_EQ(meleeHigh->getAttack(false), 16);
	EXPECT_EQ(meleeHigh->getAttack(true), 4);

	const CStackInstance stack(nullptr, rangedHigh->getId(), 1, true);
	EXPECT_EQ(stack.getAttack(false), 4);
	EXPECT_EQ(stack.getAttack(true), 16);
}

TEST_F(CreatureAttackSkillDataTest, OneValueGivenToACreatureDefinitionSetsBothSkills)
{
	// CCreature::addBonus knows nothing of attack modes; an Attack given through
	// it must not leave the ranged base behind.
	CCreature definition;
	creatureAttackSkill::setBase(definition, definition.getId(), {3, 6});
	definition.addBonus(8, BonusType::PRIMARY_SKILL, BonusSubtypeID(PrimarySkill::ATTACK));

	EXPECT_EQ(definition.getBaseMeleeAttack(), 8);
	EXPECT_EQ(definition.getBaseRangedAttack(), 8);
	EXPECT_EQ(definition.getAttack(false), 8);
	EXPECT_EQ(definition.getAttack(true), 8);
}
