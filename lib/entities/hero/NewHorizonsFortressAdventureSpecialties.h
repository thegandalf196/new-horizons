/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../GameConstants.h"
#include "../../constants/EntityIdentifiers.h"
#include <array>
class CGHeroInstance;
namespace newHorizonsHeroes
{
DLL_LINKAGE int windWitchSpeed(const CGHeroInstance *);
DLL_LINKAGE int windWitchSeaMovementPercent(const CGHeroInstance *);
DLL_LINKAGE int mendingRestoredCreatures(const CGHeroInstance *, CreatureID, int initialCount, int survivingCount);
DLL_LINKAGE int diligentStudentKnowledge(const CGHeroInstance *, int gainedLevel);
DLL_LINKAGE std::array<int, GameConstants::PRIMARY_SKILLS> completeDiligentStudentGrowth(
	const CGHeroInstance &, std::array<int, GameConstants::PRIMARY_SKILLS>);
}
