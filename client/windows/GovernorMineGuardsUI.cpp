/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GovernorProjectUI.h"
#include "../CPlayerInterface.h"
#include "../GameInstance.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/mapObjects/MiscObjects.h"

namespace governorProjectUI
{
std::string mineGuardEffect(ObjectInstanceID target, int quota, int quotedIncrease)
{
	const auto * mine = dynamic_cast<const CGMine *>(GAME->interface()->cb->getObj(target, false));
	if(!mine || !mine->getOwner().isValidPlayer() || mine->getOwner() != GAME->interface()->playerID)
		return {};
	const int current = mine->companyDefenderCount();
	const int increase = quotedIncrease >= 0 ? quotedIncrease : std::max(0, quota - current);
	return "Protected Rogues: " + std::to_string(current) + ". Adds up to " + std::to_string(increase)
		+ " at completion, replenishing this mine to " + std::to_string(quota)
		+ ". Company reinforcements can reduce the number still needed."
		+ "\nThese guards defend this mine and cannot be taken into a hero's army. Authored troops remain separate."
		+ "\nIf no protected or free army slot remains, the paid project pauses without losing work. This commission can be repeated after guard losses.";
}
}
