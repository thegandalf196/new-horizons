/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once
#include "../../lib/constants/EntityIdentifiers.h"
#include <vector>

class CCallback;
class CGHeroInstance;

namespace horizons
{
struct ArtifactSwap
{
	ObjectInstanceID owner; ///< who holds the artifact now, and gets the one it replaces
	ArtifactPosition from;
	ArtifactPosition slot;  ///< where the wearer puts it on
	double gain = 0;        ///< in gold, by the artifacts' prices
};
/// The artifacts of `other`, and of the wearer's own backpack, that are dearer than what the wearer has on in a slot
/// that takes them. In an order in which none of them moves the next. `other` may be missing.
DLL_LINKAGE std::vector<ArtifactSwap> planArtifacts(const CGHeroInstance & wearer, const CGHeroInstance * other);
double artifactGain(const CGHeroInstance & wearer, const CGHeroInstance * other);
/// Sends the whole plan. Whether there was anything to send.
bool equip(CCallback & cb, const CGHeroInstance & wearer, const CGHeroInstance * other);
}
