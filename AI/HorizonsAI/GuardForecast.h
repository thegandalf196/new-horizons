/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include <cstdint>
#include <optional>

class CCreatureSet;
class CGHeroInstance;
class CArmedInstance;
class CGCreature;
class CStackInstance;
class CGObjectInstance;
class CCallback;

namespace horizons
{
/// Scale the existing casualty estimate for an ordinary open-field encounter.
/// Only quantifies ranged attrition before melee contact; bounded explicitly
/// because deployment, terrain, spells and tactical choices remain unknown.
struct GuardForecast
{
	uint64_t visibleStrength; ///< at the middle of each stack's visible quantity band
	double lossFactor;
	uint64_t largestStrength; ///< at the top of each band
	double health; ///< at the middle of each band: what beating it yields in experience
};

/// What an army does and takes while the other one closes in.
struct RangedProfile
{
	double health = 0;
	double volleyDamage = 0;
	double fastestApproach = 1;
};

/// Whether a stack shoots under its hero, who may have turned it into melee troops.
DLL_LINKAGE bool shoots(const CStackInstance & stack);

/// The hero whose fights are weighed. Its own army is looked at once, however many guards it is held against;
/// so this lasts for one decision, not beyond the next command.
class DLL_LINKAGE Attacker
{
	mutable std::optional<RangedProfile> shooting;
public:
	const CGHeroInstance & hero;
	Attacker(const CGHeroInstance & who) : hero(who) {}
	const RangedProfile & profile() const;
};

/// `counted`: the player knows the number of creatures, not only its band.
DLL_LINKAGE GuardForecast forecastGuard(const Attacker & attacker, const CArmedInstance & defender, bool counted = false);

/// Whether the player knows how many creatures an army on the map has. As for a person that takes Visions, or
/// having been asked before a fight with it; an army out of sight is known by its band alone.
DLL_LINKAGE bool isCounted(const CCallback & cb, const CGHeroInstance & hero, const CGCreature & army);

/// What a hero meets at an object, from what its player may see.
struct Opposition
{
	double expected = 0;
	double largest = 0;
	double risk = 0; ///< what the hero has to be a match for: `largest` where a guard's number stays hidden up to the fight
	double experience = 0; ///< of wandering and stationed guards; enemy heroes' armies are priced as conquest
	double lossFactor = 1;
};
Opposition assessOpposition(const CGObjectInstance & obj, const Attacker & attacker, CCallback & cb);
/// Creature AI value of the hero's army, each stack at its Leadership efficiency.
DLL_LINKAGE double fieldStrength(const CGHeroInstance & hero);
/// The army's strength multiplied by the hero's own: what an opposition is measured against.
DLL_LINKAGE double fieldPower(const CGHeroInstance & hero);
}
