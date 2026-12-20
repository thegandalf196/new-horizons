/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include <cstdint>
#include <optional>

VCMI_LIB_NAMESPACE_BEGIN

struct Bonus;

namespace battle
{
class Unit;
}

/// Rule values of the Handling of Hazardous Beasts abilities that more than one site reads:
/// the server, the engagement walk and the AI ask here, so they cannot disagree.
namespace hazardousBeasts
{
/// A body of flesh: not undead, non-living, mechanical or a war machine.
DLL_LINKAGE bool livingBody(const battle::Unit & unit);
/// What Cannibalism eats and Parasitism infests: a living body that is neither summoned nor a clone.
DLL_LINKAGE bool organic(const battle::Unit & unit);

/// Death Incarnate: +2% damage per creature the stare kills, up to +40%, for the battle.
inline constexpr int32_t DEATH_INCARNATE_PERMILLE_PER_KILL = 20;
inline constexpr int32_t DEATH_INCARNATE_CAP_PERMILLE = 400;

/// Premium the unit already holds from Death Incarnate, in permille.
DLL_LINKAGE int32_t deathIncarnatePermille(const battle::Unit & unit);
/// The battle-long GENERAL_DAMAGE_PREMY_PERMILLE record, carrying the new running total, that a
/// stare killing `killed` creatures adds to `actor`; none without the ability, kills or room.
DLL_LINKAGE std::optional<Bonus> deathIncarnateGain(const battle::Unit & actor, int64_t killed);

/// Living Stone: creatures of the petrified target that die at once,
/// min(floor(Basilisks x 8 x potency / 100 / target Health), ceil(20% of the target)), and one
/// creature always stays, petrified.
inline constexpr int32_t LIVING_STONE_HEALTH_PER_BASILISK = 8;
inline constexpr int32_t LIVING_STONE_CAP_PERCENT = 20;
/// 0 for a target that is not living (Living Stone needs flesh to turn to stone).
DLL_LINKAGE int64_t livingStoneKills(const battle::Unit & basilisks, const battle::Unit & target);
/// The Health that kills exactly `kills` creatures of `target`, its wounded top one included.
DLL_LINKAGE int64_t livingStoneHealth(const battle::Unit & target, int64_t kills);
}

VCMI_LIB_NAMESPACE_END
