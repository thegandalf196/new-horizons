/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include <cstdint>
#include "../constants/EntityIdentifiers.h"
#include <set>
#include <stdexcept>

namespace newHorizonsCartEffects
{
struct Profile
{
	FactionID faction = FactionID::NONE;
	int siege = 0;
	int round = 0;
};
struct UnitPassives
{
	int magicalReductionBasisPoints = 0;
	int initiative = 0;
};
struct State
{
	int quiverRound = -1;
	int capacitorRound = -1;
	std::set<uint32_t> harvestedUnits;
	bool operator==(const State &) const = default;
	void validate() const
	{
		if(quiverRound < -1 || capacitorRound < -1)
			throw std::runtime_error("Invalid supply equipment round receipt");
	}
	bool empty() const { return quiverRound == -1 && capacitorRound == -1 && harvestedUnits.empty(); }
	template <typename Handler> void serialize(Handler & h)
	{
		h & quiverRound & capacitorRound & harvestedUnits;
		validate();
	}
};
}
