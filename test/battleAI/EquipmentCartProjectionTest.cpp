/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ProjectedTargetHitFixture.h"
#include "../../AI/BattleAI/PhysicalStrikeProjection.h"
#include "../../lib/battle/NewHorizonsCartEffects.h"
#include "../../lib/battle/BattleAttackInfo.h"
#include "../../lib/battle/NewHorizonsBulwark.h"

namespace
{
class EquipmentCartProjection : public ProjectedTargetHitFixture
{
protected:
	void prepareCart(const char * artifact)
	{
		ASSERT_NO_FATAL_FAILURE(prepare());
		attackerSideHero->setSecSkillLevel(
			SecondarySkill(SecondarySkill::decode("new-horizons:warMachines")),
			MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
		giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode(artifact)), ArtifactPosition::MACH2);
		while(battle()->getRound() < 1)
		{
			BattleNextRound next;
			next.battleID = BattleID(0);
			gameHandler->sendAndApply(next);
		}
		resetChild();
	}
	void strike(int64_t amount, bool shooting = false, int index = 0, bool retaliation = false)
	{
		auto actor = child->getForUpdate(braced->unitId());
		auto target = child->getForUpdate(incoming->unitId());
		BattleAttackInfo attack(actor.get(), target.get(), 0, shooting);
		attack.equipmentAttackIndex = index;
		attack.retaliation = retaliation;
		PhysicalStrikeProjection projection(child.get());
		projection.damage(*child, attack, *target, amount, battle::DamageProvenance::PHYSICAL_CREATURE);
		projection.finish(actor->unitId());
	}
};
TEST_F(EquipmentCartProjection, HellforgeUsesActualBodyLossAndLeavesLiveWorldUntouched)
{
	ASSERT_NO_FATAL_FAILURE(prepareCart("new-horizons:hellforge"));
	const auto before = child->battleGetUnitByID(incoming->unitId())->getAvailableHealth();
	const auto liveBefore = incoming->getAvailableHealth();
	const auto bonus = newHorizonsCartEffects::hellforgeDamage(*child,
		*child->battleGetUnitByID(incoming->unitId()), 16);
	strike(100);
	EXPECT_EQ(child->battleGetUnitByID(incoming->unitId())->getAvailableHealth(), before - 100 - bonus);
	EXPECT_EQ(incoming->getAvailableHealth(), liveBefore);
}
TEST_F(EquipmentCartProjection, HellforgeExcludesLaterStrikeAndRetaliation)
{
	ASSERT_NO_FATAL_FAILURE(prepareCart("new-horizons:hellforge"));
	const auto before = child->battleGetUnitByID(incoming->unitId())->getAvailableHealth();
	strike(100, false, 1);
	strike(100, false, 0, true);
	EXPECT_EQ(child->battleGetUnitByID(incoming->unitId())->getAvailableHealth(), before - 200);
}
TEST_F(EquipmentCartProjection, VenomCapturesTwoFlatTicksAndDoesNotAffectLiveState)
{
	ASSERT_NO_FATAL_FAILURE(prepareCart("new-horizons:venomCauldron"));
	strike(100, true);
	const auto target = child->getForUpdate(incoming->unitId());
	EXPECT_TRUE(target->equipmentPoison);
	EXPECT_EQ(target->physicalPoisonActivationsRemaining, 2);
	EXPECT_EQ(newHorizonsBulwark::physicalPoisonTickDamage(target.get()), 8);
	EXPECT_FALSE(incoming->equipmentPoison);
}
TEST_F(EquipmentCartProjection, QuiverAllowanceIsSharedAndCopiedPerBranch)
{
	ASSERT_NO_FATAL_FAILURE(prepareCart("new-horizons:enchantedQuiver"));
	auto actor = child->getForUpdate(braced->unitId());
	auto target = child->getForUpdate(incoming->unitId());
	BattleAttackInfo attack(actor.get(), target.get(), 0, true);
	ASSERT_EQ(newHorizonsCartEffects::shotLuck(*child, actor.get(), true), 2);
	child->projectFortuneStrike(attack, {}, actor.get(), false, ProjectedLuckOutcome::UNKNOWN);
	EXPECT_EQ(newHorizonsCartEffects::shotLuck(*child, actor.get(), true), 0);
	EXPECT_EQ(newHorizonsCartEffects::shotLuck(*live, braced, true), 2);
}
}
