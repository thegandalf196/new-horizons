/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/int3.h"
#include "../../lib/constants/EntityIdentifiers.h"
#include <map>
#include <optional>
#include <set>
#include <vector>

class CCallback;
class CGHeroInstance;
class CGTownInstance;
class CGDwelling;
class CArmedInstance;
namespace horizons
{
class Strategy;
class TownLedger;
enum class SecondLook;
struct Destination
{
	ObjectInstanceID object = ObjectInstanceID::NONE;
	int3 tile = int3(-1);
	auto operator<=>(const Destination &) const = default;
};
struct HeroCampaign
{
	Destination objective;
	std::set<Destination> exhausted;
	std::set<TeleportChannelID> impassable; // Server-confirmed, persists across turns.
	std::set<std::pair<int3,int3>> crossed;
};
struct Advance
{
	Destination objective;
	std::vector<int3> steps; // visitable coordinates, in movement order
	EPathfindingLayer layer;
	float utility;
	uint64_t loss;
	std::optional<int3> teleportExit;
	bool activateTeleport = false;
	SpellID spell = SpellID::NONE;
	std::optional<ObjectInstanceID> uncounted; ///< an army whose number the hero has to learn first: no steps then
	bool handover = false; ///< to an own hero, to give it this army
};
DLL_LINKAGE std::optional<Advance> planAdventure(CCallback & cb, const CGHeroInstance & hero, const HeroCampaign & campaign,
	const Strategy & strategy);
/// The same against goals worked out for this call alone.
DLL_LINKAGE std::optional<Advance> planAdventure(CCallback & cb, const CGHeroInstance & hero, const HeroCampaign & campaign);
/// Whether the hero stands in an own town a visible enemy army could take, and staying helps: with it
/// the town holds, or it is the last one.
bool holdsThreatenedTown(CCallback & cb, const CGHeroInstance & hero, const Strategy & strategy);
/// Whether the hero has to look at its goal again before it goes in: nobody of its team sees the place now, so that what
/// is known of it may be out of date. Never without Fog of War.
DLL_LINKAGE bool needsSecondLook(const CCallback & cb, const Destination & goal, SecondLook setting);
/// Today's leg of the walk to another hero of the same player, for a meeting the planner itself did not choose.
/// `worth` is what the meeting yields, on the scale of the planner's rewards.
DLL_LINKAGE std::optional<Advance> planRendezvous(CCallback & cb, const CGHeroInstance & hero, const CGHeroInstance & other,
	const HeroCampaign & campaign, const Strategy & strategy, double worth = 1);
/// Multiplier on an enemy hero's visible army: its level stands in for its hidden skills.
DLL_LINKAGE double enemyHeroFactor(int level);
/// Value of beating an enemy hero or taking an enemy town that fields `defeatedStrength`.
DLL_LINKAGE double conquestReward(double base, double defeatedStrength);
/// Mirrors the server's garrison-swap rule, so a swap it would refuse is never sent.
DLL_LINKAGE bool canSwapGarrisonHero(CCallback & cb, const CGTownInstance & town);
/// What the treasury serves today. GROWTH: halls and buildings before heroes. POWER: a goal lacks
/// strength, so every town gets a hero to lead its troops. POWER_FIRST: no hero found anything to do
/// either, so even the gold kept for the next hall buys troops.
enum class Spending { GROWTH, POWER, POWER_FIRST };
DLL_LINKAGE bool developTowns(CCallback & cb, std::set<std::pair<ObjectInstanceID,int>> & attempts, Spending spending = Spending::GROWTH);
/// Own towns with a need of their own. An enemy in sight could take the `besieged` ones, which spend on
/// troops first, whatever is being saved for, and the `exposed` ones, which hire no hero. `harbours` lack
/// a shipyard for a voyage worth its price.
struct TownNeeds
{
	std::set<ObjectInstanceID> besieged, exposed, harbours;
	std::map<ObjectInstanceID,double> escorts; ///< visiting heroes that carry only a small army, with the room left in it
	bool troopsFirst = false; ///< before anything is built
};
bool developTowns(CCallback & cb, std::set<std::pair<ObjectInstanceID,int>> & attempts, Spending spending,
	const TownNeeds & needs, TownLedger & ledger);
double reinforcementValue(CCallback & cb, const CGDwelling & dwelling, const CGHeroInstance & hero, const Strategy & strategy);
bool recruitAt(CCallback & cb, const CGDwelling & dwelling, const CArmedInstance & army,
	std::set<std::pair<ObjectInstanceID,int>> & attempts, int selectedRow = -1, int reserve = 0);
/// Build order of a town structure. `towardsHall` marks the next hall upgrade and what it still requires.
DLL_LINKAGE int buildingPriority(BuildingID id, bool towardsHall);
/// What one more hero is worth: its troops, its days of walking and a governor for a town without one.
DLL_LINKAGE double hireWorth(double troops, size_t heroes, bool freeSeat);
/// Gold recruitment leaves untouched for a hall upgrade that only lacks gold; 0 when it is too far away.
DLL_LINKAGE int treasuryReserve(int stepCost, int hallTotal, int gold, int dailyIncome, double hallDays);
}
