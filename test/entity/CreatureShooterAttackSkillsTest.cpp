/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../OriginalDataRequirement.h"

#include "../../lib/CCreatureHandler.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/mapObjects/army/CStackInstance.h"

// With data: the shooters' Melee and Ranged Attack from the New Horizons patch
// reach the creatures. The values are the Beta 23 balance sheet; a shooter has
// no fixed melee penalty, so its Melee Attack is the whole difference.

namespace
{
class CreatureShooterAttackSkillsTest : public vcmiTestData::OriginalDataTest
{
};

struct Expected
{
	const char * key;
	int32_t melee;
	int32_t ranged;
};
}

TEST_F(CreatureShooterAttackSkillsTest, ShootersCarryTheirOwnMeleeAndRangedAttack)
{
	const Expected rows[] = {
		{"archer", 0, 6}, {"magog", 0, 7}, {"halfling", 0, 4}, {"sharpshooter", 1, 12},
		{"airElemental", 2, 12}, {"orc", 4, 8}, {"cyclopKing", 13, 17}, {"titan", 24, 24},
		{"monk", 1, 12}, {"archMage", 4, 15}, {"lich", 1, 15}, {"powerLich", 1, 15}};
	for(const auto & row : rows)
	{
		SCOPED_TRACE(row.key);
		const CreatureID id(CreatureID::decode(std::string("core:") + row.key));
		ASSERT_TRUE(id.hasValue());
		const auto * creature = id.toCreature();
		ASSERT_NE(creature, nullptr);
		EXPECT_EQ(creature->getBaseMeleeAttack(), row.melee);
		EXPECT_EQ(creature->getBaseRangedAttack(), row.ranged);
		const CStackInstance stack(nullptr, creature->getId(), 1, true);
		EXPECT_EQ(stack.getAttack(false), row.melee);
		EXPECT_EQ(stack.getAttack(true), row.ranged);
	}
}

TEST_F(CreatureShooterAttackSkillsTest, NoCreatureWaivesAMeleePenaltyAnyMore)
{
	for(const auto & creature : LIBRARY->creh->objects)
		if(creature)
			EXPECT_FALSE(creature->hasBonusOfType(BonusType::NO_MELEE_PENALTY)) << creature->getJsonKey();
}
