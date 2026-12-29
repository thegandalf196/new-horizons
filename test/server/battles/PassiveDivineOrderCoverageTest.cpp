/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HeroCommandFixture.h"
#include "../../../lib/battle/PassiveDivineMandate.h"
#include "../../../lib/battle/HeroOrderEffects.h"
#include "../../../lib/battle/HeroCommandRoyalStandard.h"
#include "../../../lib/battle/CPlayerBattleCallback.h"
#include "../../../lib/GameLibrary.h"
#include "../../../lib/CStack.h"
#include "../../../lib/gameState/CGameState.h"
#include <vcmi/Environment.h>

namespace
{
class DivineCoverageEnvironment final : public Environment
{
	std::shared_ptr<CGameState> state;
public:
	explicit DivineCoverageEnvironment(std::shared_ptr<CGameState> value) : state(std::move(value)) {}
	const Services * services() const override { return LIBRARY; }
	const BattleCb * battle(const BattleID & id) const override { return state->getBattle(id); }
	const GameCb * game() const override { return state.get(); }
};
}

class PassiveDivineOrderCoverageTest : public HeroCommandFixture
{
protected:
	CStack * friendly = nullptr;
	CStack * other = nullptr;
	void prepare()
	{
		useRevisedOrders = true;
		prepareCommands();
		friendly = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(70), 10);
		other = addStack(BattleSide::ATTACKER, creatureByName("core:pikeman"), BattleHex(73), 10);
	}
	HeroOrderState order(HeroCommand command)
	{
		HeroOrderState result;
		result.command = command;
		result.issuedRound = battle()->getRound();
		result.passiveDivineMandate = newHorizonsPassiveDivineMandate::Policy{
			2, static_cast<uint16_t>(newHorizonsPassiveDivineMandate::Perk::RIGHTEOUS_DISCIPLINE)};
		return result;
	}
	void install(const HeroOrderState & value)
	{
		value.validateShape();
		battle()->setHeroOrderStates(BattleSide::ATTACKER, {value});
	}
};

TEST_F(PassiveDivineOrderCoverageTest, BrokenHoldCannotRearmDerivedRetaliationAtOriginalAnchor)
{
	prepare();
	const auto baseline = friendly->counterAttacks.total();
	auto state = order(HeroCommand::HOLD_THE_LINE);
	state.anchors = {{friendly->unitId(), friendly->getPosition().toInt()}};
	install(state);
	EXPECT_EQ(friendly->counterAttacks.total(), baseline + 1);
	state.holdBrokenUnitIds = {friendly->unitId()};
	install(state);
	EXPECT_EQ(friendly->counterAttacks.total(), baseline);
	EXPECT_EQ(newHorizonsPassiveDivineMandate::activeOrderRiders(*battle(), friendly).extraRetaliations, 0);
}

TEST_F(PassiveDivineOrderCoverageTest, SecondWindCoversOnlyItsActiveRecipient)
{
	prepare();
	const auto baseline = friendly->counterAttacks.total();
	auto state = order(HeroCommand::SECOND_WIND);
	state.primaryTargetUnitId = friendly->unitId();
	state.secondWindActive = true;
	install(state);
	EXPECT_EQ(friendly->counterAttacks.total(), baseline + 1);
	EXPECT_EQ(other->counterAttacks.total(), baseline);
	state.secondWindActive = false;
	install(state);
	EXPECT_EQ(friendly->counterAttacks.total(), baseline);
}

TEST_F(PassiveDivineOrderCoverageTest, OrdinaryExpiryRemovesAllDerivedRetaliations)
{
	prepare();
	const auto baseline = friendly->counterAttacks.total();
	install(order(HeroCommand::PRESS_THE_ATTACK));
	EXPECT_EQ(friendly->counterAttacks.total(), baseline + 1);
	advanceRound();
	EXPECT_EQ(friendly->counterAttacks.total(), baseline);
}

TEST_F(PassiveDivineOrderCoverageTest, AnOrderForOneStackCoversThatStackAndFollowsItsOwningSide)
{
	prepare();
	const auto baseline = friendly->counterAttacks.total();
	auto state = order(HeroCommand::FEINT);
	state.primaryTargetUnitId = friendly->unitId();
	install(state);
	EXPECT_EQ(friendly->counterAttacks.total(), baseline + 1);
	EXPECT_EQ(other->counterAttacks.total(), baseline);
	auto hypnosis = std::make_shared<Bonus>(BonusDuration::ONE_BATTLE,
		BonusType::HYPNOTIZED, BonusSource::OTHER, 1, BonusSourceID());
	friendly->addNewBonus(hypnosis);
	ASSERT_EQ(battle()->battleGetOwner(friendly), PlayerColor(1));
	EXPECT_EQ(friendly->counterAttacks.total(), baseline);
	friendly->removeBonus(hypnosis);
	EXPECT_EQ(friendly->counterAttacks.total(), baseline + 1);
}
