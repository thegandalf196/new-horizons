/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include <optional>

class BattleInfo;
struct StartAction;
struct PreCombatOrderState;

/// Publishes an accepted, already validated Order action to its side. A canonical Order
/// replaces or joins the side's Orders, completes a Battle Plan opening and consumes the
/// side's Staffbreaker stacks, which its snapshot captured; a legacy command becomes the
/// side's active Order.
DLL_LINKAGE void commitAcceptedOrderStates(BattleInfo & battle, const StartAction & pack, bool canonicalOrder,
	const std::optional<PreCombatOrderState> & acceptedPreCombatOrderState);
