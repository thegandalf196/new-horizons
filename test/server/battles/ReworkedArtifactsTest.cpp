/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HeroCommandFixture.h"

#include "../../../lib/GameConstants.h"
#include "../../../lib/battle/BattleAttackInfo.h"
#include "../../../lib/battle/DoubleDamageChance.h"
#include "../../../lib/modding/CModHandler.h"
#include "../../../lib/spells/CSpell.h"

namespace
{
/// Weapons and shields whose effect reaches the army. Both sides field the same creatures and only
/// the attacking hero wears an item, so a difference between the sides comes from that item.
class ReworkedArtifactsTest : public HeroCommandFixture
{
protected:
	static constexpr int row = 2 * GameConstants::BFIELD_WIDTH;

	void SetUp() override
	{
		HeroCommandFixture::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires the New Horizons content module";
	}

	void mapLoaded(CMap * loaded) override
	{
		HeroCommandFixture::mapLoaded(loaded);
		loaded->overrideGameSetting(EGameSettings::MAGIC_NEW_HORIZONS,
			JsonNode(JsonPath::builtin("config/newHorizonsMagic")));
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS,
			JsonNode(JsonPath::builtin("config/newHorizonsPerks")));
	}

	void startBattleWearing(const char * artifact, ArtifactPosition slot)
	{
		startGame();
		for(const auto skill : {PrimarySkill::ATTACK, PrimarySkill::DEFENSE})
			attackerSideHero->setPrimarySkill(skill, 100, ChangeValueMode::ABSOLUTE);
		attackBefore = attackerSideHero->getPrimSkillLevel(PrimarySkill::ATTACK);
		defenseBefore = attackerSideHero->getPrimSkillLevel(PrimarySkill::DEFENSE);
		giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode(artifact)), slot);
		startBattle();
	}

	CStack * own(const char * creature, int place = 0)
	{
		return addStack(BattleSide::ATTACKER, creatureByName(creature), BattleHex(leftHex - 4 * GameConstants::BFIELD_WIDTH + place * row), 100);
	}

	CStack * enemy(const char * creature, int place = 0)
	{
		return addStack(BattleSide::DEFENDER, creatureByName(creature), BattleHex(rightHex + 1 - 4 * GameConstants::BFIELD_WIDTH + place * row), 100);
	}

	int64_t damage(const CStack * attacker, const CStack * defender, bool ranged = false) const
	{
		return battle()->calculateDmgRange(BattleAttackInfo(attacker, defender, 0, ranged)).damage.max;
	}

	/// How much more, in percent, the first attack deals than the second.
	static double percentMore(int64_t first, int64_t second)
	{
		return 100.0 * static_cast<double>(first) / static_cast<double>(second) - 100;
	}

	int gainedAttack() const { return attackerSideHero->getPrimSkillLevel(PrimarySkill::ATTACK) - attackBefore; }
	int gainedDefense() const { return attackerSideHero->getPrimSkillLevel(PrimarySkill::DEFENSE) - defenseBefore; }

	int attackBefore = 0;
	int defenseBefore = 0;
};
}

TEST_F(ReworkedArtifactsTest, CentaurAxeStrengthensMeleeAttacksOnly)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:centaurAxe", ArtifactPosition::RIGHT_HAND));
	const auto * ours = own("core:marksman");
	const auto * theirs = enemy("core:marksman");
	EXPECT_EQ(gainedAttack(), 5);
	EXPECT_NEAR(percentMore(damage(ours, theirs), damage(theirs, ours)), 3, 0.5);
	EXPECT_EQ(damage(ours, theirs, true), damage(theirs, ours, true));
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
	EXPECT_NEAR(percentMore(damage(ours, living), damage(living, ours)), 8, 0.5);
	// Damage bonuses add up, so the ranged share is measured where the shot has no Attack advantage.
	EXPECT_NEAR(percentMore(damage(ours, armored, true), damage(living, ourArmored, true)), 8, 0.5);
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
	const auto cast = [&](const char * spell, const CGHeroInstance * hero)
	{
		return SpellID(SpellID::decode(spell)).toSpell()->adjustRawDamage(hero, theirs, 1000);
	};
	EXPECT_EQ(gainedAttack(), 10);
	EXPECT_EQ(cast("core:fireball", attackerSideHero), 1150);
	EXPECT_EQ(cast("core:iceBolt", attackerSideHero), 1000);
	EXPECT_EQ(cast("core:fireball", defenderSideHero), 1000);
	EXPECT_EQ(damage(ours, theirs), damage(theirs, ours));
}

TEST_F(ReworkedArtifactsTest, DwarvenShieldProtectsInMelee)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:shieldOfTheDwarvenLords", ArtifactPosition::LEFT_HAND));
	const auto * ours = own("core:marksman");
	const auto * theirs = enemy("core:marksman");
	EXPECT_EQ(gainedDefense(), 5);
	EXPECT_NEAR(percentMore(damage(theirs, ours), damage(ours, theirs)), -3, 0.5);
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

TEST_F(ReworkedArtifactsTest, SentinelsShieldTakesAShareOfTheHerosOwnAttack)
{
	ASSERT_NO_FATAL_FAILURE(startBattleWearing("core:sentinelsShield", ArtifactPosition::LEFT_HAND));
	const auto * ours = own("core:marksman");
	const auto * theirs = enemy("core:marksman");
	EXPECT_EQ(attackBefore, 100);
	EXPECT_EQ(gainedAttack(), -10);
	EXPECT_EQ(gainedDefense(), 0);
	EXPECT_NEAR(percentMore(damage(theirs, ours), damage(ours, theirs)), -10, 0.5);
	EXPECT_NEAR(percentMore(damage(theirs, ours, true), damage(ours, theirs, true)), -10, 0.5);
	giveArtifact(attackerSideHero, ArtifactID(ArtifactID::decode("core:centaurAxe")), ArtifactPosition::RIGHT_HAND);
	EXPECT_EQ(gainedAttack(), -5) << "Attack from another item stays whole";
}
