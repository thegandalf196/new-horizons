/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "MagicShotStrikeFixture.h"
#include "MagicShotStrikeProjection.h"

namespace
{
class MagicShotWaitTest : public MagicShotStrikeFixture
{
protected:
	CStack * source = nullptr;
	CStack * target = nullptr;

	void relocate(BattleHex hex)
	{
		BattleStackMoved moved;
		moved.battleID = battle()->getBattleID();
		moved.stack = target->unitId();
		moved.tilesToMove.insert(hex);
		gameHandler->sendAndApply(moved);
		ASSERT_EQ(target->getPosition(), hex);
	}

	void checkForecast(bool ranged, int64_t expected)
	{
		const auto health = target->getAvailableHealth();
		MagicShotStrikeEnvironment environment(gameState());
		auto model = environment.projection(battle());
		DamageCache cache;
		cache.buildDamageCache(model, BattleSide::ATTACKER);
		const auto * actor = model->battleGetUnitByID(source->unitId());
		const auto * victim = model->battleGetUnitByID(target->unitId());
		const BattleAttackInfo input(actor, victim, 0, ranged);
		EXPECT_EQ(input.magicShot, ranged);
		EXPECT_EQ(input.physicalDamage, !ranged);
		EXPECT_EQ(model->calculateDmgRange(input).damage.max, expected);
		const BattleHex from = ranged ? BattleHex(BattleHex::INVALID) : actor->getPosition();
		const auto preview = AttackPossibility::evaluate(input, from, cache, model);
		ASSERT_TRUE(preview.attackerState);
		EXPECT_EQ(preview.attackerState->battlecraftWaitBonusUsed, !ranged);
		EXPECT_EQ(preview.attackerState->battlecraftWaitBonusAvailable(), ranged);
		const auto hit = std::ranges::find_if(preview.affectedUnits, [this](const auto & unit)
		{
			return unit->unitId() == target->unitId();
		});
		ASSERT_NE(hit, preview.affectedUnits.end());
		EXPECT_EQ(health - (*hit)->getAvailableHealth(), expected);
		EXPECT_EQ(target->getAvailableHealth(), health);
		EXPECT_TRUE(source->battlecraftWaitBonusAvailable());
	}
};

TEST_F(MagicShotWaitTest, AMagicShotNeitherReceivesNorSpendsTheWaitBonus)
{
	startGame();
	const auto skill = SecondarySkill::decode("new-horizons:battlecraft");
	ASSERT_GE(skill, 0);
	attackerSideHero->setSecSkillLevel(SecondarySkill(skill), MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	startBattle();
	source = addStack(BattleSide::ATTACKER, creatureByName("core:titan"), BattleHex(leftHex), 100);
	target = addStack(BattleSide::DEFENDER, creatureByName("core:titan"), BattleHex(rightHex), 1000);
	grant(source, BonusType::MAGIC_SHOT, 1);
	forceMaximumDamage(source);
	blockRetaliation(source);
	beginCombat();
	const auto ordinaryMelee = battle()->calculateDmgRange(BattleAttackInfo(source, target, 0, false)).damage.max;
	ASSERT_GT(ordinaryMelee, 100);
	ASSERT_NO_FATAL_FAILURE(relocate(BattleHex(rightHex + 5)));
	const auto ordinaryShot = battle()->calculateDmgRange(BattleAttackInfo(source, target, 0, true)).damage.max;
	ASSERT_GT(ordinaryShot, 100);
	battle()->activeStack = source->unitId();
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(battle()->getBattleID(), PlayerColor(0),
		BattleAction::makeWait(source)));
	ASSERT_TRUE(source->battlecraftWaitBonusAvailable());

	battle()->activeStack = source->unitId();
	ASSERT_NO_FATAL_FAILURE(checkForecast(true, ordinaryShot));
	ASSERT_NO_FATAL_FAILURE(shoot(source, target));
	EXPECT_EQ(server.attacks.back().bsa.front().damageAmount, ordinaryShot);
	ASSERT_TRUE(source->battlecraftWaitBonusAvailable());
	EXPECT_FALSE(source->battlecraftWaitBonusUsed);

	ASSERT_NO_FATAL_FAILURE(relocate(BattleHex(rightHex)));
	battle()->activeStack = source->unitId();
	const auto boosted = ordinaryMelee * 105 / 100;
	ASSERT_NO_FATAL_FAILURE(checkForecast(false, boosted));
	ASSERT_TRUE(attack(source, target->getPosition()));
	ASSERT_EQ(server.attacks.size(), 2u);
	EXPECT_EQ(server.attacks.back().bsa.front().damageAmount, boosted);
	EXPECT_TRUE(source->battlecraftWaitBonusUsed);
	EXPECT_FALSE(source->battlecraftWaitBonusAvailable());
	ASSERT_TRUE(attack(source, target->getPosition()));
	ASSERT_EQ(server.attacks.size(), 3u);
	EXPECT_EQ(server.attacks.back().bsa.front().damageAmount, ordinaryMelee);
}
}
