/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../lib/battle/BattleHex.h"
#include <array>
#include <bitset>
#include <cstdint>
#include <utility>
#include <vector>

VCMI_LIB_NAMESPACE_BEGIN
class CPlayerBattleCallback;
struct ReachabilityInfo;
namespace battle { class Unit; }
VCMI_LIB_NAMESPACE_END

namespace horizonsCombat
{
/// What the attacks of opportunity on the way to a hex are expected to cost the mover.
struct OpportunityToll
{
	/// The health lost on the way, as its AI value.
	double value = 0;
	/// The share of the stack still standing when it gets there; 0 when it is expected to fall on the way.
	double arriving = 1;
};

/// Prices, for one activation, the way the server walks the mover to each hex: every step out
/// of an enemy's reach draws that enemy's strike once (newHorizonsOpportunityAttack). A walker
/// follows its predecessor chain; a flyer is struck only where it takes off. The strikes at a
/// hex and each enemy's blow are found once and shared by every hex the choice loop asks about.
class OpportunityTolls
{
public:
	/// The reachability must be the mover's own, from where it stands, and outlive this object.
	OpportunityTolls(const CPlayerBattleCallback & battle, const battle::Unit & mover, const ReachabilityInfo & reach);

	const OpportunityToll & to(BattleHex destination);

private:
	using Strike = std::pair<uint32_t, int64_t>; // the striking unit and the health its blow takes

	struct Way
	{
		bool known = false;
		int64_t lost = 0;
		std::vector<uint32_t> struck;
		OpportunityToll toll;
	};

	const std::vector<Strike> & strikesOnLeaving(BattleHex from, BattleHex next);
	int64_t blow(const battle::Unit & enemy);
	const Way & way(BattleHex destination);
	bool crossesAnotherUnit(BattleHex destination) const;
	OpportunityToll price(int64_t lost) const;

	const CPlayerBattleCallback & battle;
	const battle::Unit & mover;
	const ReachabilityInfo & reach;
	/// Nothing can strike: the mover ignores these attacks, or sheds its tail at the first one.
	bool free = false;
	/// Veiled Movement: a way that crosses another unit draws nothing.
	bool freeAcrossUnits = false;
	/// Hexes beside some other unit; a strike can only come where the mover touches one.
	std::bitset<GameConstants::BFIELD_SIZE> contact;
	std::array<std::vector<Strike>, GameConstants::BFIELD_SIZE> strikes;
	std::bitset<GameConstants::BFIELD_SIZE> strikesKnown;
	std::vector<Strike> blows;
	std::array<Way, GameConstants::BFIELD_SIZE> ways;
	const OpportunityToll nothing;
};
}
