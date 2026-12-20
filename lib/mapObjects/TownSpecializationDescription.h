/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "TownSpecialization.h"
#include "../GameLibrary.h"
#include "../texts/CGeneralTextHandler.h"
#include "../texts/MetaString.h"
#include "../texts/TextIdentifier.h"

namespace newHorizonsTowns::specializationText
{
/// Select the production text and amount before the caller binds the localized resource name.
template<typename TextLookup>
void describeResource(MetaString & text, const Specialization & source, TextLookup formatEffectText)
{
	const auto & weeklyResource = source.weeklyResource;
	const auto & dailyResource = source.dailyResource;
	const auto & requiresResourceSilo = source.requiresResourceSilo;
	const auto & resourceSiloBuilt = source.resourceSiloBuilt;

	if(weeklyResource > 0)
	{
		text = requiresResourceSilo
			? formatEffectText("weeklyResourceSilo", "This town produces +%d %s on day 1 of each week while its Resource Silo is built.")
			: formatEffectText("weeklyResource", "This town produces +%d %s each week on day 1 before income modifiers.");
		text.replaceNumber(weeklyResource);
	}
	else if(requiresResourceSilo)
	{
		text = resourceSiloBuilt
			? formatEffectText("resourceSilo", "This town produces +%d %s per day while its Resource Silo is built.")
			: formatEffectText("resourceSiloInactive", "Produces +%d %s per day once this town builds its Resource Silo.");
		text.replaceNumber(dailyResource);
	}
	else
	{
		text = formatEffectText("resource", "This town produces +%d %s per day for its owner before income modifiers.");
		text.replaceNumber(dailyResource);
	}
}

inline MetaString formatEffectText(const char * key, const char * fallback)
{
	const TextIdentifier text("new-horizons.town.specialization.effect", key);
	return LIBRARY->generaltexth->identifierExists(text)
		? MetaString::createFromTextID(text.get()) : MetaString::createFromRawString(fallback);
}
}
