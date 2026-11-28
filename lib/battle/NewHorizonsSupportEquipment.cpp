/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "NewHorizonsSupportEquipment.h"
#include "../entities/artifact/CArtifact.h"
#include "../entities/artifact/CArtifactInstance.h"
#include "../mapObjects/CGHeroInstance.h"

FactionID newHorizonsEquipment::manufacture(const CGHeroInstance * hero, ArtifactPosition slot)
{
	if(!hero || (slot != ArtifactPosition::MACH2 && slot != ArtifactPosition::MACH3))
		return FactionID::NONE;
	const auto * item = hero->getArt(slot);
	return item ? item->getType()->manufacturingFaction() : FactionID::NONE;
}
