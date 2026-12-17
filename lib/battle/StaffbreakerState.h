/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include <cstdint>
#include <stdexcept>

/// Yog's Staffbreaker stacks on one battle side: one per accepted enemy hero
/// spell, consumed by the side's next issued Order. The state belongs to the
/// battle and ends with it.
struct DLL_LINKAGE StaffbreakerState
{
	/// Upper bound accepted from saved state; the captured rule caps live play lower.
	static constexpr uint8_t MAX_SERIALIZED_STACKS = 10;

	uint8_t stacks = 0;

	bool operator==(const StaffbreakerState &) const = default;

	template <typename Handler> void serialize(Handler & h)
	{
		h & stacks;
		if(!h.saving && stacks > MAX_SERIALIZED_STACKS)
			throw std::runtime_error("Invalid Staffbreaker stack count");
	}
};
