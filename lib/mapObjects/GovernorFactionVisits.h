/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../rewardable/Configuration.h"

#include <optional>

class CGHeroInstance;
class TownRewardableBuildingInstance;

/// Town-building rewards that Governor faction programs scale: Arcane Reservoir, Order of Fire, Blood Obelisk,
/// Fountain of Fortune, Stables, Gates of Hell and Ballista Yard. Values are absolute, derived from the building's
/// authored reward, so repeated visits and rank changes never compound.
namespace newHorizonsGovernors
{
/// The configuration this visit should grant, or nothing when the current one already matches.
DLL_LINKAGE std::optional<Rewardable::Configuration> factionVisitConfiguration(const TownRewardableBuildingInstance & building,
	const Rewardable::Configuration & current);
/// Removes the hero's one-battle bonuses after a combat, moving a Fountain Pilgrimage blessing with combats left
/// on to the next combat.
DLL_LINKAGE void carryPilgrimageBlessing(CGHeroInstance & hero);
}
