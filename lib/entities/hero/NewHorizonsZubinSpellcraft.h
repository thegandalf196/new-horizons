/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "NewHorizonsSchoolSpellcraft.h"
class CGHeroInstance;
class JsonNode;
namespace newHorizonsHeroes
{
DLL_LINKAGE int zubinFireballPowerPermille(const CGHeroInstance *);
DLL_LINKAGE SpellcraftCastContext captureZubinSpellcraftContext(
	const JsonNode &, const CGHeroInstance *, SpellID, SpellcraftCastContext);
}
