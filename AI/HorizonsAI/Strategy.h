/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/ResourceSet.h"
#include "../../lib/int3.h"
#include "../../lib/constants/EntityIdentifiers.h"
#include "ArmyRefit.h"
#include "MatchPlan.h"
#include "Regions.h"
#include "RouteBook.h"
#include "Threats.h"
#include "Voyages.h"
#include <map>
#include <optional>
#include <string>
#include <vector>

class CCallback;
class CGHeroInstance;
class CGObjectInstance;

namespace horizons
{
/// A governor standing in the town it stewards. It stays there until a goal calls it out.
bool governorAtHome(const CGHeroInstance & hero);
/// A governor at home with a project to work on. Its office and its income do not depend on where it
/// stands, so without a project it plans and gives its troops like any other hero.
bool keepsHome(CCallback & cb, const CGHeroInstance & hero);

/// Something the player as a whole wants, whichever hero carries it out.
struct Goal
{
	enum class Kind { OPEN_BLOCKER, TAKE_TOWN, HOLD_TOWN, DEFEAT_HERO };
	enum class Status
	{
		ACCEPTED,       ///< the strongest hero has the power it requires
		SHORT_OF_POWER,
		NEEDS_KEY,      ///< `awaited` is the colour of the tent, or -1 for a quest
		BEHIND_BLOCKER, ///< `awaited` is the blocker on the way
		NEEDS_BOAT,     ///< `awaited` is the yard to build it at
		NO_ROUTE,       ///< no known way by land
	};
	Kind kind = Kind::OPEN_BLOCKER;
	Status status = Status::NO_ROUTE;
	ObjectInstanceID target;
	int3 tile;
	double value = 0;    ///< what reaching it yields within the horizon, in creature AI value
	double required = 0; ///< fighting power it takes
	double held = 0;     ///< the carrier's power now
	ObjectInstanceID carrier;
	int awaited = -1;
	int3 key = int3(-1); ///< where the tent that opens the lock stands, once seen
	bool overdue = false; ///< accepted, if at all, only because it was refused for so long
	bool operator==(const Goal &) const = default;
};
/// One word for the goal's status, the key idle hero-turns are counted by.
DLL_LINKAGE std::string reason(const Goal & goal);
DLL_LINKAGE std::string describe(const Goal & goal);
/// Power a fight requires before a goal accepts it: the largest guard its visible number allows, with
/// a margin, and never less than a multiple of the expected one.
DLL_LINKAGE double requiredPower(double expected, double largest, double margin, double expectedMargin);
/// What a town taken now yields: its gold and its troops over the planning horizon.
double townWorth(CCallback & cb, const CGObjectInstance & town);

/// A goal the player's armies are too weak for one by one, but not together with the troops at hand.
struct Gathering
{
	Goal goal;
	double shortfall = 0; ///< army strength the carrier still lacks
};

/// The player's goals and what stands in their way. Rebuilt from the visible game state, so a loaded
/// game arrives at the same goals; only the days since a refusal are forgotten.
class DLL_LINKAGE Strategy
{
public:
	void reconsider(CCallback & cb);
	/// Looks at the enemy armies again when one appeared, moved or vanished or a town's garrison changed.
	void watch(CCallback & cb);
	const Threats & threats() const { return danger; }
	/// What Tournament mode changes, or nullptr while it is off.
	const MatchPlan * match() const { return tournament ? &*tournament : nullptr; }
	/// The share of the hero's power that a guard may have. `army` is the hero's fieldStrength().
	double acceptRatio(CCallback & cb, double army) const;
	/// And the defenders of this place, which may be another player's hero or town.
	double acceptRatio(CCallback & cb, double army, const CGObjectInstance & place) const;
	/// What a visit to an object of this type is worth in this match, as a multiple of its row.
	double weigh(MapObjectID type) const { return tournament ? tournament->weigh(type) : 1; }
	/// Troops waiting for a hero are worth no more than this to it.
	double troopLimit() const;
	/// What a hero's army would gain from the troops an own town holds or sells.
	double refitGain(CCallback & cb, const CGTownInstance & town, const CGHeroInstance & hero) const { return refitLedger.gain(cb, town, hero); }
	/// Where the hero can walk from here, worked out once until the next command changes the map.
	const CPathsInfo & routes(CCallback & cb, const CGHeroInstance & hero) const { return routeBook.of(cb, hero); }
	/// For readers that need only the way to one place, or how far it is: these look no further than they must.
	const CPathsInfo & routesToward(CCallback & cb, const CGHeroInstance & hero, const int3 & tile) const { return routeBook.toward(cb, hero, tile); }
	double daysTo(CCallback & cb, const CGHeroInstance & hero, const int3 & tile, double limit = RouteBook::unreachable) const { return routeBook.days(cb, hero, tile, limit); }
	void forgetRoutes() { routeBook.clear(); }
	/// Instead of forgetting them, after a command that left the map as it was.
	void recheckRoutes(CCallback & cb) { routeBook.recheck(cb); }
	/// Most valuable first.
	const std::vector<Goal> & goals() const { return wanted; }
	/// The goal that sends a hero to this object from outside: a blocker or a foreign town.
	const Goal * goalFor(ObjectInstanceID target) const;
	/// Whether this hero alone has the power an unlocked goal requires.
	static bool within(const Goal & goal, double power);
	const std::optional<Gathering> & gathering() const { return gather; }
	bool shortOfPower() const;
	/// Whether the player knows a town it could take, behind a blocker or not.
	bool knowsTown() const;
	/// Whether the treasury pays the price without the gold saved for the next hall.
	bool affords(CCallback & cb, const ResourceSet & price) const;
	void saveForHall(int gold) { savings = gold; }
	/// The hero in the field who may command the largest army. Its level raises that limit, so
	/// experience counts in full for this hero and at a share for the others.
	ObjectInstanceID leader() const { return leading; }
	double experienceWorth(const CGHeroInstance & hero) const;
	/// Whether this is the leading hero, the strongest one or the one appointed to a second army.
	bool commands(const CGHeroInstance & hero) const;
	/// How much more army this hero should carry: without limit for the leading and the strongest one. Below
	/// zero it carries too much about, and leaves so much in a town.
	double troopRoom(CCallback & cb, const CGHeroInstance & hero) const;
	/// Worth of leaving what it carries too much in this town.
	double stationWorth(CCallback & cb, const CGHeroInstance & hero, const CGTownInstance & town) const;
	/// How far around an enemy this hero does not end its day, in days of the enemy's assumed walking.
	double caution(const CGHeroInstance & hero) const;
	/// Worth of looking around from this tile: a foreign town seen across unexplored land nearby.
	double leadWorth(const int3 & tile, int sight) const;
	/// Worth of the locks a keymaster's tent opens for a player who has not visited it.
	double keyWorth(const CGObjectInstance & tent) const;
	/// What taking a foreign town brings; more when its owner has little left to win it back with.
	double conquestWorth(CCallback & cb, const CGObjectInstance & town) const;
	/// What beating an enemy hero saves: a share of every own town it could take.
	double threatWorth(CCallback & cb, ObjectInstanceID enemy) const;
	/// Boats worth building, and what the one at this yard opens beyond its price; 0 when it is not wanted or affordable.
	const std::vector<Voyage> & voyages() const { return crossings; }
	double boatWorth(CCallback & cb, const CGHeroInstance & hero, ObjectInstanceID yard) const;
	/// What going aboard this empty boat opens; most of it for the army that can take what lies ahead.
	double boardingWorth(const CGHeroInstance & hero, ObjectInstanceID boat) const;
	/// What a hero at sea gives up by going ashore at this tile: all that the voyage still opens where the land is
	/// already open to the player's strongest army, nothing on a coast that the voyage was for.
	double landingCost(const CGHeroInstance & hero, const int3 & shore) const;
	/// Why a hero with nothing worth a move waits: the most valuable goal out of reach.
	const Goal * obstacle() const;

private:
	struct Refusal
	{
		int since = 0;
		double required = 0, held = 0;
	};
	std::vector<Goal> wanted;
	std::map<ObjectInstanceID,Refusal> refused;
	ObjectInstanceID leading, strong; ///< the largest command and the strongest army
	ObjectInstanceID second; ///< leads a second army once the towns hold enough troops the first one has no room for
	int savings = 0;
	std::map<int,double> keys;
	std::map<int3,double> leads; ///< edge of the land the player reaches -> worth of what lies across the fog
	std::map<ObjectInstanceID,bool> sealedTowns; ///< whether the map leaves no way to a town, by the towns asked about
	std::vector<Voyage> crossings;
	std::vector<bool> beachhead; ///< by tile: land the strongest army or a town of the player gets to
	double passageWorth(const CGHeroInstance & hero, const Voyage & voyage) const;
	std::optional<Gathering> gather;
	KnownMap known{int3(0, 0, 0)};
	Threats danger;
	std::optional<MatchPlan> tournament;
	std::vector<int64_t> enemies, towns; ///< what the threats were last worked out for
	mutable RefitLedger refitLedger;
	mutable RouteBook routeBook;
	int reported = 0; ///< day on which the refused goals were last written to the log

	/// Whether the goal was refused for so long that the expected guard decides, not the largest possible one.
	bool overdue(CCallback & cb, ObjectInstanceID target) const;
	bool outOfReach(CCallback & cb, const CGObjectInstance & town);
	void followLeads(CCallback & cb, const Regions & regions, const std::vector<const CGObjectInstance *> & visible, std::vector<double> & worth);
	void priceKeys(CCallback & cb, const Regions & regions, const std::vector<const CGObjectInstance *> & visible, std::vector<double> & worth);
	void appointSecond(CCallback & cb, const std::vector<const CGHeroInstance *> & heroes);
	void planCrossings(CCallback & cb, const Regions & regions, std::vector<double> & worth, const CGHeroInstance * carrier, double power);
	void remember(CCallback & cb);
	void planDefence(CCallback & cb);
	void planGathering(CCallback & cb);
};
}
