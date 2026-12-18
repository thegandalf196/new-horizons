/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"

#include "EngagementForecastFixture.h"

#include "../../../lib/entities/hero/CHero.h"
#include "../../../lib/mapping/CMap.h"
#include "../../../lib/spells/CSpell.h"

/// Each cause an attack is not described for, met by an attack that has it and by nothing else.
class EngagementRefusalTest : public engagementTest::EngagementForecastFixture
{
protected:
	/// The attacking side's hero, when a case needs its specialty.
	const char * attackerHero = nullptr;

	void mapLoaded(CMap * loaded) override
	{
		EngagementForecastFixture::mapLoaded(loaded);
		if(!attackerHero)
			return;
		for(const auto & object : loaded->objects)
			if(auto * hero = dynamic_cast<CGHeroInstance *>(object.get()); hero && hero->getOwner() == PlayerColor(0))
				hero->setHeroType(HeroTypeID(HeroTypeID::decode(attackerHero)));
	}

	void begin()
	{
		startGame();
		startBattle();
		beginCombat();
	}

	/// The cause `striker` striking a Swordsman stack beside it is not described for.
	std::string meleeCause(const char * striker, const std::function<void(CStack *)> & prepare = {})
	{
		auto * attacker = addStack(BattleSide::ATTACKER, creatureByName(striker), BattleHex(5, 5), 10);
		auto * defender = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(6, 5), 10);
		if(!attacker || !defender)
			return "no stacks";
		calm(attacker, defender);
		if(prepare)
			prepare(attacker);
		const auto description = battle::engagement::meleeEngagement(*battle(), *attacker, *defender, {attacker->getPosition()});
		remove(attacker, defender);
		return description.unsupported;
	}
};

TEST_F(EngagementRefusalTest, AWarMachineIsNotAnOrdinaryCreatureAttacker)
{
	begin();
	auto * ballista = addStack(BattleSide::ATTACKER, creatureByName("core:ballista"), BattleHex(2, 5), 1);
	auto * target = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(12, 5), 10);
	ASSERT_TRUE(ballista && target);
	EXPECT_EQ(battle::engagement::rangedEngagement(*battle(), *ballista, *target).unsupported,
		"not an ordinary creature attacker");
	remove(ballista, target);
}

TEST_F(EngagementRefusalTest, ASpellBeforeTheAttack)
{
	begin();
	EXPECT_EQ(meleeCause("core:swordsman"), "");
	EXPECT_EQ(meleeCause("core:swordsman", [this](CStack * attacker)
	{
		grant(attacker, BonusType::SPELL_BEFORE_ATTACK, 100, BonusSubtypeID(SpellID(SpellID::BLESS)));
	}), "spell before attack");
}

TEST_F(EngagementRefusalTest, AnOgresBloodlustUnderKrellion)
{
	attackerHero = "core:krellion";
	begin();
	// Bloodlust falls on one of the Ogres' side's units at random after their melee blow.
	EXPECT_EQ(meleeCause("core:ogre"), "Bloodlust after an Ogre's melee blow");
	EXPECT_EQ(meleeCause("core:goblin"), "");
}

TEST_F(EngagementRefusalTest, CounterfireFromAFurtherTargetOfAPhysicalAreaShot)
{
	startGame();
	const int archery = SecondarySkill::decode(std::string(newHorizonsArchery::SKILL));
	ASSERT_GE(archery, 0);
	defenderSideHero->setSecSkillLevel(SecondarySkill(archery), MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	defenderSideHero->applyPerkSelection({std::string(newHorizonsArchery::SKILL), std::string(newHorizonsArchery::COUNTERFIRE)});
	startBattle();
	beginCombat();
	auto * shooter = addStack(BattleSide::ATTACKER, creatureByName("core:marksman"), BattleHex(2, 5), 10);
	auto * target = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(12, 5), 10);
	auto * further = addStack(BattleSide::DEFENDER, creatureByName("core:archer"), BattleHex(12, 5).copyToNorthWest(), 10);
	ASSERT_TRUE(shooter && target && further);
	EXPECT_EQ(battle::engagement::rangedEngagement(*battle(), *shooter, *target).unsupported, "");
	// makeAttack lets every stack a physical shot strikes answer with Counterfire; the walk answers only for the target.
	grant(shooter, BonusType::SHOOTS_ALL_ADJACENT);
	EXPECT_EQ(battle::engagement::rangedEngagement(*battle(), *shooter, *target).unsupported, "Counterfire from a further target");
	remove(shooter, target);
}

TEST_F(EngagementRefusalTest, ASpellAfterTheAttackTheForecastCannotFollow)
{
	begin();
	EXPECT_EQ(meleeCause("core:swordsman", [this](CStack * attacker)
	{
		grant(attacker, BonusType::SPELL_AFTER_ATTACK, 100, BonusSubtypeID(SpellID(SpellID::BLIND)));
	}), "");
	// Armageddon strikes the whole field, which no after-hit roll of a forecast plays.
	EXPECT_EQ(meleeCause("core:swordsman", [this](CStack * attacker)
	{
		grant(attacker, BonusType::SPELL_AFTER_ATTACK, 100, BonusSubtypeID(SpellID(SpellID::ARMAGEDDON)));
	}), "spell after attack: core:armageddon");
}
