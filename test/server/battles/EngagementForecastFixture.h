/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "BattleTestFixture.h"

#include <functional>

#include "../../../AI/HorizonsBattleAI/AttackForecast.h"
#include "../../../lib/CSkillHandler.h"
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

/// Builds one attack, describes it, lets the server resolve it, and compares the two.
namespace engagementTest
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

class EngagementForecastFixture : public BattleTestFixture
{
protected:
	using Striker = engagementTest::Striker;
	using Target = engagementTest::Target;
	using Shooter = engagementTest::Shooter;
	using Mark = engagementTest::Mark;
	using Fortune = engagementTest::Fortune;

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
	int afterHitLandings = 0; ///< spells the server cast after a hit, and stacks it left Frozen, so far
	int luckyFirstBlows = 0; ///< attacks whose first blow of the attacker the server struck lucky, so far
	int unanswered = 0; ///< attacks the server resolved without an answer to the attacker, so far
	int mostAttackerBlows = 0; ///< the most blows the attacker made on the defender in one attack, so far
	int64_t sharedDealt = 0; ///< what the server dealt to the further units of `verify`, so far
	/// The forecast is read from the all-knowing view: the row depends on an enemy hero's perk
	/// the attacking player's view does not see.
	bool seesEnemyHero = false;
	/// Read after the server resolved an attack, before its stacks are removed.
	std::function<void(const CStack *, const CStack *)> afterAttack;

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

	/// Further units a blow of the attack itself may strike, such as Protect's protector.
	std::vector<uint32_t> alsoStruck;

	std::vector<StruckBlow> described(const battle::engagement::Outcome & outcome) const
	{
		std::vector<StruckBlow> result;
		for(const auto & made : outcome.blows)
			// The server's record counts a pre-emptive strike as no counter.
			result.push_back({made.blow.actor, made.blow.victim, made.blow.role != battle::engagement::BlowRole::PRIMARY
				&& made.blow.role != battle::engagement::BlowRole::PREEMPTIVE});
		return result;
	}

	std::vector<StruckBlow> recorded(const CStack * attacker, const CStack * defender)
	{
		std::vector<StruckBlow> result;
		bool first = true;
		int attackerBlows = 0;
		bool answered = false;
		for(const auto & made : server.attacks)
			for(const auto & hit : made.bsa)
				if(hit.stackAttacked == attacker->unitId() || hit.stackAttacked == defender->unitId()
					|| std::ranges::find(alsoStruck, hit.stackAttacked) != alsoStruck.end())
				{
					result.push_back({made.stackAttacking, hit.stackAttacked, made.counter()});
					luckyBlows += made.lucky();
					const bool attackers = made.stackAttacking == attacker->unitId();
					if(attackers && !made.counter() && hit.stackAttacked == defender->unitId())
					{
						luckyFirstBlows += first && made.lucky();
						first = false;
						++attackerBlows;
					}
					answered = answered || (!attackers && hit.stackAttacked == attacker->unitId());
				}
		mostAttackerBlows = std::max(mostAttackerBlows, attackerBlows);
		unanswered += answered ? 0 : 1;
		return result;
	}

	static std::string show(const std::vector<StruckBlow> & blows)
	{
		std::string result;
		for(const auto & blow : blows)
			result += std::to_string(blow.actor) + (blow.counter ? "~>" : "->") + std::to_string(blow.victim) + " ";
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

	/// A melee attack after a real move: `name` walks or flies from (3, 5) to (9, 5) and strikes
	/// a Swordsman stack at (10, 5).
	void checkMove(const char * name, int attackers, int defenders, int seedValue)
	{
		auto * attacker = addStack(BattleSide::ATTACKER, creatureByName(name), BattleHex(3, 5), attackers);
		auto * defender = addStack(BattleSide::DEFENDER, creatureByName("core:swordsman"), BattleHex(10, 5), defenders);
		ASSERT_TRUE(attacker && defender);
		calm(attacker, defender);
		const BattleHex from(9, 5);
		const int distance = static_cast<int>(battle()->battleGetDistances(attacker, attacker->getPosition())[from.toInt()]);
		ASSERT_GT(distance, 0);
		const battle::engagement::Leg leg{from, distance, attacker->hasBonusOfType(BonusType::FLYING) ? distance : 0};
		verify(battle::engagement::meleeEngagement(*battle(), *attacker, *defender, leg), attacker, defender, seedValue, [&]
		{
			battle()->activeStack = attacker->unitId();
			return gameHandler->battles->makePlayerBattleAction(BattleID(0), battle()->sideToPlayer(attacker->unitSide()),
				BattleAction::makeMeleeAttack(attacker, defender->getPosition(), from));
		});
	}

	/// Gives `hero` the skill at Expert with one perk of each rank, the last being `expert`.
	void learn(CGHeroInstance * hero, std::string_view skill, std::array<std::string_view, 3> perks)
	{
		const int id = SecondarySkill::decode(std::string(skill));
		ASSERT_GE(id, 0);
		for(const auto level : {MasteryLevel::BASIC, MasteryLevel::ADVANCED, MasteryLevel::EXPERT})
		{
			const std::string perk(perks.at(level - MasteryLevel::BASIC));
			hero->setSecSkillLevel(SecondarySkill(id), level, ChangeValueMode::ABSOLUTE);
			hero->applyPerkSelection({std::string(skill), perk});
			ASSERT_TRUE(hero->hasActivePerk(std::string(skill), perk));
		}
	}

	/// Gives `hero` the New Horizons skill `name` one rank per perk, in order.
	static void train(CGHeroInstance * hero, const std::string & name, std::initializer_list<const char *> perks)
	{
		const std::string skill = "new-horizons:" + name;
		const int decoded = SecondarySkill::decode(skill);
		ASSERT_GE(decoded, 0);
		int rank = 0;
		for(const auto * perk : perks)
		{
			const std::string id = skill + "." + perk;
			hero->setSecSkillLevel(SecondarySkill(decoded), ++rank, ChangeValueMode::ABSOLUTE);
			hero->applyPerkSelection({skill, id});
			ASSERT_TRUE(hero->hasActivePerk(skill, id)) << id;
		}
	}

	using Prepare = std::function<void(CStack *, CStack *)>;

	/// `attacker` strikes `defender` in melee, row by row and seed by seed, compared with the server.
	void verifyPair(const char * attackerName, const char * defenderName, std::initializer_list<std::pair<int, int>> rows,
		const Prepare & prepare = {}, int seeds = 20)
	{
		for(const auto [attackers, defenders] : rows)
			for(int seedValue = 1; seedValue <= seeds; ++seedValue)
			{
				SCOPED_TRACE(testing::Message() << attackerName << " " << attackers << " vs " << defenderName << " "
					<< defenders << " seed " << seedValue);
				auto * attacker = addStack(BattleSide::ATTACKER, creatureByName(attackerName), BattleHex(5, 5), attackers);
				auto * defender = addStack(BattleSide::DEFENDER, creatureByName(defenderName), BattleHex(6, 5), defenders);
				ASSERT_TRUE(attacker && defender);
				calm(attacker, defender);
				if(prepare)
					prepare(attacker, defender);
				ASSERT_NO_FATAL_FAILURE(verify(battle::engagement::meleeEngagement(*battle(), *attacker, *defender,
					{attacker->getPosition()}), attacker, defender, seedValue,
					[&] { return attack(attacker, defender->getPosition()); }));
			}
	}

	/// What the battle AI prices for the same attack, from its own player's view.
	horizonsBattleForecast::AttackForecast aiForecast(const battle::engagement::Engagement & description,
		const CStack * attacker, const CStack * defender) const
	{
		const CPlayerBattleCallback view(battle(), battle()->sideToPlayer(attacker->unitSide()));
		const bool ranged = std::ranges::any_of(description.blows, [&description](const auto & blow)
		{
			return blow.actor == description.attacker && blow.ranged;
		});
		BattleAttackInfo hit(attacker, defender, description.leg.distance, ranged);
		hit.attackerPos = description.leg.from;
		hit.voluntaryTravelDistance = description.leg.distance;
		hit.voluntaryFlightDistance = description.leg.voluntaryFlight;
		return horizonsBattleForecast::forecast(view, hit, horizonsBattleForecast::strikeCount(view, *attacker, ranged), true);
	}

	/// What the forecast's shares give `unit`, from either side's blows.
	static DamageEstimation sharedOn(const battle::engagement::Forecast & shown, const battle::Unit & unit)
	{
		DamageEstimation result;
		result.damage = result.kills = DamageRange{0, 0};
		for(const auto & shared : shown.shared)
			if(shared.victim == unit.unitId())
			{
				result.damage = {result.damage.min + shared.range.damage.min, result.damage.max + shared.range.damage.max};
				result.kills = {result.kills.min + shared.range.kills.min, result.kills.max + shared.range.kills.max};
			}
		return result;
	}

	/// `others`: further units the attack's shares may strike; the caller removes them.
	template<typename Act>
	void verify(const battle::engagement::Engagement & description, CStack * attacker, CStack * defender, int seedValue, Act && act,
		const std::vector<const CStack *> & others = {})
	{
		namespace engagement = battle::engagement;
		ASSERT_TRUE(description.supported()) << description.unsupported;
		// The range the attacking player is shown: forecast from that player's own view, unless
		// the row rests on an enemy hero's perk that view does not see.
		const CPlayerBattleCallback view(battle(), battle()->sideToPlayer(attacker->unitSide()));
		const auto shown = engagement::forecast(seesEnemyHero ? static_cast<const CBattleInfoCallback &>(*battle()) : view,
			description, *attacker, *defender);
		std::vector<engagement::Roll> ends{engagement::Roll::LOW, engagement::Roll::HIGH};
		if(description.coupled)
			ends.insert(ends.end(), {engagement::Roll::BOTH_LOW, engagement::Roll::BOTH_HIGH});
		std::vector<std::vector<StruckBlow>> corners;
		corners.push_back(described(engagement::walk(*battle(), description, *attacker, *defender, engagement::Roll::MID)));
		for(const auto roll : ends)
			corners.push_back(described(engagement::walk(*battle(), description, *attacker, *defender, roll)));
		// Every way the after-hit chances can land, at every end, as the forecast walks them.
		for(uint32_t landing = 0; landing < 32; ++landing)
			for(const auto roll : ends)
				corners.push_back(described(engagement::walk(*battle(), description, *attacker, *defender, roll, true, landing)));
		const auto priced = aiForecast(description, attacker, defender);

		const auto defenderHealth = defender->getAvailableHealth();
		const auto defenderCount = defender->getCount();
		const auto attackerHealth = attacker->getAvailableHealth();
		const auto attackerCount = attacker->getCount();
		std::vector<std::pair<int64_t, int64_t>> othersBefore;
		for(const auto * other : others)
			othersBefore.emplace_back(other->getAvailableHealth(), other->getCount());
		gameHandler->randomizer->setSeed(seedValue);
		server.attacks.clear();
		server.casts.clear();
		ASSERT_TRUE(act());
		afterHitLandings += static_cast<int>(server.casts.size());
		for(const auto * stack : {attacker, defender})
			afterHitLandings += stack->frozenLastAppliedRound() == battle()->getRound() ? 1 : 0;

		expectWithin(defenderHealth - defender->getAvailableHealth(), shown.dealt.damage, "damage dealt");
		expectWithin(defenderCount - defender->getCount(), shown.dealt.kills, "kills");
		expectWithin(attackerHealth - attacker->getAvailableHealth(), shown.taken.damage, "damage taken");
		expectWithin(attackerCount - attacker->getCount(), shown.taken.kills, "losses");
		const auto made = recorded(attacker, defender);
		EXPECT_TRUE(std::ranges::find(corners, made) != corners.end())
			<< "the server made blows the description does not list: " << show(made) << " against " << show(corners.front());
		// The battle AI reads from its own view, which does not see what such a row rests on.
		if(!seesEnemyHero)
		{
			expectWithin(priced.damage.min, shown.dealt.damage, "AI damage dealt");
			expectWithin(priced.counter.min, shown.taken.damage, "AI damage taken");
		}
		for(size_t index = 0; index < others.size(); ++index)
		{
			const auto expected = sharedOn(shown, *others[index]);
			expectWithin(othersBefore[index].first - others[index]->getAvailableHealth(), expected.damage, "damage shared");
			expectWithin(othersBefore[index].second - others[index]->getCount(), expected.kills, "kills shared");
			int64_t pricedShare = 0;
			for(const auto & [victim, damage] : priced.shared)
				pricedShare += victim == others[index]->unitId() ? damage : 0;
			expectWithin(pricedShare, expected.damage, "AI damage shared");
			sharedDealt += othersBefore[index].first - others[index]->getAvailableHealth();
		}
		if(afterAttack)
			afterAttack(attacker, defender);
		remove(attacker, defender);
	}
};
}
