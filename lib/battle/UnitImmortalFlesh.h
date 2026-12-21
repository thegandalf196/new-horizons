/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include <cstdint>

VCMI_LIB_NAMESPACE_BEGIN

namespace battle
{
class Unit;
struct DamageContext;
}

/// Immortal Flesh, the Expert ability of Handling of Hazardous Beasts (Hydras and Chaos Hydras).
///
/// After each instance of damage the topmost surviving creature heals to full Health; fallen
/// creatures stay dead. Damage that kills none is undone, and only the part that kills makes
/// progress. CUnitState::damageInternal asks this once, after the creatures took the damage, so
/// the server, its packets, the engagement walk and the AI forecast all agree.
namespace immortalFlesh
{
/// Health to give back to `unit` after it lost `creatureHealthLost` in one instance of damage:
/// what its top creature now lacks (`topCreatureMissing`, read from its health ledger so a
/// changed per-creature capacity heals only that creature), but never more than this instance
/// took. 0 without the ability, when it died, lost nothing, or the damage was a Health cost it
/// paid.
DLL_LINKAGE int64_t restoration(const battle::Unit & unit, int64_t creatureHealthLost, int64_t topCreatureMissing,
	const battle::DamageContext * context);
}

VCMI_LIB_NAMESPACE_END
