/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ArtifactCollections.h"

#include "CArtHandler.h"
#include "CArtifact.h"
#include "CArtifactInstance.h"
#include "../../GameLibrary.h"
#include "../../mapObjects/CGHeroInstance.h"

namespace artifactCollections
{
static std::set<ArtifactID> itemsHeldBy(const std::vector<const CGHeroInstance *> & heroes)
{
	std::set<ArtifactID> result;
	const auto add = [&result](const ArtSlotInfo & slot)
	{
		const auto * item = slot.locked ? nullptr : slot.getArt();
		if(!item)
			return;
		result.insert(item->getTypeId());
		for(const auto * part : item->getType()->getConstituents())
			result.insert(part->getId());
	};
	for(const auto * hero : heroes)
	{
		for(const auto & worn : hero->artifactsWorn)
			add(worn.second);
		for(const auto & carried : hero->artifactsInBackpack)
			add(carried);
	}
	return result;
}

std::vector<StartedCollection> started(const std::vector<const CGHeroInstance *> & heroes)
{
	const auto items = itemsHeldBy(heroes);
	std::vector<StartedCollection> result;
	for(const auto & artifact : LIBRARY->arth->objects)
	{
		if(!artifact || !artifact->isCombined())
			continue;
		StartedCollection collection;
		collection.combination = artifact->getId();
		for(const auto * part : artifact->getConstituents())
			(items.contains(part->getId()) ? collection.held : collection.missing).push_back(part->getId());
		if(collection.held.empty() || collection.missing.empty())
			continue;
		std::sort(collection.held.begin(), collection.held.end());
		std::sort(collection.missing.begin(), collection.missing.end());
		result.push_back(std::move(collection));
	}
	std::sort(result.begin(), result.end(), [](const StartedCollection & left, const StartedCollection & right)
	{
		return std::pair(left.missing.size(), left.combination) < std::pair(right.missing.size(), right.combination);
	});
	return result;
}
}
