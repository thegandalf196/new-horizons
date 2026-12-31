/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../bonuses/BonusCustomTypes.h"
#include "../constants/EntityIdentifiers.h"
#include <optional>
class CGHeroInstance;

/// An item that opens one combat spell each week. All spells of its levels follow each other in an
/// order that belongs to the game: it is the same for every hero, and loading a save cannot change it.
namespace itemGrimoire
{
/// The spell of this week, or of the week that begins `weeksAhead` weeks later; none without such an item.
DLL_LINKAGE SpellID openSpell(const CGHeroInstance & hero, int32_t weeksAhead = 0);
/// The item, if it lets the hero cast this spell now.
DLL_LINKAGE std::optional<BonusSourceID> sourceOf(const CGHeroInstance & hero, const SpellID & spell);
}
