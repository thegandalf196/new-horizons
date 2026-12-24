/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../constants/EntityIdentifiers.h"
#include "../../networkPacks/ArtifactLocation.h"

class CArtifactInstance;
class CArtifactSet;

/// The two outfits of a hero. The hero wears one of them; the other is remembered as the exact items
/// in their places, not as kinds of items. Until the first switch both are the same.
struct DLL_LINKAGE HeroOutfits
{
	using Items = std::map<ArtifactPosition, ArtifactInstanceID>;

	bool secondWorn = false;
	/// The outfit that is not worn. Without it, that outfit is a copy of what the hero wears.
	std::optional<Items> other;

	/// "I" or "II".
	static std::string name(bool second);

	template <typename Handler> void serialize(Handler & h)
	{
		h & secondWorn;
		h & other;
	}
};

namespace newHorizonsOutfits
{
/// The places that an outfit covers: all worn ones except the spell book and the war machines.
DLL_LINKAGE HeroOutfits::Items wornNow(const CArtifactSet & items);

/// Everything that dressing a hero needs, decided before anything moves.
struct DLL_LINKAGE Plan
{
	std::vector<MoveArtifactInfo> moves;
	/// Items that the hero no longer has, or has only as a part of another item.
	int missing = 0;
	/// Items that the hero has, but that found no free place. They are in the backpack.
	int unplaced = 0;
	/// Items in the backpack afterwards.
	size_t backpackSize = 0;
};

/// Dresses the bearer in exactly these items. An assembled item goes on first, because it also takes
/// the places of its parts; one that is worn already stays where it is. An item whose place is taken
/// goes to another place that accepts it, or to the backpack. All other worn items come off.
DLL_LINKAGE Plan plan(const CArtifactSet & bearer, const HeroOutfits::Items & wanted);
/// The same for kinds of items: any item of the kind will do, preferably the one in place already.
DLL_LINKAGE Plan planKinds(const CArtifactSet & bearer, const std::map<ArtifactPosition, ArtifactID> & wanted);
}
