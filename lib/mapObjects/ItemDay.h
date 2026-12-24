/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../constants/EntityIdentifiers.h"

class CGHeroInstance;

/// What worn items did for the hero today: how much of the Movement the hero has now comes from
/// each of them, and which of them were worn when the day began.
struct DLL_LINKAGE ItemDay
{
	/// Whether it was sea Movement: land and sea Movement are different bonuses.
	bool sea = false;
	std::map<ArtifactID, int32_t> given;
	/// Items worn at dawn, parts of assembled ones included. Without it, all items worn now count.
	std::optional<std::set<ArtifactID>> worn;

	template <typename Handler> void serialize(Handler & h)
	{
		h & sea;
		h & given;
		if(h.hasFeature(Handler::Version::NEW_HORIZONS_OUTFITS))
			h & worn;
		else if(!h.saving)
			worn.reset();
	}
};

/// Movement follows the rule of Mana. An item adds it with a refill. Taking the item
/// off removes what is left of that amount at once, and putting it on again restores nothing.
///
/// An effect on the map that is no amount, such as sight, counts only if the item was worn when the
/// day began and is worn now. Taking it off and putting it on again changes nothing.
namespace newHorizonsItemDay
{
/// The types of all worn items and of the parts inside assembled ones.
DLL_LINKAGE std::set<ArtifactID> wornItems(const CGHeroInstance & hero);
/// Whether this worn item joined after dawn, so that its effect on the map begins tomorrow.
DLL_LINKAGE bool beginsTomorrow(const CGHeroInstance & hero, ArtifactID item);
/// Whether the item in this slot has an effect on the map that begins tomorrow.
DLL_LINKAGE bool slotBeginsTomorrow(const CGHeroInstance & hero, ArtifactPosition slot);
/// A day begins: notes the items worn now, and their Movement as recordRefill does.
DLL_LINKAGE void beginDay(CGHeroInstance & hero);
/// Daily Movement of worn items that gave the hero none of it today.
DLL_LINKAGE int32_t idleMovement(const CGHeroInstance & hero);

/// What every worn item adds to the hero's daily Movement now.
DLL_LINKAGE std::map<ArtifactID, int32_t> added(const CGHeroInstance & hero, bool sea);
/// The record of a hero whose whole daily Movement was refilled with the items worn now.
DLL_LINKAGE ItemDay recordOfDay(const CGHeroInstance & hero);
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
DLL_LINKAGE int32_t settle(ItemDay & day, const std::map<ArtifactID, int32_t> & before,
	const std::map<ArtifactID, int32_t> & after);

/// What taking this worn item off would cost right now.
DLL_LINKAGE int32_t movementCostOfRemoval(const CGHeroInstance & hero, ArtifactPosition slot);
DLL_LINKAGE int32_t manaCostOfRemoval(const CGHeroInstance & hero, ArtifactPosition slot);
}
