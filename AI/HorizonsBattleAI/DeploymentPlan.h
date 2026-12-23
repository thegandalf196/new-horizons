/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/battle/BattleAction.h"

#include <optional>
#include <set>

class CPlayerBattleCallback;

namespace horizonsCombat
{
/// The relocation that improves the line most, or nothing when the army stands well.
/// Shooters keep away from the enemy and behind friends, but within their Range; fast troops
/// that fight hand to hand stand forward; slow ones stand before the shooters.
/// Every stack in settled has been placed already and stays.
std::optional<BattleAction> nextRelocation(const CPlayerBattleCallback & battle, const std::set<uint32_t> & settled);
}
