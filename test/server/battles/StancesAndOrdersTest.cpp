/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HeroCommandFixture.h"

#include "../../../lib/battle/BattleAttackInfo.h"
#include "../../../lib/battle/HeroOrderEffects.h"
#include "../../../lib/battle/NewHorizonsFrozen.h"
#include "../../../lib/json/JsonValidator.h"
#include "../../../lib/serializer/CMemorySerializer.h"
#include "../../../lib/spells/CSpell.h"
#include "../../../lib/spells/ISpellMechanics.h"

#include <functional>

/// The rules of stances and Orders. The heroes have no attributes, perks or opening stance of their own,
/// so every value is the fixed part of its formula: 10% for the stances (Spread Out 15%), all at a price of 10%.
class StancesAndOrdersTest : public HeroCommandFixture
{
protected:
	using Commands = std::vector<HeroCommand>;

	CStack * first = nullptr;
	CStack * second = nullptr;
	CStack * enemy = nullptr;

	/// Two equal stacks of ours and one hostile stack of the same creature.
	void lineUp()
	{
		first = addStack(BattleSide::ATTACKER, creatureByName("core:angel"), BattleHex(70), 100);
		second = addStack(BattleSide::ATTACKER, creatureByName("core:angel"), BattleHex(104), 100);
		enemy = addStack(BattleSide::DEFENDER, creatureByName("core:angel"), BattleHex(74), 100);
	}

	void prepare()
	{
		ASSERT_NO_FATAL_FAILURE(prepareCommands());
		lineUp();
	}

	double blow(const CStack * from, const CStack * to) const
	{
		return static_cast<double>(battle()->calculateDmgRange(BattleAttackInfo(from, to, 0, false)).damage.max);
	}

	double shot(const CStack * from, const CStack * to) const
	{
		return static_cast<double>(battle()->calculateDmgRange(BattleAttackInfo(from, to, 0, true)).damage.max);
	}

	double answer(const CStack * from, const CStack * to) const
	{
		BattleAttackInfo attack(from, to, 0, false);
		attack.retaliation = true;
		return static_cast<double>(battle()->calculateDmgRange(attack).damage.max);
	}

	double hostileBolt(const CStack * target) const
	{
		const auto * bolt = SpellID(SpellID::LIGHTNING_BOLT).toSpell();
		spells::BattleCast cast(battle(), defenderSideHero, spells::Mode::HERO, bolt);
		return static_cast<double>(bolt->battleMechanics(&cast)->adjustEffectValue(target));
	}

	std::optional<HeroOrderState> own(HeroCommand command) const
	{
		return battle()->getHeroOrderState(BattleSide::ATTACKER, command);
	}

	bool benefits(HeroCommand command, const battle::Unit * unit) const
	{
		const auto order = own(command);
		return order && battle()->battleOrderBenefitAppliesTo(*order, BattleSide::ATTACKER, unit);
	}

	Commands inForce(BattleSide side = BattleSide::ATTACKER) const
	{
		Commands result;
		for(const auto & order : battle()->getHeroOrderStates(side))
			result.push_back(order.command);
		return result;
	}

	int percent(HeroCommand command, const battle::Unit * target = nullptr) const
	{
		const auto values = battle()->battleGetCommandValues(BattleSide::ATTACKER, command,
			target ? target->unitId() : HeroOrderState::INVALID_UNIT_ID);
		return values ? values->percent : -1;
	}

	/// The hero's Attack and Defense count for its creatures too, so the enemy hero gets the same points
	/// against them. What is left is the work of the commands.
	void setHero(int attack, int defense)
	{
		attackerSideHero->setPrimarySkill(PrimarySkill::ATTACK, attack, ChangeValueMode::ABSOLUTE);
		attackerSideHero->setPrimarySkill(PrimarySkill::DEFENSE, defense, ChangeValueMode::ABSOLUTE);
		defenderSideHero->setPrimarySkill(PrimarySkill::DEFENSE, attackerSideHero->getPrimSkillLevel(PrimarySkill::ATTACK), ChangeValueMode::ABSOLUTE);
		defenderSideHero->setPrimarySkill(PrimarySkill::ATTACK, attackerSideHero->getPrimSkillLevel(PrimarySkill::DEFENSE), ChangeValueMode::ABSOLUTE);
	}

	/// The state that every load and packet demands.
	void expectValid() const
	{
		EXPECT_NO_THROW(battle()->validateFocusFireStates());
		const auto restored = CMemorySerializer::deepCopy(*battle(), gameState().get());
		ASSERT_NE(restored, nullptr);
		EXPECT_EQ(restored->getStance(BattleSide::ATTACKER), battle()->getStance(BattleSide::ATTACKER));
		EXPECT_EQ(restored->getHeroOrderStates(BattleSide::ATTACKER), battle()->getHeroOrderStates(BattleSide::ATTACKER));
	}
};

TEST_F(StancesAndOrdersTest, AStanceStaysThroughRoundsAndOrdersUntilTheNextStance)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	EXPECT_EQ(battle()->battleGetStance(BattleSide::ATTACKER), HeroCommand::NONE);
	ASSERT_TRUE(issue(HeroCommand::HOLD_THE_LINE));
	advanceRound();
	EXPECT_EQ(inForce(), Commands{HeroCommand::HOLD_THE_LINE});
	EXPECT_FALSE(battle()->battleCanUseHeroCommand(BattleSide::ATTACKER, HeroCommand::HOLD_THE_LINE)) << "it is in force";
	expectValid();
	ASSERT_TRUE(issue(HeroCommand::FEINT, first));
	EXPECT_FALSE(issue(HeroCommand::PRESS_THE_ATTACK)) << "one action a round";
	EXPECT_EQ(inForce(), (Commands{HeroCommand::HOLD_THE_LINE, HeroCommand::FEINT}));
	expectValid();
	advanceRound();
	EXPECT_EQ(inForce(), Commands{HeroCommand::HOLD_THE_LINE}) << "the Order lasted one round";
	for(const auto next : {HeroCommand::SPREAD_OUT, HeroCommand::PRESS_THE_ATTACK, HeroCommand::VOLLEY})
	{
		ASSERT_TRUE(issue(next));
		EXPECT_EQ(inForce(), Commands{next}) << "one stance at a time";
		EXPECT_EQ(battle()->battleGetStance(BattleSide::ATTACKER), next);
		advanceRound();
		advanceRound();
		EXPECT_EQ(inForce(), Commands{next});
		expectValid();
	}
}

TEST_F(StancesAndOrdersTest, AStanceIsForTheWholeArmyAndForNobodyElse)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto * machine = addStack(BattleSide::ATTACKER, creatureByName("core:ballista"), BattleHex(52), 1);
	ASSERT_TRUE(issue(HeroCommand::PRESS_THE_ATTACK));
	EXPECT_TRUE(benefits(HeroCommand::PRESS_THE_ATTACK, first));
	EXPECT_TRUE(benefits(HeroCommand::PRESS_THE_ATTACK, second));
	EXPECT_FALSE(benefits(HeroCommand::PRESS_THE_ATTACK, machine));
	EXPECT_FALSE(benefits(HeroCommand::PRESS_THE_ATTACK, enemy));
	EXPECT_THROW(BattleAction::makeTargetedHeroCommand(BattleSide::ATTACKER, HeroCommand::SPREAD_OUT, first->unitId()), std::invalid_argument);
	advanceRound();
	auto aimed = BattleAction::makeHeroCommand(BattleSide::ATTACKER, HeroCommand::SPREAD_OUT);
	aimed.aimToUnit(first);
	EXPECT_FALSE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), aimed));
}

TEST_F(StancesAndOrdersTest, HoldTheLineTakesTheNewPlacesEveryRound)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	ASSERT_TRUE(issue(HeroCommand::HOLD_THE_LINE));
	EXPECT_TRUE(benefits(HeroCommand::HOLD_THE_LINE, first));
	battle()->moveUnit(first->unitId(), BattleHex(72));
	EXPECT_FALSE(benefits(HeroCommand::HOLD_THE_LINE, first));
	EXPECT_TRUE(benefits(HeroCommand::HOLD_THE_LINE, second));
	battle()->moveUnit(first->unitId(), BattleHex(70));
	EXPECT_FALSE(benefits(HeroCommand::HOLD_THE_LINE, first)) << "it has moved this round";
	expectValid();
	battle()->moveUnit(first->unitId(), BattleHex(72));
	advanceRound();
	EXPECT_TRUE(benefits(HeroCommand::HOLD_THE_LINE, first));
	expectValid();
}

TEST_F(StancesAndOrdersTest, AStanceChosenLateInTheRoundLeavesOutTheStacksThatHaveMoved)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto * archer = addStack(BattleSide::ATTACKER, CreatureID::ARCHER, BattleHex(36), 10);
	for(const auto stance : {HeroCommand::HOLD_THE_LINE, HeroCommand::VOLLEY})
	{
		battle()->moveUnit(archer->unitId(), archer->getPosition() == BattleHex(36) ? BattleHex(38) : BattleHex(36));
		ASSERT_TRUE(issue(stance));
		EXPECT_FALSE(benefits(stance, archer)) << heroCommands::key(stance);
		EXPECT_EQ(benefits(stance, second), stance == HeroCommand::HOLD_THE_LINE) << "it stands where it stood";
		expectValid();
		advanceRound();
		EXPECT_TRUE(benefits(stance, archer)) << heroCommands::key(stance) << " takes the new place";
	}
}

TEST_F(StancesAndOrdersTest, EveryStanceHasItsGainAndItsPrice)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto * archers = addStack(BattleSide::DEFENDER, CreatureID::ARCHER, BattleHex(76), 1000);
	const double dealt = blow(first, enemy);
	const double taken = blow(enemy, first);
	const double shotAt = shot(archers, first);
	const double struck = hostileBolt(first);
	ASSERT_GT(shotAt, 100);
	ASSERT_GT(struck, 0);

	ASSERT_TRUE(issue(HeroCommand::HOLD_THE_LINE));
	EXPECT_NEAR(blow(first, enemy), dealt * 0.9, 2);
	EXPECT_NEAR(blow(enemy, first), taken * 0.9, 2);
	EXPECT_NEAR(shot(archers, first), shotAt * 0.9, 2);
	EXPECT_NEAR(hostileBolt(first), struck, 1);
	advanceRound();

	ASSERT_TRUE(issue(HeroCommand::PRESS_THE_ATTACK));
	EXPECT_NEAR(blow(first, enemy), dealt * 1.1, 2) << "without a run-up";
	EXPECT_NEAR(answer(first, enemy), dealt, 2) << "not a retaliation";
	EXPECT_NEAR(blow(enemy, first), taken * 1.1, 2);
	EXPECT_NEAR(shot(archers, first), shotAt * 1.1, 2);
	EXPECT_NEAR(hostileBolt(first), struck, 1);
	advanceRound();

	ASSERT_TRUE(issue(HeroCommand::SPREAD_OUT));
	EXPECT_NEAR(blow(first, enemy), dealt, 1);
	EXPECT_NEAR(blow(enemy, first), taken * 1.1, 2);
	EXPECT_NEAR(shot(archers, first), shotAt * 0.85, 2);
	EXPECT_NEAR(hostileBolt(first), struck * 0.85, 2);
	advanceRound();

	ASSERT_TRUE(issue(HeroCommand::VOLLEY));
	EXPECT_NEAR(blow(enemy, first), taken, 1);
	EXPECT_NEAR(shot(archers, first), shotAt * 1.1, 2);
	EXPECT_NEAR(hostileBolt(first), struck * 1.1, 2);
	expectValid();
}

TEST_F(StancesAndOrdersTest, VolleyAddsToFocusFireUntilTheShooterMoves)
{
	ASSERT_NO_FATAL_FAILURE(prepareCommands());
	// Within the Archers' full damage distance: Focus Fire also eases the penalty beyond it.
	auto * archers = addStack(BattleSide::ATTACKER, CreatureID::ARCHER, BattleHex(70), 1000);
	const auto * angels = addStack(BattleSide::DEFENDER, creatureByName("core:angel"), BattleHex(73), 100);
	const double plain = shot(archers, angels);
	const double hand = blow(archers, angels);
	ASSERT_TRUE(issue(HeroCommand::VOLLEY));
	const double volley = shot(archers, angels);
	EXPECT_GT(volley, plain);
	EXPECT_EQ(blow(archers, angels), hand);
	advanceRound();
	EXPECT_EQ(shot(archers, angels), volley);
	ASSERT_TRUE(issue(HeroCommand::FOCUS_FIRE, angels));
	EXPECT_NEAR(shot(archers, angels) - plain, (volley - plain) * 2, plain / 50) << "points are added";
	battle()->moveUnit(archers->unitId(), BattleHex(71));
	EXPECT_NEAR(shot(archers, angels) - plain, volley - plain, plain / 50) << "Focus Fire alone is left";
	expectValid();
	advanceRound();
	EXPECT_NEAR(shot(archers, angels), volley, 1);
}

TEST_F(StancesAndOrdersTest, FocusFireIsForMeleeToo)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto * other = addStack(BattleSide::DEFENDER, creatureByName("core:angel"), BattleHex(108), 100);
	const double dealt = blow(first, enemy);
	ASSERT_TRUE(issue(HeroCommand::FOCUS_FIRE, enemy));
	EXPECT_NEAR(blow(first, enemy), dealt * 1.1, 2);
	EXPECT_NEAR(blow(first, other), dealt, 1);
	expectValid();
	advanceRound();
	EXPECT_NEAR(blow(first, enemy), dealt, 1);
}

TEST_F(StancesAndOrdersTest, FeintIsNotAnsweredAndRaisesItsOneStacksDamage)
{
	ASSERT_NO_FATAL_FAILURE(prepareCommands());
	setHero(10, 6);
	lineUp();
	const double dealt = blow(first, enemy);
	EXPECT_FALSE(issue(HeroCommand::FEINT)) << "it needs a target";
	EXPECT_FALSE(issue(HeroCommand::FEINT, enemy)) << "an own one";
	ASSERT_TRUE(issue(HeroCommand::FEINT, first));
	EXPECT_TRUE(first->hasBonusOfType(BonusType::BLOCKS_RETALIATION));
	EXPECT_FALSE(second->hasBonusOfType(BonusType::BLOCKS_RETALIATION));
	EXPECT_EQ(percent(HeroCommand::FEINT, first), 16);
	EXPECT_NEAR(blow(first, enemy), dealt * 1.16, 2);
	EXPECT_NEAR(blow(second, enemy), dealt, 1);
	expectValid();
	advanceRound();
	EXPECT_FALSE(first->hasBonusOfType(BonusType::BLOCKS_RETALIATION));
	EXPECT_NEAR(blow(first, enemy), dealt, 1);
}

TEST_F(StancesAndOrdersTest, StandReadyStrikesFirstForItsOneStackFromAnyDistance)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto strikesFirst = [&](const CStack * stack) { return battle()->battleStandReadyStrikesFirst(enemy, stack); };
	const double dealt = blow(first, enemy);
	EXPECT_FALSE(strikesFirst(first));
	EXPECT_FALSE(issue(HeroCommand::STAND_READY)) << "it needs a target";
	EXPECT_FALSE(issue(HeroCommand::STAND_READY, enemy)) << "an own one";
	ASSERT_TRUE(issue(HeroCommand::STAND_READY, first));
	EXPECT_TRUE(strikesFirst(first));
	EXPECT_FALSE(strikesFirst(second));
	BattleAttackInfo strike(first, enemy, 0, false);
	strike.bracePreemptive = true;
	EXPECT_NEAR(battle()->calculateDmgRange(strike).damage.max, dealt * 0.6, 2);
	EXPECT_NEAR(answer(first, enemy), dealt, 1) << "no more for the retaliation";
	expectValid();
	advanceRound();
	EXPECT_FALSE(strikesFirst(first));
}

TEST_F(StancesAndOrdersTest, AStackThatCannotStrikeDoesNotStrikeFirst)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	const auto expectReady = [&](bool expected, const char * why)
	{
		EXPECT_EQ(battle()->battleStandReadyStrikesFirst(enemy, first), expected) << why;
		EXPECT_EQ(percent(HeroCommand::STAND_READY, first), expected ? 60 : 0) << why;
	};
	ASSERT_TRUE(issue(HeroCommand::STAND_READY, first));
	expectReady(true, "free");
	for(const auto type : {BonusType::NOT_ACTIVE, BonusType::NO_RETALIATION})
	{
		const auto bond = std::make_shared<Bonus>(BonusDuration::PERMANENT, type, BonusSource::OTHER, 1, BonusSourceID());
		first->addNewBonus(bond);
		expectReady(false, type == BonusType::NOT_ACTIVE ? "blinded or paralysed" : "may not strike back");
		first->removeBonus(bond);
	}
	first->addNewBonus(std::make_shared<Bonus>(newHorizonsFrozen::makeFrozenMarker(BonusSourceID(), battle()->getRound())));
	ASSERT_TRUE(newHorizonsFrozen::isFrozen(*first));
	expectReady(false, "frozen");
}

TEST_F(StancesAndOrdersTest, TheServerLetsABlindedStackBeStruckFirst)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	ASSERT_TRUE(issue(HeroCommand::STAND_READY, first));
	first->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::NOT_ACTIVE, BonusSource::OTHER, 1, BonusSourceID()));
	server.attacks.clear();
	battle()->activeStack = enemy->unitId();
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(1),
		BattleAction::makeMeleeAttack(enemy, first, BattleHex(71), false)));
	ASSERT_FALSE(server.attacks.empty());
	EXPECT_EQ(server.attacks.front().stackAttacking, enemy->unitId());
}

TEST_F(StancesAndOrdersTest, SecondWindRestsForARound)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	first->movedThisRound = true;
	ASSERT_TRUE(issue(HeroCommand::SECOND_WIND, first));
	EXPECT_EQ(battle()->getActiveStackID(), first->unitId());
	EXPECT_TRUE(heroCommands::hadSecondWind(*first));
	advanceRound();
	first->movedThisRound = true;
	second->movedThisRound = true;
	EXPECT_TRUE(heroCommands::hadSecondWind(*first)) << "the round after";
	EXPECT_FALSE(battle()->battlePrepareHeroOrderState(BattleSide::ATTACKER, HeroCommand::SECOND_WIND, {first->unitId()}));
	EXPECT_TRUE(battle()->battlePrepareHeroOrderState(BattleSide::ATTACKER, HeroCommand::SECOND_WIND, {second->unitId()}));
	advanceRound();
	EXPECT_FALSE(heroCommands::hadSecondWind(*first));
}

TEST_F(StancesAndOrdersTest, TheValuesFollowTheAttributesUpToTheirCaps)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	first->movedThisRound = true;
	const auto expectAll = [&](int attack, int defense, const std::map<HeroCommand, int> & expected)
	{
		setHero(attack, defense);
		for(const auto & [command, value] : expected)
			EXPECT_EQ(percent(command, command == HeroCommand::FOCUS_FIRE ? enemy
				: heroCommands::needsTarget(command) ? first : nullptr), value)
				<< heroCommands::key(command) << " at " << attack << "/" << defense;
	};
	expectAll(0, 0, {{HeroCommand::HOLD_THE_LINE, 10}, {HeroCommand::PRESS_THE_ATTACK, 10}, {HeroCommand::SPREAD_OUT, 15},
		{HeroCommand::VOLLEY, 10}, {HeroCommand::SECOND_WIND, 40}, {HeroCommand::FOCUS_FIRE, 10}, {HeroCommand::FEINT, 0},
		{HeroCommand::STAND_READY, 60}});
	expectAll(6, 4, {{HeroCommand::HOLD_THE_LINE, 14}, {HeroCommand::PRESS_THE_ATTACK, 16}, {HeroCommand::SPREAD_OUT, 21},
		{HeroCommand::VOLLEY, 16}, {HeroCommand::SECOND_WIND, 50}, {HeroCommand::FOCUS_FIRE, 28}, {HeroCommand::FEINT, 10},
		{HeroCommand::STAND_READY, 70}});
	expectAll(90, 90, {{HeroCommand::HOLD_THE_LINE, 40}, {HeroCommand::PRESS_THE_ATTACK, 40}, {HeroCommand::SPREAD_OUT, 40},
		{HeroCommand::VOLLEY, 40}, {HeroCommand::SECOND_WIND, 70}, {HeroCommand::FOCUS_FIRE, 50}, {HeroCommand::FEINT, 100},
		{HeroCommand::STAND_READY, 100}});
}

/// The specialty points of a hero are in no list of bonuses, so a rule that added up the list would miss them.
TEST_F(StancesAndOrdersTest, TereksValuesAreShownAndAppliedWithTheSpecialtyPoints)
{
	ASSERT_NO_FATAL_FAILURE(prepareCommands());
	attackerSideHero->setHeroType(HeroTypeID(HeroTypeID::decode("core:terek")));
	attackerSideHero->level = 20;
	setHero(6, 4);
	lineUp();
	const auto * ours = addStack(BattleSide::ATTACKER, CreatureID::ARCHER, BattleHex(36), 1000);
	const auto * theirs = addStack(BattleSide::DEFENDER, CreatureID::ARCHER, BattleHex(76), 1000);
	const int attack = attackerSideHero->getPrimSkillLevel(PrimarySkill::ATTACK);
	const int defense = attackerSideHero->getPrimSkillLevel(PrimarySkill::DEFENSE);
	ASSERT_EQ(attack, 6 + 2) << "a point of each attribute every 10 levels";
	ASSERT_EQ(defense, 4 + 2);
	first->movedThisRound = true;
	const auto firstStrike = [&]
	{
		BattleAttackInfo strike(first, enemy, 0, false);
		strike.bracePreemptive = true;
		return static_cast<double>(battle()->calculateDmgRange(strike).damage.max);
	};
	const double dealt = blow(first, enemy);
	const double taken = blow(enemy, first);
	const double shotAt = shot(theirs, first);
	const double fired = shot(ours, enemy);
	struct Row
	{
		HeroCommand command;
		int shown;
		const CStack * target;
		std::function<double()> applied;
	};
	const std::vector<Row> rows{
		{HeroCommand::HOLD_THE_LINE, 10 + defense, nullptr, [&] { return 100 - blow(enemy, first) * 100 / taken; }},
		{HeroCommand::PRESS_THE_ATTACK, 10 + attack, nullptr, [&] { return blow(first, enemy) * 100 / dealt - 100; }},
		{HeroCommand::SPREAD_OUT, 15 + defense * 3 / 2, nullptr, [&] { return 100 - shot(theirs, first) * 100 / shotAt; }},
		{HeroCommand::VOLLEY, 10 + attack, nullptr, [&] { return shot(ours, enemy) * 100 / fired - 100; }},
		// Under Volley, which leaves melee attacks alone.
		{HeroCommand::FOCUS_FIRE, 10 + attack * 3, enemy, [&] { return blow(first, enemy) * 100 / dealt - 100; }},
		{HeroCommand::STAND_READY, 60 + defense * 5 / 2, first, [&] { return firstStrike() * 100 / dealt; }},
	};
	for(const auto & row : rows)
	{
		SCOPED_TRACE(heroCommands::key(row.command));
		EXPECT_EQ(percent(row.command, row.target), row.shown);
		ASSERT_TRUE(issue(row.command, row.target));
		EXPECT_NEAR(row.applied(), row.shown, 1);
		advanceRound();
	}
	first->movedThisRound = true;
	for(const auto command : {HeroCommand::SECOND_WIND, HeroCommand::FEINT})
	{
		const int shown = percent(command, first);
		ASSERT_TRUE(issue(command, first));
		EXPECT_EQ(battle()->battleHeroCommandPercent(attackerSideHero, *own(command), first->unitId()), shown) << heroCommands::key(command);
		EXPECT_NEAR(blow(first, enemy) * 100 / dealt, command == HeroCommand::FEINT ? 100 + shown : shown, 1) << heroCommands::key(command);
		advanceRound();
	}
}

TEST_F(StancesAndOrdersTest, TheArmyBeginsInTheHerosStanceAndTheHeroKeepsTheAction)
{
	startGame();
	attackerSideHero->openingStance = HeroCommand::SPREAD_OUT;
	const auto outside = heroCommands::standingStanceValues(gameState()->getHeroCommandRules(), *attackerSideHero, HeroCommand::SPREAD_OUT);
	startBattle();
	beginCombat();
	ASSERT_EQ(battle()->getRound(), 1);
	EXPECT_EQ(inForce(), Commands{HeroCommand::SPREAD_OUT});
	EXPECT_FALSE(battle()->getHeroCommandUsed(BattleSide::ATTACKER));
	EXPECT_EQ(outside, battle()->battleGetCommandValues(BattleSide::ATTACKER, HeroCommand::SPREAD_OUT));
	EXPECT_TRUE(battle()->battleCanUseHeroCommand(BattleSide::ATTACKER, HeroCommand::PRESS_THE_ATTACK));
	expectValid();
}

TEST_F(StancesAndOrdersTest, AHeroBeginsBattlesHoldingTheLineUntilThePlayerChooses)
{
	startGame();
	const CGHeroInstance fresh(gameState().get());
	EXPECT_EQ(fresh.openingStance, HeroCommand::HOLD_THE_LINE);
	EXPECT_TRUE(gameHandler->setOpeningStance(attackerSideHero->id, HeroCommand::VOLLEY));
	EXPECT_EQ(attackerSideHero->openingStance, HeroCommand::VOLLEY);
	EXPECT_FALSE(gameHandler->setOpeningStance(attackerSideHero->id, HeroCommand::FEINT));
	EXPECT_FALSE(gameHandler->setOpeningStance(attackerSideHero->id, HeroCommand::NONE));
	EXPECT_EQ(attackerSideHero->openingStance, HeroCommand::VOLLEY);
	auto restored = std::make_shared<CGameState>();
	restored->preInit(LIBRARY);
	restored->loadFromMemory(gameState()->saveToMemory());
	const auto * restoredHero = restored->getHero(attackerSideHero->id);
	ASSERT_NE(restoredHero, nullptr);
	EXPECT_EQ(restoredHero->openingStance, HeroCommand::VOLLEY);
}

struct OpeningCase
{
	const char * ours;
	const char * theirs;
	bool person;
	HeroCommand expected;
};

/// The whole way: armies on the map, the server's battle start, the stance the battle begins with.
class OpeningStanceTest : public StancesAndOrdersTest, public ::testing::WithParamInterface<OpeningCase>
{
};

TEST_P(OpeningStanceTest, TheComputerWeighsTheArmiesAndAPersonsOwnChoiceStands)
{
	const auto & row = GetParam();
	startGame();
	gameState()->players.at(PlayerColor(0)).human = row.person;
	attackerSideHero->openingStance = HeroCommand::HOLD_THE_LINE;
	attackerSideHero->clearSlots();
	defenderSideHero->clearSlots();
	ASSERT_TRUE(attackerSideHero->setCreature(SlotID(0), creatureByName(row.ours), 100));
	ASSERT_TRUE(defenderSideHero->setCreature(SlotID(0), creatureByName(row.theirs), 100));
	gameHandler->battles->startBattle(attackerSideHero, defenderSideHero);
	EXPECT_EQ(battle()->getStance(BattleSide::ATTACKER), row.expected) << row.ours << " against " << row.theirs;
}

INSTANTIATE_TEST_SUITE_P(Armies, OpeningStanceTest, ::testing::Values(
	OpeningCase{"core:titan", "core:skeleton", false, HeroCommand::VOLLEY}, // ours shoot and nobody shoots back
	OpeningCase{"core:skeleton", "core:titan", false, HeroCommand::SPREAD_OUT}, // only shots to fear
	OpeningCase{"core:champion", "core:skeleton", false, HeroCommand::PRESS_THE_ATTACK}, // ours do the harm
	OpeningCase{"core:halberdier", "core:champion", false, HeroCommand::HOLD_THE_LINE}, // theirs do the harm
	OpeningCase{"core:titan", "core:skeleton", true, HeroCommand::HOLD_THE_LINE}));

TEST_F(StancesAndOrdersTest, TheStrengthOnTheMapCountsTheStanceAndNoOrderBesideTheAttributes)
{
	startGame();
	const auto strengthOf = [&](int attack, int defense) { setHero(attack, defense); return attackerSideHero->getOrderStrength(); };
	EXPECT_NEAR(strengthOf(0, 0), 1.0, 1e-9);
	EXPECT_NEAR(strengthOf(20, 0), std::sqrt(1.3 / 1.1), 1e-9);
	EXPECT_NEAR(strengthOf(0, 20), std::sqrt(0.9 / 0.7), 1e-9);
	EXPECT_NEAR(strengthOf(90, 90), std::sqrt(0.9 / 0.6), 1e-9) << "the caps bound it";
	EXPECT_NEAR(attackerSideHero->getFightingStrength(), attackerSideHero->getArmyAttributeStrength() * std::sqrt(0.9 / 0.6), 1e-9);
}

/// Core data is not checked for "required" fields, so the empty default block must not also pass as ruleset 5.
TEST(StancesAndOrdersSchema, TheGamesValidatorTakesTheRulesAndTheEmptyBlock)
{
	JsonNode empty;
	empty.Struct();
	empty.setModScope("core");
	EXPECT_EQ(JsonValidator().check("vcmi:newHorizonsCombat", empty), "");

	JsonNode rules = JsonNode(JsonPath::builtin("config/newHorizonsCombat"))["combat"]["heroCommands"];
	rules.setModScope("core");
	EXPECT_EQ(JsonValidator().check("vcmi:newHorizonsCombat", rules), "");
	rules["commands"].Struct().erase("feint");
	EXPECT_NE(JsonValidator().check("vcmi:newHorizonsCombat", rules), "");
}
