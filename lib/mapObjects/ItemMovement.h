/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../constants/EntityIdentifiers.h"

class CGHeroInstance;

/// The Movement that worn items added when the hero's day began.
struct DLL_LINKAGE ItemMovement
{
	/// Whether the day began at sea: land and sea Movement are different bonuses.
	bool sea = false;
	std::map<ArtifactID, int32_t> given;

	template <typename Handler> void serialize(Handler & h)
	{
		h & sea;
		h & given;
	}
};

/// Movement follows the rule of Mana. An item adds it with the morning's refill. Taking the item
/// off removes what is left of that amount at once, and putting it on again restores nothing.
namespace newHorizonsItemMovement
{
/// What every worn item adds to the hero's daily Movement now.
DLL_LINKAGE std::map<ArtifactID, int32_t> added(const CGHeroInstance & hero, bool sea);
/// The record of a day that begins now.
DLL_LINKAGE ItemMovement recordOfDay(const CGHeroInstance & hero);
/// The Movement the hero loses by a change of items. `before` is what the items added before the
/// change. A new item covers the loss of an old one only within the same change; `day` then names it.
DLL_LINKAGE int32_t settle(ItemMovement & day, const std::map<ArtifactID, int32_t> & before,
	const std::map<ArtifactID, int32_t> & after);

/// What taking this worn item off would cost right now.
DLL_LINKAGE int32_t movementCostOfRemoval(const CGHeroInstance & hero, ArtifactPosition slot);
DLL_LINKAGE int32_t manaCostOfRemoval(const CGHeroInstance & hero, ArtifactPosition slot);
}
