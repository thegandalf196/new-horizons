/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include <string>
class CArtifactInstance;
class CGHeroInstance;
/// Ammo Cart Stores text shared by the equipment icon, its tooltip and the battle popup.
namespace cartStoresPresentation
{
/// "x/y" for the equipment icon overlay.
std::string iconOverlay(const CArtifactInstance & cart, const CGHeroInstance * holder);
/// True when the Cart has no Stores left for its holder.
bool empty(const CArtifactInstance & cart, const CGHeroInstance * holder);
/// The Cart's effect with the holder's current values, its Stores and whether
/// the faction benefit is active, with the reason when it is not.
std::string inspection(const CArtifactInstance & cart, const CGHeroInstance * holder, bool inBattle);
}
