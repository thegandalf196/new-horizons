/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "Caravan.h"
#include <optional>
#include <span>

namespace caravans
{
/// Equipment and source-local traits need their own slot. Derived training is merged from its receipt.
DLL_LINKAGE bool requiresEmptySlot(const CStackInstance & stack);

/// Plans one atomic delivery against the physical town garrison.
DLL_LINKAGE std::optional<std::vector<SlotID>> planDelivery(const Caravan & caravan, const CGTownInstance & destination);

/// Predicts delivery after reserving capacity for each already committed arrival.
bool canFitCargo(const CGTownInstance & destination, std::span<const Caravan * const> inbound,
	std::span<const CargoStack> additional);
}
