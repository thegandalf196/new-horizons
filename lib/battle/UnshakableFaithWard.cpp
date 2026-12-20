/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "UnshakableFaithWard.h"
#include "CBattleInfoCallback.h"
#include "CreatureAbility.h"
#include "IBattleState.h"
#include "Unit.h"
#include "resistance/ResistanceAttack.h"
#include "../bonuses/BonusList.h"
#include "../bonuses/BonusSelector.h"

namespace unshakableFaithWard
{
namespace
{
bool isSpentMarker(const Bonus * bonus)
{
	return bonus && bonus->type == BonusType::NONE && bonus->source == BonusSource::OTHER
		&& bonus->stacking == SPENT_MARKER;
}
}

bool ready(const CBattleInfoCallback & battle, const CreatureAbilityDescriptor & effect,
	const battle::Unit & target)
{
	const auto * state = battle.getBattle();
	if(!state || !resistance::rulesActive(state->getMagicRules())
		|| creatureAbility::unshakableResistanceBP(effect, target) <= 0)
		return false;
	return spentMarkers(target).empty();
}

Bonus spentMarker()
{
	// Nonmagical OTHER metadata: no dispel or cleanse gives the ward back. The value 3
	// sets it apart from the Disrupted Supply (1) and Mirror Scales (2) markers:
	// effect removal does not compare `stacking`, so a fresh prayer must not clear them.
	Bonus marker(BonusDuration::ONE_BATTLE, BonusType::NONE, BonusSource::OTHER, 3, BonusSourceID());
	marker.stacking = SPENT_MARKER;
	return marker;
}

std::vector<Bonus> spentMarkers(const battle::Unit & unit)
{
	std::vector<Bonus> result;
	for(const auto bonuses = unit.getBonuses(CSelector(isSpentMarker)); const auto & bonus : *bonuses)
		result.push_back(*bonus);
	return result;
}
}
