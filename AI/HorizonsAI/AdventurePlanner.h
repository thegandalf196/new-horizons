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
};
DLL_LINKAGE std::optional<Advance> planAdventure(CCallback & cb, const CGHeroInstance & hero, const HeroCampaign & campaign);
/// Today's leg of the walk to another hero of the same player, for a meeting the planner itself did not choose.
DLL_LINKAGE std::optional<Advance> planRendezvous(CCallback & cb, const CGHeroInstance & hero, const CGHeroInstance & other,
	const HeroCampaign & campaign);
/// Multiplier on an enemy hero's visible army: its level stands in for its hidden skills.
DLL_LINKAGE double enemyHeroFactor(int level);
/// Value of beating an enemy hero or taking an enemy town that fields `defeatedStrength`.
DLL_LINKAGE double conquestReward(double base, double defeatedStrength);
/// Mirrors the server's garrison-swap rule, so a swap it would refuse is never sent.
DLL_LINKAGE bool canSwapGarrisonHero(CCallback & cb, const CGTownInstance & town);
DLL_LINKAGE bool developTowns(CCallback & cb, std::set<std::pair<ObjectInstanceID,int>> & attempts);
double reinforcementValue(CCallback & cb, const CGDwelling & dwelling, const CGHeroInstance & hero);
bool recruitAt(CCallback & cb, const CGDwelling & dwelling, const CArmedInstance & army,
	std::set<std::pair<ObjectInstanceID,int>> & attempts, int selectedRow = -1, int reserve = 0);
/// Build order of a town structure. `towardsHall` marks the next hall upgrade and what it still requires.
DLL_LINKAGE int buildingPriority(BuildingID id, bool towardsHall);
/// Whether the player hires a further hero now: up to two more heroes than towns.
DLL_LINKAGE bool affordsAnotherHero(size_t heroes, size_t towns, int gold, int cost);
/// Gold recruitment leaves untouched for a hall upgrade that only lacks gold; 0 when it is too far away.
DLL_LINKAGE int treasuryReserve(int hallCost, int gold, int dailyIncome);
}
