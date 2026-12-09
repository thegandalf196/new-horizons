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
/// Standing Cart contributions to one friendly creature stack (live queries, never bonuses).
struct UnitPassives
{
	/// Royal Supply Wagon: Speed, also Initiative once (through Speed, or flat for an explicit Initiative base).
	int speed = 0;
	/// Muster Drum: Creature Attack in the current round.
	int attack = 0;
	/// Elemental Prism: share of a friendly Elemental's vulnerability bonus damage suppressed.
	int vulnerabilitySuppressionBasisPoints = 0;
	/// Umbral Obelisk: Medusa / Medusa Queen replaces its shot with a ranged gaze (no ammo).
	bool obeliskRangedGaze = false;
};
struct State
{
	/// Soul Reliquary: enemy creatures killed while it stood, and the hero's battle-start Spell Power.
	int32_t reliquarySouls = 0;
	int32_t reliquaryBaseSpellPower = 0;
	// Quartermaster format: the retired Supply Line's second Quiver shot and
	// Capacitor refund (inert, kept for the format), the first Ballista hit (Mana Bolts, Spell Conduit), the round of a
	// pending Spell Conduit reduction (-1 once spent) and Arcane Volley.
	int supplyLineQuiverRound = -1;
	int supplyLineCapacitorRound = -1;
	int ballistaHitRound = -1;
	int conduitRound = -1;
	int volleyRound = -1;
	bool operator==(const State &) const = default;
	void validate() const
	{
		if(supplyLineQuiverRound < -1 || supplyLineCapacitorRound < -1
			|| ballistaHitRound < -1 || conduitRound < -1 || volleyRound < -1)
			throw std::runtime_error("Invalid supply equipment round receipt");
		if(reliquarySouls < 0 || reliquaryBaseSpellPower < 0)
			throw std::runtime_error("Invalid Soul Reliquary state");
	}
	bool quartermasterEmpty() const
	{
		return supplyLineQuiverRound == -1 && supplyLineCapacitorRound == -1 && ballistaHitRound == -1
			&& conduitRound == -1 && volleyRound == -1;
	}
	bool reliquaryEmpty() const { return reliquarySouls == 0 && reliquaryBaseSpellPower == 0; }
	bool empty() const { return reliquaryEmpty() && quartermasterEmpty(); }
	void swap(State & other) noexcept
	{
		std::swap(reliquarySouls, other.reliquarySouls);
		std::swap(reliquaryBaseSpellPower, other.reliquaryBaseSpellPower);
		std::swap(supplyLineQuiverRound, other.supplyLineQuiverRound);
		std::swap(supplyLineCapacitorRound, other.supplyLineCapacitorRound);
		std::swap(ballistaHitRound, other.ballistaHitRound);
		std::swap(conduitRound, other.conduitRound);
		std::swap(volleyRound, other.volleyRound);
	}
	template <typename Handler> void serialize(Handler & h)
	{
		if(h.hasFeature(Handler::Version::NEW_HORIZONS_STANDING_CART_EFFECTS))
		{
			h & reliquarySouls & reliquaryBaseSpellPower;
			h & supplyLineQuiverRound & supplyLineCapacitorRound & ballistaHitRound & conduitRound & volleyRound;
			validate();
			return;
		}
		if(h.saving && !reliquaryEmpty())
			throw std::runtime_error("Cannot discard Soul Reliquary state");
		// Retired passive Cart receipts (Quiver and Capacitor rounds, restored Reliquary victims) are read and discarded.
		int legacyQuiverRound = -1;
		int legacyCapacitorRound = -1;
		std::set<uint32_t> legacyHarvestedUnits;
		h & legacyQuiverRound & legacyCapacitorRound & legacyHarvestedUnits;
		if(h.hasFeature(Handler::Version::NEW_HORIZONS_QUARTERMASTER))
			h & supplyLineQuiverRound & supplyLineCapacitorRound & ballistaHitRound & conduitRound & volleyRound;
		else if(h.saving && !quartermasterEmpty())
			throw std::runtime_error("Cannot discard Quartermaster and Ballista perk receipts");
		else if(!h.saving)
			supplyLineQuiverRound = supplyLineCapacitorRound = ballistaHitRound = conduitRound = volleyRound = -1;
		if(!h.saving)
			reliquarySouls = reliquaryBaseSpellPower = 0;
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
