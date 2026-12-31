/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/int3.h"
#include "../../lib/constants/EntityIdentifiers.h"
#include <limits>
#include <map>
#include <set>
#include <string>
#include <vector>

class CCallback;
class CGHeroInstance;
class CGTownInstance;
class CFaction;
struct ArmyDescriptor;

namespace horizons
{
struct KnownMap;

inline constexpr int beyondReach = std::numeric_limits<int>::max();

/// The terrains, by number, an army pays the ordinary price for, judged by what a player is shown of it: the hero's
/// class and the kinds of its troops. Its skills and artifacts are its secret.
DLL_LINKAGE std::vector<bool> homeGround(const CFaction * faction, const ArmyDescriptor & army);

/// Movement an army needs over the known land to each tile, `beyondReach` where it exceeds the
/// allowance. Blockers stop it, and land the player cannot see is not guessed at. It also strikes
/// from the shore at a boat beside it, and an army at sea sails and strikes at the shore; neither
/// goes on from there the same day. An army whose `home` is empty is at home everywhere.
DLL_LINKAGE std::vector<int> marchCosts(const KnownMap & known, const int3 & from, int movement, const std::vector<bool> & home = {});

/// A visible enemy hero with the land it reaches in the next two turns.
struct Menace
{
	ObjectInstanceID hero;
	double strength = 0; ///< its visible army, at the planner's usual factor for the hero
	int march = 0; ///< movement it is assumed to have in a day
	std::vector<int> costs;

	bool reaches(size_t tile, double days = 1) const { return tile < costs.size() && costs[tile] <= days * march; }
};

/// An own town whose garrison would lose to an enemy that reaches it next turn. The last town is
/// looked after a day earlier: once the enemy is at the gate a hero in the field comes too late.
struct Invasion
{
	double priority = 0;
	double strength = 0; ///< of the strongest attacker
	std::set<ObjectInstanceID> attackers;
	/// The nearest hero whose army holds the town together with its garrison. For the last town
	/// the strongest hero when none suffices, for other towns NONE.
	ObjectInstanceID defender;
};

/// What the visible enemy armies can do next turn. Every rule about avoiding or meeting them asks here.
class DLL_LINKAGE Threats
{
public:
	/// Enemy heroes looked at, nearest to an own hero or town first, counting the days since they were seen.
	static constexpr size_t maximumMenaces = 16;

	/// Works out where the enemies in sight can go, and which towns they threaten.
	void reconsider(CCallback & cb, const KnownMap & known);
	/// Looks at the towns again without a new flood: enough when only a garrison or an own army changed.
	void reviewTowns(CCallback & cb);
	/// Changes whenever an enemy in sight does.
	static std::vector<int64_t> enemyOutlook(CCallback & cb);
	/// Changes, with an enemy in sight, whenever an own town, its garrison or an own army does.
	std::vector<int64_t> townOutlook(CCallback & cb) const;
	/// The strongest enemy that could beat an army of this power left on the tile overnight. In an own
	/// town, or one the hero is about to take, the garrison and the walls fight with it.
	const Menace * endangers(CCallback & cb, const int3 & tile, double power, double days = 1) const;
	/// Days until the first enemy that beats an army of this power gets to the tile, on open ground; two when none does sooner.
	double respite(const int3 & tile, double power) const;
	/// Whether an enemy the town cannot stop as it stands now is so many days away at most.
	bool exposes(const CGTownInstance & town, double days) const;
	/// The strongest other enemy hero that gets to the tile within so many days, two at most: it would
	/// stand in the town, or beside the army, before we arrive.
	double relief(const int3 & tile, double days, ObjectInstanceID besides) const;
	/// The strongest army seen in that player's hands, 0 before the first one.
	double strongestOf(PlayerColor player) const;
	const std::map<ObjectInstanceID,Invasion> & invasions() const { return invaded; }
	/// Whether the town stands with this much more fighting power inside.
	static double heldPower(const CGTownInstance & town, double power);

private:
	/// An enemy hero as last seen. One that went out of sight is still somewhere near.
	struct Sighting
	{
		int3 place;
		int day = 0, level = 1;
		double strength = 0;
		std::vector<bool> home;
	};
	/// The strongest army a player showed on the last day one was seen.
	struct Rival
	{
		int day = 0;
		double strength = 0;
	};
	size_t index(const int3 & tile) const;
	void look(CCallback & cb);
	void lookAtTowns(CCallback & cb, const KnownMap & known);

	int3 size;
	std::map<ObjectInstanceID,Sighting> sightings;
	std::map<PlayerColor,Rival> rivals;
	/// Land around the enemies' towns, where the owner's strongest army may come from out of sight. `hero` is the
	/// town. It endangers heroes, but no town is defended against it.
	std::vector<Menace> strongholds;
	std::vector<Menace> menaces;
	std::map<ObjectInstanceID,Invasion> invaded;
};
}
