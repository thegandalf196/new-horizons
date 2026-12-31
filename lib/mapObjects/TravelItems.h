/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../constants/EntityIdentifiers.h"

class CArtifactInstance;
class CGameState;
class CGHeroInstance;
struct Bonus;

/// Items that give a way to travel, such as flight, water walking, free boarding or protection
/// from whirlpools, serve one hero a day: the first who wears them, at dawn or later. The item
/// remembers that hero (CArtifactInstance::servesToday) until the next dawn, and an assembled item
/// serves only a hero whom none of its parts refuses.
namespace newHorizonsItemDay
{
/// CGHeroInstance::acceptsBonus: false for a way to travel from an item that serves another hero today.
DLL_LINKAGE bool servesWearer(const CGHeroInstance & hero, const Bonus & bonus);
/// The hero whom the item in this slot serves today instead of its wearer, if it gives a way to travel.
DLL_LINKAGE HeroTypeID servesAnother(const CGHeroInstance & hero, ArtifactPosition slot);
/// Every item the hero wears that has served nobody today serves this hero.
void claimWorn(CGameState & gs, const CGHeroInstance & hero);
/// Dawn: all items are free again, and then serve the hero who wears them.
void beginServiceDay(CGameState & gs);
}
