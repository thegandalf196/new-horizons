/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "RunicReflectionFixture.h"
#include "../../../lib/spells/NewHorizonsShadowMagnitudes.h"

// The Dwarves' Magic Resistance shrinks a spell and the damage it kept out
// returns to their nearest enemy. Nothing is drawn, and nobody rejects a spell.

TEST_F(NewHorizonsRunicReflectionCombatTest, KeptOutDamageReturnsWithOnePaymentAndNoDraw)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto generator = wire(*gameHandler->randomizer);
	const auto nativeHealth = dwarf->getAvailableHealth(), ownHealth = casterArmy->getAvailableHealth();
	const auto mana = attackerSideHero->getManaAvailable();
	const auto command = battle()->getCommandResources(BattleSide::ATTACKER);
	ASSERT_TRUE(castArrow());
	EXPECT_EQ(dwarf->getAvailableHealth(), nativeHealth - 13); // 20 less 35% Magic Resistance.
	EXPECT_EQ(casterArmy->getAvailableHealth(), ownHealth - 7);
	EXPECT_EQ(attackerSideHero->getManaAvailable(), mana - 9);
	EXPECT_EQ(battle()->getHeroActionAllowances(BattleSide::ATTACKER).remainingCounts(battle()->getRound()).heroActions, 0u);
	EXPECT_EQ(battle()->getCommandResources(BattleSide::ATTACKER), command);
	const auto casts = server.castsOf(SpellID::LIGHTNING_BOLT);
	ASSERT_EQ(casts.size(), 1u);
	EXPECT_TRUE(casts.front().announcement.reflectedCres.empty());
	EXPECT_TRUE(casts.front().announcement.resistedCres.empty());
	EXPECT_EQ(wire(*gameHandler->randomizer), generator);
}

// Elemental Conduit raises the bolt from 20 to 23 after Magic Resistance, and so the return from 7 to 8.
TEST_F(NewHorizonsRunicReflectionCombatTest, TheReturnTakesTheMultipliersOfTheFinalDamage)
{
	spellBonusesMultiply = true;
	ASSERT_NO_FATAL_FAILURE(prepare(0, false, true));
	const auto * bolt = SpellID(SpellID::LIGHTNING_BOLT).toSpell();
	auto * plain = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(16, 9), 100);
	spells::BattleCast open(battle(), attackerSideHero, spells::Mode::HERO, bolt);
	ASSERT_EQ(bolt->battleMechanics(&open)->adjustEffectValue(plain), 23);
	const auto ownHealth = casterArmy->getAvailableHealth();
	ASSERT_TRUE(castArrow());
	EXPECT_EQ(casterArmy->getAvailableHealth(), ownHealth - 8);
}

TEST_F(NewHorizonsRunicReflectionCombatTest, EverySourceOfMagicResistanceCountsTowardTheReturn)
{
	ASSERT_NO_FATAL_FAILURE(prepare(15));
	const auto nativeHealth = dwarf->getAvailableHealth(), ownHealth = casterArmy->getAvailableHealth();
	ASSERT_TRUE(castArrow());
	EXPECT_EQ(dwarf->getAvailableHealth(), nativeHealth - 10); // 35% and 15% add up to the cap.
	EXPECT_EQ(casterArmy->getAvailableHealth(), ownHealth - 10);
}

TEST_F(NewHorizonsRunicReflectionCombatTest, AreaSpellReturnsOnlyTheShareOfTheDwarves)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode("new-horizons:havocMagic")), 1, ChangeValueMode::ABSOLUTE);
	attackerSideHero->addSpellToSpellbook(SpellID::FIREBALL);
	auto * secondOwn = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(69), 1000);
	auto * ordinaryVictim = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(73), 1000);
	const auto nativeHealth = dwarf->getAvailableHealth(), ownHealth = casterArmy->getAvailableHealth();
	const auto secondOwnHealth = secondOwn->getAvailableHealth(), ordinaryHealth = ordinaryVictim->getAvailableHealth();
	BattleAction action; action.actionType = EActionType::HERO_SPELL;
	action.side = BattleSide::ATTACKER; action.spell = SpellID::FIREBALL; action.aimToHex(dwarf->getPosition());
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action));
	const auto dealt = nativeHealth - dwarf->getAvailableHealth();
	EXPECT_EQ(dealt, 16);
	EXPECT_EQ(ordinaryVictim->getAvailableHealth(), ordinaryHealth - 25);
	EXPECT_EQ(casterArmy->getAvailableHealth(), ownHealth - (25 - dealt));
	EXPECT_EQ(secondOwn->getAvailableHealth(), secondOwnHealth) << "Only the nearest enemy receives the return";
	EXPECT_EQ(server.castsOf(SpellID::FIREBALL).size(), 1u);
}

TEST_F(NewHorizonsRunicReflectionCombatTest, LaterChainJumpReturnsOnlyWhatThatJumpLost)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode("new-horizons:havocMagic")), 3, ChangeValueMode::ABSOLUTE);
	attackerSideHero->addSpellToSpellbook(SpellID::CHAIN_LIGHTNING);
	auto * primary = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(73), 1000);
	const auto nativeHealth = dwarf->getAvailableHealth(), ownHealth = casterArmy->getAvailableHealth();
	const auto primaryHealth = primary->getAvailableHealth();
	const auto * spell = SpellID(SpellID::CHAIN_LIGHTNING).toSpell();
	spells::BattleCast prediction(battle(), attackerSideHero, spells::Mode::HERO, spell);
	const auto mechanics = spell->battleMechanics(&prediction);
	int64_t dwarfJump = -1, ownJump = -1;
	mechanics->forEachEffect([&](const spells::effects::Effect & effect)
	{
		if(const auto * damage = dynamic_cast<const spells::effects::native::Damage *>(&effect))
		{
			dwarfJump = damage->damageForTarget(1, mechanics.get(), dwarf);
			ownJump = damage->damageForTarget(2, mechanics.get(), casterArmy);
		}
		return true;
	});
	ASSERT_GT(dwarfJump, 0); ASSERT_GT(ownJump, 0);
	const auto returned = mechanics->magicResistancePreventedDamage(dwarf) * dwarfJump / mechanics->adjustEffectValue(dwarf);
	ASSERT_LT(returned, mechanics->magicResistancePreventedDamage(dwarf));
	BattleAction action; action.actionType = EActionType::HERO_SPELL;
	action.side = BattleSide::ATTACKER; action.spell = SpellID::CHAIN_LIGHTNING; action.aimToUnit(primary);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action));
	EXPECT_EQ(primary->getAvailableHealth(), primaryHealth - 130);
	EXPECT_EQ(dwarf->getAvailableHealth(), nativeHealth - dwarfJump);
	EXPECT_EQ(casterArmy->getAvailableHealth(), ownHealth - ownJump - returned);
}

TEST_F(NewHorizonsRunicReflectionCombatTest, CreatureCastReturnsWithoutChargingTheHeroOrAddingAnotherCreatureAction)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	casterArmy->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE,
		BonusType::SPELLCASTER, BonusSource::CREATURE_ABILITY, 1, BonusSourceID(), BonusSubtypeID(SpellID(SpellID::LIGHTNING_BOLT))));
	casterArmy->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE,
		BonusType::CASTS, BonusSource::CREATURE_ABILITY, 1, BonusSourceID()));
	ASSERT_EQ(casterArmy->casts.available(), 1);
	const auto nativeHealth = dwarf->getAvailableHealth(), ownHealth = casterArmy->getAvailableHealth();
	const auto mana = attackerSideHero->getManaAvailable();
	const auto allowance = battle()->getHeroActionAllowances(BattleSide::ATTACKER);
	const auto command = battle()->getCommandResources(BattleSide::ATTACKER);
	const battle::Target destination{battle::Destination(dwarf)};
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0),
		BattleAction::makeCreatureSpellcast(casterArmy, destination, SpellID::LIGHTNING_BOLT)));
	EXPECT_EQ(dwarf->getAvailableHealth(), nativeHealth - 13);
	EXPECT_EQ(casterArmy->getAvailableHealth(), ownHealth - 7);
	EXPECT_EQ(casterArmy->casts.available(), 0);
	EXPECT_TRUE(casterArmy->movedThisRound);
	EXPECT_EQ(attackerSideHero->getManaAvailable(), mana);
	EXPECT_EQ(battle()->getHeroActionAllowances(BattleSide::ATTACKER), allowance);
	EXPECT_EQ(battle()->getCommandResources(BattleSide::ATTACKER), command);
	ASSERT_EQ(server.castsOf(SpellID::LIGHTNING_BOLT).size(), 1u);
}
