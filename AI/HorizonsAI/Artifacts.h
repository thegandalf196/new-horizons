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

/// A combination whose parts the wearer has all put on by then.
struct ArtifactAssembly
{
	ArtifactID combination;
	ArtifactPosition slot; ///< of one of the parts
	int added = 0;         ///< how many of the parts were not worn before
};

/// What a hero changes about its artifacts, in the order in which it is done.
struct DLL_LINKAGE ArtifactPlan
{
	std::vector<ArtifactPosition> cleared; ///< worn artifacts that go to the wearer's backpack first
	std::vector<ArtifactSwap> swaps;       ///< in an order in which none of them moves the next
	std::vector<ArtifactAssembly> assemblies;
	double gain = 0;                       ///< of everything that is not simply assembled where it is worn

	bool empty() const { return swaps.empty() && assemblies.empty(); }
};

/// The artifacts of `other`, and of the wearer's own backpack, that are worth more than everything they push out, and
/// the combinations that the wearer can assemble from them. `other` may be missing.
DLL_LINKAGE ArtifactPlan planArtifacts(const CGHeroInstance & wearer, const CGHeroInstance * other);
/// Sends the whole plan. Whether there was anything to send.
DLL_LINKAGE bool equip(CCallback & cb, const CGHeroInstance & wearer, const CGHeroInstance * other);
}
