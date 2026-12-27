/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"

#include "EngagementForecastFixture.h"
#include "HistoricalOrderFixture.h"

#include "../../../lib/battle/BattleInfo.h"
#include "../../../lib/battle/ConsecratedArms.h"
#include "../../../lib/battle/HeroCommand.h"
#include "../../../lib/battle/NewHorizonsArmorer.h"
#include "../../../lib/battle/NewHorizonsCombatSkills.h"
#include "../../../lib/battle/NewHorizonsOffense.h"
#include "../../../lib/IGameSettings.h"
#include "../../../lib/mapping/CMap.h"

/// What a struck stack answers with from inside the blow, and what may lift or prevent an
/// answer: the forecast's description against the server.
class EngagementReactionsTest : public engagementTest::EngagementForecastFixture
{
protected:
	/// The battle uses the original eight Orders, which still have Protect, instead of the current ones.
	bool historicalOrders = false;

	void mapLoaded(CMap * loaded) override
	{
		EngagementForecastFixture::mapLoaded(loaded);
		const JsonNode file(JsonPath::builtin(historicalOrders ? "config/newHorizonsCombatV3" : "config/newHorizonsCombat"));
		if(historicalOrders)
			historicalOrderTest::install(*loaded, file["combat"]["heroCommands"]);
		else
			loaded->overrideGameSetting(EGameSettings::COMBAT_HERO_COMMANDS, file["combat"]["heroCommands"]);
	}

	static bool has(const battle::engagement::Engagement & description, battle::engagement::Preempt kind)
	{
		return std::ranges::any_of(description.blows, [kind](const auto & blow) { return blow.preempt == kind; });
	}

	void defending(const CStack * stack)
	{
		spend(stack, [](battle::CUnitState & state) { state.defending = true; });
	}

	/// The defender's side Order, issued this round.
	void order(HeroCommand command, uint32_t primary = HeroOrderState::INVALID_UNIT_ID,
		uint32_t secondary = HeroOrderState::INVALID_UNIT_ID)
	{
		HeroOrderState state;
		state.command = command;
		state.issuedRound = battle()->getRound();
		state.primaryTargetUnitId = primary;
		state.secondaryTargetUnitId = secondary;
		battle()->setHeroOrderState(BattleSide::DEFENDER, state);
	}

	/// Attacks met first by Brace or by a Pre-emptive Strike that petrifies the attacker half the
	/// time. `judge` receives each attack that `petrified` describes: the attacker lost its blow or made it.
	void meetPetrifyingStrikes(bool petrified, const std::function<void(const CStack *, const CStack *)> & judge)
	{
		int judged = 0;
		const auto petrifying = [](CStack *, CStack * defender)
		{
			grant(defender, BonusType::SPELL_AFTER_ATTACK, 50, BonusSubtypeID(SpellID(SpellID::STONE_GAZE)));
		};
		afterAttack = [&](const CStack * attacker, const CStack * defender)
		{
			ASSERT_TRUE(attacker->alive() && defender->alive());
			ASSERT_FALSE(server.attacks.empty());
			ASSERT_EQ(server.attacks.front().stackAttacking, defender->unitId()) << "the defender strikes first";
			// An attacker petrified after two strikes was petrified by the answer: it had struck by then.
			if((attacker->isFrozen() && strikesOf(defender) == 1) != petrified)
				return;
			judge(attacker, defender);
			++judged;
		};
		for(int seedValue = 1; seedValue <= 20; ++seedValue)
		{
			SCOPED_TRACE(testing::Message() << "Brace, seed " << seedValue);
			order(HeroCommand::BRACE);
			ASSERT_NO_FATAL_FAILURE(checkMove("core:swordsman", 20, 20, seedValue, petrifying));
		}
		EXPECT_GT(std::exchange(judged, 0), 0) << "Brace";
		// These attackers do not move, so the Brace still in force does not meet them.
		verifyPair("core:swordsman", "core:swordsman", {{20, 20}}, [&](CStack * attacker, CStack * defender)
		{
			defending(defender);
			petrifying(attacker, defender);
		});
		EXPECT_GT(judged, 0) << "Pre-emptive Strike";
		afterAttack = {};
	}

	int64_t strikesOf(const CStack * stack) const
	{
		return std::ranges::count_if(server.attacks, [stack](const BattleAttack & made) { return made.stackAttacking == stack->unitId(); });
	}

	void startWithPreemptiveStrike()
	{
		startGame();
		ASSERT_NO_FATAL_FAILURE(train(defenderSideHero, "battlecraft", {"entrench", "preEmptiveStrike"}));
		startBattle();
		beginCombat();
	}
};

TEST_F(EngagementReactionsTest, AnAttackerPetrifiedBeforeItsBlowStrikesNotAndIsNotAnswered)
{
	ASSERT_NO_FATAL_FAILURE(startWithPreemptiveStrike());
	meetPetrifyingStrikes(true, [this](const CStack * attacker, const CStack * defender)
	{
		EXPECT_EQ(strikesOf(attacker), 0) << "a petrified attacker struck";
		EXPECT_EQ(defender->counterAttacks.available(), 1) << "no blow came, so no retaliation is spent";
		EXPECT_NE(battle()->battleActiveUnit(), attacker) << "the attacker's action is spent";
	});
}

TEST_F(EngagementReactionsTest, AnAttackerThatCanStillActStrikesAndIsAnswered)
{
	ASSERT_NO_FATAL_FAILURE(startWithPreemptiveStrike());
	meetPetrifyingStrikes(false, [this](const CStack * attacker, const CStack * defender)
	{
		EXPECT_EQ(strikesOf(attacker), 1);
		EXPECT_EQ(strikesOf(defender), 2) << "the strike before the blow and the answer to it";
		EXPECT_EQ(defender->counterAttacks.available(), 0);
	});
}

TEST_F(EngagementReactionsTest, BattlecraftStrikesBeforeTheBlowItAnswers)
{
	startGame();
	ASSERT_NO_FATAL_FAILURE(train(defenderSideHero, "battlecraft", {"entrench", "preEmptiveStrike"}));
	startBattle();
	beginCombat();
	const auto prepare = [this](CStack *, CStack * defender) { defending(defender); };
	auto * attacker = addStack(BattleSide::ATTACKER, creatureByName("core:crusader"), BattleHex(5, 5), 20);
	auto * defender = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(6, 5), 20);
	ASSERT_TRUE(attacker && defender);
	prepare(attacker, defender);
	const auto description = battle::engagement::meleeEngagement(*battle(), *attacker, *defender, {attacker->getPosition()});
	ASSERT_TRUE(description.supported()) << description.unsupported;
	EXPECT_TRUE(has(description, battle::engagement::Preempt::BATTLECRAFT));
	remove(attacker, defender);
	verifyPair("core:crusader", "core:swordsman", {{10, 30}, {20, 20}, {40, 10}}, prepare, 8);
}

TEST_F(EngagementReactionsTest, RelentlessAssaultAddsToTheBlowsOnItsTarget)
{
	startGame();
	ASSERT_NO_FATAL_FAILURE(learn(attackerSideHero, newHorizonsOffense::SKILL,
		{"new-horizons:offense.encirclement", newHorizonsOffense::VENGEANCE, newHorizonsOffense::RELENTLESS_ASSAULT}));
	startBattle();
	beginCombat();
	const auto prepare = [this](CStack *, CStack * defender)
	{
		auto & state = battle()->getSide(BattleSide::ATTACKER).relentlessAssault;
		state = {};
		state.targetUnitId = defender->unitId();
		state.tier = 1;
		state.activationInitialized = true;
	};
	auto [attacker, defender] = deploy(Striker::DOUBLE, Target::PLAIN, 20, 20);
	prepare(attacker, defender);
	const auto description = battle::engagement::meleeEngagement(*battle(), *attacker, *defender, {attacker->getPosition()});
	EXPECT_EQ(description.relentlessPercent, 20);
	remove(attacker, defender);
	verifyPair("core:crusader", "core:swordsman", {{10, 30}, {30, 10}}, prepare, 8);
}

TEST_F(EngagementReactionsTest, DefiantLiftsTheAttackersRetaliationBlock)
{
	startGame();
	ASSERT_NO_FATAL_FAILURE(learn(defenderSideHero, newHorizonsArmorer::SKILL_ID,
		{newHorizonsCombatSkills::PAVISE_PERK_ID, "new-horizons:armorer.defiant", newHorizonsCombatSkills::BASTION_PERK_ID}));
	startBattle();
	beginCombat();
	const auto prepare = [this](CStack * attacker, CStack *)
	{
		blockRetaliation(attacker);
		for(const auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
			battle()->getSide(side).armorerDefiant = {};
	};
	auto * attacker = addStack(BattleSide::ATTACKER, creatureByName("core:swordsman"), BattleHex(5, 5), 20);
	auto * defender = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(6, 5), 20);
	ASSERT_TRUE(attacker && defender);
	calm(attacker, defender);
	prepare(attacker, defender);
	const auto description = battle::engagement::meleeEngagement(*battle(), *attacker, *defender, {attacker->getPosition()});
	EXPECT_TRUE(std::ranges::any_of(description.blows, [](const auto & blow) { return blow.defiant; }));
	remove(attacker, defender);
	verifyPair("core:swordsman", "core:swordsman", {{10, 30}, {20, 20}}, prepare, 8);
}

TEST_F(EngagementReactionsTest, FearlessAdvanceMayPreventTheAnswer)
{
	startGame();
	startBattle();
	beginCombat();
	const auto prepare = [](CStack * attacker, CStack *)
	{
		consecratedArms::Policy policy;
		policy.rank = 1;
		policy.perks = static_cast<uint16_t>(consecratedArms::Perk::FEARLESS_ADVANCE);
		for(const auto & bonus : consecratedArms::prayerBonuses(consecratedArms::Prayer::DAUNTLESS_ASSAULT, 200, policy, 3, 1))
			attacker->addNewBonus(std::make_shared<Bonus>(bonus));
	};
	auto * attacker = addStack(BattleSide::ATTACKER, creatureByName("core:swordsman"), BattleHex(5, 5), 20);
	auto * defender = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(6, 5), 20);
	ASSERT_TRUE(attacker && defender);
	calm(attacker, defender);
	prepare(attacker, defender);
	const auto description = battle::engagement::meleeEngagement(*battle(), *attacker, *defender, {attacker->getPosition()});
	ASSERT_TRUE(description.supported()) << description.unsupported;
	EXPECT_TRUE(std::ranges::any_of(description.blows, [](const auto & blow) { return blow.fearless; }));
	const auto shown = battle::engagement::forecast(*battle(), description, *attacker, *defender);
	EXPECT_EQ(shown.taken.damage.min, 0) << "the answer may not come";
	EXPECT_EQ(shown.takenEffect, "Fearless Advance");
	remove(attacker, defender);
	unanswered = 0;
	verifyPair("core:swordsman", "core:swordsman", {{10, 30}, {20, 20}}, prepare, 10);
	EXPECT_GT(unanswered, 0) << "Fearless Advance denied some answer";
}

TEST_F(EngagementReactionsTest, BraceStrikesTheChargingAttackerFirst)
{
	startGame();
	startBattle();
	beginCombat();
	for(int seedValue = 1; seedValue <= 8; ++seedValue)
	{
		SCOPED_TRACE(testing::Message() << "seed " << seedValue);
		order(HeroCommand::BRACE);
		auto * attacker = addStack(BattleSide::ATTACKER, creatureByName("core:swordsman"), BattleHex(3, 5), 20);
		auto * defender = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(10, 5), 20);
		ASSERT_TRUE(attacker && defender);
		calm(attacker, defender);
		const BattleHex from(9, 5);
		const int distance = static_cast<int>(battle()->battleGetDistances(attacker, attacker->getPosition())[from.toInt()]);
		ASSERT_GE(distance, 3);
		const auto description = battle::engagement::meleeEngagement(*battle(), *attacker, *defender, {from, distance, 0});
		EXPECT_TRUE(has(description, battle::engagement::Preempt::BRACE));
		ASSERT_NO_FATAL_FAILURE(verify(description, attacker, defender, seedValue, [&]
		{
			battle()->activeStack = attacker->unitId();
			return gameHandler->battles->makePlayerBattleAction(BattleID(0), battle()->sideToPlayer(attacker->unitSide()),
				BattleAction::makeMeleeAttack(attacker, defender->getPosition(), from));
		}));
	}
}

TEST_F(EngagementReactionsTest, ProtectSendsTheFirstBlowToTheProtector)
{
	historicalOrders = true;
	startGame();
	startBattle();
	beginCombat();
	for(int seedValue = 1; seedValue <= 8; ++seedValue)
	{
		SCOPED_TRACE(testing::Message() << "seed " << seedValue);
		auto [attacker, ward] = deploy(Striker::DOUBLE, Target::PLAIN, 20, 20);
		auto * protector = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(7, 5), 20);
		ASSERT_TRUE(protector);
		calm(protector, ward);
		order(HeroCommand::PROTECT, protector->unitId(), ward->unitId());
		const auto description = battle::engagement::meleeEngagement(*battle(), *attacker, *ward, {attacker->getPosition()});
		ASSERT_TRUE(description.supported()) << description.unsupported;
		ASSERT_FALSE(description.blows.empty());
		EXPECT_EQ(description.blows.front().victim, protector->unitId());
		EXPECT_EQ(description.blows.front().ward, ward->unitId());
		alsoStruck = {protector->unitId()};
		ASSERT_NO_FATAL_FAILURE(verify(description, attacker, ward, seedValue,
			[&] { return attack(attacker, ward->getPosition()); }, {protector}));
		alsoStruck.clear();
		BattleUnitsChanged pack;
		pack.battleID = BattleID(0);
		pack.changedStacks.emplace_back(protector->unitId(), UnitChanges::EOperation::REMOVE);
		gameHandler->sendAndApply(pack);
	}
}

TEST_F(EngagementReactionsTest, AProtectorAnswersALongReachAttackerBesideItsWard)
{
	historicalOrders = true;
	startGame();
	startBattle();
	beginCombat();
	// Long Reach is judged against the ward the attacker stands beside, so the attack is an
	// ordinary one and the protector who takes the blow answers it, written from the rules.
	auto [attacker, ward] = deploy(Striker::SINGLE, Target::PLAIN, 100, 300);
	grant(attacker, BonusType::LONG_REACH);
	auto * protector = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(7, 5), 200);
	ASSERT_TRUE(protector);
	calm(protector, ward);
	order(HeroCommand::PROTECT, protector->unitId(), ward->unitId());
	server.attacks.clear();
	ASSERT_TRUE(attack(attacker, ward->getPosition()));
	std::vector<std::tuple<uint32_t, uint32_t, bool>> struck;
	for(const auto & made : server.attacks)
		for(const auto & hit : made.bsa)
			struck.emplace_back(made.stackAttacking, hit.stackAttacked, made.counter());
	const std::vector<std::tuple<uint32_t, uint32_t, bool>> expected{
		{attacker->unitId(), protector->unitId(), false}, {protector->unitId(), attacker->unitId(), true}};
	EXPECT_EQ(struck, expected);
}

TEST_F(EngagementReactionsTest, AfterHitBindDiseaseAndDispelAreFollowed)
{
	startGame();
	startBattle();
	beginCombat();
	afterHitLandings = 0;
	verifyPair("core:dendroidGuard", "core:swordsman", {{10, 20}, {20, 10}}, {}, 6);
	EXPECT_GT(afterHitLandings, 0) << "Bind landed";
	{
		auto * zombies = addStack(BattleSide::ATTACKER, creatureByName("core:zombieLord"), BattleHex(5, 5), 20);
		auto * swordsmen = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(6, 5), 20);
		calm(zombies, swordsmen);
		const auto description = battle::engagement::meleeEngagement(*battle(), *zombies, *swordsmen, {zombies->getPosition()});
		EXPECT_TRUE(std::ranges::any_of(description.afterHit[0], [](const auto & spell) { return spell.spell == SpellID::DISEASE; }))
			<< "the description reads Disease";
		remove(zombies, swordsmen);
	}
	int diseased = 0;
	afterAttack = [this, &diseased](const CStack *, const CStack * defender)
	{
		diseased += !server.castsOf(SpellID(SpellID::DISEASE)).empty()
			|| defender->hasBonusFrom(BonusSource::SPELL_EFFECT, BonusSourceID(SpellID(SpellID::DISEASE))) ? 1 : 0;
	};
	verifyPair("core:zombieLord", "core:swordsman", {{20, 20}, {40, 10}, {30, 30}}, {}, 20);
	afterAttack = {};
	EXPECT_GT(diseased, 0) << "Disease landed";
	afterHitLandings = 0;
	const auto buff = [](CStack *, CStack * defender)
	{
		auto stoneSkin = std::make_shared<Bonus>(BonusDuration::N_TURNS, BonusType::PRIMARY_SKILL, BonusSource::SPELL_EFFECT, 5,
			BonusSourceID(SpellID(SpellID::STONE_SKIN)), BonusSubtypeID(PrimarySkill::DEFENSE));
		stoneSkin->turnsRemain = 3;
		defender->addNewBonus(stoneSkin);
	};
	verifyPair("core:fireDragonFly", "core:swordsman", {{10, 20}, {30, 10}}, buff, 10);
	EXPECT_GT(afterHitLandings, 0) << "Dispel landed";
}

TEST_F(EngagementReactionsTest, FrailtyAfterAHitSoftensTheNextBlow)
{
	startGame();
	startBattle();
	beginCombat();
	const auto twice = [this](CStack * attacker, CStack *) { grant(attacker, BonusType::ADDITIONAL_ATTACK); };
	auto * flies = addStack(BattleSide::ATTACKER, creatureByName("core:fireDragonFly"), BattleHex(5, 5), 20);
	auto * angels = addStack(BattleSide::DEFENDER, creatureByName("core:archangel"), BattleHex(6, 5), 20);
	ASSERT_TRUE(flies && angels);
	calm(flies, angels);
	const auto description = battle::engagement::meleeEngagement(*battle(), *flies, *angels, {flies->getPosition()});
	ASSERT_TRUE(description.supported()) << description.unsupported;
	const SpellID frailty(SpellID::decode("new-horizons:frailty"));
	EXPECT_TRUE(std::ranges::any_of(description.afterHit[0], [frailty](const auto & spell) { return spell.spell == frailty; }));
	remove(flies, angels);
	verifyPair("core:fireDragonFly", "core:archangel", {{200, 20}, {400, 30}}, twice, 10);
}

TEST_F(EngagementReactionsTest, AWardWhoseProtectorDiedMeetsItsOwnPreemptiveStrike)
{
	historicalOrders = true;
	startGame();
	// Battlecraft's Pre-emptive Strike comes once a round per defending stack: the protector's,
	// then the ward's own.
	ASSERT_NO_FATAL_FAILURE(train(defenderSideHero, "battlecraft", {"entrench", "preEmptiveStrike"}));
	startBattle();
	beginCombat();
	for(int seedValue = 1; seedValue <= 8; ++seedValue)
	{
		SCOPED_TRACE(testing::Message() << "seed " << seedValue);
		auto [attacker, ward] = deploy(Striker::DOUBLE, Target::PLAIN, 30, 20);
		auto * protector = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(7, 5), 1);
		ASSERT_TRUE(protector);
		calm(protector, ward);
		defending(protector);
		defending(ward);
		order(HeroCommand::PROTECT, protector->unitId(), ward->unitId());
		const auto description = battle::engagement::meleeEngagement(*battle(), *attacker, *ward, {attacker->getPosition()});
		ASSERT_TRUE(description.supported()) << description.unsupported;
		// The lone protector dies to the first blow: the second goes to the ward, which strikes first.
		const auto low = battle::engagement::walk(*battle(), description, *attacker, *ward, battle::engagement::Roll::LOW);
		EXPECT_TRUE(std::ranges::any_of(low.blows, [&](const auto & made)
		{
			return made.blow.role == battle::engagement::BlowRole::PREEMPTIVE && made.blow.actor == ward->unitId();
		})) << "the ward's own pre-emptive strike";
		alsoStruck = {protector->unitId()};
		ASSERT_NO_FATAL_FAILURE(verify(description, attacker, ward, seedValue,
			[&] { return attack(attacker, ward->getPosition()); }, {protector}));
		alsoStruck.clear();
		BattleUnitsChanged pack;
		pack.battleID = BattleID(0);
		if(battle()->battleGetUnitByID(protector->unitId()))
			pack.changedStacks.emplace_back(protector->unitId(), UnitChanges::EOperation::REMOVE);
		gameHandler->sendAndApply(pack);
	}
}

TEST_F(EngagementReactionsTest, ABreathThroughAProtectorReachesTheWard)
{
	historicalOrders = true;
	startGame();
	startBattle();
	beginCombat();
	for(int seedValue = 1; seedValue <= 8; ++seedValue)
	{
		SCOPED_TRACE(testing::Message() << "seed " << seedValue);
		auto * dragon = addStack(BattleSide::ATTACKER, creatureByName("core:redDragon"), BattleHex(5, 5), 4);
		auto * ward = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(6, 5), 20);
		auto * protector = addStack(BattleSide::DEFENDER, creatureByName("core:pikeman"), BattleHex(7, 5), 20);
		ASSERT_TRUE(dragon && ward && protector);
		calm(dragon, ward);
		calm(protector, ward);
		order(HeroCommand::PROTECT, protector->unitId(), ward->unitId());
		const auto description = battle::engagement::meleeEngagement(*battle(), *dragon, *ward, {dragon->getPosition()});
		ASSERT_TRUE(description.supported()) << description.unsupported;
		ASSERT_FALSE(description.blows.empty());
		EXPECT_EQ(description.blows.front().victim, protector->unitId());
		alsoStruck = {protector->unitId()};
		ASSERT_NO_FATAL_FAILURE(verify(description, dragon, ward, seedValue,
			[&] { return attack(dragon, ward->getPosition()); }, {protector}));
		alsoStruck.clear();
		BattleUnitsChanged pack;
		pack.battleID = BattleID(0);
		if(battle()->battleGetUnitByID(protector->unitId()))
			pack.changedStacks.emplace_back(protector->unitId(), UnitChanges::EOperation::REMOVE);
		gameHandler->sendAndApply(pack);
	}
}
