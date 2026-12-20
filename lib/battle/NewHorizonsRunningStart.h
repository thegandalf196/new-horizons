/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
class CGHeroInstance;
struct SideInBattle;
class CStack;
namespace newHorizonsRunningStart
{
/// Snapshot before combat-start effects. Only the attacking hero starts this combat.
DLL_LINKAGE void capture(SideInBattle & side, const CGHeroInstance * hero, bool attacking);
DLL_LINKAGE void apply(CStack & stack, const SideInBattle & side);
}
