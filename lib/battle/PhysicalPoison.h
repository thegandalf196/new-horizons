/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include <cstdint>

namespace battle
{
class CUnitState;
}

/// Stored physical Poison: a base damage that ticks at the poisoned unit's next three real
/// activations for 1x, 1.5x and 2x the base. Creature stings, Poison cart effects and poison
/// spells apply it; Cure removes it.
namespace physicalPoison
{
/// The base damage a poison applied from `actualHealthLoss` carries: a quarter, at least 1.
DLL_LINKAGE int64_t baseFromHealthLoss(int64_t actualHealthLoss);
/// Applies a poison of `baseDamage`; a weaker one than the unit carries is ignored.
/// Returns whether it took hold.
DLL_LINKAGE bool apply(battle::CUnitState * target, int64_t baseDamage, int32_t sourceStackId);
/// What the unit's poison deals at its next tick; 0 without poison.
DLL_LINKAGE int64_t tickDamage(const battle::CUnitState * target);
/// Spends one tick; the poison ends after its last.
DLL_LINKAGE void advance(battle::CUnitState * target);
DLL_LINKAGE void clear(battle::CUnitState * target);
}
