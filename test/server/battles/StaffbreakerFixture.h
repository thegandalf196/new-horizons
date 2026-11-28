/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "CastleSpecialtyFixture.h"
#include "../../../lib/battle/BattleInfo.h"
#include "../../../lib/battle/NewHorizonsStaffbreaker.h"

namespace staffbreakerTest
{
constexpr auto ATTACKER = BattleSide::ATTACKER;
constexpr auto DEFENDER = BattleSide::DEFENDER;

/// Yog (attacker) against a casting enemy hero, on the shipped rules and through
/// the authoritative battle processor. `stripped` reproduces a pre-Staffbreaker capture.
class StaffbreakerFixture : public CastleSpecialtyTest
{
protected:
	/// `contact` puts the Swordsmen beside a large enemy stack (an Order has work to do).
	void duel(int level = 1, bool contact = false)
	{
		ASSERT_NO_FATAL_FAILURE(specialist("core:yog", level, false));
		ASSERT_NO_FATAL_FAILURE(book(defenderSideHero, SpellID::BLESS, "new-horizons:lightMagic"));
		attackerSideHero->setPrimarySkill(PrimarySkill::ATTACK, 10, ChangeValueMode::ABSOLUTE);
		attackerSideHero->setPrimarySkill(PrimarySkill::DEFENSE, 10, ChangeValueMode::ABSOLUTE);
		ASSERT_NO_FATAL_FAILURE(emptyField());
		active = place(ATTACKER, "core:pikeman", BattleHex(1, 5), 20, 1000);
		actor = place(ATTACKER, "core:swordsman", contact ? BattleHex(7, 5) : BattleHex(1, 7), contact ? 40 : 20, 800);
		enemy = place(DEFENDER, "core:pikeman", BattleHex(contact ? 8 : 15, 5), contact ? 150 : 20, 600);
		ASSERT_TRUE(active && actor && enemy);
		ASSERT_NO_FATAL_FAILURE(beginCombat());
	}

	int stacks() const
	{
		return battle()->getStaffbreakerStacks(ATTACKER);
	}

	/// The enemy hero casts Bless on his own stack during its activation.
	bool enemyCasts()
	{
		activate(enemy);
		return cast(defenderSideHero, SpellID::BLESS, enemy);
	}

	/// One accepted enemy hero spell per round, then the next round.
	void gainStacks(int count)
	{
		for(int index = 0; index < count; ++index)
		{
			ASSERT_TRUE(enemyCasts());
			advanceRound();
		}
	}

	bool issue(HeroCommand command)
	{
		activate(active);
		return submit(BattleAction::makeHeroCommand(ATTACKER, command));
	}

	/// The Order Yog would issue now, prepared on his own activation.
	std::optional<HeroOrderState> prepared(HeroCommand command)
	{
		activate(active);
		return battle()->battlePrepareHeroOrderState(ATTACKER, command, {});
	}

	void addUnentitledOrderAllowance()
	{
		// Exercise rejection of a structurally valid but unentitled typed Order.
		// This synthetic grant has no authorized gameplay grant producer;
		// ROUND belongs exclusively to resetForRound's single flexible Hero Action.
		battle()->getSide(ATTACKER).heroActionAllowances.grantAllowance(HeroActionAllowanceState::AllowanceKind::ORDER,
			HeroActionAllowanceState::GrantSource::OTHER, battle()->getRound());
	}
};
}
