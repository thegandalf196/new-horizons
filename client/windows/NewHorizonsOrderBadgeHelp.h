/*
 * NewHorizonsOrderBadgeHelp.h, part of VCMI engine
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 */

#pragma once

#include <cstdint>
#include <algorithm>
#include <string>

#include "../../lib/battle/BattleSide.h"
#include "../../lib/battle/HeroCommand.h"
#include "../../lib/texts/MetaString.h"

namespace newHorizonsOrderBadgeHelp
{
inline MetaString sourceAndExpiry(const HeroOrderState & state, BattleSide side, int32_t currentRound)
{
	if(state.command == HeroCommand::NONE
		|| (side != BattleSide::ATTACKER && side != BattleSide::DEFENDER)
		|| state.issuedRound <= 0 || !state.hasScheduledRecipients(currentRound))
		return {};

	MetaString result = MetaString::createFromTextID(currentRound == state.issuedRound
		? "new-horizons.combat.orderBadge.sourceExpiry"
		: state.carriedForWholeRound() ? "new-horizons.combat.orderBadge.carriedRound"
		: "new-horizons.combat.orderBadge.carriedExpiry");
	result.replaceTokenTextID("%SOURCE%", side == BattleSide::ATTACKER
		? "new-horizons.combat.orderBadge.attacker"
		: "new-horizons.combat.orderBadge.defender");
	// Feint and Stand Ready with a carry last for the next round too.
	const bool longer = currentRound == state.issuedRound && state.carriedForWholeRound();
	result.replaceTokenNumber("%ROUND%", state.issuedRound + (longer ? state.effectRounds() - 1 : 0));
	return result;
}
}
