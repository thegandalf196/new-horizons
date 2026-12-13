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

/// Tent and Cart perks (revised owner table, 2026-12-08). Each keeps the captured
/// identifier of the retired perk at its tier position, so old saves hold the
/// replacement: surgeon → Quartermaster's Contacts, battlefieldMedic → Medical
/// Supplies, fieldWorkshop → Salvage Crew, readyReserves → Spare Parts,
/// forager → Ordnance Supplies, triage → Recovery Teams, supplyLine → Master
/// Quartermaster. Five slots (surgeon, battlefieldMedic, fieldWorkshop, readyReserves
/// as quartermaster, triage) were War Machines perks before the Quartermaster roster; a
/// historical capture keeps them there, so both identities are accepted.
enum class Perk : uint8_t
{
	QuartermastersContacts,
	SwiftOrderlies,
	ReinforcedPavilion,
	WellStocked,
	MedicalSupplies,
	SalvageCrew,
	SpareParts,
	OrdnanceSupplies,
	RecoveryTeams,
	MasterQuartermaster,
	Count
};

/// Supply Medical Supplies (Tent action) and Ordnance Supplies (Cart effect) add.
constexpr int SUPPLIES_EFFECTIVE_SUPPLY = 20;
/// Actual Supply Master Quartermaster adds.
constexpr int MASTER_QUARTERMASTER_SUPPLY = 20;
/// Blacksmith price of a Cart or Tent with Quartermaster's Contacts: 75%.
constexpr int CONTACTS_PRICE_PERCENT = 75;

/// Captured perk identifier ("new-horizons:quartermaster.<key>") of a perk.
DLL_LINKAGE const char * perkId(Perk perk);
/// The War Machines identifier the perk had in older captures, or nullptr.
DLL_LINKAGE const char * legacyWarMachinesPerkId(Perk perk);

/// Whether the hero's captured roster has the Quartermaster Skill.
DLL_LINKAGE bool usesSupply(const CGHeroInstance * hero);
/// Old perk captures retain their original machine health and per-strike loss.
DLL_LINKAGE bool usesReinforcedMachines(const CGHeroInstance * hero);
DLL_LINKAGE int quartermasterRank(const CGHeroInstance * hero);
/// The commanding hero's actual Supply (Sp), Master Quartermaster included; Siege for
/// captures without Quartermaster. Hit markers read this value.
DLL_LINKAGE int supplyRating(const CGHeroInstance * hero);
/// Supply the Tent's treatment and faction action use: actual Supply, +20 with Medical Supplies.
DLL_LINKAGE int tentSupply(const CGHeroInstance * hero);
/// Supply the Cart's faction effect uses: actual Supply, +20 with Ordnance Supplies.
DLL_LINKAGE int cartSupply(const CGHeroInstance * hero);
DLL_LINKAGE bool hasPerk(const CGHeroInstance * hero, Perk perk);
/// Tent Initiative with Swift Orderlies (+3: the prototype 5 becomes 8).
DLL_LINKAGE int tentInitiative(const CGHeroInstance * hero, int baseInitiative);
/// Blacksmith price of a Cart or Tent (any faction variant) for this hero: 75% with Quartermaster's Contacts.
DLL_LINKAGE int64_t machinePrice(const CGHeroInstance * hero, ArtifactID machine, int64_t price);

/// Hero prototypes (such as Vulnavia's) name Quartermaster. A hero created under a
/// capture without the Quartermaster roster gets War Machines and the perks'
/// War Machines identities instead; perks that had none are not granted.
DLL_LINKAGE std::vector<std::pair<SecondarySkill, ui8>> prototypeSkillsForRoster(const CGHeroInstance & hero,
	std::vector<std::pair<SecondarySkill, ui8>> skills);
DLL_LINKAGE std::vector<newHorizonsHeroes::PerkSelection> prototypePerksForRoster(const CGHeroInstance & hero,
	const std::vector<newHorizonsHeroes::PerkSelection> & perks);
}
