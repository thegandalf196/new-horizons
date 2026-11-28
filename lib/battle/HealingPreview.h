/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "CHealth.h"
#include "../bonuses/Bonus.h"
#include <vector>
#include <functional>
namespace battle
{
class Unit;
class CUnitState;
/// Evaluate a detached recipient with exact bonus removals; callback state cannot escape.
DLL_LINKAGE void withBonusesRemoved(const Unit & unit, const std::vector<Bonus> & removed,
	const std::function<void(CUnitState &)> & inspect);
/// Pure recovery quote after exact bonus removals on one copied recipient.
/// Reuses normal wounds, usable-remains, incoming-modifier and form accounting.
DLL_LINKAGE HealInfo previewHealingAfterRemoval(const Unit & unit, const std::vector<Bonus> & removed,
	int64_t amount, EHealLevel level, EHealPower power);
/// Recipient-dependent budgets are evaluated after cleansing and HP-cap reconciliation.
DLL_LINKAGE HealInfo previewHealingAfterRemoval(const Unit & unit, const std::vector<Bonus> & removed,
	const std::function<int64_t(const Unit &)> & budget, EHealLevel level, EHealPower power);
}
