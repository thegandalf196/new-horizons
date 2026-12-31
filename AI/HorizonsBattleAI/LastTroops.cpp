/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "LastTroops.h"
#include "../../lib/CStack.h"
#include "../../lib/battle/CPlayerBattleCallback.h"
#include "../../lib/spells/CSpell.h"
#include "../../lib/spells/ISpellMechanics.h"

#include <algorithm>

namespace horizonsCombat
{
bool killsLastTroops(const CPlayerBattleCallback & battle, const spells::Mechanics & mechanics, const battle::Target & aim)
{
	if(!mechanics.getSpell()->isDamage())
		return false;
	const auto side = battle.battleGetMySide();
	const auto struck = mechanics.getAffectedStacks(aim);
	if(std::ranges::none_of(struck, [side](const CStack * unit) { return unit->unitSide() == side; }))
		return false;
	// The same creatures decide whether a side still stands: war machines and towers fight on for nobody.
	return std::ranges::none_of(battle.battleAliveUnits(side), [&](const battle::Unit * unit)
	{
		if(unit->isTurret() || unit->hasBonusOfType(BonusType::SIEGE_WEAPON))
			return false;
		const bool hit = std::ranges::any_of(struck, [unit](const CStack * other) { return other->unitId() == unit->unitId(); });
		return !hit || mechanics.adjustEffectValue(unit) < unit->getAvailableHealth();
	});
}
}
