/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ElementalNexusAI.h"
#include "../../lib/CCreatureHandler.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/mapObjects/CGTownInstance.h"

namespace NK2AI
{
int64_t elementalNexusModeValue(const CGTownInstance & town, newHorizonsElementalNexus::Mode mode)
{
	int64_t value = 0;
	// Growth only reaches lines whose dwelling is built; value it by the best form on offer.
	for(const auto & [available, forms] : town.creatures)
	{
		if(forms.empty())
			continue;
		const auto * best = forms.back().toCreature();
		if(best)
			value += static_cast<int64_t>(newHorizonsElementalNexus::modeGrowth(town, mode, best->getId())) * best->getAIValue();
	}
	return value;
}

newHorizonsElementalNexus::Mode preferredElementalNexusMode(const CGTownInstance & town)
{
	auto preferred = town.elementalNexus.mode;
	auto preferredValue = elementalNexusModeValue(town, preferred);
	for(const auto mode : newHorizonsElementalNexus::allModes)
	{
		const auto value = elementalNexusModeValue(town, mode);
		if(value > preferredValue)
		{
			preferred = mode;
			preferredValue = value;
		}
	}
	return preferred;
}

void focusElementalNexuses(CCallback & callback, PlayerColor owner)
{
	const auto week = newHorizonsElementalNexus::currentWeek(callback);
	for(const auto * town : callback.getTownsInfo())
	{
		if(!town || !newHorizonsElementalNexus::isBuilt(*town))
			continue;
		const auto mode = preferredElementalNexusMode(*town);
		// Only legal requests: the server would refuse the rest.
		if(newHorizonsElementalNexus::refusal(*town, owner, mode, week).empty())
			callback.changeElementalNexusMode(town->id, mode);
	}
}
}
