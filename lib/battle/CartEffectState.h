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
	/// Quartermaster Supply Line: standing benefits gain 25% of their value.
	bool supplyLine = false;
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
	// Quartermaster format: Supply Line's second Quiver shot and Capacitor
	// refund, the first Ballista hit (Mana Bolts, Spell Conduit), the round of a
	// pending Spell Conduit reduction (-1 once spent) and Arcane Volley.
	int supplyLineQuiverRound = -1;
	int supplyLineCapacitorRound = -1;
	int ballistaHitRound = -1;
	int conduitRound = -1;
	int volleyRound = -1;
	bool operator==(const State &) const = default;
	void validate() const
	{
		if(quiverRound < -1 || capacitorRound < -1 || supplyLineQuiverRound < -1 || supplyLineCapacitorRound < -1
			|| ballistaHitRound < -1 || conduitRound < -1 || volleyRound < -1)
			throw std::runtime_error("Invalid supply equipment round receipt");
	}
	bool quartermasterEmpty() const
	{
		return supplyLineQuiverRound == -1 && supplyLineCapacitorRound == -1 && ballistaHitRound == -1
			&& conduitRound == -1 && volleyRound == -1;
	}
	bool empty() const { return quiverRound == -1 && capacitorRound == -1 && harvestedUnits.empty() && quartermasterEmpty(); }
	// Storage exchange: associative-container moves may allocate on MSVC.
	void swap(State & other) noexcept
	{
		std::swap(quiverRound, other.quiverRound);
		std::swap(capacitorRound, other.capacitorRound);
		std::swap(supplyLineQuiverRound, other.supplyLineQuiverRound);
		std::swap(supplyLineCapacitorRound, other.supplyLineCapacitorRound);
		std::swap(ballistaHitRound, other.ballistaHitRound);
		std::swap(conduitRound, other.conduitRound);
		std::swap(volleyRound, other.volleyRound);
		static_assert(noexcept(harvestedUnits.swap(other.harvestedUnits)));
		harvestedUnits.swap(other.harvestedUnits);
	}
	template <typename Handler> void serialize(Handler & h)
	{
		h & quiverRound & capacitorRound & harvestedUnits;
		if(h.hasFeature(Handler::Version::NEW_HORIZONS_QUARTERMASTER))
			h & supplyLineQuiverRound & supplyLineCapacitorRound & ballistaHitRound & conduitRound & volleyRound;
		else if(h.saving && !quartermasterEmpty())
			throw std::runtime_error("Cannot discard Quartermaster and Ballista perk receipts");
		else if(!h.saving)
			supplyLineQuiverRound = supplyLineCapacitorRound = ballistaHitRound = conduitRound = volleyRound = -1;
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
