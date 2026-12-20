/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"

#include "EngagementForecastFixture.h"
#include "HistoricalOrderFixture.h"
#include "../../../lib/battle/HeroCommand.h"
#include "../../../lib/callback/GameRandomizer.h"
#include "../../../server/CGameHandler.h"

/// Where the first blow's damage sent back kills one more of its striker, the blows after it
/// change. The server, left to its own rolls, against the range the forecast shows.
class EngagementThresholdServerTest : public engagementTest::EngagementForecastFixture
{
protected:
	using Roll = battle::engagement::Roll;

	struct Struck
	{
		int64_t first = 0;
		int64_t dealt = 0;
		int64_t killed = 0;
		int64_t taken = 0;
		int64_t lost = 0;
	};

	struct Setup
	{
		int crusaders = 0;
		int sultans = 0;
		int wound = 0; ///< taken from the top Crusader beforehand
		bool unanswered = false;
	};

	/// The battle uses the original eight Orders, which still have Protect.
	bool historicalOrders = false;

	void mapLoaded(CMap * loaded) override
	{
		EngagementForecastFixture::mapLoaded(loaded);
		if(historicalOrders)
			historicalOrderTest::install(*loaded, JsonNode(JsonPath::builtin("config/newHorizonsCombatV3"))["combat"]["heroCommands"]);
	}

	void begin()
	{
		startGame();
		startBattle();
		beginCombat();
	}

	std::pair<CStack *, CStack *> place(const Setup & setup)
	{
		auto * attacker = addStack(BattleSide::ATTACKER, creatureByName("core:crusader"), BattleHex(5, 5), setup.crusaders);
		auto * defender = addStack(BattleSide::DEFENDER, creatureByName("core:efreetSultan"), BattleHex(6, 5), setup.sultans);
		if(!attacker || !defender)
			return {attacker, defender};
		calm(attacker, defender);
		if(setup.unanswered)
			blockRetaliation(attacker);
		if(setup.wound > 0)
			spend(attacker, [&setup](battle::CUnitState & state)
			{
				int64_t taken = setup.wound;
				state.damage(taken);
			});
		return {attacker, defender};
	}

	/// The server's attack as the rolls of `seed` make it.
	Struck serve(const Setup & setup, int seed)
	{
		gameHandler->randomizer->setSeed(seed);
		auto [attacker, defender] = place(setup);
		EXPECT_TRUE(attacker && defender);
		if(!attacker || !defender)
			return {};
		const auto attackerHealth = attacker->getAvailableHealth();
		const auto attackerCount = attacker->getCount();
		const auto defenderHealth = defender->getAvailableHealth();
		const auto defenderCount = defender->getCount();
		server.attacks.clear();
		EXPECT_TRUE(attack(attacker, defender->getPosition()));
		Struck result;
		for(const auto & made : server.attacks)
			if(made.stackAttacking == attacker->unitId() && !made.bsa.empty())
			{
				result.first = made.bsa.front().damageAmount;
				break;
			}
		result.dealt = defenderHealth - defender->getAvailableHealth();
		result.killed = defenderCount - defender->getCount();
		result.taken = attackerHealth - attacker->getAvailableHealth();
		result.lost = attackerCount - attacker->getCount();
		remove(attacker, defender);
		return result;
	}

	static bool within(const Struck & made, const battle::engagement::Forecast & shown)
	{
		const auto holds = [](int64_t value, const DamageRange & range) { return value >= range.min && value <= range.max; };
		return holds(made.dealt, shown.dealt.damage) && holds(made.killed, shown.dealt.kills)
			&& holds(made.taken, shown.taken.damage) && holds(made.lost, shown.taken.kills);
	}

	/// The forecast, and the range only its walks at the ends of every roll would give.
	std::pair<battle::engagement::Forecast, battle::engagement::Forecast> forecast(const Setup & setup, DamageRange & first)
	{
		namespace engagement = battle::engagement;
		auto [attacker, defender] = place(setup);
		EXPECT_TRUE(attacker && defender);
		if(!attacker || !defender)
			return {};
		const auto description = engagement::meleeEngagement(*battle(), *attacker, *defender, {attacker->getPosition()});
		EXPECT_TRUE(description.supported()) << description.unsupported;
		const auto shown = engagement::forecast(*battle(), description, *attacker, *defender);
		engagement::Forecast ends;
		ends.dealt.damage = ends.dealt.kills = ends.taken.damage = ends.taken.kills = {INT64_MAX, INT64_MIN};
		const auto widen = [](DamageRange & range, int64_t value)
		{
			range = {std::min(range.min, value), std::max(range.max, value)};
		};
		for(const auto roll : {Roll::LOW, Roll::HIGH, Roll::BOTH_LOW, Roll::BOTH_HIGH})
		{
			const auto walked = engagement::walk(*battle(), description, *attacker, *defender, roll, true, 0u);
			widen(ends.dealt.damage, walked.dealt);
			widen(ends.dealt.kills, walked.killed);
			widen(ends.taken.damage, walked.taken);
			widen(ends.taken.kills, walked.lost);
			first = walked.blows.front().range.damage;
		}
		remove(attacker, defender);
		return {shown, ends};
	}
};

TEST_F(EngagementThresholdServerTest, CrusadersAnsweredBySultansAreNotShown)
{
	begin();
	// The Sultans' answer kills one Crusader more where the first blow's Fire Shield took one
	// point more from the top one, so the second blow is weaker after a stronger first: the
	// server leaves the range of the walks at the ends, and the forecast is not shown.
	const Setup setup{4, 1, 2, false};
	DamageRange first;
	const auto [shown, ends] = forecast(setup, first);
	EXPECT_EQ(shown.unspanned, battle::engagement::SENT_BACK_LATER);
	int outside = 0;
	for(int seed = 1; seed <= 60; ++seed)
		outside += within(serve(setup, seed), ends) ? 0 : 1;
	EXPECT_GT(outside, 0) << "the server stays within the walks at the ends";
}

TEST_F(EngagementThresholdServerTest, FireShieldKillingAStrikerTurnsTheSecondBlow)
{
	begin();
	// 3 Crusaders, unanswered, the top one with 4 health left, on 12 Sultans: the first blow
	// strikes 16-22; from 19 on, the 20% it sends back kills the top Crusader, and the second
	// blow is struck by 2 instead of 3. Both blows near their tops (18, then 22 with 3 alive)
	// deal more than the first at its top with the second also at its top (22, then 14).
	const Setup setup{3, 12, 31, true};
	{
		auto [attacker, defender] = place(setup);
		ASSERT_TRUE(attacker && defender);
		const auto description = battle::engagement::meleeEngagement(*battle(), *attacker, *defender, {attacker->getPosition()});
		const auto lost = [&](int64_t struck)
		{
			return battle::engagement::walk(*battle(), description, *attacker, *defender, Roll::LOW, true, 0u, nullptr, struck, true).lost;
		};
		EXPECT_EQ(lost(18), 0);
		EXPECT_EQ(lost(19), 1);
		remove(attacker, defender);
	}
	DamageRange first;
	const auto [shown, ends] = forecast(setup, first);
	ASSERT_TRUE(shown.spanned) << shown.unspanned;
	EXPECT_GT(shown.dealt.damage.max, ends.dealt.damage.max) << "the first blow's attacker-kill threshold is walked";
	std::set<int64_t> met;
	bool beyond = false;
	for(int seed = 1; seed <= 300 && (met.size() < static_cast<size_t>(first.max - first.min + 1) || !beyond); ++seed)
	{
		const auto made = serve(setup, seed);
		SCOPED_TRACE(testing::Message() << "seed " << seed << " first blow " << made.first);
		met.insert(made.first);
		beyond = beyond || !within(made, ends);
		EXPECT_TRUE(within(made, shown)) << "dealt " << made.dealt << "/" << made.killed << " in " << shown.dealt.damage.min << "-"
			<< shown.dealt.damage.max << "/" << shown.dealt.kills.min << "-" << shown.dealt.kills.max << ", taken " << made.taken
			<< "/" << made.lost << " in " << shown.taken.damage.min << "-" << shown.taken.damage.max << "/"
			<< shown.taken.kills.min << "-" << shown.taken.kills.max;
	}
	EXPECT_TRUE(met.contains(18) && met.contains(19)) << "the first blow on both sides of its attacker-kill threshold";
	EXPECT_TRUE(beyond) << "the server went beyond the walks at the ends";
}

TEST_F(EngagementThresholdServerTest, AProtectorSendingDamageBackGetsThresholds)
{
	namespace engagement = battle::engagement;
	historicalOrders = true;
	begin();
	// 32 Swordsmen strike 10 Swordsmen whom 3 Efreet Sultans beside both Protect: the Sultans
	// take the blow, send back a share of it and answer with those it leaves.
	auto * attacker = addStack(BattleSide::ATTACKER, creatureByName("core:swordsman"), BattleHex(5, 5), 32);
	auto * defender = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(6, 5), 10);
	ASSERT_TRUE(attacker && defender);
	CStack * protector = nullptr;
	for(const auto hex : attacker->getSurroundingHexes())
		if(!protector && hex.isAvailable() && !battle()->battleGetUnitByPos(hex) && defender->getSurroundingHexes().contains(hex))
			protector = addStack(BattleSide::DEFENDER, creatureByName("core:efreetSultan"), hex, 3);
	ASSERT_TRUE(protector);
	calm(attacker, defender);
	calm(protector, defender);
	HeroOrderState state;
	state.command = HeroCommand::PROTECT;
	state.issuedRound = battle()->getRound();
	state.primaryTargetUnitId = protector->unitId();
	state.secondaryTargetUnitId = defender->unitId();
	battle()->setHeroOrderState(BattleSide::DEFENDER, state);
	const auto description = engagement::meleeEngagement(*battle(), *attacker, *defender, {attacker->getPosition()});
	ASSERT_TRUE(description.supported()) << description.unsupported;
	ASSERT_TRUE(description.coupled);
	const auto shown = engagement::forecast(*battle(), description, *attacker, *defender);
	ASSERT_TRUE(shown.spanned) << shown.unspanned;
	const auto low = engagement::walk(*battle(), description, *attacker, *defender, Roll::LOW, true, 0u);
	ASSERT_FALSE(low.blows.empty());
	ASSERT_EQ(low.blows.front().blow.victim, protector->unitId());
	const auto range = low.blows.front().range.damage;
	// Every value the first blow can strike, at every end of the other blows.
	DamageRange taken{INT64_MAX, 0};
	int64_t endsTaken = 0;
	for(auto struck = range.min; struck <= range.max; ++struck)
		for(const auto roll : {Roll::LOW, Roll::HIGH, Roll::BOTH_LOW, Roll::BOTH_HIGH})
		{
			const auto walked = engagement::walk(*battle(), description, *attacker, *defender, roll, true, 0u, nullptr, struck);
			taken = {std::min(taken.min, walked.taken), std::max(taken.max, walked.taken)};
			if(struck == range.min || struck == range.max)
				endsTaken = std::max(endsTaken, walked.taken);
		}
	EXPECT_EQ(shown.taken.damage.min, taken.min);
	EXPECT_EQ(shown.taken.damage.max, taken.max);
	EXPECT_GT(taken.max, endsTaken) << "the ends of the first blow's range miss the largest answer";
	BattleUnitsChanged pack;
	pack.battleID = BattleID(0);
	pack.changedStacks.emplace_back(protector->unitId(), UnitChanges::EOperation::REMOVE);
	gameHandler->sendAndApply(pack);
	remove(attacker, defender);
}
