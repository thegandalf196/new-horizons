/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"

#include "EngagementForecastFixture.h"

#include "../../../lib/battle/HeroCommand.h"
#include "../../../lib/battle/PassiveDivineMandate.h"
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

	/// Issues `command` for the attacking side, its Divine Mandate riders those of `perks`.
	void order(HeroCommand command, uint16_t perks)
	{
		HeroOrderState state;
		state.command = command;
		state.issuedRound = battle()->getRound();
		if(perks)
			state.passiveDivineMandate = newHorizonsPassiveDivineMandate::Policy{1, perks};
		battle()->setHeroOrderState(BattleSide::ATTACKER, state);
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

TEST_F(EngagementRefusalTest, DivineFuryUnderAnOrder)
{
	begin();
	order(HeroCommand::RIPOSTE, 0);
	EXPECT_EQ(meleeCause("core:crusader"), "");
	// Holy Wrath, a hero spell, may follow any blow of a striker under the Order.
	order(HeroCommand::RIPOSTE, static_cast<uint16_t>(newHorizonsPassiveDivineMandate::Perk::DIVINE_FURY));
	EXPECT_EQ(meleeCause("core:crusader"), "Divine Fury");
}

TEST_F(EngagementRefusalTest, AChargeTheFirstBlowSpends)
{
	begin();
	auto * attacker = addStack(BattleSide::ATTACKER, creatureByName("core:crusader"), BattleHex(2, 5), 10);
	auto * defender = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(6, 5), 10);
	ASSERT_TRUE(attacker && defender);
	calm(attacker, defender);
	const BattleHex from(5, 5);
	const int distance = static_cast<int>(battle()->battleGetDistances(attacker, attacker->getPosition())[from.toInt()]);
	ASSERT_GE(distance, 3);
	const auto cause = [&](int travel)
	{
		return battle::engagement::meleeEngagement(*battle(), *attacker, *defender, {from, travel, 0}).unsupported;
	};
	order(HeroCommand::CHARGE, 0);
	EXPECT_EQ(cause(distance), "");
	// Knightly Valor's damage is the Charge's: the walk now consumes Charge on a per-walk Order
	// copy right after the first primary hit, so Charge attacks are described instead of refused.
	order(HeroCommand::CHARGE, static_cast<uint16_t>(newHorizonsPassiveDivineMandate::Perk::KNIGHTLY_VALOR));
	EXPECT_EQ(cause(distance), "");
	EXPECT_EQ(cause(2), "");
	remove(attacker, defender);
}

TEST_F(EngagementRefusalTest, AUnitRisingAgainBeforeALaterBlow)
{
	begin();
	auto * attacker = addStack(BattleSide::ATTACKER, creatureByName("core:crusader"), BattleHex(5, 5), 10);
	auto * phoenix = addStack(BattleSide::DEFENDER, creatureByName("core:phoenix"), BattleHex(6, 5), 1);
	ASSERT_TRUE(attacker && phoenix);
	calm(attacker, phoenix);
	const auto shown = [&]
	{
		const auto description = battle::engagement::meleeEngagement(*battle(), *attacker, *phoenix, {attacker->getPosition()});
		EXPECT_TRUE(description.supported()) << description.unsupported;
		return battle::engagement::forecast(*battle(), description, *attacker, *phoenix).unspanned;
	};
	EXPECT_EQ(shown(), "");
	// With a few Health left the first blow destroys the Phoenix, which rises for the second.
	spend(phoenix, [](battle::CUnitState & state)
	{
		int64_t wound = state.getAvailableHealth() - 5;
		state.damage(wound);
	});
	EXPECT_EQ(shown(), battle::engagement::RISES_AGAIN);
	remove(attacker, phoenix);
}

namespace
{
/// The forecast of `attacker` striking `defender` beside it, and why it is not shown.
std::string engagementUnshown(const CBattleInfoCallback & battle, const CStack * attacker, const CStack * defender)
{
	const auto description = battle::engagement::meleeEngagement(battle, *attacker, *defender, {attacker->getPosition()});
	if(!description.supported())
		return "not described: " + description.unsupported;
	return battle::engagement::forecast(battle, description, *attacker, *defender).unspanned;
}
}

TEST_F(EngagementRefusalTest, AStrikeBeforeTheFirstBlowThatSendsDamageBack)
{
	begin();
	// The Swordsmen strike first; what the Sultans' Fire Shield sends back at them, and so the
	// Swordsmen the Sultans' blow then meets, moves with that roll.
	auto * attacker = addStack(BattleSide::ATTACKER, creatureByName("core:efreetSultan"), BattleHex(5, 5), 10);
	auto * defender = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(6, 5), 30);
	ASSERT_TRUE(attacker && defender);
	calm(attacker, defender);
	EXPECT_EQ(engagementUnshown(*battle(), attacker, defender), "");
	grant(defender, BonusType::FIRST_STRIKE, 0, BonusCustomSubtype::damageTypeAll);
	EXPECT_EQ(engagementUnshown(*battle(), attacker, defender), battle::engagement::BEFORE_FIRST_BLOW);
	remove(attacker, defender);
}

TEST_F(EngagementRefusalTest, DamageSentBackByALaterBlow)
{
	begin();
	// The Sultans answer the first blow, and the second blow's Fire Shield reads the Crusaders
	// that answer left.
	auto * attacker = addStack(BattleSide::ATTACKER, creatureByName("core:crusader"), BattleHex(5, 5), 10);
	auto * defender = addStack(BattleSide::DEFENDER, creatureByName("core:efreetSultan"), BattleHex(6, 5), 12);
	ASSERT_TRUE(attacker && defender);
	calm(attacker, defender);
	EXPECT_EQ(engagementUnshown(*battle(), attacker, defender), battle::engagement::SENT_BACK_LATER);
	// Unanswered, the second blow's Fire Shield reads only what the first left.
	blockRetaliation(attacker);
	EXPECT_EQ(engagementUnshown(*battle(), attacker, defender), "");
	remove(attacker, defender);
}

TEST_F(EngagementRefusalTest, AFirstBlowThatHealsAndBurnsItsStriker)
{
	begin();
	// Life Drain heals the Vampire Lords by what the blow deals; Fire Shield burns them by it.
	for(const auto & [target, cause] : {std::pair{"core:swordsman", ""}, std::pair{"core:efreetSultan", battle::engagement::HEALS_AND_BURNS}})
	{
		auto * attacker = addStack(BattleSide::ATTACKER, creatureByName("core:vampireLord"), BattleHex(5, 5), 10);
		auto * defender = addStack(BattleSide::DEFENDER, creatureByName(target), BattleHex(6, 5), 12);
		ASSERT_TRUE(attacker && defender);
		calm(attacker, defender);
		EXPECT_EQ(engagementUnshown(*battle(), attacker, defender), cause) << target;
		remove(attacker, defender);
	}
}
