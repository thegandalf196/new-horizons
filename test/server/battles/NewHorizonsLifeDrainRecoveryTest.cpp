/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "NewHorizonsLifeDrainFixture.h"

TEST_F(NewHorizonsLifeDrainTest, TemporaryHealthOnlyDamageProducesNoRecovery)
{
	checkTemporaryTransfer(500, 0);
}
TEST_F(NewHorizonsLifeDrainTest, TemporaryHealthIsExcludedBeforeOrdinaryTransfer)
{
	checkTemporaryTransfer(100, 63);
}
TEST_F(NewHorizonsLifeDrainTest, TemporaryHealthIsExcludedBeforeBloodDrinkerTransfer)
{
	checkTemporaryTransfer(100, 99, true);
}

TEST_F(NewHorizonsLifeDrainTest, WardAndTemporaryHealthAreEachExcludedOnce)
{
	checkTemporaryTransfer(100, 33, false, 50);
}
TEST_F(NewHorizonsLifeDrainTest, RebirthDoesNotEraseTheAppliedBodyLossReceipt)
{
	ASSERT_NO_FATAL_FAILURE(prepare(100, "core:angel", 1));
	enemy->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT,
		BonusType::REBIRTH, BonusSource::OTHER, 100, BonusSourceID()));
	enemy->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT,
		BonusType::CASTS, BonusSource::OTHER, 1, BonusSourceID()));
	injure(friendly, 150);
	grantTemporaryHealth(100);
	const auto before = friendly->getAvailableHealth();
	const auto body = enemy->getShadowGiftCurrentHealth();
	ASSERT_TRUE(cast(enemy, friendly));
	EXPECT_TRUE(enemy->alive());
	EXPECT_EQ(enemy->getShadowGiftCurrentHealth(), body);
	EXPECT_EQ(friendly->getAvailableHealth() - before, body * 60 / 100);
}
