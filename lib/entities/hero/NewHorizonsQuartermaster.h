/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../../Global.h"
#include "NewHorizonsPerkTypes.h"
#include "../../constants/EntityIdentifiers.h"
#include <array>
#include <cstdint>
#include <utility>
#include <vector>

class CGHeroInstance;

/// Quartermaster: the Skill that governs the First Aid Tent and the Ammo Cart,
/// and its secondary attribute Supply. Every Tent and Cart formula, preview and
/// AI forecast reads Supply through supplyRating(); captures from before the
/// Quartermaster roster project Supply from Siege so their games keep their rules.
namespace newHorizonsQuartermaster
{
/// Supply granted by Quartermaster rank 0..3: +20 / +40 / +60 total.
constexpr std::array<int, 4> SUPPLY_BY_RANK{0, 20, 40, 60};
constexpr int supplyForRank(int rank)
{
	return SUPPLY_BY_RANK[static_cast<size_t>(rank < 0 ? 0 : rank > 3 ? 3 : rank)];
}

/// Tent and Cart perks. Surgeon, Battlefield Medic, Field Workshop, Triage and
/// Ready Reserves were War Machines perks before the Quartermaster roster; a
/// historical capture keeps them there, so both identities are accepted.
enum class Perk : uint8_t
{
	Surgeon,
	SwiftOrderlies,
	ReinforcedPavilion,
	WellStocked,
	BattlefieldMedic,
	FieldWorkshop,
	ReadyReserves,
	Forager,
	Triage,
	SupplyLine,
	Count
};

/// Captured perk identifier ("new-horizons:quartermaster.<key>") of a perk.
DLL_LINKAGE const char * perkId(Perk perk);
/// The War Machines identifier the perk had in older captures, or nullptr.
DLL_LINKAGE const char * legacyWarMachinesPerkId(Perk perk);

/// Whether the hero's captured roster has the Quartermaster Skill.
DLL_LINKAGE bool usesSupply(const CGHeroInstance * hero);
DLL_LINKAGE int quartermasterRank(const CGHeroInstance * hero);
/// The commanding hero's Supply (Sp); Siege for captures without Quartermaster.
DLL_LINKAGE int supplyRating(const CGHeroInstance * hero);
DLL_LINKAGE bool hasPerk(const CGHeroInstance * hero, Perk perk);
/// Tent Initiative with Swift Orderlies (+3: the prototype 5 becomes 8).
DLL_LINKAGE int tentInitiative(const CGHeroInstance * hero, int baseInitiative);
/// Tent maximum HP with Reinforced Pavilion (+50%) applied to the Tent's base.
DLL_LINKAGE int tentMaxHealth(const CGHeroInstance * hero, int baseHealth);

/// Hero prototypes (such as Vulnavia's) name Quartermaster. A hero created under a
/// capture without the Quartermaster roster gets War Machines and the perks'
/// War Machines identities instead; perks that had none are not granted.
DLL_LINKAGE std::vector<std::pair<SecondarySkill, ui8>> prototypeSkillsForRoster(const CGHeroInstance & hero,
	std::vector<std::pair<SecondarySkill, ui8>> skills);
DLL_LINKAGE std::vector<newHorizonsHeroes::PerkSelection> prototypePerksForRoster(const CGHeroInstance & hero,
	const std::vector<newHorizonsHeroes::PerkSelection> & perks);
}
