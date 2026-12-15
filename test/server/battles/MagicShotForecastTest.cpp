/* Part of VCMI / New Horizons. GPL-2.0-or-later. See license.txt. */
#include "StdInc.h"
#include "MagicShotBattleFixture.h"
#include "MagicShotStrikeProjection.h"

#include "../../../AI/BattleAI/HypotheticBattleTypes.h"
#include "../../../lib/CRandomGenerator.h"
#include "../../../lib/battle/NewHorizonsBattlecraft.h"
#include "../../../lib/callback/GameRandomizer.h"
#include "../../../lib/networkPacks/SetStackEffect.h"
#include "../../../lib/serializer/CMemorySerializer.h"

class MagicShotForecastTest : public MagicShotBattleFixture
{
protected:
	template<typename Generator>
	static auto drawState(Generator & generator)
	{
		CMemorySerializer wire;
		wire.oser & generator;
		return wire.extractBuffer();
	}

	void giveOverwatch()
	{
		const std::string skill = "new-horizons:battlecraft";
		const std::string perk = "new-horizons:battlecraft.overwatch";
		defenderSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode(skill)), MasteryLevel::BASIC,
			ChangeValueMode::ABSOLUTE);
		ASSERT_TRUE(defenderSideHero->getPerkState().canAcquirePerk(skill, perk, MasteryLevel::BASIC));
		defenderSideHero->applyPerkSelection({skill, perk});
		ASSERT_TRUE(newHorizonsBattlecraft::hasOverwatch(defenderSideHero));
	}

	void shieldMover(CStack * mover, int capacity)
	{
		Bonus shield(BonusDuration::N_TURNS, BonusType::GUARDIAN_SPIRIT, BonusSource::SPELL_EFFECT,
			capacity, BonusSourceID(SpellID(SpellID::HASTE)));
		shield.turnsRemain = 3;
		SetStackEffect effects;
		effects.battleID = battle()->getBattleID();
		effects.toAdd.emplace_back(mover->unitId(), std::vector<Bonus>{shield});
		gameHandler->sendAndApply(effects);
		ASSERT_EQ(mover->guardianSpiritHitPoints, capacity);
	}

	void activateForProjection(CStack * stack)
	{
		BattleSetActiveStack active;
		active.battleID = BattleID(0);
		active.stack = stack->unitId();
		active.reason = BattleUnitTurnReason::TURN_QUEUE;
		gameHandler->sendAndApply(active);
	}
};

TEST_F(MagicShotForecastTest, TheAIOverwatchProjectionOfABearerIsMagical)
{
	startGame();
	ASSERT_NO_FATAL_FAILURE(giveOverwatch());
	startBattle();
	auto * mover = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(2, 5), 10000);
	auto * sentry = addStack(BattleSide::DEFENDER, creatureByName("vcmi-test:testMagicShooter"), BattleHex(14, 5), 200);
	ASSERT_NE(mover, nullptr);
	ASSERT_NE(sentry, nullptr);
	forceMaximumDamage(sentry);
	beginCombat();
	activateForProjection(sentry);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(1), BattleAction::makeWait(sentry)));
	ASSERT_TRUE(battle()->battleOverwatchReady(sentry));
	ASSERT_TRUE(sentry->battlecraftWaitBonusAvailable());
	activateForProjection(mover);
	constexpr int shield = 5000;
	ASSERT_NO_FATAL_FAILURE(shieldMover(mover, shield));
	const BattleHex landing(4, 5);
	ASSERT_TRUE(battle()->battleCanOverwatch(sentry, mover, BattleHex(3, 5), landing));
	const auto health = mover->getAvailableHealth();
	MagicShotStrikeEnvironment environment(gameState());
	const auto world = environment.projection(battle());
	const auto draws = drawState(*gameHandler->randomizer);
	const auto hits = world->projectVoluntaryMovement(mover->unitId(), landing);
	ASSERT_EQ(hits.size(), 1u);
	EXPECT_EQ(hits.front().shooterId, sentry->unitId());
	EXPECT_EQ(hits.front().position, landing);
	ASSERT_GT(hits.front().healthLoss, 0);
	ASSERT_LT(hits.front().healthLoss, shield);
	const auto copy = world->getForUpdate(mover->unitId());
	EXPECT_EQ(health - copy->getAvailableHealth(), hits.front().healthLoss);
	EXPECT_EQ(copy->guardianSpiritHitPoints, shield);
	ASSERT_GT(copy->getKilled(), 0);
	EXPECT_EQ(copy->getHealth().getCasualtyCount(battle::DamageProvenance::SPELL), copy->getKilled());
	EXPECT_EQ(copy->getHealth().getCasualtyCount(battle::DamageProvenance::PHYSICAL_CREATURE), 0);
	const auto actor = world->getForUpdate(sentry->unitId());
	EXPECT_EQ(actor->battlecraftOverwatchUsedRound, battle()->battleGetRound());
	EXPECT_FALSE(actor->battlecraftWaitBonusUsed);
	EXPECT_TRUE(actor->battlecraftWaitBonusAvailable());
	EXPECT_EQ(mover->getAvailableHealth(), health);
	EXPECT_EQ(mover->guardianSpiritHitPoints, shield);
	EXPECT_TRUE(battle()->battleOverwatchReady(sentry));
	EXPECT_EQ(draws, drawState(*gameHandler->randomizer));
}

TEST_F(MagicShotForecastTest, TheAIForecastOfAMagicShotEqualsTheDealtDamage)
{
	startGame();
	ASSERT_NO_FATAL_FAILURE(prepareLuck(true));
	const auto archery = SecondarySkill(SecondarySkill::decode("new-horizons:archery"));
	attackerSideHero->setSecSkillLevel(archery, MasteryLevel::EXPERT, ChangeValueMode::ABSOLUTE);
	ASSERT_EQ(attackerSideHero->getPerkSkillRank("new-horizons:archery"), 3);
	ASSERT_NO_FATAL_FAILURE(startShots(false));
	const auto serverDraws = drawState(*gameHandler->randomizer);
	const auto aiDraws = drawState(CRandomGenerator::getDefault());
	const BattleAttackInfo attack(shooter, victim, 0, true);
	ASSERT_TRUE(battle()->battleCanTriggerPerfectFortune(attack));
	const auto forecast = battle()->battleExpectedLuckDamage(attack);
	ASSERT_GT(forecast, 0);
	MagicShotStrikeEnvironment environment(gameState());
	auto model = environment.projection(battle());
	const auto from = model->getForUpdate(shooter->unitId());
	const auto to = model->getForUpdate(victim->unitId());
	const BattleAttackInfo projected(from.get(), to.get(), 0, true);
	ASSERT_TRUE(projected.magicShot);
	EXPECT_EQ(model->captureFortuneStrikeOutcome(projected), ProjectedLuckOutcome::POSITIVE);
	EXPECT_EQ(model->battleExpectedLuckDamage(projected), forecast);
	DamageCache cache;
	cache.buildDamageCache(model, BattleSide::ATTACKER);
	const auto candidate = AttackPossibility::evaluate(projected, BattleHex::INVALID, cache, model);
	const auto found = std::ranges::find_if(candidate.affectedUnits, [this](const auto & unit)
	{
		return unit->unitId() == victim->unitId();
	});
	ASSERT_NE(found, candidate.affectedUnits.end());
	const auto before = victim->getAvailableHealth();
	EXPECT_EQ(before - (*found)->getAvailableHealth(), forecast);
	EXPECT_EQ(drawState(*gameHandler->randomizer), serverDraws);
	EXPECT_EQ(drawState(CRandomGenerator::getDefault()), aiDraws);
	ASSERT_TRUE(battle()->getPerfectFortuneState(BattleSide::ATTACKER).available());
	ASSERT_NO_FATAL_FAILURE(shootOnce());
	EXPECT_TRUE(server.attacks.back().lucky());
	EXPECT_EQ(server.attacks.back().bsa.front().damageAmount, forecast);
	EXPECT_EQ(before - victim->getAvailableHealth(), forecast);
}
