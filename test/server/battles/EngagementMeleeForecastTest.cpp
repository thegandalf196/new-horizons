/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"

#include "BattleTestFixture.h"

#include "../../../lib/GameConstants.h"
#include "../../../lib/battle/CPlayerBattleCallback.h"
#include "../../../lib/battle/CUnitState.h"
#include "../../../lib/battle/engagement/Engagement.h"
#include "../../../lib/callback/GameRandomizer.h"
#include "../../../lib/modding/CModHandler.h"
#include "../../../lib/networkPacks/PacksForClientBattle.h"
#include "../../../server/CGameHandler.h"

namespace
{
enum class Striker { SINGLE, DOUBLE, NO_RETALIATION, LONG_REACH };
enum class Target { PLAIN, FIRST_STRIKE, UNLIMITED, RETALIATED, DOOMED };

/// One blow as the server records it and as the description names it.
struct StruckBlow
{
	uint32_t actor;
	uint32_t victim;
	bool counter;
	bool operator==(const StruckBlow &) const = default;
};

class EngagementMeleeForecastTest : public BattleTestFixture
{
protected:
	void SetUp() override
	{
		BattleTestFixture::SetUp();
		if(!vstd::contains(LIBRARY->modh->getActiveMods(), GameConstants::NEW_HORIZONS_MOD_SCOPE))
			GTEST_SKIP() << "Requires the New Horizons content module";
	}

	static void grant(CStack * stack, BonusType type, int value = 1, BonusSubtypeID subtype = BonusSubtypeID())
	{
		stack->addNewBonus(std::make_shared<Bonus>(BonusDuration::PERMANENT, type, BonusSource::OTHER, value,
			BonusSourceID(), subtype));
	}

	void spendRetaliation(const CStack * stack)
	{
		auto state = stack->acquireState();
		state->counterAttacks.use();
		BattleUnitsChanged changed;
		changed.battleID = BattleID(0);
		UnitChanges update(state->unitId(), UnitChanges::EOperation::UPDATE);
		update.data = state->save();
		changed.changedStacks.push_back(std::move(update));
		gameHandler->sendAndApply(changed);
	}

	std::pair<CStack *, CStack *> deploy(Striker striker, Target target, int attackers, int defenders)
	{
		auto * attacker = addStack(BattleSide::ATTACKER, creatureByName(striker == Striker::DOUBLE ? "core:crusader" : "core:swordsman"),
			striker == Striker::LONG_REACH ? BattleHex(4, 5) : BattleHex(5, 5), attackers);
		auto * defender = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(6, 5),
			target == Target::DOOMED ? 2 : defenders);
		for(auto * stack : {attacker, defender})
			for(const auto type : {BonusType::NO_LUCK, BonusType::NO_MORALE})
				grant(stack, type);
		if(striker == Striker::NO_RETALIATION)
			blockRetaliation(attacker);
		if(striker == Striker::LONG_REACH)
			grant(attacker, BonusType::LONG_REACH);
		if(target == Target::FIRST_STRIKE)
			grant(defender, BonusType::FIRST_STRIKE, 0, BonusCustomSubtype::damageTypeAll);
		if(target == Target::UNLIMITED)
			grant(defender, BonusType::UNLIMITED_RETALIATIONS);
		if(target == Target::RETALIATED)
			spendRetaliation(defender);
		return {attacker, defender};
	}

	void remove(const CStack * attacker, const CStack * defender)
	{
		BattleUnitsChanged pack;
		pack.battleID = BattleID(0);
		for(const auto * stack : {attacker, defender})
			pack.changedStacks.emplace_back(stack->unitId(), UnitChanges::EOperation::REMOVE);
		gameHandler->sendAndApply(pack);
	}

	static std::vector<StruckBlow> described(const battle::engagement::Outcome & outcome)
	{
		std::vector<StruckBlow> result;
		for(const auto & made : outcome.blows)
			result.push_back({made.blow.actor, made.blow.victim, made.blow.role != battle::engagement::BlowRole::PRIMARY});
		return result;
	}

	std::vector<StruckBlow> recorded(const CStack * attacker, const CStack * defender) const
	{
		std::vector<StruckBlow> result;
		for(const auto & made : server.attacks)
			for(const auto & hit : made.bsa)
				if(hit.stackAttacked == attacker->unitId() || hit.stackAttacked == defender->unitId())
					result.push_back({made.stackAttacking, hit.stackAttacked, made.counter()});
		return result;
	}

	static void expectWithin(int64_t value, const DamageRange & range, const char * what)
	{
		EXPECT_GE(value, range.min) << what;
		EXPECT_LE(value, range.max) << what;
	}

	/// Forecast, AI midpoint and the server's own resolution of one attack.
	void check(Striker striker, Target target, int attackers, int defenders, int seedValue)
	{
		namespace engagement = battle::engagement;
		auto [attacker, defender] = deploy(striker, target, attackers, defenders);
		ASSERT_TRUE(attacker && defender);
		const auto description = engagement::meleeEngagement(*battle(), *attacker, *defender, {attacker->getPosition()});
		ASSERT_TRUE(description.supported()) << description.unsupported;
		const auto shown = engagement::forecast(*battle(), description, *attacker, *defender);
		std::vector<std::vector<StruckBlow>> corners;
		for(const auto roll : {engagement::Roll::LOW, engagement::Roll::MID, engagement::Roll::HIGH})
			corners.push_back(described(engagement::walk(*battle(), description, *attacker, *defender, roll)));
		const auto middle = engagement::walk(*battle(), description, *attacker, *defender, engagement::Roll::MID);

		const auto defenderHealth = defender->getAvailableHealth();
		const auto defenderCount = defender->getCount();
		const auto attackerHealth = attacker->getAvailableHealth();
		const auto attackerCount = attacker->getCount();
		gameHandler->randomizer->setSeed(seedValue);
		server.attacks.clear();
		ASSERT_TRUE(attack(attacker, defender->getPosition()));

		expectWithin(defenderHealth - defender->getAvailableHealth(), shown.dealt.damage, "damage dealt");
		expectWithin(defenderCount - defender->getCount(), shown.dealt.kills, "kills");
		expectWithin(attackerHealth - attacker->getAvailableHealth(), shown.taken.damage, "damage taken");
		expectWithin(attackerCount - attacker->getCount(), shown.taken.kills, "losses");
		EXPECT_TRUE(std::ranges::find(corners, recorded(attacker, defender)) != corners.end())
			<< "the server made blows the description does not list";
		expectWithin(middle.dealt, shown.dealt.damage, "AI damage dealt");
		expectWithin(middle.taken, shown.taken.damage, "AI damage taken");
		remove(attacker, defender);
	}
};
}

TEST_F(EngagementMeleeForecastTest, ForecastContainsWhatTheServerDealsAcrossTheMatrix)
{
	startGame();
	startBattle();
	beginCombat();
	for(const auto striker : {Striker::SINGLE, Striker::DOUBLE, Striker::NO_RETALIATION, Striker::LONG_REACH})
		for(const auto target : {Target::PLAIN, Target::FIRST_STRIKE, Target::UNLIMITED, Target::RETALIATED, Target::DOOMED})
			for(const auto [attackers, defenders] : {std::pair{10, 30}, std::pair{20, 20}, std::pair{30, 10}})
				for(int seedValue = 1; seedValue <= 20; ++seedValue)
				{
					SCOPED_TRACE(testing::Message() << "striker " << static_cast<int>(striker) << " target "
						<< static_cast<int>(target) << " " << attackers << " vs " << defenders << " seed " << seedValue);
					ASSERT_NO_FATAL_FAILURE(check(striker, target, attackers, defenders, seedValue));
				}
}

TEST_F(EngagementMeleeForecastTest, DescriptionListsTheBlowsInTheServersOrder)
{
	namespace engagement = battle::engagement;
	startGame();
	startBattle();
	beginCombat();
	const auto roles = [&](Striker striker, Target target)
	{
		auto [attacker, defender] = deploy(striker, target, 20, 20);
		std::vector<engagement::BlowRole> result;
		for(const auto & blow : engagement::meleeEngagement(*battle(), *attacker, *defender, {attacker->getPosition()}).blows)
			result.push_back(blow.role);
		remove(attacker, defender);
		return result;
	};
	using enum engagement::BlowRole;
	EXPECT_EQ(roles(Striker::SINGLE, Target::PLAIN), (std::vector{PRIMARY, RETALIATION}));
	EXPECT_EQ(roles(Striker::DOUBLE, Target::PLAIN), (std::vector{PRIMARY, RETALIATION, PRIMARY}));
	EXPECT_EQ(roles(Striker::DOUBLE, Target::FIRST_STRIKE), (std::vector{FIRST_STRIKE, PRIMARY, PRIMARY}));
	EXPECT_EQ(roles(Striker::NO_RETALIATION, Target::FIRST_STRIKE), (std::vector{PRIMARY}));
	EXPECT_EQ(roles(Striker::LONG_REACH, Target::PLAIN), (std::vector{PRIMARY}));
}

TEST_F(EngagementMeleeForecastTest, EachSidesViewDescribesAndForecastsTheSameAttack)
{
	namespace engagement = battle::engagement;
	startGame();
	startBattle();
	beginCombat();
	for(const auto target : {Target::PLAIN, Target::FIRST_STRIKE})
	{
		auto [attacker, defender] = deploy(Striker::DOUBLE, target, 20, 20);
		const auto full = engagement::meleeEngagement(*battle(), *attacker, *defender, {attacker->getPosition()});
		const auto fullForecast = engagement::forecast(*battle(), full, *attacker, *defender);
		for(const auto player : {PlayerColor(0), PlayerColor(1)})
		{
			const CPlayerBattleCallback view(battle(), player);
			const auto seen = engagement::meleeEngagement(view, *attacker, *defender, {attacker->getPosition()});
			EXPECT_EQ(seen.blows, full.blows);
			EXPECT_EQ(seen.unsupported, full.unsupported);
			const auto seenForecast = engagement::forecast(view, seen, *attacker, *defender);
			for(const auto & [a, b] : {std::pair{seenForecast.dealt.damage, fullForecast.dealt.damage},
				std::pair{seenForecast.taken.damage, fullForecast.taken.damage}})
			{
				EXPECT_EQ(a.min, b.min);
				EXPECT_EQ(a.max, b.max);
			}
		}
		remove(attacker, defender);
	}
}

TEST_F(EngagementMeleeForecastTest, ShippedCreaturesReportWhyTheirAttackIsNotDescribed)
{
	namespace engagement = battle::engagement;
	startGame();
	startBattle();
	beginCombat();
	std::map<std::string, int> causes;
	int described = 0;
	for(const auto & creature : LIBRARY->creh->objects)
	{
		if(!creature || creature->special)
			continue;
		auto * attacker = addStack(BattleSide::ATTACKER, creature->getId(), BattleHex(5, 5), 10);
		auto * defender = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(7, 5), 10);
		ASSERT_TRUE(attacker && defender);
		const auto description = engagement::meleeEngagement(*battle(), *attacker, *defender, {BattleHex(6, 5)});
		if(description.supported())
			++described;
		else
			++causes[description.unsupported];
		remove(attacker, defender);
	}
	EXPECT_GT(described, 0);
	for(const auto & [cause, count] : causes)
		std::cout << "not described: " << cause << " " << count << "\n";
	std::cout << "described " << described << " of " << described + std::accumulate(causes.begin(), causes.end(), 0,
		[](int sum, const auto & entry) { return sum + entry.second; }) << " ordinary creatures\n";
}
