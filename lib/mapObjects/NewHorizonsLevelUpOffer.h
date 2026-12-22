/*
 * NewHorizonsLevelUpOffer.h, part of VCMI engine
 * License: GNU General Public License v2.0 or later
 */
#pragma once

#include "../entities/hero/HeroChoices.h"

class CGHeroInstance;
struct HeroLevelUp;
struct HeroChoiceUpdate;
namespace newHorizonsHeroes
{
DLL_LINKAGE void applyLevelUpOffer(CGHeroInstance * hero, const HeroLevelUp & pack);
/// A level whose choice waits behind the hero's open one: attributes only.
DLL_LINKAGE void applyGainedLevel(CGHeroInstance * hero, const GainedHeroLevel & gained);
DLL_LINKAGE void applyChoiceUpdate(CGHeroInstance * hero, const HeroChoiceUpdate & pack);
/// Opens a choice whose options are part of the hero's other state.
DLL_LINKAGE void openDerivedChoice(CGHeroInstance * hero, HeroChoiceKind kind, QueryID id, std::vector<ui32> commanderSkills = {});
DLL_LINKAGE void applyFourOfferLevelUp(CGHeroInstance & hero, const HeroLevelUp & pack);
DLL_LINKAGE bool applyCapturedLevelUpOffer(CGHeroInstance & hero, const HeroLevelUp & pack);
}
