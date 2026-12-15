/* Part of VCMI / New Horizons. GPL-2.0-or-later. See license.txt. */
#include "StdInc.h"
#include "MagicShotBattleFixture.h"

#include "../../../AI/BattleAI/HypotheticBattle.h"
#include "../../../lib/battle/resistance/DamageClassification.h"
#include "../../../lib/gameState/CGameState.h"
#include <vcmi/Environment.h>

namespace
{
class SuppressedShooterEnvironment final : public Environment
{
	std::shared_ptr<CGameState> state;
public:
	explicit SuppressedShooterEnvironment(std::shared_ptr<CGameState> value) : state(std::move(value)) {}
	const Services * services() const override { return LIBRARY; }
	const BattleCb * battle(const BattleID & id) const override { return state->getBattle(id); }
	const GameCb * game() const override { return state.get(); }
};
}

class MagicShotSuppressionTest : public MagicShotBattleFixture
{
};

TEST_F(MagicShotSuppressionTest, ASuppressedBearerShootsPhysically)
{
	startGame();
	ASSERT_NO_FATAL_FAILURE(startShots(false));
	ASSERT_TRUE(BattleAttackInfo(shooter, victim, 0, true).magicShot);
	shooter->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE,
		BonusType::CREATURE_ABILITY_SUPPRESSION, BonusSource::SPELL_EFFECT, 1, BonusSourceID(SpellID(SpellID::FORGETFULNESS))));
	const BattleAttackInfo ordinary(shooter, victim, 0, true);
	ASSERT_FALSE(ordinary.magicShot);
	ASSERT_TRUE(ordinary.physicalDamage);
	EXPECT_EQ(battle::damageKind(ordinary), battle::DamageKind::RANGED);
	const auto open = battle()->calculateDmgRange(ordinary).damage;
	victim->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, BonusType::PRIMARY_SKILL, BonusSource::OTHER,
		20, BonusSourceID(), BonusSubtypeID(PrimarySkill::DEFENSE)));
	const auto forecast = battle()->calculateDmgRange(ordinary).damage;
	EXPECT_LT(forecast.min, open.min);
	EXPECT_EQ(forecast.min, forecast.max);

	SuppressedShooterEnvironment environment(gameState());
	auto callback = std::make_shared<CPlayerBattleCallback>(battle(), PlayerColor(0));
	auto copy = std::make_shared<HypotheticBattle>(&environment, callback);
	const BattleAttackInfo projected(copy->getForUpdate(shooter->unitId()).get(),
		copy->getForUpdate(victim->unitId()).get(), 0, true);
	EXPECT_TRUE(projected.physicalDamage);
	EXPECT_FALSE(projected.magicShot);
	const auto estimate = copy->calculateDmgRange(projected).damage;
	EXPECT_EQ(estimate.min, forecast.min);
	EXPECT_EQ(estimate.max, forecast.max);
	// Forgetfulness also bars firing. Resolve a ranged hit on a copy to exercise the
	// physical pipeline without bypassing the live action validator.
	EXPECT_FALSE(shooter->canShoot());
	EXPECT_FALSE(battle()->battleCanShootAction(shooter, victim->getPosition()));
	const auto before = victim->getAvailableHealth();
	auto state = victim->acquireState();
	BattleStackAttacked hit;
	hit.stackAttacked = victim->unitId();
	hit.attackerID = shooter->unitId();
	hit.damageAmount = forecast.max;
	CStack::prepareAttacked(hit, gameHandler->getRandomGenerator(), state, battle::damageKind(ordinary),
		false, false, battle::DamageProvenance::PHYSICAL_CREATURE);
	EXPECT_EQ(hit.damageKind, battle::DamageKind::RANGED);
	EXPECT_EQ(before - state->getAvailableHealth(), estimate.max);
	EXPECT_EQ(victim->getAvailableHealth(), before);
}
