/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CartReliquary.h"
#include "NewHorizonsCartEffects.h"
#include "IBattleState.h"
#include "CBattleInfoCallback.h"
#include "Unit.h"
#include <algorithm>
#include <limits>

namespace newHorizonsCartEffects
{
namespace
{
bool soulBearer(const battle::Unit & victim)
{
	return victim.unitType() && !victim.isTurret() && !victim.hasBonusOfType(BonusType::SIEGE_WEAPON)
		&& !victim.isClone() && victim.getPhantomInitialIntegrity() == 0;
}
BattleSide opponent(const battle::Unit & victim)
{
	if(victim.unitSide() == BattleSide::ATTACKER) return BattleSide::DEFENDER;
	if(victim.unitSide() == BattleSide::DEFENDER) return BattleSide::ATTACKER;
	return BattleSide::NONE;
}
}
bool reliquaryHarvests(const CBattleInfoCallback & battle, const battle::Unit & victim)
{
	const auto side = opponent(victim);
	return side != BattleSide::NONE && battle.getBattle() && soulBearer(victim)
		&& equipped(battle, battle.getBattle()->getSideHero(side), FactionID::NECROPOLIS);
}
void harvestSouls(IBattleState & state, const CBattleInfoCallback & battle,
	const battle::Unit & victim, int32_t previousCount)
{
	const int32_t killed = previousCount - victim.getCount();
	if(killed <= 0 || !reliquaryHarvests(battle, victim))
		return;
	const auto side = opponent(victim);
	auto cart = state.getCartEffectState(side);
	cart.reliquarySouls = static_cast<int32_t>(std::min<int64_t>(std::numeric_limits<int32_t>::max(),
		int64_t{cart.reliquarySouls} + killed));
	state.setCartEffectState(side, cart);
}
}
