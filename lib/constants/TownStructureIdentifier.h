/* Part of VCMI / New Horizons. GPL v2.0 or later; see license.txt. */
#pragma once
#include "EntityIdentifiers.h"

namespace townStructureIdentifier
{
/// Resolve a building in its faction's namespace. Content loading may defer both lookups.
void request(const std::string & scope, const std::string & identifier,
	const std::function<void(BuildingTypeUniqueID)> & assign);
}
