/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"

#include "EngagementForecastFixture.h"
#include "EngagementStateGuard.h"
#include "HistoricalPassiveDivineRules.h"
#include "../../hero/PinnedStartingPerks.h"
#include "../../../lib/battle/ArcaneInspiration.h"
#include "../../../lib/battle/ConsecratedArmsOrder.h"
#include "../../../lib/battle/HeroCommand.h"
#include "../../../lib/battle/PassiveDivineMandate.h"
#include "../../../lib/battle/TentRiderState.h"
#include "../../../lib/networkPacks/SetStackEffect.h"

/// The guard of engagementGuard on attacks armed with a mechanic that acts between two blows of
/// one attack. Each asserts that the mechanic acted on the server, so that no case passes by
/// never meeting it.
class EngagementArmedGuardTest : public engagementTest::EngagementForecastFixture
{
protected:
	engagementGuard::Tally tally;
	/// Install the captured Divine Mandate rules that still offer Divine Fury.
	bool historicalDivine = false;

	void mapLoaded(CMap * map) override
	{
		EngagementForecastFixture::mapLoaded(map);
		if(!historicalDivine)
			return;
		JsonNode perks(JsonPath::builtin("config/newHorizonsPerks"));
		perks.Struct().erase("fourOfferProgressionVersion");
		perks["unifiedSkillProgressionVersion"].Integer() = 1;
		captureHistoricalPassiveDivineRules(perks);
		map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS, heroesForPinnedPerks(perks));
		map->overrideGameSetting(EGameSettings::HEROES_NEW_HORIZONS_PERKS, perks);
	}

	void SetUp() override
	{
		EngagementForecastFixture::SetUp();
		if(IsSkipped())
			return;
		startGame();
	}

	void begin()
	{
		startBattle();
		beginCombat();
	}

	std::pair<CStack *, CStack *> place(const char * striker, int attackers, const char * target, int defenders,
		BattleHex from = BattleHex(5, 5))
	{
		auto * attacker = addStack(BattleSide::ATTACKER, creatureByName(striker), from, attackers);
		auto * defender = addStack(BattleSide::DEFENDER, creatureByName(target), BattleHex(6, 5), defenders);
		if(attacker && defender)
			calm(attacker, defender);
		return {attacker, defender};
	}

	/// Guards `act`; an attack the guard leaves out is still made, so the server meets the mechanic.
	template<typename Act>
	void guarded(const battle::engagement::Engagement & description, CStack * attacker, CStack * defender, Act && act)
	{
		tally.label = "armed";
		const auto compared = tally.guarded;
		engagementGuard::guard(*this, description, attacker, defender, act, tally);
		if(tally.guarded == compared)
			ASSERT_TRUE(act());
	}

	/// `attacker` strikes `defender` where it stands, guarded.
	void strike(CStack * attacker, CStack * defender)
	{
		guarded(battle::engagement::meleeEngagement(*battle(), *attacker, *defender, {attacker->getPosition()}),
			attacker, defender, [&] { return attack(attacker, defender->getPosition()); });
	}

	/// The cause the guard left the attack out for, or "" when it compared it.
	std::string leftOut() const
	{
		for(const auto & [cause, labels] : tally.left)
			if(labels.contains("armed"))
				return cause;
		return {};
	}

	static int64_t mostDamage(const CBattleInfoCallback & battle, const CStack * attacker, const CStack * defender)
	{
		return battle.calculateDmgRange(BattleAttackInfo(attacker, defender, 0, false)).damage.max;
	}
};

TEST_F(EngagementArmedGuardTest, TentTonicHealsTheAttackerBeforeTheAnswer)
{
	begin();
	auto [attacker, defender] = place("core:crusader", 30, "core:swordsman", 40);
	ASSERT_TRUE(attacker && defender);
	spend(attacker, [](battle::CUnitState & state)
	{
		int64_t wound = state.getMaxHealth() * 2 + 5;
		state.damage(wound);
		state.tentRiders = {5000, 500, true};
	});
	ASSERT_TRUE(attacker->tentRiders.tonicArmed);
	strike(attacker, defender);
	EXPECT_TRUE(attacker->tentRiders.empty()) << "the server spent the tonic";
	EXPECT_EQ(leftOut(), "");
}

TEST_F(EngagementArmedGuardTest, ArcaneReprisalStrikesTheAttackerBeforeTheAnswer)
{
	begin();
	auto [attacker, defender] = place("core:crusader", 30, "core:swordsman", 40);
	ASSERT_TRUE(attacker && defender);
	SetStackEffect inspired;
	inspired.battleID = BattleID(0);
	inspired.toAdd.emplace_back(defender->unitId(), std::vector<Bonus>{arcaneInspiration::activeMarker(
		{10, arcaneInspiration::REPRISAL, false}, battle()->battleGetOwner(defender), battle()->getRound())});
	gameHandler->sendAndApply(inspired);
	const auto before = server.injuries.size();
	strike(attacker, defender);
	const bool reprisal = std::any_of(server.injuries.begin() + before, server.injuries.end(), [&](const StacksInjured & injury)
	{
		return std::ranges::any_of(injury.stacks, [&](const BattleStackAttacked & hit)
		{
			return hit.stackAttacked == attacker->unitId() && hit.attackerID == defender->unitId() && hit.isSecondary();
		});
	});
	EXPECT_TRUE(reprisal) << "the server dealt Arcane Reprisal's damage";
	// The walk follows it; the second blow's Reprisal reads the Crusaders the answer left, so
	// the forecast is not shown.
	EXPECT_EQ(leftOut(), std::string("not shown: ") + battle::engagement::SENT_BACK_LATER);
}

TEST_F(EngagementArmedGuardTest, VicariousRedemptionShieldsTheStruckUnitAndACommunionAlly)
{
	// A shield holds a fifth of what the stack had at the start of battle: only the hero's own
	// army has that, so the two Swordsmen stacks are the defending hero's.
	defenderSideHero->setSecSkillLevel(SecondarySkill(SecondarySkill::decode(consecratedArms::SKILL)),
		MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	ASSERT_TRUE(defenderSideHero->setCreature(SlotID(0), creatureByName("core:swordsman"), 40));
	ASSERT_TRUE(defenderSideHero->setCreature(SlotID(1), creatureByName("core:swordsman"), 20));
	begin();
	CStack * defender = nullptr;
	CStack * ally = nullptr;
	for(const auto & stack : battle()->stacks)
		if(stack->unitSide() == BattleSide::DEFENDER && stack->unitSlot() == SlotID(0))
			defender = stack.get();
		else if(stack->unitSide() == BattleSide::DEFENDER && stack->unitSlot() == SlotID(1))
			ally = stack.get();
	ASSERT_TRUE(defender && ally);
	defender->setPosition(BattleHex(6, 5));
	ally->setPosition(BattleHex(9, 9));
	auto * attacker = addStack(BattleSide::ATTACKER, creatureByName("core:crusader"), BattleHex(5, 5), 30);
	ASSERT_TRUE(attacker);
	calm(attacker, defender);
	using consecratedArms::Perk;
	const consecratedArms::Policy communion{2, static_cast<uint16_t>(Perk::COMMUNION_OF_SAINTS), 50, 100};
	for(const auto * unit : {defender, ally})
	{
		auto prayer = consecratedArms::orderEffects(*battle(), BattleSide::DEFENDER, {unit->unitId()},
			{consecratedArms::Prayer::VICARIOUS_REDEMPTION}, communion, 150);
		gameHandler->sendAndApply(prayer);
	}
	ASSERT_TRUE(consecratedArms::activePrayer(*defender, consecratedArms::Prayer::VICARIOUS_REDEMPTION));
	ASSERT_TRUE(consecratedArms::activePrayer(*ally, consecratedArms::Prayer::VICARIOUS_REDEMPTION));
	ASSERT_GT(ally->redemptionShield.capacity, 0);
	ASSERT_EQ(defender->getRedemptionShieldHitPoints(), 0);
	ASSERT_EQ(ally->getRedemptionShieldHitPoints(), 0);
	strike(attacker, defender);
	EXPECT_GT(ally->getRedemptionShieldHitPoints(), 0) << "the server shielded the Communion ally";
	EXPECT_LT(defender->getCount(), 40);
	EXPECT_EQ(leftOut(), "");
}

/// Divine Fury is offered only by the captured Divine Mandate rules of an earlier version.
class EngagementFuryGuardTest : public EngagementArmedGuardTest
{
protected:
	EngagementFuryGuardTest() { historicalDivine = true; }
};

TEST_F(EngagementFuryGuardTest, DivineFuryCastsHolyWrathAfterABlow)
{
	ASSERT_NO_FATAL_FAILURE(learn(attackerSideHero, newHorizonsPassiveDivineMandate::SKILL,
		{"new-horizons:divineMandate.sacredCommand", "new-horizons:divineMandate.righteousDiscipline",
			"new-horizons:divineMandate.divineFury"}));
	ASSERT_TRUE(newHorizonsPassiveDivineMandate::capturePolicy(attackerSideHero).has(
		newHorizonsPassiveDivineMandate::Perk::DIVINE_FURY));
	begin();
	const auto holyWrath = SpellID(SpellID::decode("new-horizons:holyWrath"));
	// Fury is a chance: strike until the server has cast it once.
	for(int attempt = 0; attempt < 60 && server.castsOf(holyWrath).empty(); ++attempt)
	{
		auto [attacker, defender] = place("core:crusader", 30, "core:swordsman", 40);
		ASSERT_TRUE(attacker && defender);
		HeroOrderState order;
		order.command = HeroCommand::RIPOSTE;
		order.issuedRound = battle()->getRound();
		order.passiveDivineMandate = newHorizonsPassiveDivineMandate::Policy{3,
			static_cast<uint16_t>(newHorizonsPassiveDivineMandate::Perk::DIVINE_FURY)};
		battle()->setHeroOrderState(BattleSide::ATTACKER, order);
		ASSERT_TRUE(newHorizonsPassiveDivineMandate::activeOrderRiders(*battle(), attacker).fury);
		strike(attacker, defender);
		remove(attacker, defender);
	}
	EXPECT_FALSE(server.castsOf(holyWrath).empty()) << "the server cast Holy Wrath";
	EXPECT_EQ(leftOut(), "Divine Fury");
}

TEST_F(EngagementArmedGuardTest, ChargeSpentByTheFirstBlowEndsItsRidersForTheSecond)
{
	begin();
	auto [attacker, defender] = place("core:crusader", 30, "core:swordsman", 40, BattleHex(2, 5));
	ASSERT_TRUE(attacker && defender);
	HeroOrderState order;
	order.command = HeroCommand::CHARGE;
	order.issuedRound = battle()->getRound();
	order.passiveDivineMandate = newHorizonsPassiveDivineMandate::Policy{1,
		static_cast<uint16_t>(newHorizonsPassiveDivineMandate::Perk::KNIGHTLY_VALOR)};
	battle()->setHeroOrderState(BattleSide::ATTACKER, order);
	ASSERT_EQ(newHorizonsPassiveDivineMandate::activeOrderRiders(*battle(), attacker).meleeDamagePercent, 10);
	const BattleHex from(5, 5);
	const auto distance = static_cast<int>(battle()->battleGetDistances(attacker, attacker->getPosition())[from.toInt()]);
	ASSERT_GE(distance, 3);
	guarded(battle::engagement::meleeEngagement(*battle(), *attacker, *defender, {from, distance, 0}),
		attacker, defender, [&]
		{
			battle()->activeStack = attacker->unitId();
			return gameHandler->battles->makePlayerBattleAction(BattleID(0), battle()->sideToPlayer(attacker->unitSide()),
				BattleAction::makeMeleeAttack(attacker, defender->getPosition(), from));
		});
	EXPECT_EQ(std::ranges::count_if(server.attacks, [&](const BattleAttack & blow) { return blow.stackAttacking == attacker->unitId(); }), 2)
		<< "the attacker struck twice";
	const auto spent = battle()->getHeroOrderState(BattleSide::ATTACKER, HeroCommand::CHARGE);
	ASSERT_TRUE(spent);
	EXPECT_TRUE(spent->containsConsumed(attacker->unitId())) << "the server spent the Charge";
	EXPECT_EQ(newHorizonsPassiveDivineMandate::activeOrderRiders(*battle(), attacker).meleeDamagePercent, 0);
	EXPECT_EQ(leftOut(), "") << "the walk spends Charge on its own Order copy and matches the server";
}

TEST_F(EngagementArmedGuardTest, RebirthRaisesADefenderTheFirstBlowWiped)
{
	begin();
	auto [attacker, phoenix] = place("core:crusader", 10, "core:phoenix", 1);
	ASSERT_TRUE(attacker && phoenix);
	// One Phoenix with a few Health left: the first blow of the two wipes the stack.
	spend(phoenix, [](battle::CUnitState & state)
	{
		int64_t wound = state.getAvailableHealth() - 5;
		state.damage(wound);
	});
	ASSERT_GT(mostDamage(*battle(), attacker, phoenix), phoenix->getAvailableHealth());
	const auto attacks = server.attacks.size();
	strike(attacker, phoenix);
	EXPECT_TRUE(phoenix->alive()) << "the server raised the Phoenix";
	EXPECT_EQ(server.attacks.size() - attacks, 2u) << "the second blow struck the risen stack";
	EXPECT_EQ(leftOut(), battle::engagement::RISES_AGAIN);
}
