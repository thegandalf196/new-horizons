/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
// Natural Venom, a Basic perk of Handling of Hazardous Beasts: poison the hero's creatures
// inflict is 25% stronger - a stored physical Poison's base damage, and Wyvern venom's loss and
// cap (10 / 30 becomes 12 / 37). Enemy poison is unchanged.
#include "StdInc.h"
#include "CastleSpecialtyFixture.h"
#include "../../../lib/CStack.h"
#include "../../../lib/battle/BattleAttackInfo.h"
#include "../../../lib/battle/NewHorizonsBeasts.h"
#include "../../../lib/battle/NewHorizonsSpecialtyProcs.h"
#include "../../../lib/battle/NewHorizonsToxicSting.h"
#include "../../../lib/battle/PhysicalPoison.h"
#include "../../../lib/bonuses/BonusParameters.h"

namespace newHorizonsNaturalVenomTest
{

namespace
{
const std::string BEASTS = "new-horizons:bulwarkOfTheMire";

class NewHorizonsNaturalVenomTest : public CastleSpecialtyTest
{
protected:
	void venomous(const char * hero)
	{
		ASSERT_NO_FATAL_FAILURE(specialist(hero, 1, false));
		ASSERT_NO_FATAL_FAILURE(emptyField());
		attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode(BEASTS)), 1, ChangeValueMode::ABSOLUTE);
		ASSERT_NO_FATAL_FAILURE(selectPerk(attackerSideHero, BEASTS, BEASTS + ".naturalVenom", MasteryLevel::BASIC));
	}

	static int64_t value(const std::vector<Bonus> & plan, BonusType type)
	{
		for(const auto & bonus : plan)
			if(bonus.type == type)
				return bonus.val;
		return 0;
	}
};
}

TEST_F(NewHorizonsNaturalVenomTest, WyvernVenomOfTheHerosCreaturesIsAQuarterStrongerAndTheEnemysIsNot)
{
	ASSERT_NO_FATAL_FAILURE(venomous("core:wystan"));
	auto * ours = place(BattleSide::ATTACKER, "core:wyvernMonarch", BattleHex(3, 5), 10, 50);
	auto * theirs = place(BattleSide::DEFENDER, "core:wyvernMonarch", BattleHex(10, 5), 10, 40);
	ASSERT_TRUE(ours && theirs);
	ASSERT_TRUE(hazardousBeasts::naturalVenom(*ours));
	ASSERT_FALSE(hazardousBeasts::naturalVenom(*theirs));
	ASSERT_NO_FATAL_FAILURE(beginCombat());

	const auto strong = newHorizonsSpecialtyProcs::poisonBonusPlan(*battle(), *ours, 3);
	EXPECT_EQ(value(strong, BonusType::POISON), 37);
	EXPECT_EQ(value(strong, BonusType::STACK_HEALTH), -12);
	for(const auto & bonus : strong)
	{
		ASSERT_NE(bonus.parameters, nullptr);
		EXPECT_EQ(bonus.parameters->toNumber(), 12) << "it ramps by the stronger loss";
		EXPECT_TRUE(newHorizonsSpecialtyProcs::isStrongWyvernPoison(&bonus));
	}
	const auto plain = newHorizonsSpecialtyProcs::poisonBonusPlan(*battle(), *theirs, 3);
	EXPECT_EQ(value(plain, BonusType::POISON), 30);
	EXPECT_EQ(value(plain, BonusType::STACK_HEALTH), -10);
}

TEST_F(NewHorizonsNaturalVenomTest, AStoredPoisonOfTheHerosCreaturesCarriesAQuarterMoreBaseDamage)
{
	ASSERT_NO_FATAL_FAILURE(venomous("core:synca"));
	auto * manticores = place(BattleSide::ATTACKER, "core:manticore", BattleHex(3, 5), 10, 50);
	auto * enemyManticores = place(BattleSide::DEFENDER, "core:manticore", BattleHex(10, 5), 10, 40);
	auto * pikemen = place(BattleSide::DEFENDER, "core:pikeman", BattleHex(4, 5), 50, 10);
	ASSERT_TRUE(manticores && enemyManticores && pikemen);
	ASSERT_NO_FATAL_FAILURE(beginCombat());

	BattleAttackInfo sting(manticores, pikemen, 0, false);
	const auto ours = newHorizonsToxicSting::prepare(*battle(), sting, 400);
	ASSERT_TRUE(ours.has_value()) << "Synca's Manticores sting";
	EXPECT_EQ(ours->baseDamage, physicalPoison::baseFromHealthLoss(400) * 125 / 100);
	EXPECT_EQ(hazardousBeasts::withNaturalVenom(*enemyManticores, 100), 100) << "the enemy's poison is unchanged";
	EXPECT_EQ(hazardousBeasts::withNaturalVenom(*manticores, 100), 125);
}
}
