/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../constants/EntityIdentifiers.h"

class CGHeroInstance;
class CArtifact;
namespace battle { class Unit; }

namespace newHorizonsEquipment
{
/// The item's manufacturing faction follows it through inventory exchanges.
DLL_LINKAGE FactionID manufacture(const CGHeroInstance * hero, ArtifactPosition slot);
/// Captured Vulnavia specialty applies only to an equipped Necropolis Pavilion.
DLL_LINKAGE int embalmerTreatmentPercent(const CGHeroInstance * hero);
/// Read-only preview for an offered Tent, before changing the equipment slot.
DLL_LINKAGE int embalmerTreatmentPercent(const CGHeroInstance * hero, FactionID tentManufacture);
/// The faction Cart or Tent variant the hero deploys as this machine unit (MACH2 for
/// the Ammo Cart, MACH3 for the First Aid Tent), or nullptr for a plain machine.
/// The variant follows the item, so a Tent traded to another faction's hero keeps it.
DLL_LINKAGE const CArtifact * deployedMachineVariant(const CGHeroInstance * hero, const battle::Unit & unit);
/// The combat title of a machine unit: its deployed variant's localized name, else empty.
DLL_LINKAGE std::string deployedMachineName(const CGHeroInstance * hero, const battle::Unit & unit);
}
