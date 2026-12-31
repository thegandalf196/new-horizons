/*
 * HeroSightings.h, part of New Horizons
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#pragma once

#include "../constants/EntityIdentifiers.h"
#include "../int3.h"

class CGameState;
class CGHeroInstance;
struct CPackForClient;

/// Where and how a team last saw a rival hero who is out of its sight now. It holds only what the picture on
/// the map and an ordinary look at the hero tell.
struct DLL_LINKAGE HeroSighting
{
	/// Kinds of creatures with the number of the word for their quantity, as in ArmyDescriptor. Empty when
	/// the hero was in disguise.
	using Army = std::map<SlotID, std::pair<CreatureID, int32_t>>;

	HeroTypeID hero;
	PlayerColor owner = PlayerColor::NEUTRAL;
	int3 place; ///< the tile where the hero stood
	int32_t day = 0;
	uint8_t direction = 0; ///< CGHeroInstance::moveDir
	BoatId boat = BoatId::NONE; ///< the kind of boat, for a hero aboard
	Army army;

	/// Estimate from the words for the quantities; 0 when nothing is known.
	uint64_t getStrength() const;

	template <typename Handler> void serialize(Handler & h)
	{
		h & hero;
		h & owner;
		h & place;
		h & day;
		h & direction;
		h & boat;
		h & army;
	}
};

/// The last sightings of every team while SightWatch conceals. Followed after every pack by the simulation and
/// the client alike, and saved with the game. See docs/developers/Fog_Of_War.md.
class DLL_LINKAGE HeroSightings
{
public:
	using Sightings = std::map<ObjectInstanceID, HeroSighting>;
	/// A sighting older than this many days says nothing any more.
	static constexpr int LAST_DAYS = 7;

	/// Begin with what a save has brought.
	void start(const CGameState & gs);
	/// After a pack, with SightWatch already up to date and not yet settled.
	void follow(const CGameState & gs, const CPackForClient & pack);

	/// Rival heroes the team once saw and does not see now.
	const Sightings & of(TeamID team) const;
	/// Another number after every change.
	uint64_t getRevision() const { return revision; }

	template <typename Handler> void serialize(Handler & h) { h & sightings; }

private:
	using InView = std::map<ObjectInstanceID, int3>;
	/// A player's hero on the map, outside any garrison.
	struct Traveller
	{
		ObjectInstanceID id;
		TeamID team;
		int3 place;

		bool operator==(const Traveller & other) const = default;
	};

	static std::vector<Traveller> findTravellers(const CGameState & gs);
	InView rivalsInView(const CGameState & gs, TeamID team) const;
	static HeroSighting look(const CGameState & gs, const CGHeroInstance & hero, const int3 & place);

	std::map<TeamID, Sightings> sightings;
	std::map<TeamID, InView> inView; ///< after the last pack
	/// What the view of the last pack was made of. As long as it stays, there is nothing to look for.
	std::vector<Traveller> travellers;
	uint64_t sightRevision = 0;
	uint32_t day = 0;
	uint64_t revision = 0;
};
