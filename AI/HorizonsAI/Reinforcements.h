/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/constants/EntityIdentifiers.h"
#include <optional>
class CGHeroInstance;
class CArmedInstance;
namespace horizons
{
struct Delivery { SlotID keep; double value; };
DLL_LINKAGE std::optional<Delivery> planDelivery(const CArmedInstance & donor, const CGHeroInstance & receiver,
	int day, std::optional<int> donorMovementOnArrival = std::nullopt);
}
