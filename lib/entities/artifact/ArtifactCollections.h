/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../../constants/EntityIdentifiers.h"

#include <vector>

class CGHeroInstance;

/// Which combination artifacts a kingdom is collecting.
namespace artifactCollections
{
struct DLL_LINKAGE StartedCollection
{
	ArtifactID combination;
	std::vector<ArtifactID> held; ///< in the order of their ids
	std::vector<ArtifactID> missing; ///< in the order of their ids, never empty
};

/// Every combination of which the heroes together hold at least one part, but not all.
/// Worn and carried items count, and so do the parts inside an assembled item.
/// The combination with the fewest missing parts comes first, then the one with the lowest id.
DLL_LINKAGE std::vector<StartedCollection> started(const std::vector<const CGHeroInstance *> & heroes);
}
