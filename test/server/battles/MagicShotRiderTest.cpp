/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "MagicShotPayloadFixture.h"

#include "../../../lib/battle/NewHorizonsCoordinatedMarks.h"
#include "../../../lib/battle/NewHorizonsShroud.h"
#include "../../../lib/battle/RelentlessAssaultState.h"
#include "../../../lib/battle/SideInBattle.h"

class MagicShotRiderTest : public MagicShotPayloadFixture
{
};

TEST_F(MagicShotRiderTest, TargetCallerAddsItsRiderToAMarkedShot)
{
	ASSERT_NO_FATAL_FAILURE(world());
	// Use a hero without Orrin's Volley so the order itself never fires a shot.
	attackerSideHero->setHeroType(HeroTypeID(HeroTypeID::decode("core:ingham")));
	const std::string skill(newHorizonsArchery::SKILL);
	attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode(skill)), MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	ASSERT_NO_FATAL_FAILURE(field());
	grant(shooter, BonusType::MAGIC_SHOT, 1);
	ASSERT_NO_FATAL_FAILURE(begin());
	ASSERT_TRUE(submit(BattleAction::makeTargetedHeroCommand(BattleSide::ATTACKER, HeroCommand::FOCUS_FIRE, target->unitId())));
	const auto percent = battle()->battleTargetedRangedCommandPercent(shooter, target, true);
	ASSERT_GT(percent, 0);
	const auto marked = shot();
	attackerSideHero->applyPerkSelection({skill, "new-horizons:archery.targetCaller"});
	ASSERT_TRUE(newHorizonsArchery::hasTargetCaller(attackerSideHero));
	ASSERT_EQ(battle()->battleTargetedRangedCommandPercent(shooter, target, true), percent);
	EXPECT_GT(shot().min, marked.max);
	ASSERT_NO_FATAL_FAILURE(expectShots());
}

TEST_F(MagicShotRiderTest, BloodrageAppliesWithoutASpellLikeAttack)
{
	ASSERT_NO_FATAL_FAILURE(world());
	const auto skill = SecondarySkill(SecondarySkill::decode("new-horizons:bloodrage"));
	ASSERT_TRUE(skill.hasValue());
	attackerSideHero->setSecSkillLevel(skill, MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	ASSERT_NO_FATAL_FAILURE(field());
	ASSERT_FALSE(shooter->hasBonusOfType(BonusType::SPELL_LIKE_ATTACK));
	grant(shooter, BonusType::MAGIC_SHOT, 1);
	ASSERT_NO_FATAL_FAILURE(begin());
	auto & side = battle()->getSide(BattleSide::ATTACKER);
	ASSERT_GE(side.bloodrageCapPercent, 10);
	side.bloodrageDamagePercent = 0;
	const auto plain = shot();
	side.bloodrageDamagePercent = 10;
	ASSERT_EQ(battle()->battleGetBloodrageDamagePercent(shooter, target), 10);
	EXPECT_GT(shot().min, plain.max);
	ASSERT_NO_FATAL_FAILURE(expectShots());
}

TEST_F(MagicShotRiderTest, CombinedArmsAdmitsABearersPhysicalMelee)
{
	ASSERT_NO_FATAL_FAILURE(world());
	attackerSideHero->setHeroType(HeroTypeID(HeroTypeID::decode("core:ingham")));
	ASSERT_NO_FATAL_FAILURE(combinedArms());
	ASSERT_NO_FATAL_FAILURE(field("core:lich", BattleHex(leftHex - 4)));
	ASSERT_TRUE(shooter->hasBonusOfType(BonusType::SPELL_LIKE_ATTACK));
	ASSERT_NO_FATAL_FAILURE(begin());
	ASSERT_TRUE(submit(BattleAction::makeTargetedHeroCommand(BattleSide::ATTACKER, HeroCommand::FOCUS_FIRE, target->unitId())));
	const auto before = battle()->calculateDmgRange(BattleAttackInfo(shooter, target, 0, false));
	ASSERT_EQ(before.attackerOrderCause, HeroCommand::NONE);
	grant(shooter, BonusType::MAGIC_SHOT, 1);
	const BattleAttackInfo melee(shooter, target, 0, false);
	ASSERT_TRUE(melee.physicalDamage);
	ASSERT_FALSE(melee.magicShot);
	const auto ordered = battle()->calculateDmgRange(melee);
	EXPECT_EQ(ordered.attackerOrderCause, HeroCommand::FOCUS_FIRE);
	EXPECT_GT(ordered.damage.min, before.damage.max);
	ASSERT_NO_FATAL_FAILURE(expectProjection(melee));
	blockRetaliation(shooter);
	ASSERT_TRUE(attack(shooter, target->getPosition()));
	ASSERT_EQ(server.attacks.size(), 1u);
	ASSERT_EQ(server.attacks.front().bsa.size(), 1u);
	EXPECT_FALSE(server.attacks.front().shot());
	EXPECT_EQ(server.attacks.front().bsa.front().damageKind, battle::DamageKind::MELEE);
	EXPECT_EQ(server.attacks.front().bsa.front().damageAmount, ordered.damage.min);
}

TEST_F(MagicShotRiderTest, PerfectMomentAppliesButPatientHunterStaysPhysical)
{
	ASSERT_NO_FATAL_FAILURE(world());
	ASSERT_NO_FATAL_FAILURE(learn(attackerSideHero, "new-horizons:sylvanLuck", {"serendipity", "startle", "perfectMoment"}));
	ASSERT_NO_FATAL_FAILURE(field());
	grant(shooter, BonusType::MAGIC_SHOT, 1);
	ASSERT_NO_FATAL_FAILURE(begin());
	const auto tactics = battle()->getSylvanLuckState(BattleSide::ATTACKER).tactics;
	ASSERT_TRUE(tactics.patientHunter);
	ASSERT_TRUE(tactics.perfectMoment);
	const auto plain = shot();
	shooter->waitedThisTurn = true;
	ASSERT_TRUE(shooter->battlecraftWaitBonusAvailable());
	EXPECT_EQ(shot().min, plain.min);
	BattleAttackInfo lucky(shooter, target, 0, true);
	lucky.luckyStrike = true;
	const auto result = battle()->calculateDmgRange(lucky);
	EXPECT_NEAR(result.damage.min, plain.min * 3.5, 3.5);
	ASSERT_NO_FATAL_FAILURE(expectProjection(lucky));
}

TEST_F(MagicShotRiderTest, RelentlessAssaultIncludesOnlyABearingLich)
{
	ASSERT_NO_FATAL_FAILURE(world());
	ASSERT_NO_FATAL_FAILURE(learn(attackerSideHero, "new-horizons:offense", {"executioner", "armorPiercer", "relentlessAssault"}));
	ASSERT_NO_FATAL_FAILURE(field("core:lich"));
	ASSERT_TRUE(shooter->hasBonusOfType(BonusType::SPELL_LIKE_ATTACK));
	ASSERT_NO_FATAL_FAILURE(begin());
	RelentlessAssaultState chain;
	chain.recordAttack(target->unitId());
	chain.beginActivation();
	battle()->setRelentlessAssaultState(BattleSide::ATTACKER, chain);
	EXPECT_EQ(battle()->battleGetRelentlessAssaultDamagePercent(shooter, target), 0);
	grant(shooter, BonusType::MAGIC_SHOT, 1);
	BattleAttackInfo repeated(shooter, target, 0, true);
	const auto plain = shot();
	repeated.relentlessAssaultDamagePercent = battle()->battleGetRelentlessAssaultDamagePercent(shooter, target);
	ASSERT_EQ(repeated.relentlessAssaultDamagePercent, 10);
	EXPECT_GT(battle()->calculateDmgRange(repeated).damage.min, plain.max);
	ASSERT_NO_FATAL_FAILURE(expectProjection(repeated));
}

TEST_F(MagicShotRiderTest, DeepFlankIncludesAnOrdinaryMagicShotBetweenAllies)
{
	ASSERT_NO_FATAL_FAILURE(world());
	ASSERT_NO_FATAL_FAILURE(learn(attackerSideHero, "new-horizons:shroudOfMalassa", {"backstab", "deepFlank"}));
	ASSERT_TRUE(newHorizonsShroud::hasDeepFlank(attackerSideHero));
	ASSERT_NO_FATAL_FAILURE(field());
	grant(shooter, BonusType::MAGIC_SHOT, 1);
	ASSERT_FALSE(shooter->hasBonusOfType(BonusType::SPELL_LIKE_ATTACK));
	ASSERT_NE(addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(7, 5), 10), nullptr);
	ASSERT_NE(addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(9, 5), 10), nullptr);
	ASSERT_NO_FATAL_FAILURE(begin());
	BattleAttackInfo primary(shooter, target, 0, true);
	EXPECT_EQ(battle()->battleDeepFlankDamagePercent(primary), 20.0);
	primary.secondaryAttack = true;
	EXPECT_EQ(battle()->battleDeepFlankDamagePercent(primary), 0.0);
	ASSERT_NO_FATAL_FAILURE(expectShots());
}

TEST_F(MagicShotRiderTest, PointBlankAdmitsABearingLichForDirectAndReactionShots)
{
	ASSERT_NO_FATAL_FAILURE(world());
	ASSERT_NO_FATAL_FAILURE(learn(attackerSideHero, "new-horizons:battlecraft", {"overwatch"}));
	ASSERT_NO_FATAL_FAILURE(learn(attackerSideHero, "new-horizons:archery", {"pointBlankShot"}));
	ASSERT_NO_FATAL_FAILURE(field("core:lich", BattleHex(leftHex - 4)));
	ASSERT_TRUE(shooter->hasBonusOfType(BonusType::SPELL_LIKE_ATTACK));
	ASSERT_NO_FATAL_FAILURE(begin());
	shooter->battlecraftOverwatchReadyRound = battle()->battleGetRound();
	ASSERT_TRUE(battle()->battleOverwatchReady(shooter));
	const auto to = target->getPosition();
	const BattleHex from(15, 5);
	EXPECT_FALSE(battle()->battleCanShoot(shooter, to));
	EXPECT_FALSE(battle()->battleCanShootAction(shooter, to));
	EXPECT_FALSE(battle()->battleCanOverwatch(shooter, target, from, to));
	grant(shooter, BonusType::MAGIC_SHOT, 1);
	EXPECT_TRUE(battle()->battleCanShoot(shooter, to));
	EXPECT_TRUE(battle()->battleCanShootAction(shooter, to));
	EXPECT_TRUE(battle()->battleCanOverwatch(shooter, target, from, to));
	ASSERT_NO_FATAL_FAILURE(expectShots());
}

TEST_F(MagicShotRiderTest, AMonkPlacesTheMarkWithoutLettingMagicConsumeIt)
{
	ASSERT_NO_FATAL_FAILURE(world());
	attackerSideHero->setHeroType(HeroTypeID(HeroTypeID::decode("core:ingham")));
	ASSERT_NO_FATAL_FAILURE(field("core:monk"));
	grant(shooter, BonusType::MAGIC_SHOT, 1);
	auto * ally = addStack(BattleSide::ATTACKER, creatureByName("core:archer"), BattleHex(7, 5), 10);
	ASSERT_NE(ally, nullptr);
	grant(ally, BonusType::MAGIC_SHOT, 1);
	grant(ally, BonusType::FREE_SHOOTING, 0);
	ASSERT_NO_FATAL_FAILURE(begin());
	BattleAttackInfo primary(shooter, target, 0, true);
	ASSERT_TRUE(newHorizonsCoordinatedMarks::needsProjection(*battle(), primary));
	const auto mark = newHorizonsCoordinatedMarks::consecratingShot(*battle(), primary);
	ASSERT_TRUE(mark);
	EXPECT_EQ(mark->statusIdentity, "consecratedTarget");
	primary.secondaryAttack = true;
	EXPECT_FALSE(newHorizonsCoordinatedMarks::consecratingShot(*battle(), primary));
	EXPECT_FALSE(newHorizonsCoordinatedMarks::needsProjection(*battle(), primary));
	ASSERT_NO_FATAL_FAILURE(expectShots());
	ASSERT_TRUE(newHorizonsCoordinatedMarks::hasMark(*target));
	ASSERT_TRUE(battle()->battleCanShoot(ally, target->getPosition()));
	const BattleAttackInfo otherShot(ally, target, 0, true);
	ASSERT_TRUE(otherShot.magicShot);
	EXPECT_FALSE(newHorizonsCoordinatedMarks::needsProjection(*battle(), otherShot));
	EXPECT_TRUE(newHorizonsCoordinatedMarks::consumed(*battle(), otherShot).empty());
	EXPECT_EQ(newHorizonsCoordinatedMarks::creatureDefenseIgnorePercent(*battle(), otherShot), 0);
	const BattleAttackInfo melee(ally, target, 0, false);
	EXPECT_TRUE(newHorizonsCoordinatedMarks::needsProjection(*battle(), melee));
	EXPECT_EQ(newHorizonsCoordinatedMarks::consumed(*battle(), melee).size(), 1u);
	EXPECT_EQ(newHorizonsCoordinatedMarks::creatureDefenseIgnorePercent(*battle(), melee), 25);
}
