/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../lib/battle/BattleHex.h"
#include <array>
#include <cstdint>

VCMI_LIB_NAMESPACE_BEGIN
class CPlayerBattleCallback;
struct ReachabilityInfo;
namespace battle { class Unit; }
VCMI_LIB_NAMESPACE_END

namespace horizonsCombat
{
/// Prices visible battlefield hazards (moats, Fire Walls, visible Land Mines and Quicksand)
/// along the reachability path to a destination hex.
/// Hidden enemy traps are ignored. Flyers only pay for hazards on their landing footprint.
class PathHazards
{
public:
	/// Both battle and reach must outlive this object.
	PathHazards(const CPlayerBattleCallback & battle, const battle::Unit & mover, const ReachabilityInfo & reach);

	/// Estimated AI value cost of hazards entered on the way to destination (0 if safe).
	double to(BattleHex destination) const;

	/// True when the path to destination enters or lands on any known hazard.
	bool entersHazard(BattleHex destination) const { return to(destination) > 0.0; }

private:
	double hexPenalty(BattleHex hex) const;

	const battle::Unit & mover;
	const ReachabilityInfo & reach;
	double armyValue = 0.0;
	std::array<double, GameConstants::BFIELD_SIZE> tileCost{};
};
}
