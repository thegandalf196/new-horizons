/*
 * BattleStalemate.h, part of VCMI / New Horizons
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#pragma once

#include <array>
#include <cstdint>
#include <vector>

class CBattleInfoCallback;

/// Round limit for battles that make no progress (owner decision, 30 November 2026).
/// A full round makes progress when a stack is destroyed or either side's total creature
/// health falls at least 1% below its lowest so far in the battle. After ROUND_LIMIT rounds in
/// a row without progress the attacker is forced to retreat; both sides are warned from
/// WARNING_FROM stalled rounds. The authority counts; the state is saved with the battle.
namespace battleStalemate
{
inline constexpr int32_t ROUND_LIMIT = 30;
inline constexpr int32_t WARNING_FROM = 25;

struct DLL_LINKAGE State
{
	bool started = false;
	int32_t stalledRounds = 0;
	/// Lowest total creature health of each side so far; progress does not raise it.
	std::array<int64_t, 2> lowestHealth{0, 0};
	/// Units alive at the last round boundary, sorted.
	std::vector<uint32_t> livingUnits;

	bool operator==(const State &) const = default;
	void validate() const;
	template <typename Handler> void serialize(Handler & h)
	{
		h & started;
		h & stalledRounds;
		h & lowestHealth;
		h & livingUnits;
		if(!h.saving)
			validate();
	}
};

struct DLL_LINKAGE Observation
{
	std::array<int64_t, 2> creatureHealth{0, 0};
	std::vector<uint32_t> livingUnits;
};

/// Health of living creature stacks (war machines and turrets excluded) and every living unit.
DLL_LINKAGE Observation observe(const CBattleInfoCallback & battle);
/// A new window starting from the observed battle.
DLL_LINKAGE State begin(const Observation & now);
/// The state after one more completed round.
DLL_LINKAGE State afterRound(const State & window, const Observation & now);
DLL_LINKAGE bool warns(const State & state);
DLL_LINKAGE bool expired(const State & state);
DLL_LINKAGE int32_t roundsLeft(const State & state);
}
