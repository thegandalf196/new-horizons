/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "../server/battles/MagicShotRainFixture.h"
#include "../server/battles/MagicShotStrikeProjection.h"
#include "../../AI/BattleAI/BattleEvaluator.h"
#include "../../lib/callback/CBattleCallback.h"

namespace
{
class MagicShotDefendCallback final : public CBattleCallback
{
public:
	MagicShotDefendCallback() : CBattleCallback(PlayerColor(0), nullptr) {}
	void battleMakeSpellAction(const BattleID &, const BattleAction &) override {}
};

class MagicShotDefendAITest : public MagicShotStrikeFixture
{
protected:
	CStack * active = nullptr;

	void prepareDefender(int count, std::initializer_list<const char *> perks)
	{
		startGame();
		ASSERT_NO_FATAL_FAILURE(train(attackerSideHero, "bulwarkOfTheMire", perks));
		startBattle();
		beginCombat();
		active = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(3, 5), count);
		grant(active, BonusType::STACKS_SPEED, -static_cast<int>(active->getMovementRange(0)));
		ASSERT_EQ(active->getMovementRange(0), 0);
		ASSERT_FALSE(active->waitedThisTurn);
	}

	void isolate(std::initializer_list<CStack *> others)
	{
		BattleUnitsChanged remove;
		remove.battleID = battle()->getBattleID();
		for(const auto * unit : battle()->battleGetAllUnits(false))
			if(unit->unitId() != active->unitId() && std::ranges::none_of(others, [unit](const auto * kept)
			{
				return unit->unitId() == kept->unitId();
			}))
				remove.changedStacks.emplace_back(unit->unitId(), UnitChanges::EOperation::REMOVE);
		if(!remove.changedStacks.empty())
			gameHandler->sendAndApply(remove);
		battle()->activeStack = active->unitId();
	}

	BattleAction choose()
	{
		auto callback = std::make_shared<MagicShotDefendCallback>();
		callback->onBattleStarted(battle());
		auto environment = std::make_shared<MagicShotStrikeEnvironment>(gameState());
		BattleEvaluator evaluator(environment, callback, active, PlayerColor(0), battle()->getBattleID(),
			BattleSide::ATTACKER, 1.0f, 2);
		return evaluator.selectStackAction(active);
	}

	void checkReflectionDecision(CStack * threat, bool physical)
	{
		isolate({threat});
		forceMaximumDamage(threat);
		ASSERT_TRUE(battle()->battleCanShoot(threat, active->getPosition()));
		MagicShotStrikeEnvironment environment(gameState());
		auto model = environment.projection(battle());
		auto defender = model->getForUpdate(active->unitId());
		const auto * shooter = model->battleGetUnitByID(threat->unitId());
		const BattleAttackInfo shot(shooter, defender.get(), 0, true);
		ASSERT_EQ(shot.physicalDamage, physical);
		const auto health = active->getAvailableHealth();
		ASSERT_GE(model->battleExpectedLuckDamage(shot), health);
		defender->defending = true;
		ASSERT_GE(model->battleExpectedLuckDamage(shot), health);
		// Either stance is lethal. Only physical reflection can justify Defend.
		const auto before = threat->acquireState()->save();
		EXPECT_EQ(choose().actionType, physical ? EActionType::DEFEND : EActionType::WAIT);
		EXPECT_EQ(threat->acquireState()->save(), before);
		EXPECT_FALSE(active->defended());
		EXPECT_EQ(active->getAvailableHealth(), health);
	}

	int64_t coverDamage(const CStack * ally, bool defending, bool spent)
	{
		MagicShotStrikeEnvironment environment(gameState());
		auto model = environment.projection(battle());
		model->getForUpdate(active->unitId())->defending = defending;
		auto recipient = model->getForUpdate(ally->unitId());
		const auto threats = model->battleGetUnitsIf([](const auto * unit)
		{
			return unit->unitSide() == BattleSide::DEFENDER && unit->alive() && !unit->isGhost();
		});
		int64_t sum = 0;
		for(const auto * threat : threats)
		{
			sum += model->battleExpectedLuckDamage(BattleAttackInfo(threat, recipient.get(), 0, true));
			if(spent)
				recipient->bulwarkImmovableRound = model->battleGetRound();
		}
		return sum;
	}
};

TEST_F(MagicShotDefendAITest, ASpellLikeAndAConvertedShooterKeepTheirPhysicalStrikeOutcomes)
{
	ASSERT_NO_FATAL_FAILURE(prepareDefender(20, {"thickHide", "swampRenewal", "immovable"}));
	auto * magog = addStack(BattleSide::DEFENDER, creatureByName("core:magog"), BattleHex(12, 5), 300);
	ASSERT_TRUE(magog->hasBonusOfType(BonusType::SPELL_LIKE_ATTACK));
	ASSERT_FALSE(magog->hasBonusOfType(BonusType::MAGIC_SHOT));
	ASSERT_NO_FATAL_FAILURE(checkReflectionDecision(magog, false));

	auto * converted = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(12, 6), 1000);
	ASSERT_NO_FATAL_FAILURE(convertWithFocusMagic(converted));
	ASSERT_FALSE(converted->hasBonusOfType(BonusType::MAGIC_SHOT));
	ASSERT_NO_FATAL_FAILURE(checkReflectionDecision(converted, true));
	EXPECT_EQ(newHorizonsFocusMagic::charges(*converted), 3);
}

TEST_F(MagicShotDefendAITest, AMagicShotDoesNotMakeDefendWorthwhileThroughReflection)
{
	ASSERT_NO_FATAL_FAILURE(prepareDefender(20, {"thickHide", "swampRenewal", "immovable"}));
	auto * mage = addStack(BattleSide::DEFENDER, creatureByName("core:mage"), BattleHex(12, 5), 300);
	ASSERT_FALSE(mage->hasBonusOfType(BonusType::SPELL_LIKE_ATTACK));
	ASSERT_NO_FATAL_FAILURE(checkReflectionDecision(mage, true));
	grant(mage, BonusType::MAGIC_SHOT, 1);
	ASSERT_NO_FATAL_FAILURE(checkReflectionDecision(mage, false));
}

TEST_F(MagicShotDefendAITest, AMagicShotLeavesImmovableForTheNextThreatUnderSharedCover)
{
	ASSERT_NO_FATAL_FAILURE(prepareDefender(1, {"mireborn", "sharedCover", "immovable"}));
	auto * ally = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(4, 5), 1000);
	ally->defending = true;
	auto * mage = addStack(BattleSide::DEFENDER, creatureByName("core:mage"), BattleHex(12, 3), 30);
	auto * archer = addStack(BattleSide::DEFENDER, creatureByName("core:archer"), BattleHex(12, 7), 400);
	isolate({ally, mage, archer});
	for(const auto * threat : {mage, archer})
	{
		ASSERT_TRUE(battle()->battleCanShoot(threat, ally->getPosition()));
		ASSERT_EQ(threat->getTotalAttacks(true), 1);
	}
	forceMaximumDamage(mage);
	forceMaximumDamage(archer);
	auto marker = std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::MAGIC_SHOT, BonusSource::OTHER, 1, BonusSourceID());
	mage->addNewBonus(marker);
	const auto before = coverDamage(ally, false, false);
	ASSERT_LT(before, ally->getAvailableHealth());
	ASSERT_LT(coverDamage(ally, true, false), before);
	ASSERT_GE(coverDamage(ally, true, true), before);
	// The active stack dies either way. Cover is valuable only if the second
	// shot still meets Immovable after the first threat was classified.
	EXPECT_EQ(choose().actionType, EActionType::DEFEND);
	EXPECT_EQ(ally->bulwarkImmovableRound, -1);
	EXPECT_FALSE(active->defended());
	mage->removeBonus(marker);
	ASSERT_GE(coverDamage(ally, true, true), coverDamage(ally, false, false));
	EXPECT_EQ(choose().actionType, EActionType::WAIT);
}

class MagicShotRainAITest : public MagicShotRainFixture {};

TEST_P(MagicShotRainAITest, RainOfArrowsFromABearerIsATransferredMagicalHit)
{
	ASSERT_NO_FATAL_FAILURE(prepareRain());
	const auto primaryHealth = primary->getAvailableHealth();
	const auto secondaryHealth = secondary->getAvailableHealth();
	const auto serial = battle()->getBattle()->getActivationSerial();
	MagicShotStrikeEnvironment environment(gameState());
	auto model = environment.projection(battle());
	DamageCache cache;
	cache.buildDamageCache(model, BattleSide::ATTACKER);
	const auto * actor = model->battleGetUnitByID(shooter->unitId());
	const auto * victim = model->battleGetUnitByID(primary->unitId());
	const auto preview = AttackPossibility::evaluate(BattleAttackInfo(actor, victim, 0, true),
		BattleHex::INVALID, cache, model);
	ASSERT_TRUE(preview.effectPreview);
	ASSERT_TRUE(preview.attackerState);
	EXPECT_EQ(preview.attackerState->archeryRainOfArrowsActivationSerial, static_cast<int32_t>(serial));
	const auto afterPrimary = preview.effectPreview->getForUpdate(primary->unitId());
	const auto afterSecondary = preview.effectPreview->getForUpdate(secondary->unitId());
	const auto projectedPrimary = primaryHealth - afterPrimary->getAvailableHealth();
	ASSERT_GT(projectedPrimary, 0);
	const auto projectedTransfer = projectedPrimary * 35 / 100 * GetParam().percent / 100;
	checkRainBody(*afterSecondary, secondaryHealth, projectedTransfer);
	EXPECT_TRUE(preview.tacticsSecondaryHits.empty());
	EXPECT_EQ(primary->getAvailableHealth(), primaryHealth);
	EXPECT_EQ(secondary->getAvailableHealth(), secondaryHealth);
	ASSERT_NO_FATAL_FAILURE(checkServerRain());
	EXPECT_EQ(primaryHealth - primary->getAvailableHealth(), projectedPrimary);
	EXPECT_EQ(secondaryHealth - secondary->getAvailableHealth(), projectedTransfer);
}

INSTANTIATE_TEST_SUITE_P(Immunity, MagicShotRainAITest, ::testing::ValuesIn(magicShotRainGuards), magicShotRainGuardName);
}
