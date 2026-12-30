/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ReworkedArtifactFixture.h"

#include "../../../lib/battle/DoubleDamageChance.h"

/// Weapons and shields.
class ReworkedArtifactsTest : public ReworkedArtifactFixture
{
};

TEST_F(ReworkedArtifactsTest, CentaurAxeRewardsACharge)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:centaurAxe", ArtifactPosition::RIGHT_HAND));
	const auto * ours = own("core:marksman");
	const auto * theirs = enemy("core:marksman");
	const auto * cavalry = own("core:cavalier", 1);
	const auto * theirCavalry = enemy("core:cavalier", 1);
	const auto charge = [&](const CStack * attacker, const CStack * defender, int hexes)
	{
		return battle()->calculateDmgRange(BattleAttackInfo(attacker, defender, hexes, false)).damage.max;
	};
	EXPECT_EQ(gainedAttack(), 0);
	EXPECT_EQ(charge(ours, theirs, 0), charge(theirs, ours, 0));
	EXPECT_NEAR(percentMore(charge(ours, theirs, 6), charge(theirs, ours, 6)), 12, 0.7);
	EXPECT_GT(charge(cavalry, theirCavalry, 6), charge(theirCavalry, cavalry, 6)) << "adds to the Cavalier's own charge";
}

TEST_F(ReworkedArtifactsTest, BlackshardHurtsOnlyTheLiving)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:blackshardOfTheDeadKnight", ArtifactPosition::RIGHT_HAND));
	const auto * ours = own("core:marksman");
	const auto * living = enemy("core:marksman");
	const auto * ourUndead = own("core:skeleton", 1);
	const auto * undead = enemy("core:skeleton", 1);
	const auto * ourArmored = own("core:archangel", 2);
	const auto * armored = enemy("core:archangel", 2);
	EXPECT_EQ(gainedAttack(), 0);
	EXPECT_NEAR(percentMore(damage(ours, living), damage(living, ours)), 10, 0.5);
	// Damage bonuses add up, so the ranged share is measured where the shot has no Attack advantage.
	EXPECT_NEAR(percentMore(damage(ours, armored, true), damage(living, ourArmored, true)), 10, 0.5);
	EXPECT_EQ(damage(ours, undead), damage(living, ourUndead));
}

TEST_F(ReworkedArtifactsTest, GnollsFlailBreaksArmorInMelee)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:greaterGnollsFlail", ArtifactPosition::RIGHT_HAND));
	const auto * ours = own("core:marksman");
	const auto * theirs = enemy("core:marksman");
	const auto * ourArmored = own("core:archangel", 1);
	const auto * armored = enemy("core:archangel", 1);
	EXPECT_EQ(gainedAttack(), 0);
	EXPECT_GT(damage(ours, armored), damage(theirs, ourArmored));
	EXPECT_EQ(damage(ours, armored, true), damage(theirs, ourArmored, true));
}

TEST_F(ReworkedArtifactsTest, OgresClubGivesStrongCreaturesDoubleDamageInMelee)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:ogresClubOfHavoc", ArtifactPosition::RIGHT_HAND));
	const auto * weak = own("core:griffin");
	const auto * strong = own("core:swordsman", 1);
	const auto * dreadful = own("core:dreadKnight", 2);
	const auto * theirs = enemy("core:dreadKnight", 2);
	EXPECT_EQ(gainedAttack(), 0);
	EXPECT_EQ(battle::doubleDamageChance(*weak, false), 0);
	EXPECT_EQ(battle::doubleDamageChance(*strong, false), 10);
	EXPECT_EQ(battle::doubleDamageChance(*strong, true), 0);
	EXPECT_EQ(battle::doubleDamageChance(*dreadful, false), battle::doubleDamageChance(*theirs, false) + 10);
	EXPECT_EQ(battle::doubleDamageChance(*dreadful, true), battle::doubleDamageChance(*theirs, true));
	EXPECT_GT(battle::doubleDamageChance(*theirs, true), 0) << "the creature's own chance has no range";
}

TEST_F(ReworkedArtifactsTest, OgresClubStrikesInARealAttack)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:ogresClubOfHavoc", ArtifactPosition::RIGHT_HAND));
	auto * ours = addStack(BattleSide::ATTACKER, creatureByName("core:swordsman"), BattleHex(leftHex), 10);
	auto * theirs = addStack(BattleSide::DEFENDER, creatureByName("core:angel"), BattleHex(rightHex), 10000);
	blockRetaliation(ours);
	beginCombat();
	server.attacks.clear();
	for(int strike = 0; strike < 100; ++strike)
		ASSERT_TRUE(attack(ours, theirs->getPosition()));
	const auto doubled = std::ranges::count_if(server.attacks, [](const BattleAttack & blow) { return blow.deathBlow(); });
	EXPECT_GT(doubled, 0);
	EXPECT_LT(doubled, 30);
}

TEST_F(ReworkedArtifactsTest, SwordOfHellfireBurnsHotter)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:swordOfHellfire", ArtifactPosition::RIGHT_HAND));
	const auto * ours = own("core:marksman");
	const auto * theirs = enemy("core:marksman");
	EXPECT_EQ(gainedAttack(), 2);
	EXPECT_EQ(spellDamage("core:fireball", attackerSideHero, theirs), 1150);
	EXPECT_EQ(spellDamage("core:iceBolt", attackerSideHero, theirs), 1000);
	EXPECT_EQ(spellDamage("core:fireball", defenderSideHero, theirs), 1000);
	EXPECT_EQ(ours->getAttack(false), theirs->getAttack(false) + 2);
	defenderSideHero->setPrimarySkill(PrimarySkill::ATTACK, 102, ChangeValueMode::ABSOLUTE);
	EXPECT_EQ(damage(ours, theirs), damage(theirs, ours)) << "The sword gives creatures nothing but the hero's Attack";
}

TEST_F(ReworkedArtifactsTest, DwarvenShieldProtectsWhoDefends)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:shieldOfTheDwarvenLords", ArtifactPosition::LEFT_HAND));
	auto * ours = own("core:marksman");
	auto * theirs = enemy("core:marksman");
	EXPECT_EQ(gainedDefense(), 0);
	EXPECT_EQ(damage(theirs, ours), damage(ours, theirs));
	for(auto * stack : {ours, theirs})
		stack->addNewBonus(std::make_shared<Bonus>(BonusDuration::STACK_GETS_TURN, BonusType::UNIT_DEFENDING,
			BonusSource::OTHER, 0, BonusSourceID()));
	EXPECT_NEAR(percentMore(damage(theirs, ours), damage(ours, theirs)), -15, 0.7);
	EXPECT_EQ(damage(theirs, ours, true), damage(ours, theirs, true));
}

TEST_F(ReworkedArtifactsTest, YawningDeadShieldProtectsTheUndead)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:shieldOfTheYawningDead", ArtifactPosition::LEFT_HAND));
	const auto * living = own("core:marksman");
	const auto * undead = own("core:skeleton", 1);
	const auto * theirs = enemy("core:marksman");
	const auto * theirUndead = enemy("core:skeleton", 1);
	EXPECT_EQ(gainedDefense(), 0);
	EXPECT_NEAR(percentMore(damage(theirs, undead), damage(living, theirUndead)), -10, 0.5);
	EXPECT_NEAR(percentMore(damage(theirs, undead, true), damage(living, theirUndead, true)), -10, 0.5);
	EXPECT_EQ(damage(theirs, living), damage(living, theirs));
}

TEST_F(ReworkedArtifactsTest, GnollKingsBucklerProtectsLowLevels)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:bucklerOfTheGnollKing", ArtifactPosition::LEFT_HAND));
	const auto * low = own("core:griffin");
	const auto * high = own("core:swordsman", 1);
	const auto * theirLow = enemy("core:griffin");
	const auto * theirHigh = enemy("core:swordsman", 1);
	EXPECT_EQ(gainedDefense(), 0);
	EXPECT_NEAR(percentMore(damage(theirHigh, low), damage(high, theirLow)), -10, 0.5);
	EXPECT_EQ(damage(theirLow, high), damage(low, theirHigh));
}

TEST_F(ReworkedArtifactsTest, ShieldOfTheDamnedLowersEnemyMorale)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:shieldOfTheDamned", ArtifactPosition::LEFT_HAND));
	const auto * ours = own("core:marksman");
	const auto * theirs = enemy("core:marksman");
	const auto * theirUndead = enemy("core:skeleton", 1);
	const auto morale = [](const CStack * stack)
	{
		return stack->valOfBonuses(Selector::type()(BonusType::MORALE).And(Selector::sourceTypeSel(BonusSource::ARTIFACT)));
	};
	EXPECT_EQ(gainedDefense(), 0);
	EXPECT_NEAR(percentMore(damage(theirs, ours), damage(ours, theirs)), -5, 0.5);
	EXPECT_EQ(morale(ours), 0);
	EXPECT_EQ(morale(theirs), -1);
	EXPECT_EQ(theirUndead->moraleVal(), 0);
}

TEST_F(ReworkedArtifactsTest, SentinelsShieldTakesAPointOfAttack)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:sentinelsShield", ArtifactPosition::LEFT_HAND));
	const auto * ours = own("core:marksman");
	const auto * theirs = enemy("core:marksman");
	EXPECT_EQ(attackBefore, 100);
	EXPECT_EQ(gainedAttack(), -1);
	EXPECT_EQ(gainedDefense(), 0);
	EXPECT_EQ(ours->getAttack(false), theirs->getAttack(false) - 1);
	defenderSideHero->setPrimarySkill(PrimarySkill::ATTACK, 99, ChangeValueMode::ABSOLUTE);
	EXPECT_NEAR(percentMore(damage(theirs, ours), damage(ours, theirs)), -10, 0.5);
	EXPECT_NEAR(percentMore(damage(theirs, ours, true), damage(ours, theirs, true)), -10, 0.5);
	giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode("core:swordOfHellfire")), ArtifactPosition::RIGHT_HAND);
	EXPECT_EQ(gainedAttack(), 1) << "Both items count in full: +2 and -1";
}
