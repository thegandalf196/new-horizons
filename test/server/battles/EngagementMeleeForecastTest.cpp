/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"

#include "BattleTestFixture.h"

#include "../../../lib/GameConstants.h"
#include "../../../lib/battle/CPlayerBattleCallback.h"
#include "../../../lib/battle/CUnitState.h"
#include "../../../lib/battle/NewHorizonsArchery.h"
#include "../../../lib/battle/engagement/Engagement.h"
#include "../../../lib/callback/GameRandomizer.h"
#include "../../../lib/mapObjects/CGHeroInstance.h"
#include "../../../lib/modding/CModHandler.h"
#include "../../../lib/networkPacks/PacksForClientBattle.h"
#include "../../../server/CGameHandler.h"
#include "../../../server/battles/BattleProcessor.h"

namespace
{
enum class Striker { SINGLE, DOUBLE, NO_RETALIATION, LONG_REACH, SHOOTER };
enum class Target { PLAIN, FIRST_STRIKE, UNLIMITED, RETALIATED, DOOMED };
enum class Shooter { SINGLE, DOUBLE, LAST_SHOT };
enum class Mark { PLAIN, SHOOTS_BACK, SHOOTS_FIRST, DOOMED };
/// Both stacks' Luck: none at all, -3, +3, or Perfect Fortune on both sides.
enum class Fortune { NONE, UNLUCKY, LUCKY, CERTAIN };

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

	template<typename Spend>
	void spend(const CStack * stack, Spend && spendOn)
	{
		auto state = stack->acquireState();
		spendOn(*state);
		BattleUnitsChanged changed;
		changed.battleID = BattleID(0);
		UnitChanges update(state->unitId(), UnitChanges::EOperation::UPDATE);
		update.data = state->save();
		changed.changedStacks.push_back(std::move(update));
		gameHandler->sendAndApply(changed);
	}

	std::pair<CStack *, CStack *> deploy(Striker striker, Target target, int attackers, int defenders)
	{
		const char * name = striker == Striker::DOUBLE ? "core:crusader" : striker == Striker::SHOOTER ? "core:archer" : "core:swordsman";
		auto * attacker = addStack(BattleSide::ATTACKER, creatureByName(name),
			striker == Striker::LONG_REACH ? BattleHex(4, 5) : BattleHex(5, 5), attackers);
		auto * defender = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(6, 5),
			target == Target::DOOMED ? 2 : defenders);
		calm(attacker, defender);
		if(striker == Striker::NO_RETALIATION)
			blockRetaliation(attacker);
		if(striker == Striker::LONG_REACH)
			grant(attacker, BonusType::LONG_REACH);
		if(target == Target::FIRST_STRIKE)
			grant(defender, BonusType::FIRST_STRIKE, 0, BonusCustomSubtype::damageTypeAll);
		if(target == Target::UNLIMITED)
			grant(defender, BonusType::UNLIMITED_RETALIATIONS);
		if(target == Target::RETALIATED)
			spend(defender, [](battle::CUnitState & state) { state.counterAttacks.use(); });
		return {attacker, defender};
	}

	Fortune fortune = Fortune::NONE;
	int luckyBlows = 0; ///< blows the server struck as lucky so far

	void calm(CStack * attacker, CStack * defender)
	{
		for(auto * stack : {attacker, defender})
		{
			grant(stack, BonusType::NO_MORALE);
			if(fortune == Fortune::NONE)
				grant(stack, BonusType::NO_LUCK);
			else if(fortune != Fortune::CERTAIN)
				grant(stack, BonusType::LUCK, fortune == Fortune::LUCKY ? 3 : -3);
		}
		for(const auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
			battle()->setPerfectFortuneState(side, {fortune == Fortune::CERTAIN, false});
	}

	std::pair<CStack *, CStack *> deployVolley(Shooter shooter, Mark mark, int attackers, int defenders)
	{
		auto * attacker = addStack(BattleSide::ATTACKER, creatureByName(shooter == Shooter::SINGLE ? "core:archer" : "core:marksman"),
			BattleHex(2, 5), attackers);
		auto * defender = addStack(BattleSide::DEFENDER, creatureByName(mark == Mark::DOOMED ? "core:pikeman" : "core:archer"),
			BattleHex(10, 5), mark == Mark::DOOMED ? 2 : defenders);
		calm(attacker, defender);
		if(shooter == Shooter::LAST_SHOT)
			spend(attacker, [](battle::CUnitState & state) { state.shots.use(state.shots.available() - 1); });
		if(mark == Mark::SHOOTS_BACK || mark == Mark::SHOOTS_FIRST)
			grant(defender, BonusType::RANGED_RETALIATION);
		if(mark == Mark::SHOOTS_FIRST)
			grant(defender, BonusType::FIRST_STRIKE, 0, BonusCustomSubtype::damageTypeRanged);
		return {attacker, defender};
	}

	bool shoot(const CStack * shooter, const CStack * target)
	{
		battle()->activeStack = shooter->unitId();
		return gameHandler->battles->makePlayerBattleAction(BattleID(0),
			battle()->sideToPlayer(shooter->unitSide()), BattleAction::makeShotAttack(shooter, target));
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

	std::vector<StruckBlow> recorded(const CStack * attacker, const CStack * defender)
	{
		std::vector<StruckBlow> result;
		for(const auto & made : server.attacks)
			for(const auto & hit : made.bsa)
				if(hit.stackAttacked == attacker->unitId() || hit.stackAttacked == defender->unitId())
				{
					result.push_back({made.stackAttacking, hit.stackAttacked, made.counter()});
					luckyBlows += made.lucky();
				}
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
		auto [attacker, defender] = deploy(striker, target, attackers, defenders);
		ASSERT_TRUE(attacker && defender);
		verify(battle::engagement::meleeEngagement(*battle(), *attacker, *defender, {attacker->getPosition()}),
			attacker, defender, seedValue, [&] { return attack(attacker, defender->getPosition()); });
	}

	void checkVolley(Shooter shooter, Mark mark, int attackers, int defenders, int seedValue)
	{
		auto [attacker, defender] = deployVolley(shooter, mark, attackers, defenders);
		ASSERT_TRUE(attacker && defender);
		verify(battle::engagement::rangedEngagement(*battle(), *attacker, *defender), attacker, defender, seedValue,
			[&] { return shoot(attacker, defender); });
	}

	template<typename Act>
	void verify(const battle::engagement::Engagement & description, CStack * attacker, CStack * defender, int seedValue, Act && act)
	{
		namespace engagement = battle::engagement;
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
		ASSERT_TRUE(act());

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
	for(const auto striker : {Striker::SINGLE, Striker::DOUBLE, Striker::NO_RETALIATION, Striker::LONG_REACH, Striker::SHOOTER})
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

TEST_F(EngagementMeleeForecastTest, VolleyForecastContainsWhatTheServerDealsAcrossTheMatrix)
{
	startGame();
	startBattle();
	beginCombat();
	for(const auto shooter : {Shooter::SINGLE, Shooter::DOUBLE, Shooter::LAST_SHOT})
		for(const auto mark : {Mark::PLAIN, Mark::SHOOTS_BACK, Mark::SHOOTS_FIRST, Mark::DOOMED})
			for(const auto [attackers, defenders] : {std::pair{10, 30}, std::pair{20, 20}, std::pair{30, 10}})
				for(int seedValue = 1; seedValue <= 20; ++seedValue)
				{
					SCOPED_TRACE(testing::Message() << "shooter " << static_cast<int>(shooter) << " mark "
						<< static_cast<int>(mark) << " " << attackers << " vs " << defenders << " seed " << seedValue);
					ASSERT_NO_FATAL_FAILURE(checkVolley(shooter, mark, attackers, defenders, seedValue));
				}
}

TEST_F(EngagementMeleeForecastTest, VolleyDescriptionListsTheShotsInTheServersOrder)
{
	namespace engagement = battle::engagement;
	startGame();
	startBattle();
	beginCombat();
	const auto roles = [&](Shooter shooter, Mark mark)
	{
		auto [attacker, defender] = deployVolley(shooter, mark, 20, 20);
		std::vector<engagement::BlowRole> result;
		for(const auto & blow : engagement::rangedEngagement(*battle(), *attacker, *defender).blows)
			result.push_back(blow.role);
		remove(attacker, defender);
		return result;
	};
	using enum engagement::BlowRole;
	EXPECT_EQ(roles(Shooter::SINGLE, Mark::PLAIN), (std::vector{PRIMARY}));
	EXPECT_EQ(roles(Shooter::DOUBLE, Mark::PLAIN), (std::vector{PRIMARY, PRIMARY}));
	EXPECT_EQ(roles(Shooter::DOUBLE, Mark::SHOOTS_BACK), (std::vector{PRIMARY, RANGED_RETALIATION, PRIMARY}));
	EXPECT_EQ(roles(Shooter::DOUBLE, Mark::SHOOTS_FIRST), (std::vector{RANGED_RETALIATION, PRIMARY, PRIMARY}));
}

TEST_F(EngagementMeleeForecastTest, CounterfireAnswersTheFirstShotThatHurtsOnceARound)
{
	namespace engagement = battle::engagement;
	startGame();
	const int archery = SecondarySkill::decode(std::string(newHorizonsArchery::SKILL));
	ASSERT_GE(archery, 0);
	defenderSideHero->setSecSkillLevel(SecondarySkill(archery), MasteryLevel::BASIC, ChangeValueMode::ABSOLUTE);
	defenderSideHero->applyPerkSelection({std::string(newHorizonsArchery::SKILL), std::string(newHorizonsArchery::COUNTERFIRE)});
	ASSERT_TRUE(defenderSideHero->hasActivePerk(std::string(newHorizonsArchery::SKILL), std::string(newHorizonsArchery::COUNTERFIRE)));
	startBattle();
	beginCombat();
	for(const auto [attackers, defenders] : {std::pair{10, 30}, std::pair{20, 20}, std::pair{30, 10}})
		for(int seedValue = 1; seedValue <= 20; ++seedValue)
		{
			SCOPED_TRACE(testing::Message() << attackers << " vs " << defenders << " seed " << seedValue);
			auto [attacker, defender] = deployVolley(Shooter::DOUBLE, Mark::PLAIN, attackers, defenders);
			std::vector<engagement::BlowRole> roles;
			const auto description = engagement::rangedEngagement(*battle(), *attacker, *defender);
			for(const auto & blow : engagement::walk(*battle(), description, *attacker, *defender, engagement::Roll::MID).blows)
				roles.push_back(blow.blow.role);
			using enum engagement::BlowRole;
			EXPECT_EQ(roles, (std::vector{PRIMARY, COUNTERFIRE, PRIMARY}));
			ASSERT_NO_FATAL_FAILURE(verify(description, attacker, defender, seedValue, [&] { return shoot(attacker, defender); }));
		}
}

TEST_F(EngagementMeleeForecastTest, EachSidesViewDescribesAndForecastsTheSameVolley)
{
	namespace engagement = battle::engagement;
	startGame();
	startBattle();
	beginCombat();
	for(const auto mark : {Mark::PLAIN, Mark::SHOOTS_BACK, Mark::SHOOTS_FIRST})
	{
		auto [attacker, defender] = deployVolley(Shooter::DOUBLE, mark, 20, 20);
		const auto full = engagement::rangedEngagement(*battle(), *attacker, *defender);
		const auto fullForecast = engagement::forecast(*battle(), full, *attacker, *defender);
		for(const auto player : {PlayerColor(0), PlayerColor(1)})
		{
			const CPlayerBattleCallback view(battle(), player);
			const auto seen = engagement::rangedEngagement(view, *attacker, *defender);
			EXPECT_EQ(seen.blows, full.blows);
			EXPECT_EQ(seen.unsupported, full.unsupported);
			const auto seenForecast = engagement::forecast(view, seen, *attacker, *defender);
			EXPECT_EQ(seenForecast.dealt.damage.max, fullForecast.dealt.damage.max);
			EXPECT_EQ(seenForecast.taken.damage.max, fullForecast.taken.damage.max);
		}
		remove(attacker, defender);
	}
}

TEST_F(EngagementMeleeForecastTest, LuckWidensTheForecastToWhatTheServerMayDeal)
{
	startGame();
	startBattle();
	beginCombat();
	// A rolled Luck needs many seeds to be struck both ways; Perfect Fortune is certain.
	for(const auto [luck, seeds] : {std::pair{Fortune::UNLUCKY, 200}, std::pair{Fortune::LUCKY, 200}, std::pair{Fortune::CERTAIN, 20}})
	{
		fortune = luck;
		luckyBlows = 0;
		for(const auto striker : {Striker::SINGLE, Striker::DOUBLE})
			for(const auto target : {Target::PLAIN, Target::FIRST_STRIKE})
				for(int seedValue = 1; seedValue <= seeds; ++seedValue)
				{
					SCOPED_TRACE(testing::Message() << "luck " << static_cast<int>(luck) << " striker "
						<< static_cast<int>(striker) << " target " << static_cast<int>(target) << " seed " << seedValue);
					ASSERT_NO_FATAL_FAILURE(check(striker, target, 20, 20, seedValue));
				}
		for(const auto mark : {Mark::PLAIN, Mark::SHOOTS_BACK})
			for(int seedValue = 1; seedValue <= seeds; ++seedValue)
			{
				SCOPED_TRACE(testing::Message() << "luck " << static_cast<int>(luck) << " mark "
					<< static_cast<int>(mark) << " seed " << seedValue);
				ASSERT_NO_FATAL_FAILURE(checkVolley(Shooter::DOUBLE, mark, 20, 20, seedValue));
			}
		if(luck == Fortune::UNLUCKY)
			EXPECT_EQ(luckyBlows, 0);
		else
			EXPECT_GT(luckyBlows, 0) << "the cells must include lucky strikes";
	}
}

TEST_F(EngagementMeleeForecastTest, TheTopOfARangeNamesTheLuckItNeeds)
{
	namespace engagement = battle::engagement;
	startGame();
	startBattle();
	beginCombat();
	const auto shown = [&](Fortune luck)
	{
		fortune = luck;
		auto [attacker, defender] = deploy(Striker::SINGLE, Target::PLAIN, 20, 40);
		const auto description = engagement::meleeEngagement(*battle(), *attacker, *defender, {attacker->getPosition()});
		const auto result = engagement::forecast(*battle(), description, *attacker, *defender);
		const auto middle = engagement::walk(*battle(), description, *attacker, *defender, engagement::Roll::MID);
		remove(attacker, defender);
		return std::pair{result, middle};
	};
	const auto [plain, plainMiddle] = shown(Fortune::NONE);
	const auto [lucky, luckyMiddle] = shown(Fortune::LUCKY);
	const auto [unlucky, unluckyMiddle] = shown(Fortune::UNLUCKY);
	const auto [certain, certainMiddle] = shown(Fortune::CERTAIN);
	EXPECT_EQ(plain.dealtTop, engagement::Chance::NONE);
	EXPECT_EQ(lucky.dealtTop, engagement::Chance::LUCK);
	EXPECT_EQ(lucky.takenTop, engagement::Chance::LUCK) << "the answer's top needs the defender's lucky strike";
	EXPECT_GT(lucky.dealt.damage.max, plain.dealt.damage.max);
	EXPECT_EQ(lucky.dealt.damage.min, plain.dealt.damage.min);
	EXPECT_LT(unlucky.dealt.damage.min, plain.dealt.damage.min);
	EXPECT_EQ(unlucky.dealtTop, engagement::Chance::NONE);
	EXPECT_EQ(luckyMiddle.dealt, plainMiddle.dealt) << "the AI's middle walk counts no chance";
	EXPECT_EQ(certain.dealtTop, engagement::Chance::NONE) << "Perfect Fortune is certain, not a chance";
	EXPECT_GT(certain.dealt.damage.min, plain.dealt.damage.min);
	EXPECT_GT(certainMiddle.dealt, plainMiddle.dealt);
}
