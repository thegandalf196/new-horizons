/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../lib/battle/engagement/Engagement.h"

VCMI_LIB_NAMESPACE_BEGIN
class CPlayerBattleCallback;
struct BattleAttackInfo;
VCMI_LIB_NAMESPACE_END

/// The last forecast of each hover entry point, given again while the same attack is hovered and
/// no game state has changed (CGameState::stateChanges), so a mouse move does not walk it anew.
/// UI thread only: hover handlers run there under ENGINE->interfaceMutex, which the network
/// thread also holds while it applies a pack to the client's game state.
namespace battleForecastCache
{
battle::engagement::Forecast melee(const CPlayerBattleCallback & battle, const BattleAttackInfo & hit, BattleHex aim);
battle::engagement::Forecast volley(const CPlayerBattleCallback & battle, const battle::Unit & shooter,
	const battle::Unit & target, int enchantedPercent = 0);
battle::engagement::Forecast skirmish(const CPlayerBattleCallback & battle, const battle::Unit & shooter,
	const battle::Unit & target, const battle::engagement::Leg & leg, int enchantedPercent = 0);
/// The forecasts computed rather than given again, since the start.
int64_t computed();
}
