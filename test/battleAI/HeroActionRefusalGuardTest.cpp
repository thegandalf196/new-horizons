/* HeroActionRefusalGuardTest.cpp, part of VCMI engine; GPL v2.0 or later. */
#include "StdInc.h"
#include "../../AI/BattleAI/HeroActionRefusalGuard.h"

// An AI-only game hung for hours in one battle: the authority refused a Hero Action, reactivated
// the stack, and BattleAI chose and submitted the same refused action again, ten thousand times.
namespace
{
const HeroActionRefusalGuard::Activation first{BattleID(3), 7, 2};
}

TEST(HeroActionRefusalGuardTest, AnAcceptedHeroActionLeavesTheNextActivationFree)
{
	HeroActionRefusalGuard guard;
	ASSERT_TRUE(guard.allowed(first));
	guard.submitting(first);
	guard.actionStarted(BattleID(3)); // StartAction: accepted.
	EXPECT_TRUE(guard.allowed(first)); // The creature itself still acts.
}

TEST(HeroActionRefusalGuardTest, ARefusedHeroActionIsNotSubmittedAgainThatRound)
{
	HeroActionRefusalGuard guard;
	ASSERT_TRUE(guard.allowed(first));
	guard.submitting(first);
	EXPECT_FALSE(guard.allowed(first)); // Reactivated without StartAction: refused.
	EXPECT_FALSE(guard.allowed(first)); // Still refused if the stack is activated again this round.
	EXPECT_TRUE(guard.allowed({BattleID(3), 7, 3})); // Next round: a fresh evaluation.
	EXPECT_TRUE(guard.allowed({BattleID(3), 8, 2})); // Another stack is unaffected.
}

TEST(HeroActionRefusalGuardTest, StartedActionsOfOtherBattlesAndUnsubmittedEvaluationsDoNotConfirm)
{
	HeroActionRefusalGuard guard;
	guard.submitting(first);
	guard.actionStarted(BattleID(4));
	EXPECT_FALSE(guard.allowed(first));

	HeroActionRefusalGuard idle;
	idle.submitting(first);
	idle.notSubmitted(); // The evaluation chose no Hero Action after all.
	EXPECT_TRUE(idle.allowed(first));
}
