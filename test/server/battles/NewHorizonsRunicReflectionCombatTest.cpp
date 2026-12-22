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
	EXPECT_EQ(attackerSideHero->getManaAvailable(), mana - 4);
	EXPECT_EQ(battle()->getHeroActionAllowances(BattleSide::ATTACKER).remainingCounts(battle()->getRound()).heroActions, 0u);
	EXPECT_EQ(battle()->getCommandResources(BattleSide::ATTACKER), command);
	const auto casts = server.castsOf(SpellID::MAGIC_ARROW);
	ASSERT_EQ(casts.size(), 1u);
	EXPECT_TRUE(casts.front().announcement.reflectedCres.empty());
	EXPECT_TRUE(casts.front().announcement.resistedCres.empty());
	EXPECT_EQ(wire(*gameHandler->randomizer), generator);
}

// Elemental Conduit raises the arrow from 20 to 23 after Magic Resistance, and so the return from 7 to 8.
TEST_F(NewHorizonsRunicReflectionCombatTest, TheReturnTakesTheMultipliersOfTheFinalDamage)
{
	ASSERT_NO_FATAL_FAILURE(prepare(0, false, true));
	const auto * arrow = SpellID(SpellID::MAGIC_ARROW).toSpell();
	auto * plain = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(16, 9), 100);
	spells::BattleCast open(battle(), attackerSideHero, spells::Mode::HERO, arrow);
	ASSERT_EQ(arrow->battleMechanics(&open)->adjustEffectValue(plain), 23);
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
		BonusType::SPELLCASTER, BonusSource::CREATURE_ABILITY, 1, BonusSourceID(), BonusSubtypeID(SpellID(SpellID::MAGIC_ARROW))));
	casterArmy->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE,
		BonusType::CASTS, BonusSource::CREATURE_ABILITY, 1, BonusSourceID()));
	ASSERT_EQ(casterArmy->casts.available(), 1);
	const auto nativeHealth = dwarf->getAvailableHealth(), ownHealth = casterArmy->getAvailableHealth();
	const auto mana = attackerSideHero->getManaAvailable();
	const auto allowance = battle()->getHeroActionAllowances(BattleSide::ATTACKER);
	const auto command = battle()->getCommandResources(BattleSide::ATTACKER);
	const battle::Target destination{battle::Destination(dwarf)};
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0),
		BattleAction::makeCreatureSpellcast(casterArmy, destination, SpellID::MAGIC_ARROW)));
	EXPECT_EQ(dwarf->getAvailableHealth(), nativeHealth - 13);
	EXPECT_EQ(casterArmy->getAvailableHealth(), ownHealth - 7);
	EXPECT_EQ(casterArmy->casts.available(), 0);
	EXPECT_TRUE(casterArmy->movedThisRound);
	EXPECT_EQ(attackerSideHero->getManaAvailable(), mana);
	EXPECT_EQ(battle()->getHeroActionAllowances(BattleSide::ATTACKER), allowance);
	EXPECT_EQ(battle()->getCommandResources(BattleSide::ATTACKER), command);
	ASSERT_EQ(server.castsOf(SpellID::MAGIC_ARROW).size(), 1u);
}

TEST_F(NewHorizonsRunicReflectionCombatTest, NativeCreatureCasterFactsSurviveActualSourceRemovalWithoutBorrowingItsGraph)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	casterArmy->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE,
		BonusType::CREATURE_SPELL_POWER, BonusSource::CREATURE_ABILITY, 50, BonusSourceID()));
	const auto * spell = SpellID(SpellID::MAGIC_ARROW).toSpell();
	const int power = casterArmy->getEffectPower(spell);
	const auto id = casterArmy->unitId();
	const battle::Units recipients{dwarf};
	auto snapshot = spells::captureRunicCreatureCaster(*casterArmy, *spell, *battle(), recipients);
	ASSERT_NE(snapshot, nullptr);
	auto * reserve = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(69), 1000);
	BattleUnitsChanged remove; remove.battleID = BattleID(0);
	remove.changedStacks.emplace_back(id, UnitChanges::EOperation::REMOVE);
	gameHandler->sendAndApply(remove);
	const auto * removed = battle()->battleGetUnitByID(id);
	ASSERT_NE(removed, nullptr);
	ASSERT_TRUE(removed->isGhost());
	EXPECT_EQ(spells::captureRunicCreatureCaster(*removed, *spell, *battle(), recipients), nullptr);
	EXPECT_EQ(snapshot->getCasterUnitId(), id);
	EXPECT_EQ(snapshot->getCasterOwner(), PlayerColor(0));
	EXPECT_EQ(snapshot->getEffectPower(spell), power);
	EXPECT_EQ(snapshot->getSpellBonus(spell, 123, dwarf), 123);
	EXPECT_EQ(snapshot->getSpecificSpellBonus(spell, 456), 456);
	MetaString description;
	EXPECT_NO_THROW(snapshot->getCastDescription(spell, recipients, description));
	const auto reserveBefore = reserve->save();
	EXPECT_THROW(snapshot->spendMana(gameHandler->spellEnv.get(), 1), std::logic_error);
	EXPECT_EQ(reserve->save(), reserveBefore);
}

TEST_F(NewHorizonsRunicReflectionCombatTest, NativeCasterSnapshotRejectsForeignOccurrenceWrappersAndOtherBattleDomains)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto * spell = SpellID(SpellID::MAGIC_ARROW).toSpell();
	const battle::Units recipients{dwarf};
	CStackBasicDescriptor descriptor(casterArmy->creatureId(), casterArmy->unitBaseAmount());
	CStack foreign(&descriptor, casterArmy->unitOwner(), casterArmy->unitId(), casterArmy->unitSide(), casterArmy->unitSlot());
	foreign.initialPosition = BattleHex(80); foreign.localInit(battle());
	ASSERT_EQ(foreign.getBattle(), battle());
	struct ForgedCallback final : CPlayerBattleCallback
	{
		const battle::Unit & foreign;
		ForgedCallback(const BattleInfo * native, const battle::Unit & unit)
			: CPlayerBattleCallback(native, PlayerColor(0)), foreign(unit) {}
		const battle::Unit * battleGetUnitByID(uint32_t id) const override
		{ return id == foreign.unitId() ? &foreign : nullptr; }
	} forged(battle(), foreign);
	EXPECT_EQ(spells::captureRunicCreatureCaster(foreign, *spell, forged, recipients), nullptr);
	spells::AbilityCaster foreignWrapper(&foreign, 1);
	EXPECT_EQ(spells::captureRunicCreatureCaster(foreignWrapper, *spell, forged, recipients), nullptr);
	BattleInfo other(gameState().get());
	const CPlayerBattleCallback otherDomain(&other, PlayerColor(0));
	EXPECT_EQ(spells::captureRunicCreatureCaster(*casterArmy, *spell, otherDomain, recipients), nullptr);
	spells::AbilityCaster admitted(casterArmy, 1);
	EXPECT_NE(spells::captureRunicCreatureCaster(admitted, *spell, *battle(), recipients), nullptr);
	std::vector<std::unique_ptr<spells::BonusCaster>> chain;
	const spells::Caster * cursor = casterArmy;
	for(int depth = 0; depth < 9; ++depth)
	{
		auto descriptor = std::make_shared<Bonus>(BonusDuration::ONE_BATTLE,
			BonusType::NONE, BonusSource::OTHER, 0, BonusSourceID());
		chain.push_back(std::make_unique<spells::BonusCaster>(cursor, descriptor));
		cursor = chain.back().get();
	}
	EXPECT_EQ(spells::captureRunicCreatureCaster(*cursor, *spell, *battle(), recipients), nullptr);
	// The unknown cyclic proxy is rejected by native type admission before
	// any delegated virtual getter can recurse through its self-reference.
	spells::ExternalCaster cyclic;
	cyclic.setActualCaster(&cyclic);
	EXPECT_EQ(spells::captureRunicCreatureCaster(cyclic, *spell, *battle(), recipients), nullptr);
}
