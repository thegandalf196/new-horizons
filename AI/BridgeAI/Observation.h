/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "BridgeJson.h"

class CCallback;
class CGCreature;
class CGHeroInstance;
class CGObjectInstance;
class CGTownInstance;
class CGDwelling;
struct Component;

namespace bridge
{
/// Everything the controller learns about the world is read in Observation.cpp, through the
/// player's own callback. The rule: only what the interface would show this player.
class Observation
{
	CCallback & cb;
	struct Sighting { JsonNode view; int day; };
	std::map<ObjectInstanceID, Sighting> sightings;
	JsonNode player() const;
	JsonNode rivals();
public:
	explicit Observation(CCallback & callback) : cb(callback) {}
	/// The whole visible world: "player", "towns", "heroes", "objects" and "enemies", the last four
	/// keyed by object id so that two snapshots can be compared field by field.
	JsonNode snapshot();
	/// An enemy hero is known to have left the map.
	void forget(ObjectInstanceID id) { sightings.erase(id); }
	/// The match rules a controller must know, once per game.
	static JsonNode options(CCallback & cb);
};

/// An object the player can see now; anything else is refused with the same words, whether it
/// does not exist or is hidden.
const CGObjectInstance & visibleObject(CCallback & cb, ObjectInstanceID id);
const CGHeroInstance & ownHero(CCallback & cb, ObjectInstanceID id);
const CGTownInstance & ownTown(CCallback & cb, ObjectInstanceID id);
int3 visibleTile(CCallback & cb, const int3 & pos);

struct Strength { double low = 0, middle = 0, high = 0; };
/// AI value of the visible part of an army, from exact counts or the ends of its bands. Nullopt
/// when the interface shows no troops for this object.
std::optional<Strength> visibleStrength(CCallback & cb, const CGObjectInstance & object, const CGHeroInstance * observer);

std::string objectName(const CGObjectInstance & object);
JsonNode component(const Component & item);
JsonNode components(const std::vector<Component> & items);
JsonNode dwellingStock(CCallback & cb, const CGDwelling & dwelling);
/// Object ids of the heroes and towns another player owns and this player sees now.
std::set<ObjectInstanceID> visibleRivals(CCallback & cb);
/// The wandering monster that attacks whoever enters the tile, if the player can see it.
ObjectInstanceID guardOf(CCallback & cb, const int3 & pos);
}

namespace newHorizonsGovernors { enum class ProjectType : int8_t; }
namespace bridge
{
std::string projectKey(newHorizonsGovernors::ProjectType type);
}
