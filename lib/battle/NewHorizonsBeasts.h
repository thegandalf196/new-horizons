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
/// Death Incarnate: +2% damage per creature the stare kills, up to +40%, for the battle.
inline constexpr int32_t DEATH_INCARNATE_PERMILLE_PER_KILL = 20;
inline constexpr int32_t DEATH_INCARNATE_CAP_PERMILLE = 400;

/// Premium the unit already holds from Death Incarnate, in permille.
DLL_LINKAGE int32_t deathIncarnatePermille(const battle::Unit & unit);
/// The battle-long GENERAL_DAMAGE_PREMY_PERMILLE record, carrying the new running total, that a
/// stare killing `killed` creatures adds to `actor`; none without the ability, kills or room.
DLL_LINKAGE std::optional<Bonus> deathIncarnateGain(const battle::Unit & actor, int64_t killed);
}

VCMI_LIB_NAMESPACE_END
