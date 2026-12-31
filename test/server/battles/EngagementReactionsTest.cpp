/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"

#include "EngagementForecastFixture.h"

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
	void mapLoaded(CMap * loaded) override
	{
		EngagementForecastFixture::mapLoaded(loaded);
		const JsonNode file(JsonPath::builtin("config/newHorizonsCombat"));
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

	/// The defender's side Order for `target`, given this round.
	void order(HeroCommand command, const CStack * target)
	{
		HeroOrderState state;
		state.command = command;
		state.issuedRound = battle()->getRound();
		state.primaryTargetUnitId = target->unitId();
		battle()->setHeroOrderState(BattleSide::DEFENDER, state);
	}

	/// Attacks met first by Stand Ready or by a Pre-emptive Strike that petrifies the attacker half the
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
			SCOPED_TRACE(testing::Message() << "Stand Ready, seed " << seedValue);
			ASSERT_NO_FATAL_FAILURE(checkMove("core:swordsman", 20, 20, seedValue, [&](CStack * attacker, CStack * defender)
			{
				order(HeroCommand::STAND_READY, defender);
				petrifying(attacker, defender);
			}));
		}
		EXPECT_GT(std::exchange(judged, 0), 0) << "Stand Ready";
		battle()->setHeroOrderStates(BattleSide::DEFENDER, {});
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

TEST_F(EngagementReactionsTest, StandReadyStrikesTheAttackerFirst)
{
	startGame();
	startBattle();
	beginCombat();
	for(int seedValue = 1; seedValue <= 8; ++seedValue)
	{
		SCOPED_TRACE(testing::Message() << "seed " << seedValue);
		auto * attacker = addStack(BattleSide::ATTACKER, creatureByName("core:swordsman"), BattleHex(3, 5), 20);
		auto * defender = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(10, 5), 20);
		ASSERT_TRUE(attacker && defender);
		calm(attacker, defender);
		order(HeroCommand::STAND_READY, defender);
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
