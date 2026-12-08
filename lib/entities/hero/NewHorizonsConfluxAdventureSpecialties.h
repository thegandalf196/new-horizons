/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../ResourceSet.h"
#include <set>
class CGHeroInstance;
class CSpell;
namespace newHorizonsHeroes
{
DLL_LINKAGE int battleTestedAward(const CGHeroInstance & hero);
DLL_LINKAGE int64_t wiseBenefactorGold(const CGHeroInstance * hero, const CSpell & spell);
DLL_LINKAGE TResource wiseBenefactorReward(const CGHeroInstance * hero, const std::set<SpellID> & spells, TResource currentGold);
/// Elandris's Connoisseur of Ancient Tomes discount at his current level, in percent (0 when
/// inactive). It applies only to House of Wisdom scroll quotes; see newHorizonsHouseOfWisdom::scrollQuote.
DLL_LINKAGE int ancientTomesDiscountPercent(const CGHeroInstance * hero);
DLL_LINKAGE int goldNoseBonusPermille(const CGHeroInstance * hero);
DLL_LINKAGE ResourceSet goldNosePickup(const ResourceSet & original, const ResourceSet & effective,
	const CGHeroInstance * hero);
}
