/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"

#include "EngagementForecastFixture.h"

#include "../../../lib/battle/BattleInfo.h"
#include "../../../lib/battle/NewHorizonsBulwark.h"
#include "../../../lib/modding/IdentifierStorage.h"
#include "../../../lib/modding/ModScope.h"

/// What a stack's attack-event abilities do inside an attack: Death Stare, Fire Shield and
/// Life Drain, as the forecast walks them against the server.
class EngagementEventsTest : public engagementTest::EngagementForecastFixture
{
protected:
	int64_t attackerLoss = 0; ///< attacks in which the attacker lost health without an answer
	int64_t attackerGain = 0; ///< attacks after which the attacker had more health than before
	int deathStares = 0;

	void tally()
	{
		afterAttack = [this](const CStack *, const CStack *)
		{
			deathStares += static_cast<int>(server.castsOf(SpellID(SpellID::DEATH_STARE)).size());
		};
	}

	static std::shared_ptr<Bonus> fireShieldSpell(int value)
	{
		const auto script = ScriptID(*LIBRARY->identifiers()->getIdentifier(ModScope::scopeGame(), "script", "fireShield", false));
		auto bonus = std::make_shared<Bonus>(BonusDuration::N_TURNS, BonusType::COMBAT_EVENT_TRIGGER, BonusSource::SPELL_EFFECT,
			value, BonusSourceID(SpellID(SpellID::FIRE_SHIELD)), BonusSubtypeID(script));
		bonus->turnsRemain = 3;
		bonus->stacking = "fireShield";
		return bonus;
	}

	/// `attacker` strikes `defender`, compared with the server; counts the attacks after which
	/// the attacker had lost or gained health.
	void verifyAnswerless(const char * attackerName, const char * defenderName, int attackers, int defenders, const Prepare & prepare,
		int seeds = 10)
	{
		for(int seedValue = 1; seedValue <= seeds; ++seedValue)
		{
			SCOPED_TRACE(testing::Message() << attackerName << " vs " << defenderName << " seed " << seedValue);
			auto * attacker = addStack(BattleSide::ATTACKER, creatureByName(attackerName), BattleHex(5, 5), attackers);
			auto * defender = addStack(BattleSide::DEFENDER, creatureByName(defenderName), BattleHex(6, 5), defenders);
			ASSERT_TRUE(attacker && defender);
			calm(attacker, defender);
			if(prepare)
				prepare(attacker, defender);
			const auto before = attacker->getAvailableHealth();
			afterAttack = [&](const CStack * struck, const CStack *)
			{
				attackerLoss += struck->getAvailableHealth() < before ? 1 : 0;
				attackerGain += struck->getAvailableHealth() > before ? 1 : 0;
			};
			ASSERT_NO_FATAL_FAILURE(verify(battle::engagement::meleeEngagement(*battle(), *attacker, *defender,
				{attacker->getPosition()}), attacker, defender, seedValue, [&] { return attack(attacker, defender->getPosition()); }));
			afterAttack = {};
		}
	}
};

TEST_F(EngagementEventsTest, DeathStareFollowsTheGorgonsBlowAndItsAnswer)
{
	startGame();
	startBattle();
	beginCombat();
	tally();
	verifyPair("core:mightyGorgon", "core:swordsman", {{10, 20}, {20, 10}, {30, 30}}, {}, 10);
	// The Gorgons' answer stares as well.
	verifyPair("core:swordsman", "core:mightyGorgon", {{20, 10}}, {}, 10);
	EXPECT_GT(deathStares, 0) << "Death Stare struck in some seed";
	afterAttack = {};
	auto * gorgons = addStack(BattleSide::ATTACKER, creatureByName("core:mightyGorgon"), BattleHex(5, 5), 30);
	auto * swordsmen = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(7, 5), 30);
	calm(gorgons, swordsmen);
	const auto description = battle::engagement::meleeEngagement(*battle(), *gorgons, *swordsmen, {BattleHex(6, 5)});
	ASSERT_TRUE(description.supported()) << description.unsupported;
	const auto low = battle::engagement::walk(*battle(), description, *gorgons, *swordsmen, battle::engagement::Roll::LOW);
	const auto high = battle::engagement::walk(*battle(), description, *gorgons, *swordsmen, battle::engagement::Roll::HIGH);
	EXPECT_GT(high.killed, low.killed) << "the stare's kills widen the range";
	remove(gorgons, swordsmen);
}

TEST_F(EngagementEventsTest, AnEfreetSultansShieldBurnsTheMeleeAttacker)
{
	startGame();
	startBattle();
	beginCombat();
	// Without an answer, all the attacker loses is the shield's fire.
	const auto spent = [this](CStack *, CStack * defender)
	{
		spend(defender, [](battle::CUnitState & state) { state.counterAttacks.use(state.counterAttacks.available()); });
	};
	verifyAnswerless("core:swordsman", "core:efreetSultan", 20, 10, spent);
	EXPECT_GT(attackerLoss, 0);
	attackerLoss = 0;
	// Water creatures take double from it; a Fire-immune attacker takes none.
	verifyAnswerless("core:waterElemental", "core:efreetSultan", 20, 10, spent, 4);
	verifyAnswerless("core:efreet", "core:efreetSultan", 20, 10, spent, 4);
	verifyPair("core:crusader", "core:efreetSultan", {{10, 10}, {20, 5}}, {}, 10);
	// A shot is not burnt.
	for(int seedValue = 1; seedValue <= 4; ++seedValue)
	{
		auto * archers = addStack(BattleSide::ATTACKER, creatureByName("core:archer"), BattleHex(5, 5), 20);
		auto * sultans = addStack(BattleSide::DEFENDER, creatureByName("core:efreetSultan"), BattleHex(12, 5), 10);
		calm(archers, sultans);
		ASSERT_NO_FATAL_FAILURE(verify(battle::engagement::rangedEngagement(*battle(), *archers, *sultans), archers, sultans,
			seedValue, [&] { return shoot(archers, sultans); }));
	}
}

TEST_F(EngagementEventsTest, TheFireShieldSpellBurnsTheMeleeAttacker)
{
	startGame();
	startBattle();
	beginCombat();
	const auto shielded = [this](CStack *, CStack * defender)
	{
		defender->addNewBonus(fireShieldSpell(20));
		spend(defender, [](battle::CUnitState & state) { state.counterAttacks.use(state.counterAttacks.available()); });
	};
	verifyAnswerless("core:swordsman", "core:pikeman", 20, 30, shielded);
	EXPECT_GT(attackerLoss, 0);
	// With the answer: both the shield's fire and the retaliation come back.
	verifyPair("core:crusader", "core:pikeman", {{10, 30}, {20, 20}},
		[](CStack *, CStack * defender) { defender->addNewBonus(fireShieldSpell(20)); }, 10);
}

TEST_F(EngagementEventsTest, LifeDrainHealsTheVampiresByWhatTheyDealt)
{
	startGame();
	startBattle();
	beginCombat();
	const auto hurt = [this](CStack * attacker, CStack *)
	{
		spend(attacker, [](battle::CUnitState & state)
		{
			int64_t wound = state.getMaxHealth() * 4 + 3;
			state.damage(wound);
		});
	};
	verifyAnswerless("core:vampireLord", "core:swordsman", 20, 20, hurt);
	EXPECT_GT(attackerGain, 0) << "the drain raised fallen vampires";
	verifyPair("core:vampireLord", "core:swordsman", {{10, 30}, {30, 10}}, {}, 10);
	// The drain heals the defender's answer too, after the vampires' blow is struck back.
	verifyPair("core:swordsman", "core:vampireLord", {{20, 10}}, hurt, 10);
}

TEST_F(EngagementEventsTest, ReflectionAndTheAnswerAreBothSpanned)
{
	startGame();
	const int bulwark = SecondarySkill::decode("new-horizons:bulwarkOfTheMire");
	ASSERT_GE(bulwark, 0);
	defenderSideHero->setSecSkillLevel(SecondarySkill(bulwark), MasteryLevel::ADVANCED, ChangeValueMode::ABSOLUTE);
	startBattle();
	beginCombat();
	const auto defending = [this](CStack *, CStack * defender)
	{
		spend(defender, [](battle::CUnitState & state) { state.defending = true; });
	};
	auto * attacker = addStack(BattleSide::ATTACKER, creatureByName("core:swordsman"), BattleHex(5, 5), 20);
	auto * defender = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(6, 5), 20);
	calm(attacker, defender);
	defending(attacker, defender);
	const auto description = battle::engagement::meleeEngagement(*battle(), *attacker, *defender, {attacker->getPosition()});
	ASSERT_TRUE(description.supported()) << description.unsupported;
	EXPECT_TRUE(description.coupled) << "reflection comes back to the side that struck";
	remove(attacker, defender);
	verifyPair("core:swordsman", "core:swordsman", {{10, 30}, {20, 20}, {30, 10}}, defending, 12);
	verifyPair("core:crusader", "core:swordsman", {{10, 20}, {20, 10}}, defending, 12);
}

TEST_F(EngagementEventsTest, AnUnfollowedAttackEventIsRefusedByName)
{
	startGame();
	startBattle();
	beginCombat();
	auto * attacker = addStack(BattleSide::ATTACKER, creatureByName("core:swordsman"), BattleHex(5, 5), 20);
	auto * defender = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(6, 5), 20);
	calm(attacker, defender);
	// An attack-event script the walk does not follow, on the attacker.
	const auto script = ScriptID(*LIBRARY->identifiers()->getIdentifier(ModScope::scopeGame(), "script", "destruction", false));
	attacker->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::COMBAT_EVENT_TRIGGER, BonusSource::OTHER,
		20, BonusSourceID(), BonusSubtypeID(script)));
	const auto description = battle::engagement::meleeEngagement(*battle(), *attacker, *defender, {attacker->getPosition()});
	EXPECT_EQ(description.unsupported.rfind("attack-event reaction: ", 0), 0u) << description.unsupported;
	EXPECT_NE(description.unsupported.find("destruction"), std::string::npos) << description.unsupported;
	remove(attacker, defender);
}

TEST_F(EngagementEventsTest, VampirismHealsTheWoundedAttackerWithoutRaising)
{
	startGame();
	startBattle();
	beginCombat();
	const auto script = ScriptID(*LIBRARY->identifiers()->getIdentifier(ModScope::scopeGame(), "script", "vampirism", false));
	// The spell's trigger at 40%, on a stack that lost creatures and part of its top one.
	const auto drinking = [this, script](CStack * attacker, CStack *)
	{
		attacker->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::COMBAT_EVENT_TRIGGER,
			BonusSource::SPELL_EFFECT, 4000, BonusSourceID(), BonusSubtypeID(script)));
		spend(attacker, [](battle::CUnitState & state)
		{
			int64_t wound = state.getMaxHealth() * 3 + state.getMaxHealth() / 2;
			state.damage(wound);
		});
	};
	verifyAnswerless("core:swordsman", "core:pikeman", 20, 30, [&](CStack * attacker, CStack * defender)
	{
		drinking(attacker, defender);
		spend(defender, [](battle::CUnitState & state) { state.counterAttacks.use(state.counterAttacks.available()); });
	});
	EXPECT_GT(attackerGain, 0) << "Vampirism healed the attacker";
	verifyPair("core:crusader", "core:swordsman", {{10, 30}, {20, 20}}, drinking, 10);
	auto * attacker = addStack(BattleSide::ATTACKER, creatureByName("core:swordsman"), BattleHex(5, 5), 20);
	auto * defender = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(6, 5), 20);
	calm(attacker, defender);
	drinking(attacker, defender);
	const auto description = battle::engagement::meleeEngagement(*battle(), *attacker, *defender, {attacker->getPosition()});
	EXPECT_TRUE(description.supported()) << description.unsupported;
	EXPECT_TRUE(description.coupled) << "the heal sums the attacker's blow with the answer";
	remove(attacker, defender);
}
