/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HeroCommandFixture.h"
#include "SecondWindFormationFixture.h"
#include "../../../lib/battle/NewHorizonsWarfare.h"
#include "../../../lib/battle/HeroCommandRules.h"
#include "../../../lib/battle/NewHorizonsCommandResources.h"
#include "../../../lib/battle/NewHorizonsDivineMandate.h"
#include "../../../lib/battle/BattleAttackInfo.h"
#include "../../../lib/battle/BattleLayout.h"
#include "../../../lib/battle/BattleProxy.h"
#include "../../../lib/battle/CPlayerBattleCallback.h"
#include "../../../lib/combatScripts/IDamageCalculatorScript.h"
#include "../../../lib/serializer/CMemorySerializer.h"
#include "../../../lib/spells/CSpell.h"
#include "../../../lib/spells/ISpellMechanics.h"
#include "../../../lib/spells/effects/Effects.h"

namespace
{
constexpr auto skill = "new-horizons:command";

class NewHorizonsWarfareTest : public HeroCommandFixture
{
protected:
	NewHorizonsWarfareTest() { useRevisedOrders = true; }
	void mapLoaded(CMap * loaded) override
	{
		HeroCommandFixture::mapLoaded(loaded);
		const JsonNode combat(JsonPath::builtin("config/newHorizonsCombat"));
		auto rules = combat["combat"]["heroCommands"];
		heroCommands::validateRules(rules);
		loaded->overrideGameSetting(EGameSettings::COMBAT_HERO_COMMANDS, rules);
		auto perks = JsonNode(JsonPath::builtin("config/newHorizonsPerks"));
		perks["warfarePolicyVersion"].Integer() = 1;
		for(auto & perk : perks["skills"][skill]["perks"].Vector())
			perk["effect"]["status"].String() = "active";
		newHorizonsWarfare::validatePolicy(perks);
		loaded->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, perks);
	}
	void select(const char * id, int rank)
	{
		attackerSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode(skill)), rank, ChangeValueMode::ABSOLUTE);
		attackerSideHero->applyPerkSelection({skill, id});
		ASSERT_TRUE(attackerSideHero->hasActivePerk(skill, id));
	}
	void startWith(const char * advanced = nullptr, const char * expert = nullptr,
		const char * basic = "new-horizons:command.battlePlan")
	{
		startGame();
		select(basic, 1);
		if(advanced) select(advanced, 2);
		if(expert) select(expert, 3);
		startBattle();
		beginCombat();
	}
};
}

TEST_F(NewHorizonsWarfareTest, OrdersUseOnlyOrdinaryActionAcrossMoreThanFormerMaximumRounds)
{
	ASSERT_NO_FATAL_FAILURE(startWith());
	EXPECT_FALSE(battle()->getCommandResources(BattleSide::ATTACKER).initialized);
	const auto mana = attackerSideHero->getManaAvailable();
	for(int round = 0; round < 12; ++round)
	{
		SCOPED_TRACE(round);
		const bool press = round % 2 == 0;
		ASSERT_TRUE(issue(press ? HeroCommand::PRESS_THE_ATTACK : HeroCommand::HOLD_THE_LINE));
		EXPECT_FALSE(issue(HeroCommand::SPREAD_OUT));
		EXPECT_EQ(attackerSideHero->getManaAvailable(), mana);
		EXPECT_EQ(battle()->getCommandResources(BattleSide::ATTACKER), newHorizonsCommand::ResourceState{});
		advanceRound();
	}
	EXPECT_FALSE(heroCommands::hasBattlePlan(attackerSideHero));
	EXPECT_FALSE(heroCommands::hasDoubleCommand(attackerSideHero));
	EXPECT_FALSE(battle()->getPreCombatOrderState(BattleSide::ATTACKER).orderPending());
}

TEST_F(NewHorizonsWarfareTest, BattlePlanIsForTheFirstOrderAndNoStanceUsesItUp)
{
	ASSERT_NO_FATAL_FAILURE(startWith());
	const auto * recipient = battle()->battleActiveUnit();
	const auto bonusOf = [&](HeroCommand command)
	{
		return battle()->getHeroOrderState(BattleSide::ATTACKER, command)->battlePlanEfficiencyBonusPercent;
	};
	const auto stance = battle()->battlePrepareHeroOrderState(BattleSide::ATTACKER, HeroCommand::PRESS_THE_ATTACK, {});
	ASSERT_TRUE(stance);
	EXPECT_EQ(stance->battlePlanEfficiencyBonusPercent, 0);
	ASSERT_TRUE(issue(HeroCommand::PRESS_THE_ATTACK));
	EXPECT_EQ(bonusOf(HeroCommand::PRESS_THE_ATTACK), 0);
	EXPECT_FALSE(battle()->getHeroActionAllowances(BattleSide::ATTACKER).orderIssuedThisCombat);
	advanceRound();

	const auto before = battle()->getHeroActionAllowances(BattleSide::ATTACKER);
	for(int preview = 0; preview < 3; ++preview)
	{
		const auto state = battle()->battlePrepareHeroOrderState(BattleSide::ATTACKER, HeroCommand::FEINT, {recipient->unitId()});
		ASSERT_TRUE(state);
		EXPECT_EQ(state->battlePlanEfficiencyBonusPercent, 20);
	}
	EXPECT_FALSE(issue(HeroCommand::FEINT)) << "without its target";
	EXPECT_EQ(battle()->getHeroActionAllowances(BattleSide::ATTACKER), before);
	ASSERT_TRUE(issue(HeroCommand::FEINT, recipient));
	EXPECT_TRUE(battle()->getHeroActionAllowances(BattleSide::ATTACKER).orderIssuedThisCombat);
	EXPECT_EQ(bonusOf(HeroCommand::FEINT), 20);
	advanceRound();
	ASSERT_TRUE(issue(HeroCommand::FEINT, recipient));
	EXPECT_EQ(bonusOf(HeroCommand::FEINT), 0);
}

/// Terek's specialty adds a point of each attribute every 10 levels. The Orders that count the hero's Attack
/// and Defense from a list of bonuses must use the attributes that the hero shows.
TEST_F(NewHorizonsWarfareTest, OrdersCountTheAttributesOfASpecialtyByLevels)
{
	startGame();
	attackerSideHero->setHeroType(HeroTypeID(HeroTypeID::decode("core:terek")));
	attackerSideHero->level = 20;
	attackerSideHero->setPrimarySkill(PrimarySkill::ATTACK, 7, ChangeValueMode::ABSOLUTE);
	attackerSideHero->setPrimarySkill(PrimarySkill::DEFENSE, 7, ChangeValueMode::ABSOLUTE);
	const int attack = attackerSideHero->getPrimSkillLevel(PrimarySkill::ATTACK);
	const int defense = attackerSideHero->getPrimSkillLevel(PrimarySkill::DEFENSE);
	ASSERT_EQ(attack, 9);
	ASSERT_EQ(defense, 9);
	ASSERT_NO_FATAL_FAILURE(startBattle());
	ASSERT_NO_FATAL_FAILURE(beginCombat());

	const auto & rules = battle()->getBattle()->getHeroCommandRules();
	const auto command = orderFormation::command(*attackerSideHero);
	HeroOrderState secondWind;
	secondWind.command = HeroCommand::SECOND_WIND;
	secondWind.issuedRound = 1;
	const auto efficiency = heroCommands::leadershipEfficiencyPercent(*attackerSideHero, 0);
	EXPECT_EQ(battle()->battleSecondWindPercent(BattleSide::ATTACKER, secondWind, 0),
		orderFormation::secondWindPercent(rules, attack, defense, command, efficiency));
	EXPECT_NE(orderFormation::secondWindPercent(rules, attack, defense, command, efficiency),
		orderFormation::secondWindPercent(rules, 7, 7, command, efficiency));

	const auto expected = [&](HeroCommand order, int heroAttack, int heroDefense)
	{
		return orderFormation::snapshot(rules, order, 1, heroAttack, heroDefense, command,
			heroCommands::attributeEfficiencyPercent(*attackerSideHero, PrimarySkill::ATTACK, 0, true),
			heroCommands::attributeEfficiencyPercent(*attackerSideHero, PrimarySkill::DEFENSE, 0, true), efficiency);
	};
	const auto feint = battle()->battlePrepareHeroOrderState(BattleSide::ATTACKER, HeroCommand::FEINT, {});
	ASSERT_TRUE(feint && feint->revision);
	EXPECT_EQ(feint->revision->feintReductionPercent, expected(HeroCommand::FEINT, attack, defense).feintReductionPercent);
	EXPECT_NE(feint->revision->feintReductionPercent, expected(HeroCommand::FEINT, 7, 7).feintReductionPercent);
	const auto vanguard = battle()->battlePrepareHeroOrderState(BattleSide::ATTACKER, HeroCommand::VANGUARD, {});
	ASSERT_TRUE(vanguard && vanguard->revision);
	EXPECT_EQ(vanguard->revision->vanguardStatBonus, expected(HeroCommand::VANGUARD, attack, defense).vanguardStatBonus);
	EXPECT_NE(vanguard->revision->vanguardStatBonus, expected(HeroCommand::VANGUARD, 7, 7).vanguardStatBonus);
}

TEST_F(NewHorizonsWarfareTest, MasterAndBattlePlanScaleAttributesWithoutChangingFixedBase)
{
	ASSERT_NO_FATAL_FAILURE(startWith("new-horizons:command.veteranCommander", "new-horizons:command.doubleCommand"));
	attackerSideHero->setPrimarySkill(PrimarySkill::ATTACK, 100, ChangeValueMode::ABSOLUTE);
	const auto prepared = battle()->battlePrepareHeroOrderState(BattleSide::ATTACKER, HeroCommand::FEINT,
		{battle()->battleActiveUnit()->unitId()});
	ASSERT_TRUE(prepared);
	EXPECT_EQ(heroCommands::efficiencyPercent(*attackerSideHero), 145);
	JsonNode formula;
	formula["base"].Integer() = 17;
	formula["attack"].Integer() = 1;
	formula["defense"].Integer() = 0;
	EXPECT_EQ(heroCommands::coefficient(formula, *attackerSideHero, prepared->divineMandateEfficiencyBonusPercent()), 182);
	formula["attack"].Integer() = 0;
	EXPECT_EQ(heroCommands::coefficient(formula, *attackerSideHero, prepared->divineMandateEfficiencyBonusPercent()), 17);
}

TEST_F(NewHorizonsWarfareTest, CombinedArmsStrengthensFocusFireAndLiftsItsCap)
{
	ASSERT_NO_FATAL_FAILURE(startWith("new-horizons:command.combinedArms", nullptr, "new-horizons:command.ironWill"));
	const auto * melee = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(70), 100);
	const auto * shooter = addStack(BattleSide::ATTACKER, CreatureID::ARCHER, BattleHex(104), 100);
	const auto * target = addStack(BattleSide::DEFENDER, creatureByName("core:angel"), BattleHex(74), 100);
	const auto values = [&](int attack)
	{
		attackerSideHero->setPrimarySkill(PrimarySkill::ATTACK, attack, ChangeValueMode::ABSOLUTE);
		return battle()->battleGetCommandValues(BattleSide::ATTACKER, HeroCommand::FOCUS_FIRE, target->unitId());
	};
	EXPECT_EQ(values(90)->percent, 60);
	EXPECT_EQ(values(90)->cap, 60);
	EXPECT_EQ(values(2)->percent, 27) << "10 + 10 + 3 x 2 at the 120% of advanced Command";
	ASSERT_TRUE(issue(HeroCommand::FOCUS_FIRE, target));
	EXPECT_EQ(battle()->battleFocusFirePercent(BattleSide::ATTACKER, melee->unitId()), 27);
	EXPECT_EQ(battle()->battleFocusFirePercent(BattleSide::ATTACKER, shooter->unitId()), 27);
}

TEST_F(NewHorizonsWarfareTest, FocusFireUsesSameBattlePlanAndHeroMoraleSnapshotAsAcceptedOrder)
{
	startGame();
	select("new-horizons:command.battlePlan", 1);
	const SecondarySkill leadership(SecondarySkill::decode("new-horizons:discipline"));
	const std::array<const char *, 3> perks{"new-horizons:discipline.inspirationalLeader",
		"new-horizons:discipline.standardBearer", "new-horizons:discipline.heroicSpirit"};
	for(int rank = 1; rank <= 3; ++rank)
	{
		attackerSideHero->setSecSkillLevel(leadership, rank, ChangeValueMode::ABSOLUTE);
		attackerSideHero->applyPerkSelection({"new-horizons:discipline", perks[rank - 1]});
	}
	attackerSideHero->setPrimarySkill(PrimarySkill::ATTACK, 5, ChangeValueMode::ABSOLUTE);
	startBattle();
	beginCombat();
	attackerSideHero->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE,
		BonusType::MORALE, BonusSource::OTHER, 4 - attackerSideHero->moraleVal(), BonusSourceID()));
	ASSERT_EQ(attackerSideHero->moraleVal(), 4);
	const auto enemies = battle()->battleGetUnitsIf([this](const battle::Unit * unit)
		{ return unit->alive() && battle()->battleGetOwner(unit) == PlayerColor(1); });
	ASSERT_FALSE(enemies.empty());
	const auto id = enemies.front()->unitId();
	const auto prepared = battle()->battlePrepareHeroOrderState(BattleSide::ATTACKER, HeroCommand::FOCUS_FIRE, {id});
	const auto mark = battle()->battlePrepareFocusFireState(BattleSide::ATTACKER, id);
	ASSERT_TRUE(prepared);
	ASSERT_TRUE(mark);
	EXPECT_EQ(prepared->heroicSpiritEfficiencyBonusPercent, 20);
	EXPECT_EQ(prepared->battlePlanEfficiencyBonusPercent, 20);
	const auto & formula = heroCommands::percentFormula(battle()->getHeroCommandRules(), HeroCommand::FOCUS_FIRE);
	EXPECT_EQ(mark->rangedDamagePercent, heroCommands::coefficient(formula, *attackerSideHero,
		prepared->divineMandateEfficiencyBonusPercent()));
	const auto action = BattleAction::makeTargetedHeroCommand(BattleSide::ATTACKER, HeroCommand::FOCUS_FIRE, id);
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0), action));
	const auto issued = battle()->getHeroOrderState(BattleSide::ATTACKER, HeroCommand::FOCUS_FIRE);
	ASSERT_TRUE(issued);
	EXPECT_EQ(issued->heroicSpiritEfficiencyBonusPercent, 20);
	EXPECT_FALSE(issued->heroMorale);
	attackerSideHero->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE,
		BonusType::MORALE, BonusSource::OTHER, -8, BonusSourceID()));
	EXPECT_EQ(battle()->getFocusFireState(BattleSide::ATTACKER)->rangedDamagePercent, mark->rangedDamagePercent);
	EXPECT_EQ(battle()->getHeroOrderState(BattleSide::ATTACKER, HeroCommand::FOCUS_FIRE)->heroicSpiritEfficiencyBonusPercent, 20);
	EXPECT_FALSE(battle()->battleGetOrderActionAllowance(BattleSide::ATTACKER));
}

TEST_F(NewHorizonsWarfareTest, VeteranStatsFollowAnOrderAndNoStance)
{
	ASSERT_NO_FATAL_FAILURE(startWith("new-horizons:command.veteranCommander"));
	const auto * recipient = battle()->battleActiveUnit();
	ASSERT_NE(recipient, nullptr);
	const int attackBefore = recipient->getAttack(false);
	const int defenseBefore = recipient->getDefense(false);
	EXPECT_EQ(battle()->battleWarfareStatBonus(recipient), 0);
	ASSERT_TRUE(issue(HeroCommand::PRESS_THE_ATTACK));
	EXPECT_EQ(battle()->battleWarfareStatBonus(recipient), 0) << "a stance is no Order";
	EXPECT_EQ(recipient->getAttack(false), attackBefore);
	advanceRound();
	ASSERT_TRUE(issue(HeroCommand::FEINT, recipient));
	EXPECT_EQ(battle()->battleWarfareStatBonus(recipient), 2);
	EXPECT_EQ(recipient->getAttack(false), attackBefore + 2);
	EXPECT_EQ(recipient->getDefense(false), defenseBefore + 2);
	const auto detached = recipient->acquireState();
	EXPECT_EQ(detached->getAttack(false), attackBefore + 2);
	EXPECT_EQ(detached->getDefenseIgnoringDefensiveStance(false), defenseBefore + 2);
	auto second = *battle()->getHeroOrderState(BattleSide::ATTACKER, HeroCommand::FEINT);
	second.command = HeroCommand::STAND_READY;
	battle()->setHeroOrderState(BattleSide::ATTACKER, second);
	EXPECT_EQ(battle()->battleWarfareStatBonus(recipient), 2) << "two Orders do not add up";
	battle()->setHeroOrderStates(BattleSide::ATTACKER, {});
	EXPECT_EQ(battle()->battleWarfareStatBonus(recipient), 0);
	EXPECT_EQ(recipient->getAttack(false), attackBefore);
	EXPECT_EQ(recipient->getDefense(false), defenseBefore);
	EXPECT_EQ(detached->getAttack(false), attackBefore);
	EXPECT_EQ(detached->getDefenseIgnoringDefensiveStance(false), defenseBefore);
}

TEST_F(NewHorizonsWarfareTest, AKeptFeintOrStandReadyLastsTheWholeNextRoundInAllItsParts)
{
	ASSERT_NO_FATAL_FAILURE(startWith("new-horizons:command.veteranCommander", nullptr, "new-horizons:command.ironWill"));
	const auto * recipient = battle()->battleActiveUnit();
	const auto * enemy = addStack(BattleSide::DEFENDER, creatureByName("core:angel"), BattleHex(74), 100);
	for(const auto command : {HeroCommand::FEINT, HeroCommand::STAND_READY})
	{
		const auto expectInForce = [&](bool expected, const char * when)
		{
			EXPECT_EQ(battle()->battleWarfareStatBonus(recipient), expected ? 2 : 0) << heroCommands::key(command) << " " << when;
			if(command == HeroCommand::FEINT)
				EXPECT_EQ(recipient->hasBonusOfType(BonusType::BLOCKS_RETALIATION), expected) << when;
			else
				EXPECT_EQ(battle()->battleStandReadyStrikesFirst(enemy, recipient), expected) << when;
		};
		ASSERT_TRUE(issue(command, recipient));
		expectInForce(true, "in its round");
		advanceRound();
		expectInForce(true, "in the next round");
		newHorizonsDivineMandate::completeDisciplineActivation(*battle(), recipient->unitId(), true);
		expectInForce(true, "after the stack has acted");
		EXPECT_NO_THROW(battle()->validateFocusFireStates());
		advanceRound();
		expectInForce(false, "two rounds later");
		EXPECT_FALSE(battle()->getHeroOrderState(BattleSide::ATTACKER, command));
	}
}

TEST_F(NewHorizonsWarfareTest, AKeptFeintGivenToAnotherStackLeavesTheFirstEntirely)
{
	ASSERT_NO_FATAL_FAILURE(startWith("new-horizons:command.veteranCommander", nullptr, "new-horizons:command.ironWill"));
	const auto * former = battle()->battleActiveUnit();
	const auto * next = addStack(BattleSide::ATTACKER, creatureByName("core:angel"), BattleHex(104), 100);
	ASSERT_TRUE(issue(HeroCommand::FEINT, former));
	advanceRound();
	ASSERT_TRUE(issue(HeroCommand::FEINT, next));
	EXPECT_EQ(battle()->battleWarfareStatBonus(former), 0);
	EXPECT_FALSE(former->hasBonusOfType(BonusType::BLOCKS_RETALIATION));
	EXPECT_EQ(battle()->battleWarfareStatBonus(next), 2);
	EXPECT_TRUE(next->hasBonusOfType(BonusType::BLOCKS_RETALIATION));
}

TEST_F(NewHorizonsWarfareTest, AKeptFocusFireEndsWithTheNextActivation)
{
	ASSERT_NO_FATAL_FAILURE(startWith("new-horizons:command.veteranCommander", nullptr, "new-horizons:command.ironWill"));
	const auto * recipient = battle()->battleActiveUnit();
	const auto * enemy = addStack(BattleSide::DEFENDER, creatureByName("core:angel"), BattleHex(74), 100);
	ASSERT_TRUE(issue(HeroCommand::FOCUS_FIRE, enemy));
	advanceRound();
	EXPECT_EQ(battle()->battleWarfareStatBonus(recipient), 2);
	newHorizonsDivineMandate::completeDisciplineActivation(*battle(), recipient->unitId(), false);
	EXPECT_EQ(battle()->battleWarfareStatBonus(recipient), 2);
	newHorizonsDivineMandate::completeDisciplineActivation(*battle(), recipient->unitId(), true);
	EXPECT_EQ(battle()->battleWarfareStatBonus(recipient), 0);
}

TEST_F(NewHorizonsWarfareTest, DecisiveAndUnbrokenCoverDirectMagicalAttacksAndRetaliationsOnce)
{
	ASSERT_NO_FATAL_FAILURE(startWith("new-horizons:command.crisisCommand", "new-horizons:command.decisiveOrders"));
	const auto * recipient = battle()->battleActiveUnit();
	const auto enemies = battle()->battleGetUnitsIf([this](const battle::Unit * unit)
		{ return unit->alive() && battle()->battleGetOwner(unit) == PlayerColor(1); });
	ASSERT_FALSE(enemies.empty());
	ASSERT_TRUE(issue(HeroCommand::PRESS_THE_ATTACK));
	EXPECT_EQ(newHorizonsWarfare::directAttackBonus(*battle(), BattleAttackInfo(recipient, enemies.front(), 0, false)), 0);
	EXPECT_EQ(newHorizonsCommand::mitigateIncomingDamage(*battle(), recipient, 40), 40) << "a stance is no Order";
	advanceRound();
	ASSERT_TRUE(issue(HeroCommand::FEINT, recipient));
	for(bool shooting : {false, true})
		for(bool physical : {false, true})
			for(bool retaliation : {false, true})
			{
				BattleAttackInfo attack(recipient, enemies.front(), 0, shooting);
				attack.physicalDamage = physical;
				attack.retaliation = retaliation;
				DamageAttackInfo payload;
				newHorizonsWarfare::appendAttackModifiers(*battle(), attack, payload);
				ASSERT_EQ(payload.heroOrderFinalDamageMultipliers.size(), 1u);
				EXPECT_EQ(payload.heroOrderFinalDamageMultipliers.front(), 110);
			}
	EXPECT_EQ(newHorizonsCommand::mitigateIncomingDamage(*battle(), recipient, 40), 32);
	EXPECT_EQ(newHorizonsCommand::mitigateIncomingDamage(*battle(), recipient, 32), 25);
	battle()->setHeroOrderStates(BattleSide::ATTACKER, {});
	BattleAttackInfo attack(recipient, enemies.front(), 0, false);
	EXPECT_EQ(newHorizonsWarfare::directAttackBonus(*battle(), attack), 0);
	EXPECT_EQ(newHorizonsCommand::mitigateIncomingDamage(*battle(), recipient, 40), 40);
}

TEST_F(NewHorizonsWarfareTest, EveryOrderForAnOwnStackCanBeginWithoutALeadershipRequirement)
{
	ASSERT_NO_FATAL_FAILURE(startWith());
	auto * spent = addStack(BattleSide::ATTACKER, CreatureID(CreatureID::decode("core:pikeman")), BattleHex(leftHex), 10);
	ASSERT_NE(spent, nullptr);
	spent->defending = true;
	for(auto command : {HeroCommand::SECOND_WIND, HeroCommand::FEINT, HeroCommand::STAND_READY})
	{
		EXPECT_TRUE(battle()->battleCanBeginHeroCommand(BattleSide::ATTACKER, command));
	}
}

namespace
{
// Current Divine Mandate is passive. Exercise the retained Crown recipient
// consumer with an explicit Order-only snapshot, without inventing a current
// Crown perk/allowance or installing unsupported provenance in the live battle.
class SecondWindOrderSnapshot final : public BattleProxy
{
	HeroOrderState captured;
public:
	SecondWindOrderSnapshot(Subject subject, HeroOrderState order)
		: BattleProxy(std::move(subject)), captured(std::move(order))
	{
		captured.validateShape();
	}
	std::vector<HeroOrderState> getHeroOrderStates(BattleSide side) const override
	{
		return side == BattleSide::ATTACKER ? std::vector<HeroOrderState>{captured}
			: BattleProxy::getHeroOrderStates(side);
	}
	// Follow the read-only proxy contract: delegate reads and reject simulation mutations.
	BattleID getBattleID() const override { return subject->getBattle()->getBattleID(); }
	const scripting::Pool & getScriptContextPool() const override { return subject->getBattle()->getScriptContextPool(); }
	std::vector<SpellID> getUsedSpells(BattleSide side) const override { return subject->getBattle()->getUsedSpells(side); }
	uint32_t nextUnitId() const override { return subject->getBattle()->nextUnitId(); }
	int64_t getActualDamage(const DamageRange & damage, int32_t count, vstd::RNG & rng) const override
	{
		return subject->getBattle()->getActualDamage(damage, count, rng);
	}
	int3 getLocation() const override { return subject->getBattle()->getLocation(); }
	BattleLayout getLayout() const override { return subject->getBattle()->getLayout(); }
	void nextRound() override { refuseMutation(); }
	void nextTurn(uint32_t, BattleUnitTurnReason) override { refuseMutation(); }
	void addUnit(uint32_t, const JsonNode &) override { refuseMutation(); }
	void updateUnit(uint32_t, const JsonNode &, int64_t) override { refuseMutation(); }
	void moveUnit(uint32_t, const BattleHex &) override { refuseMutation(); }
	void removeUnit(uint32_t) override { refuseMutation(); }
	void addUnitBonus(uint32_t, const std::vector<Bonus> &) override { refuseMutation(); }
	void updateUnitBonus(uint32_t, const std::vector<Bonus> &) override { refuseMutation(); }
	void removeUnitBonus(uint32_t, const std::vector<Bonus> &) override { refuseMutation(); }
	void setWallState(EWallPart, EWallState) override { refuseMutation(); }
	void addObstacle(const ObstacleChanges &) override { refuseMutation(); }
	void updateObstacle(const ObstacleChanges &) override { refuseMutation(); }
	void removeObstacle(uint32_t) override { refuseMutation(); }
private:
	[[noreturn]] static void refuseMutation() { throw std::logic_error("Read-only Second Wind snapshot cannot mutate battle"); }
};

class NewHorizonsSecondWindFormationTest : public SecondWindFormationFixture
{
protected:
	CStack * actor = nullptr;
	CStack * window = nullptr;
	CStack * target = nullptr;

	void prepare()
	{
		startGame();
		ASSERT_GE(ESerializationVersion::CURRENT, ESerializationVersion::NEW_HORIZONS_LEADERSHIP_EFFICIENCY);
		ASSERT_EQ(attackerSideHero->getCapabilityRules()["rulesetVersion"].Integer(), 7);
		ASSERT_NO_FATAL_FAILURE(selectBasicAuthority());
		ASSERT_FALSE(newHorizonsDivineMandate::hasCrownAndAltarPerk(attackerSideHero));
		ASSERT_FALSE(attackerSideHero->getArmyCommand());
		attackerSideHero->setPrimarySkill(PrimarySkill::ATTACK, 10, ChangeValueMode::ABSOLUTE);
		attackerSideHero->setPrimarySkill(PrimarySkill::DEFENSE, 10, ChangeValueMode::ABSOLUTE);
		ASSERT_EQ(heroCommands::efficiencyPercent(*attackerSideHero), 100);
		startBattle();
		ASSERT_TRUE(newHorizonsWarfare::usesRules(battle()->getHeroCommandRules()));
		ASSERT_EQ(heroCommands::percentFormula(battle()->getHeroCommandRules(), HeroCommand::SECOND_WIND)["base"].Integer(), 40);
		BattleUnitsChanged remove;
		remove.battleID = BattleID(0);
		for(const auto * unit : battle()->battleGetAllUnits(false))
			remove.changedStacks.emplace_back(unit->unitId(), UnitChanges::EOperation::REMOVE);
		gameHandler->sendAndApply(remove);
		actor = addStack(BattleSide::ATTACKER, creatureByName("core:fairieDragon"), BattleHex(leftHex), 10);
		window = addStack(BattleSide::ATTACKER, CreatureID(CreatureID::decode("core:pikeman")), BattleHex(leftHex - 3), 10);
		target = addStack(BattleSide::DEFENDER, CreatureID(CreatureID::decode("core:pikeman")), BattleHex(rightHex), 10000);
		ASSERT_NE(actor, nullptr);
		ASSERT_NE(window, nullptr);
		ASSERT_NE(target, nullptr);
		for(auto * unit : {actor, window, target})
			unit->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE,
				BonusType::NO_MORALE, BonusSource::OTHER, 0, BonusSourceID()));
		for(auto [unit, initiative] : {std::pair{actor, 1000}, std::pair{window, 900}})
			unit->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE,
				BonusType::STACKS_INITIATIVE_BASE, BonusSource::OTHER, initiative,
				BonusSourceID(), BonusSubtypeID(), BonusValueType::BASE_NUMBER));
		for(const auto bound : {BonusValueType::INDEPENDENT_MIN, BonusValueType::INDEPENDENT_MAX})
		{
			actor->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, BonusType::PRIMARY_SKILL,
				BonusSource::OTHER, 10, BonusSourceID(), BonusSubtypeID(PrimarySkill::ATTACK), bound));
			target->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, BonusType::PRIMARY_SKILL,
				BonusSource::OTHER, 10, BonusSourceID(), BonusSubtypeID(PrimarySkill::DEFENSE), bound));
			for(const auto subtype : {BonusCustomSubtype::creatureDamageMin, BonusCustomSubtype::creatureDamageMax})
				actor->addNewBonus(std::make_shared<Bonus>(BonusDuration::ONE_BATTLE, BonusType::CREATURE_DAMAGE,
					BonusSource::OTHER, 100, BonusSourceID(), subtype, bound));
		}
		beginCombat();
		ASSERT_EQ(battle()->battleActiveUnit(), actor);
	}

	void grantSecondWind()
	{
		ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0),
			BattleAction::makeDefend(actor)));
		ASSERT_EQ(battle()->battleActiveUnit(), window);
		ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0),
			BattleAction::makeTargetedHeroCommand(BattleSide::ATTACKER, HeroCommand::SECOND_WIND, actor->unitId())));
		ASSERT_EQ(battle()->battleActiveUnit(), actor);
		const auto order = battle()->getHeroOrderState(BattleSide::ATTACKER, HeroCommand::SECOND_WIND);
		ASSERT_TRUE(order);
		ASSERT_TRUE(order->secondWindActive);
		ASSERT_EQ(order->primaryTargetUnitId, actor->unitId());
		ASSERT_EQ(order->divineMandateEfficiencyBonusPercent(), 0);
		ASSERT_TRUE(order->crownAndAltarRecipientUnitIds.empty());
	}

	void expectAttackDamage(const CBattleInfoCallback & callback, int expected)
	{
		const auto damage = callback.calculateDmgRange(BattleAttackInfo(actor, target, 0, false)).damage;
		EXPECT_EQ(damage.min, expected);
		EXPECT_EQ(damage.max, expected);
	}
};
}

TEST_F(NewHorizonsSecondWindFormationTest, AcceptedOrderUsesSixtyPercentInActualAttackCalculation)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	EXPECT_EQ(heroCommands::coefficient(heroCommands::percentFormula(battle()->getHeroCommandRules(),
		HeroCommand::SECOND_WIND), *attackerSideHero), 60);
	expectAttackDamage(*battle(), 1000);
	ASSERT_NO_FATAL_FAILURE(grantSecondWind());
	const auto order = *battle()->getHeroOrderState(BattleSide::ATTACKER, HeroCommand::SECOND_WIND);
	EXPECT_EQ(battle()->battleHeroCommandPercent(attackerSideHero, order, actor->unitId()), 60);
	expectAttackDamage(*battle(), 600);
}

TEST_F(NewHorizonsSecondWindFormationTest, CapturedCrownScalesOnlyTheAttributePart)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	ASSERT_NO_FATAL_FAILURE(grantSecondWind());
	const auto liveOrder = *battle()->getHeroOrderState(BattleSide::ATTACKER, HeroCommand::SECOND_WIND);
	auto captured = liveOrder;
	captured.crownAndAltarRecipientUnitIds = {actor->unitId()};
	SecondWindOrderSnapshot snapshot(std::make_shared<CPlayerBattleCallback>(battle(), PlayerColor(0)), captured);
	EXPECT_EQ(snapshot.battleHeroCommandPercent(attackerSideHero, captured, actor->unitId()), 64);
	EXPECT_EQ(snapshot.battleHeroCommandPercent(attackerSideHero, captured, window->unitId()), 60);
	expectAttackDamage(snapshot, 640); // 40 fixed + 24 from the attributes, never 60 * 1.2 = 72.
	expectAttackDamage(*battle(), 600);
	EXPECT_EQ(*battle()->getHeroOrderState(BattleSide::ATTACKER, HeroCommand::SECOND_WIND), liveOrder);
}

TEST_F(NewHorizonsSecondWindFormationTest, CreatureActiveSpellDamageUsesTheSamePercentages)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	ASSERT_NO_FATAL_FAILURE(grantSecondWind());
	auto captured = *battle()->getHeroOrderState(BattleSide::ATTACKER, HeroCommand::SECOND_WIND);
	captured.crownAndAltarRecipientUnitIds = {actor->unitId()};
	SecondWindOrderSnapshot snapshot(std::make_shared<CPlayerBattleCallback>(battle(), PlayerColor(0)), captured);
	const SpellID arrow(SpellID::MAGIC_ARROW);
	spells::BattleCast ordinaryCast(battle(), actor, spells::Mode::CREATURE_ACTIVE, arrow.toSpell());
	spells::BattleCast crownCast(&snapshot, actor, spells::Mode::CREATURE_ACTIVE, arrow.toSpell());
	ordinaryCast.setSpellLevel(MasteryLevel::ADVANCED);
	crownCast.setSpellLevel(MasteryLevel::ADVANCED);
	const auto ordinary = arrow.toSpell()->battleMechanics(&ordinaryCast);
	const auto crown = arrow.toSpell()->battleMechanics(&crownCast);
	ASSERT_EQ(ordinary->getDirectCreatureActivationDamagePercent(), 60);
	ASSERT_EQ(crown->getDirectCreatureActivationDamagePercent(), 64);
	const auto full = ordinary->adjustEffectValue(target);
	ASSERT_GT(full, 0);
	EXPECT_EQ(crown->adjustEffectValue(target), full);
	JsonNode effect;
	effect["damage"]["type"].String() = "core:damage";
	const auto effects = spells::effects::Effects::loadJson(effect, "core", "magicArrow");
	const battle::Target aim{spells::Destination(target)};
	EXPECT_EQ(-effects.at("damage")->getHealthChange(ordinary.get(), aim).hpDelta, full * 60 / 100);
	EXPECT_EQ(-effects.at("damage")->getHealthChange(crown.get(), aim).hpDelta, full * 64 / 100);
	EXPECT_GT(full * 64 / 100, full * 60 / 100);
}

TEST_F(NewHorizonsSecondWindFormationTest, CurrentFormatCopiedCrownEligibilitySurvivesSourceAndLiveOrderCompletion)
{
	ASSERT_NO_FATAL_FAILURE(prepare());
	ASSERT_NO_FATAL_FAILURE(grantSecondWind());
	auto outgoing = *battle()->getHeroOrderState(BattleSide::ATTACKER, HeroCommand::SECOND_WIND);
	outgoing.crownAndAltarRecipientUnitIds = {actor->unitId()};
	CMemorySerializer wire;
	wire.oser.version = ESerializationVersion::CURRENT;
	wire.iser.version = ESerializationVersion::CURRENT;
	ASSERT_NO_THROW(wire.oser & outgoing);
	HeroOrderState restored;
	ASSERT_NO_THROW(wire.iser & restored);
	ASSERT_EQ(restored, outgoing);
	SecondWindOrderSnapshot snapshot(std::make_shared<CPlayerBattleCallback>(battle(), PlayerColor(0)), restored);
	outgoing.crownAndAltarRecipientUnitIds.clear();
	restored.crownAndAltarRecipientUnitIds.clear();
	ASSERT_TRUE(gameHandler->battles->makePlayerBattleAction(BattleID(0), PlayerColor(0),
		BattleAction::makeDefend(actor)));
	const auto completed = battle()->getHeroOrderState(BattleSide::ATTACKER, HeroCommand::SECOND_WIND);
	ASSERT_TRUE(completed);
	ASSERT_FALSE(completed->secondWindActive);
	const auto frozen = snapshot.getHeroOrderState(BattleSide::ATTACKER, HeroCommand::SECOND_WIND);
	ASSERT_TRUE(frozen);
	EXPECT_TRUE(frozen->secondWindActive);
	EXPECT_EQ(frozen->crownAndAltarRecipientUnitIds, std::vector<uint32_t>{actor->unitId()});
	EXPECT_EQ(snapshot.battleHeroCommandPercent(attackerSideHero, *frozen, actor->unitId()), 64);
	EXPECT_EQ(snapshot.battleHeroCommandPercent(attackerSideHero, *frozen, window->unitId()), 60);
	expectAttackDamage(snapshot, 640);
	expectAttackDamage(*battle(), 1000);
}
