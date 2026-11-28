/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsSupportEquipment.h"
#include "../entities/artifact/CArtifact.h"
#include "../entities/artifact/CArtifactInstance.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../entities/hero/CHero.h"
#include "../entities/hero/NewHorizonsNecropolisCombatSpecialties.h"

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
