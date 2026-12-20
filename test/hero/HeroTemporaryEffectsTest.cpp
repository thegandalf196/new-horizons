/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../../client/windows/HeroTemporaryEffects.h"
#include <limits>

TEST(HeroTemporaryEffects, PreciseOutgoingDamageKeepsTenthsAndSignedValues)
{
	const auto text = [](int value)
	{
		return heroTemporaryEffects::preciseOutgoingDamageText(BonusType::GENERAL_DAMAGE_PREMY_PERMILLE,
			BonusValueType::ADDITIVE_VALUE, value, false);
	};
	EXPECT_EQ(text(95), "+9.5% outgoing damage");
	EXPECT_EQ(text(55), "+5.5% outgoing damage");
	EXPECT_EQ(text(5), "+0.5% outgoing damage");
	EXPECT_EQ(text(100), "+10% outgoing damage");
	EXPECT_EQ(text(0), "+0% outgoing damage");
	EXPECT_EQ(text(-55), "-5.5% outgoing damage");
	EXPECT_EQ(text(std::numeric_limits<int>::min()), "-214748364.8% outgoing damage");
}

TEST(HeroTemporaryEffects, HiddenPreciseDamageIsOmittedAndOtherFormattingStaysWithItsOwner)
{
	using namespace heroTemporaryEffects;
	const auto hidden = preciseOutgoingDamageText(BonusType::GENERAL_DAMAGE_PREMY_PERMILLE,
		BonusValueType::ADDITIVE_VALUE, 95, true);
	ASSERT_TRUE(hidden);
	EXPECT_TRUE(hidden->empty());
	for(const auto type : {BonusType::LUCK, BonusType::MORALE, BonusType::MOVEMENT,
		BonusType::NONE, BonusType::GENERAL_DAMAGE_PREMY})
		EXPECT_FALSE(preciseOutgoingDamageText(type, BonusValueType::ADDITIVE_VALUE, 5, false));
	EXPECT_FALSE(preciseOutgoingDamageText(BonusType::GENERAL_DAMAGE_PREMY_PERMILLE,
		BonusValueType::BASE_NUMBER, 95, false));
}

TEST(HeroTemporaryEffects, PermanentBonusesAndExpiredCountersAreOmitted)
{
	using namespace heroTemporaryEffects;
	EXPECT_FALSE(visibleDuration(BonusDuration::PERMANENT, 0));
	EXPECT_FALSE(visibleDuration(0, 7));
	EXPECT_FALSE(visibleDuration(BonusDuration::N_DAYS, 0));
	EXPECT_FALSE(visibleDuration(BonusDuration::N_TURNS, -1));
	EXPECT_TRUE(visibleDuration(BonusDuration::N_DAYS, 1));
	EXPECT_TRUE(visibleDuration(BonusDuration::ONE_BATTLE, 0));
	EXPECT_TRUE(visibleDuration(BonusDuration::ONE_WEEK, 0));
}

TEST(HeroTemporaryEffects, AdventureExpiryReflectsActualRemainingDuration)
{
	using namespace heroTemporaryEffects;
	EXPECT_EQ(expiry(BonusDuration::ONE_WEEK, 0), "until the end of this week");
	EXPECT_EQ(expiry(BonusDuration::ONE_BATTLE, 0), "until the end of the next battle");
	EXPECT_EQ(expiry(BonusDuration::N_DAYS, 1), "1 day remaining");
	EXPECT_EQ(expiry(BonusDuration::N_DAYS, 3), "3 days remaining");
	EXPECT_EQ(expiry(BonusDuration::ONE_DAY | BonusDuration::ONE_BATTLE, 0),
		"until the end of the next battle or until the end of today");
}

TEST(HeroTemporaryEffects, CreatureActivationAndAttackLifetimesStayDistinct)
{
	using namespace heroTemporaryEffects;
	EXPECT_EQ(expiry(BonusDuration::UNTIL_NEXT_CREATURE_ACTIVATION, 0), "until its next creature activation begins");
	EXPECT_EQ(expiry(BonusDuration::STACK_ACTIVATION, 0), "through its next creature activation");
	EXPECT_EQ(expiry(BonusDuration::UNTIL_ATTACK, 0), "until an attack or retaliation");
	EXPECT_EQ(expiry(BonusDuration::UNTIL_OWN_ATTACK, 0), "until its own attack");
}
