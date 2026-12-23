/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../constants/EntityIdentifiers.h"

class CGHeroInstance;

/// How much of the Movement the hero has now comes from each worn item.
struct DLL_LINKAGE ItemMovement
{
	/// Whether it was sea Movement: land and sea Movement are different bonuses.
	bool sea = false;
	std::map<ArtifactID, int32_t> given;

	template <typename Handler> void serialize(Handler & h)
	{
		h & sea;
		h & given;
	}
};

/// Movement follows the rule of Mana. An item adds it with a refill. Taking the item
/// off removes what is left of that amount at once, and putting it on again restores nothing.
namespace newHorizonsItemMovement
{
/// What every worn item adds to the hero's daily Movement now.
DLL_LINKAGE std::map<ArtifactID, int32_t> added(const CGHeroInstance & hero, bool sea);
/// The record of a hero whose whole daily Movement was refilled with the items worn now.
DLL_LINKAGE ItemMovement recordOfDay(const CGHeroInstance & hero);
/// Writes the hero's record anew for the Movement that the hero has now. Every place that sets or
/// rescales Movement from a daily limit calls this afterwards: the morning's refill, a refill
/// during the day, boarding and landing, and the refill in the tavern. Each item then accounts
/// for its part of the daily limit, in the proportion of that limit that the hero has.
DLL_LINKAGE void recordRefill(CGHeroInstance & hero);
/// Movement that no daily limit measures was added to the `before` that the hero had. The items
/// account for no more than what was left of theirs.
DLL_LINKAGE void recordGift(CGHeroInstance & hero, int32_t before);
/// The Movement the hero loses by a change of items. `before` is what the items added before the
/// change. A new item covers the loss of an old one only within the same change; `day` then names it.
DLL_LINKAGE int32_t settle(ItemMovement & day, const std::map<ArtifactID, int32_t> & before,
	const std::map<ArtifactID, int32_t> & after);

/// What taking this worn item off would cost right now.
DLL_LINKAGE int32_t movementCostOfRemoval(const CGHeroInstance & hero, ArtifactPosition slot);
DLL_LINKAGE int32_t manaCostOfRemoval(const CGHeroInstance & hero, ArtifactPosition slot);
}
