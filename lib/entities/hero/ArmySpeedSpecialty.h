/*
 * Part of VCMI / New Horizons.
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#pragma once
class CGHeroInstance;
class CHero;
namespace newHorizonsHeroes
{
struct SpecialtyPresentation;
/// Adds the Speed that the hero's whole army has now to the text of a Speed specialty that grows with the hero level.
DLL_LINKAGE void describeArmySpeed(const CHero & hero, const CGHeroInstance * capturedHero, SpecialtyPresentation & result);
/// Lady Hortenilla took the place of a hero with a fixed Speed bonus. A hero of an older save gets the present bonus
/// rows and gender; a hero who already has the present rows stays as it is.
DLL_LINKAGE void renewArmySpeed(CGHeroInstance & hero);
}
