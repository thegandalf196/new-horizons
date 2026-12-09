/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsSupportEquipment.h"
#include "../entities/artifact/CArtifact.h"
#include "../entities/artifact/CArtifactInstance.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../entities/hero/CHero.h"
#include "../entities/hero/NewHorizonsNecropolisCombatSpecialties.h"
#include "Unit.h"

FactionID newHorizonsEquipment::manufacture(const CGHeroInstance * hero, ArtifactPosition slot)
{
	if(!hero || (slot != ArtifactPosition::MACH2 && slot != ArtifactPosition::MACH3))
		return FactionID::NONE;
	const auto * item = hero->getArt(slot);
	return item ? item->getType()->manufacturingFaction() : FactionID::NONE;
}

int newHorizonsEquipment::embalmerTreatmentPercent(const CGHeroInstance * hero, FactionID tentManufacture)
{
	if(tentManufacture != FactionID::NECROPOLIS)
		return 0;
	const auto * rules = newHorizonsHeroes::necropolisCombatRules(hero, "new-horizons:vulnavia");
	return rules && rules->embalmer ? rules->embalmer->at(hero->level) : 0;
}

int newHorizonsEquipment::embalmerTreatmentPercent(const CGHeroInstance * hero)
{
	return embalmerTreatmentPercent(hero, manufacture(hero, ArtifactPosition::MACH3));
}

const CArtifact * newHorizonsEquipment::deployedMachineVariant(const CGHeroInstance * hero, const battle::Unit & unit)
{
	if(!hero || (!unit.isFirstAidTent() && !unit.isAmmoCart()))
		return nullptr;
	const auto * item = hero->getArt(unit.isFirstAidTent() ? ArtifactPosition::MACH3 : ArtifactPosition::MACH2);
	const auto * type = item ? item->getType() : nullptr;
	const auto faction = type ? type->manufacturingFaction() : FactionID::NONE;
	return faction.getNum() >= 0 && faction.getNum() < 9 ? type : nullptr;
}

std::string newHorizonsEquipment::deployedMachineName(const CGHeroInstance * hero, const battle::Unit & unit)
{
	const auto * variant = deployedMachineVariant(hero, unit);
	return variant ? variant->getNameTranslated() : std::string();
}
