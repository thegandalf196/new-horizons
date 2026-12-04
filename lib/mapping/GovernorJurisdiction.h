/* Part of VCMI engine; GNU General Public License v2.0 or later. */
#pragma once

#include "../constants/EntityIdentifiers.h"
#include "../int3.h"
#include <map>

namespace governors
{
/// Stable entrance and permanent claims. Track policy permits monotonic Fort reach upgrades.
struct JurisdictionTown
{
	int3 anchor;
	int initialRadius = 5;
	int expansions = 0;

	template<typename Handler> void serialize(Handler & h)
	{
		h & anchor;
		h & initialRadius;
		h & expansions;
	}
};

struct Jurisdiction
{
	bool initialized = false;
	int maximumExpansions = 3;
	std::map<ObjectInstanceID, JurisdictionTown> towns;
	std::map<int3, ObjectInstanceID> claims;

	bool empty() const { return !initialized && towns.empty() && claims.empty(); }
	template<typename Handler> void serialize(Handler & h)
	{
		h & initialized;
		h & maximumExpansions;
		h & towns;
		h & claims;
	}
};
}
