/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../constants/EntityIdentifiers.h"

#include <algorithm>
#include <cstdint>
#include <map>
#include <stdexcept>
#include <utility>

namespace newHorizonsGovernors
{
/// Absolute deadlines survive ownership changes and hero tavern recruitment.
struct DLL_LINKAGE InterregnumState
{
	std::map<ObjectInstanceID, uint32_t> townReadyDays;
	std::map<HeroTypeID, uint32_t> heroReadyDays;

	bool operator==(const InterregnumState &) const = default;
	bool empty() const { return townReadyDays.empty() && heroReadyDays.empty(); }

	void validate() const
	{
		const auto valid = [](const auto & entries)
		{
			return std::all_of(entries.begin(), entries.end(), [](const auto & entry)
			{
				return entry.first.getNum() >= 0 && entry.second > 0;
			});
		};
		if(!valid(townReadyDays) || !valid(heroReadyDays))
			throw std::runtime_error("Invalid Governor interregnum deadline");
	}

	void validateSerialization(bool supported) const
	{
		validate();
		if(!supported && !empty())
			throw std::runtime_error("Governor interregnum requires the Governor save format");
	}

	template<typename Handler> void serialize(Handler & h)
	{
		if(h.saving)
		{
			validate();
			h & townReadyDays;
			h & heroReadyDays;
		}
		else
		{
			InterregnumState candidate;
			h & candidate.townReadyDays;
			h & candidate.heroReadyDays;
			candidate.validate();
			*this = std::move(candidate);
		}
	}
};
}
