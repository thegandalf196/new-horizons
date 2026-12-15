/* Part of VCMI / New Horizons. GPL-2.0-or-later. See license.txt. */
#pragma once

#include "../../lib/battle/BattleInfo.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/entities/hero/NewHorizonsLeadership.h"

/// The native comparison includes the incoming enemy's Leadership. Keep a
/// player-scoped visibility control, then compare equal information sets.
inline std::shared_ptr<CBattleInfoCallback> nativeMeleeParitySource(
	const std::shared_ptr<CGameState> & owner, BattleInfo * state, const battle::Unit * incoming)
{
	auto observer = std::make_shared<CPlayerBattleCallback>(state, PlayerColor(0));
	EXPECT_EQ(observer->battleGetMySide(), BattleSide::ATTACKER);
	const auto hidden = observer->battleLeadershipReadout(incoming);
	EXPECT_FALSE(hidden.active);
	EXPECT_DOUBLE_EQ(hidden.efficiency, 1.0);
	auto source = std::shared_ptr<CBattleInfoCallback>(owner, state);
	EXPECT_EQ(source->battleGetMySide(), BattleSide::ALL_KNOWING);
	const auto known = source->battleLeadershipReadout(incoming);
	EXPECT_TRUE(known.penaltyApplies());
	EXPECT_LT(known.efficiency, 1.0);
	return source;
}
