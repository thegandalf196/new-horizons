/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#if ENABLE_BATTLE_AI
#include "../server/battles/StaffbreakerFixture.h"
#include "../../AI/BattleAI/AttackPossibility.h"
#include "../../AI/BattleAI/HeroActionSelection.h"
#include "../../AI/BattleAI/HeroActionAdmission.h"
#include "../../AI/BattleAI/BattleEvaluatorSpellProjection.h"
#include "../../AI/BattleAI/PossibleSpellcast.h"
#include "../../lib/spells/CSpell.h"
#include "../../lib/spells/ISpellMechanics.h"

namespace
{
using namespace staffbreakerTest;

/// The battle AI values Yog's Orders through the same captured-efficiency path the
/// authority uses: its forecast prepares each Order with the current stacks.
class StaffbreakerAITest : public StaffbreakerFixture
{
protected:
	void board()
	{
		callback = std::make_shared<heroQueueTest::QueueCallback>();
		callback->onBattleStarted(battle());
		live = callback->getBattle(BattleID(0));
		environment = std::make_shared<heroQueueTest::QueueEnvironment>(gameState());
		parent = std::make_shared<HypotheticBattle>(environment.get(), live);
	}

	/// The best value the real selector gives any Order.
	float bestOrderValue()
	{
		struct Values final : heroActionSelection::Observer
		{
			std::vector<heroActionSelection::CandidateValue> rows;
			void candidate(heroActionSelection::CandidateValue value) noexcept override { rows.push_back(value); }
			void selected(heroActionSelection::SelectionValue) noexcept override {}
		} values;
		board();
		child = std::make_shared<HypotheticBattle>(environment.get(), parent);
		DamageCache damage;
		damage.buildDamageCache(child, ATTACKER);
		BattleEvaluator evaluator(environment, callback, child, damage, active, PlayerColor(0), BattleID(0), ATTACKER, 1.0f, 2);
		evaluator.selectStackAction(active);
		evaluator.attemptCastingSpell(active, true, &values);
		float best = std::numeric_limits<float>::lowest();
		for(const auto & row : values.rows)
			if(row.command != HeroCommand::NONE)
				best = std::max(best, row.value);
		return best;
	}

	/// The live selector's submitted hero request, accepted by the authority.
	std::optional<BattleAction> acceptedChoice()
	{
		characterize(false);
		if(!callback || callback->heroRequests.empty())
			return std::nullopt;
		const auto chosen = callback->heroRequests.front();
		EXPECT_TRUE(submit(chosen));
		return chosen;
	}
};
}

TEST_F(StaffbreakerAITest, YogFacingAnEnemyCasterIssuesAnOrderWithTheStackedBonus)
{
	ASSERT_NO_FATAL_FAILURE(duel(20, true));
	setTestSpellPointTotal(attackerSideHero, 0); // his hero action is an Order
	ASSERT_NO_FATAL_FAILURE(gainStacks(3));
	ASSERT_EQ(stacks(), 3);
	activate(active);

	// The AI's forecast world sees the stacks and prepares Orders with the full term.
	board();
	const auto forecast = parent->battlePrepareHeroOrderState(ATTACKER, HeroCommand::HOLD_THE_LINE, {});
	ASSERT_TRUE(forecast);
	EXPECT_EQ(forecast->staffbreakerEfficiencyBonusPercent, 90) << "3 stacks x (10 + level 20)";

	const auto withStacks = bestOrderValue();
	battle()->getSide(ATTACKER).staffbreaker.stacks = 0;
	const auto withoutStacks = bestOrderValue();
	battle()->getSide(ATTACKER).staffbreaker.stacks = 3;
	ASSERT_GT(withoutStacks, std::numeric_limits<float>::lowest() / 2) << "Orders are valued candidates";
	EXPECT_GT(withStacks, withoutStacks) << "the stacked efficiency raises the Order's forecast value";

	const auto chosen = acceptedChoice();
	ASSERT_TRUE(chosen);
	EXPECT_EQ(chosen->actionType, EActionType::HERO_COMMAND);
	const auto orders = battle()->battleGetHeroOrderStates(ATTACKER);
	ASSERT_FALSE(orders.empty()) << "the AI issued an Order";
	EXPECT_EQ(orders.back().staffbreakerEfficiencyBonusPercent, 90);
	EXPECT_EQ(stacks(), 0) << "the issued Order consumed the stacks";
}

TEST_F(StaffbreakerAITest, ProjectedOrderRejectsUnentitledExtraAllowanceWithoutReusingSpentStacks)
{
	ASSERT_NO_FATAL_FAILURE(duel(20, true));
	ASSERT_NO_FATAL_FAILURE(gainStacks(3));
	ASSERT_NO_FATAL_FAILURE(activate(active));
	addUnentitledOrderAllowance();
	board();
	child = std::make_shared<HypotheticBattle>(environment.get(), parent);
	sibling = std::make_shared<HypotheticBattle>(environment.get(), parent);
	const auto allowance = child->prepareHeroOrderAllowance(ATTACKER);
	ASSERT_TRUE(allowance);
	const auto effects = child->beginProjectedHeroOrder(ATTACKER, HeroCommand::HOLD_THE_LINE, {}, *allowance);
	ASSERT_TRUE(effects);
	EXPECT_EQ(effects->order.staffbreakerEfficiencyBonusPercent, 90);
	ASSERT_TRUE(child->projectAcceptedHeroOrder(ATTACKER, *effects, *allowance));
	EXPECT_EQ(child->getStaffbreakerStacks(ATTACKER), 0);
	EXPECT_EQ(parent->getStaffbreakerStacks(ATTACKER), 3);
	EXPECT_EQ(sibling->getStaffbreakerStacks(ATTACKER), 3);
	EXPECT_EQ(stacks(), 3);
	const auto before = child->getHeroActionAllowances(ATTACKER);
	EXPECT_FALSE(child->battlePrepareHeroOrderState(ATTACKER, HeroCommand::CHARGE, {}));
	EXPECT_EQ(child->getHeroActionAllowances(ATTACKER), before);
	EXPECT_EQ(child->getStaffbreakerStacks(ATTACKER), 0);
	child->nextRound();
	const auto nextAllowance = child->prepareHeroOrderAllowance(ATTACKER);
	ASSERT_TRUE(nextAllowance);
	const auto second = child->beginProjectedHeroOrder(ATTACKER, HeroCommand::CHARGE, {}, *nextAllowance);
	ASSERT_TRUE(second);
	EXPECT_EQ(second->order.staffbreakerEfficiencyBonusPercent, 0);
	ASSERT_TRUE(child->projectAcceptedHeroOrder(ATTACKER, *second, *nextAllowance));
	EXPECT_EQ(parent->getStaffbreakerStacks(ATTACKER), 3);
	EXPECT_EQ(sibling->getStaffbreakerStacks(ATTACKER), 3);
}

TEST_F(StaffbreakerAITest, ProjectedEnemyManualSpellEarnsLocalStacksButPassiveDoesNot)
{
	ASSERT_NO_FATAL_FAILURE(duel(20, true));
	ASSERT_NO_FATAL_FAILURE(activate(enemy));
	board();
	EXPECT_FALSE(parent->prepareHeroSpellAllowance(DEFENDER, SpellID::BLESS));
	// This explicit native lease represents both known heroes. The ordinary Yog
	// player view cannot legally forecast the hidden enemy's book or payment.
	auto authority = std::shared_ptr<CBattleInfoCallback>(gameState(), battle());
	parent = std::make_shared<HypotheticBattle>(environment.get(), authority);
	child = std::make_shared<HypotheticBattle>(environment.get(), parent);
	sibling = std::make_shared<HypotheticBattle>(environment.get(), parent);
	PossibleSpellcast candidate;
	candidate.command = HeroCommand::NONE;
	candidate.spell = SpellID(SpellID::BLESS).toSpell();
	candidate.dest.emplace_back(child->battleGetUnitByID(enemy->unitId()));
	const auto admission = heroActionProjection::admitCandidate(*child, DEFENDER, candidate);
	ASSERT_TRUE(admission.admitted);
	uint32_t target = enemy->unitId();
	ASSERT_TRUE(battleEvaluatorProjection::projectSpell(*child, *authority, defenderSideHero,
		DEFENDER, candidate, admission, target, {}).accepted);
	EXPECT_EQ(child->getStaffbreakerStacks(ATTACKER), 1);
	EXPECT_EQ(parent->getStaffbreakerStacks(ATTACKER), 0);
	EXPECT_EQ(sibling->getStaffbreakerStacks(ATTACKER), 0);
	EXPECT_EQ(stacks(), 0);
	child->getServerCallback()->recordCompletedWisdomSpellCast(DEFENDER, SpellID::BLESS, child->getRound(), true);
	EXPECT_EQ(child->getStaffbreakerStacks(ATTACKER), 1);
	const auto paidMana = child->getProjectedManaAvailable(DEFENDER);
	ASSERT_TRUE(paidMana);
	child.reset(); sibling.reset(); parent.reset();
	ASSERT_TRUE(submit(spellAt(DEFENDER, SpellID::BLESS, enemy), PlayerColor(1)));
	EXPECT_EQ(stacks(), 1);
	EXPECT_EQ(*paidMana, defenderSideHero->getManaAvailable());
}

#endif
