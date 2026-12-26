/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../bonuses/Bonus.h"

class IBonusBearer;

/// What all worn artifacts together add at most. The limit of Necromancy is in NecromancyItems.h.
namespace newHorizonsItemLimits
{
inline constexpr int MACHINE_RATING = 40; ///< Siege, and Supply on its own
inline constexpr int ELEMENT_DAMAGE_PERCENT = 60; ///< damage of the spells of one element

/// The rating from all sources, SIEGE_RATING or SUPPLY_RATING, with at most the limit from artifacts.
DLL_LINKAGE int machineRating(const IBonusBearer & bearer, BonusType type);
/// The damage of an element from all sources, with at most the limit from artifacts.
DLL_LINKAGE int elementDamage(const IBonusBearer & bearer, const BonusSubtypeID & element);
}
