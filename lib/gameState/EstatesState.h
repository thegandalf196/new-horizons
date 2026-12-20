/*
 * Part of VCMI engine
 * License: GNU General Public License v2.0 or later
 */
#pragma once

#include "../constants/EntityIdentifiers.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <map>
#include <stdexcept>
#include <utility>

namespace newHorizonsEstates
{
/// The base resources whose cumulative prices Conscription counts (slots 0-6).
inline constexpr size_t CONSCRIPTION_RESOURCES = 7;
/// The slot after them counts Domestication's cumulative Gold for Fortress creatures.
inline constexpr size_t DOMESTICATION_GOLD = 7;
/// One kingdom ledger. Quotes never modify these cumulative base prices.
using ConscriptionLedger = std::array<int64_t, 8>;

struct DLL_LINKAGE KingdomState
{
	ConscriptionLedger recruitmentBaseCost{};
	/// Town -> hero; this is the only authoritative assignment index.
	std::map<ObjectInstanceID, ObjectInstanceID> stewards;

	bool operator==(const KingdomState &) const = default;
	bool empty() const;
	void validate() const;

	template<typename Handler> void serialize(Handler & h)
	{
		if(h.saving)
		{
			validate();
			h & recruitmentBaseCost;
			h & stewards;
		}
		else
		{
			KingdomState candidate;
			if(h.hasFeature(Handler::Version::NEW_HORIZONS_HAZARDOUS_BEASTS))
				h & candidate.recruitmentBaseCost;
			else
			{
				std::array<int64_t, CONSCRIPTION_RESOURCES> conscription{};
				h & conscription;
				std::copy(conscription.begin(), conscription.end(), candidate.recruitmentBaseCost.begin());
			}
			h & candidate.stewards;
			candidate.validate();
			*this = std::move(candidate);
		}
	}
};
}
