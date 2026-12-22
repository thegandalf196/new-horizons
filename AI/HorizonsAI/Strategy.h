/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/int3.h"
#include "../../lib/constants/EntityIdentifiers.h"
#include "ArmyRefit.h"
#include "Regions.h"
#include "RouteBook.h"
#include "Threats.h"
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

/// Something the player as a whole wants, whichever hero carries it out.
struct Goal
{
	enum class Kind { OPEN_BLOCKER, TAKE_TOWN, HOLD_TOWN };
	enum class Status
	{
		ACCEPTED,       ///< the strongest hero has the power it requires
		SHORT_OF_POWER,
		NEEDS_KEY,      ///< `awaited` is the colour of the tent, or -1 for a quest
		BEHIND_BLOCKER, ///< `awaited` is the blocker on the way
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
	bool operator==(const Goal &) const = default;
};
/// One word for the goal's status, the key idle hero-turns are counted by.
DLL_LINKAGE std::string reason(const Goal & goal);
DLL_LINKAGE std::string describe(const Goal & goal);
/// Power a fight requires before a goal accepts it: the largest guard its visible number allows, with
/// a margin, and never less than twice the expected one.
DLL_LINKAGE double requiredPower(double expected, double largest, double margin);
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
	/// What a hero's army would gain from the troops an own town holds or sells.
	double refitGain(CCallback & cb, const CGTownInstance & town, const CGHeroInstance & hero) const { return refitLedger.gain(cb, town, hero); }
	/// Where the hero can walk from here, worked out once until the next command changes the map.
	const CPathsInfo & routes(CCallback & cb, const CGHeroInstance & hero) const { return routeBook.of(cb, hero); }
	void forgetRoutes() { routeBook.clear(); }
	/// Most valuable first.
	const std::vector<Goal> & goals() const { return wanted; }
	/// The goal that sends a hero to this object from outside: a blocker or a foreign town.
	const Goal * goalFor(ObjectInstanceID target) const;
	/// Whether this hero alone has the power an unlocked goal requires.
	static bool within(const Goal & goal, double power);
	const std::optional<Gathering> & gathering() const { return gather; }
	bool shortOfPower() const;
	/// Worth of the locks a keymaster's tent opens for a player who has not visited it.
	double keyWorth(const CGObjectInstance & tent) const;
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
	std::map<int,double> keys;
	std::optional<Gathering> gather;
	KnownMap known{int3(0, 0, 0)};
	Threats danger;
	std::vector<int64_t> enemies, towns; ///< what the threats were last worked out for
	mutable RefitLedger refitLedger;
	mutable RouteBook routeBook;
	int reported = 0; ///< day on which the refused goals were last written to the log

	void remember(CCallback & cb);
	void planDefence(CCallback & cb);
	void planGathering(CCallback & cb);
};
}
