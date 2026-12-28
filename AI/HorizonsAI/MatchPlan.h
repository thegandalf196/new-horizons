/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/constants/EntityIdentifiers.h"
#include "../../lib/int3.h"
#include <optional>

class CCallback;
class CGHeroInstance;
class CGObjectInstance;
class CGTownInstance;

namespace horizons
{
class Strategy;
struct PlayLevel;

/// What the rules of Tournament mode change in a player's decisions. There is none while the mode is off, and then
/// everything is weighed as in any other match. The numbers are the "tournament" settings of adventure.json.
///
/// A scheduled fight costs nothing: both sides are restored after it. So the army on the morning of a fight is what
/// counts, and what pays later than the last fight does not. A beaten hero costs the match, or, where heroes return from
/// neutral troops, the army: shortly before a fight that is nearly the same.
class DLL_LINKAGE MatchPlan
{
	int today = 0, fightDay = 0, lastDay = 0;
	bool ahead = false;
	bool heroReturns = false;
	PlayerColor rival = PlayerColor::NEUTRAL;
	const PlayLevel * level = nullptr; ///< of this side; set whenever there is a plan
public:
	static std::optional<MatchPlan> read(const CCallback & cb);

	/// Days this side can still act before the next fight, today included.
	int daysToFight() const { return fightDay - today; }
	int daysToLastFight() const { return lastDay - today; }

	/// The share of the hero's power a guard, or the rival's hero, may have at most. A forecast is least certain for a small `army`.
	double acceptRatio(double army, bool rivalHero) const;
	double caution() const;
	/// Share of its worth that something paying evenly over so many days keeps until the last fight.
	double payoff(double days) const;
	double weigh(MapObjectID type) const;
	bool isRival(PlayerColor player) const { return player == rival; }
	/// Whether the rival's hero stands there: beating it wins the match.
	bool holdsRivalHero(CCallback & cb, const CGObjectInstance & place) const;
	/// The towns spend on troops before anything else: a fight is near.
	bool troopsFirst() const;
	int buildingPriority(BuildingID id, bool towardsHall, int usual) const;
	bool hallPays() const;

	struct Stop
	{
		const CGTownInstance * town = nullptr;
		bool stay = false; ///< the hero is there and spends the night
	};
	/// The own town the hero has to go to now, to have the troops of its towns and full spell points by the next fight.
	/// With an `errand`, also when the hero would come back from there too late.
	std::optional<Stop> muster(CCallback & cb, const CGHeroInstance & hero, const Strategy & strategy, std::optional<int3> errand = {}) const;
	/// One line for the log: what the hero brings and what waits for it in the towns.
	void report(CCallback & cb, const Strategy & strategy) const;
};
}
