/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "MagicShotStrikeFixture.h"

#include "../../../lib/battle/NewHorizonsArmorer.h"
#include "../../../lib/battle/UnitShieldState.h"
#include "../../../lib/bonuses/BonusSelector.h"
#include "../../../server/battles/BattleLastStandDamage.h"

namespace
{
class MagicShotLastStandTest : public MagicShotStrikeFixture
{
protected:
	CStack * first = nullptr;
	CStack * second = nullptr;
	CStack * firstTarget = nullptr;
	CStack * secondTarget = nullptr;

	void prepareLastStand(bool nonBearers)
	{
		startGame();
		ASSERT_NO_FATAL_FAILURE(train(defenderSideHero, "armorer", {"pavise", "veteran", "lastStand"}));
		startBattle();
		first = addStack(BattleSide::ATTACKER, creatureByName(nonBearers ? "core:magog" : "core:mage"),
			BattleHex(4, 3), 100);
		second = addStack(BattleSide::ATTACKER, creatureByName(nonBearers ? "core:angel" : "core:marksman"),
			BattleHex(4, 7), 100);
		firstTarget = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(10, 3), 2);
		secondTarget = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(10, 7), 2);
		forceMaximumDamage(first);
		forceMaximumDamage(second);
		if(!nonBearers)
			grant(first, BonusType::MAGIC_SHOT, 1);
		beginCombat();
		if(nonBearers)
		{
			ASSERT_NO_FATAL_FAILURE(convertWithFocusMagic(second));
		}
		ASSERT_TRUE(newHorizonsArmorer::canTriggerLastStand(defenderSideHero, firstTarget));
		ASSERT_TRUE(newHorizonsArmorer::canTriggerLastStand(defenderSideHero, secondTarget));
		ASSERT_NO_FATAL_FAILURE(shoot(first, firstTarget));
		const auto & packet = server.attacks.back();
		EXPECT_EQ(packet.spellLike(), nonBearers);
		EXPECT_EQ(packet.bsa.front().damageKind, battle::DamageKind::MAGIC);
		EXPECT_EQ(packet.bsa.front().armorerLastStandSide, BattleSide::NONE);
		EXPECT_TRUE(packet.bsa.front().killed());
		EXPECT_FALSE(battle()->armorerLastStandUsed(BattleSide::DEFENDER));
	}

	// Prepare a valid physical Last Stand receipt, including the capped casualty update.
	// Reuse it unchanged before and after removing Magic Shot from the live source.
	void preparePhysicalReceipt(BattleAttack & packet)
	{
		battle()->activeStack = second->unitId();
		const BattleAttackInfo shot(second, secondTarget, 0, true);
		ASSERT_TRUE(shot.physicalDamage);
		packet.battleID = battle()->getBattleID();
		packet.stackAttacking = second->unitId();
		packet.flags = BattleAttack::SHOT;
		packet.tile = secondTarget->getPosition();
		auto & hit = packet.bsa.emplace_back();
		hit.stackAttacked = secondTarget->unitId();
		hit.attackerID = second->unitId();
		hit.damageAmount = battle()->calculateDmgRange(shot).damage.max;
		ASSERT_GT(hit.damageAmount, secondTarget->getAvailableHealth());
		auto victim = secondTarget->acquireState();
		std::array<bool, 2> used{};
		const battle::DamageContext context{battle::DamageClass::RANGED, battle::DamageOrigin::CREATURE_STRIKE};
		ASSERT_TRUE(battleLastStandDamage::prepare(*battle(), shot, packet, hit, *victim, used, false, context));
		CStack::prepareAttacked(hit, gameHandler->getRandomGenerator(), victim, battle::DamageKind::RANGED,
			false, false, battle::DamageProvenance::PHYSICAL_CREATURE, nullptr, &context);
		ASSERT_EQ(hit.armorerLastStandSide, BattleSide::DEFENDER);
		ASSERT_EQ(victim->getAvailableHealth(), 1);
		ASSERT_TRUE(victim->armorerLastStandDefending);
		auto actor = second->acquireState();
		actor->afterAttack(true, false, true);
		packet.attackerChanges.battleID = packet.battleID;
		auto & update = packet.attackerChanges.changedStacks.emplace_back(second->unitId(), UnitChanges::EOperation::UPDATE);
		update.data = actor->save();
	}
};

TEST_F(MagicShotLastStandTest, AMagicShotIsNotEligibleForLastStandAsAPhysicalStrike)
{
	ASSERT_NO_FATAL_FAILURE(prepareLastStand(false));
	BattleAttack packet;
	ASSERT_NO_FATAL_FAILURE(preparePhysicalReceipt(packet));
	auto marker = std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::MAGIC_SHOT, BonusSource::OTHER, 1, BonusSourceID());
	second->addNewBonus(marker);
	ASSERT_TRUE(BattleAttackInfo(second, secondTarget, 0, true).magicShot);
	const auto sourceBefore = second->acquireState()->save();
	const auto targetBefore = secondTarget->acquireState()->save();
	try
	{
		gameState()->apply(packet);
		FAIL() << "A Magic Shot accepted a physical Last Stand marker";
	}
	catch(const std::runtime_error & error)
	{
		EXPECT_STREQ(error.what(), "Invalid Last Stand attack trigger");
	}
	EXPECT_EQ(second->acquireState()->save(), sourceBefore);
	EXPECT_EQ(secondTarget->acquireState()->save(), targetBefore);
	EXPECT_FALSE(battle()->armorerLastStandUsed(BattleSide::DEFENDER));

	second->removeBonus(marker);
	ASSERT_TRUE(BattleAttackInfo(second, secondTarget, 0, true).physicalDamage);
	ASSERT_NO_THROW(gameState()->apply(packet));
	EXPECT_EQ(secondTarget->getAvailableHealth(), 1);
	EXPECT_EQ(secondTarget->getCount(), 1);
	EXPECT_TRUE(secondTarget->armorerLastStandDefending);
	EXPECT_TRUE(battle()->armorerLastStandUsed(BattleSide::DEFENDER));
}

// Beta 23: the Magog's shot is an ordinary ranged shot, so the fixture's "magical Magog" premise is retired.
TEST_F(MagicShotLastStandTest, DISABLED_ASpellLikeAndAConvertedShooterKeepTheirPhysicalStrikeOutcomes)
{
	ASSERT_NO_FATAL_FAILURE(prepareLastStand(true));
	const auto healthBefore = secondTarget->getAvailableHealth();
	ASSERT_NO_FATAL_FAILURE(shoot(second, secondTarget));
	const auto & packet = server.attacks.back();
	EXPECT_TRUE(packet.focusMagicConverted);
	EXPECT_FALSE(packet.spellLike());
	EXPECT_EQ(packet.bsa.front().damageKind, battle::DamageKind::RANGED);
	const auto & hit = packet.bsa.front();
	EXPECT_EQ(hit.armorerLastStandSide, BattleSide::DEFENDER);
	// Veteran can heal at the next activation. Inspect the state committed by this hit.
	EXPECT_EQ(hit.damageAmount, healthBefore - 1);
	EXPECT_EQ(hit.newState.data["state"]["health"]["firstHPleft"].Integer(), 1);
	EXPECT_EQ(hit.newState.data["state"]["health"]["fullUnits"].Integer(), 0);
	EXPECT_EQ(secondTarget->getCount(), 1);
	EXPECT_TRUE(battle()->armorerLastStandUsed(BattleSide::DEFENDER));
}

TEST_F(MagicShotLastStandTest, FocusConversionTakesPriorityOverSpellLikeMetadataForSerendipity)
{
	startGame();
	ASSERT_NO_FATAL_FAILURE(train(attackerSideHero, "luck", {"secondChance", "serendipity"}));
	startBattle();
	auto * source = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(leftHex - 5), 100);
	auto * target = addStack(BattleSide::DEFENDER, creatureByName("core:angel"), BattleHex(rightHex), 100);
	auto * magog = addStack(BattleSide::ATTACKER, creatureByName("core:magog"), BattleHex(4, 3), 1);
	beginCombat();
	ASSERT_NO_FATAL_FAILURE(convertWithFocusMagic(source));
	// A synthetic overlap makes a stale test of the raw bonus observable. Focus
	// conversion takes priority during target collection, so the packet has no cloud.
	const auto ability = magog->getBonus(Selector::type()(BonusType::SPELL_LIKE_ATTACK));
	ASSERT_TRUE(ability);
	ASSERT_TRUE(ability->subtype.hasValue());
	grant(source, BonusType::SPELL_LIKE_ATTACK, ability->val, ability->subtype);
	ASSERT_FALSE(source->hasBonusOfType(BonusType::MAGIC_SHOT));
	ASSERT_TRUE(source->hasBonusOfType(BonusType::SPELL_LIKE_ATTACK));
	ASSERT_TRUE(BattleAttackInfo(source, target, 0, true).physicalDamage);
	ASSERT_FALSE(battle()->getLuckSerendipityState(BattleSide::ATTACKER).firstAttackUsed);
	ASSERT_NO_FATAL_FAILURE(shoot(source, target));
	const auto & packet = server.attacks.back();
	ASSERT_TRUE(packet.focusMagicConverted);
	ASSERT_FALSE(packet.spellLike());
	ASSERT_TRUE(packet.luckSerendipityState);
	EXPECT_TRUE(packet.luckSerendipityState->firstAttackUsed);
	EXPECT_TRUE(battle()->getLuckSerendipityState(BattleSide::ATTACKER).firstAttackUsed);
}
}
