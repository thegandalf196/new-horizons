/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include "../constants/EntityIdentifiers.h"
#include <set>
#include <stdexcept>
#include <utility>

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
	// Storage exchange: associative-container moves may allocate on MSVC.
	void swap(State & other) noexcept
	{
		std::swap(quiverRound, other.quiverRound);
		std::swap(capacitorRound, other.capacitorRound);
		static_assert(noexcept(harvestedUnits.swap(other.harvestedUnits)));
		harvestedUnits.swap(other.harvestedUnits);
	}
	template <typename Handler> void serialize(Handler & h)
	{
		h & quiverRound & capacitorRound & harvestedUnits;
		validate();
	}
};
/// Exchange both sides' Cart receipts without a possibly allocating move.
inline void exchangeSides(std::array<State, 2> & target, std::array<State, 2> & source) noexcept
{
	for(std::size_t index = 0; index < target.size(); ++index)
		target[index].swap(source[index]);
}
}
