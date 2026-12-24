/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HeroOutfits.h"

#include "ArtifactUtils.h"
#include "CArtifact.h"
#include "CArtifactFittingSet.h"
#include "CArtifactInstance.h"

std::string HeroOutfits::name(bool second)
{
	return second ? "II" : "I";
}

namespace newHorizonsOutfits
{
namespace
{
struct Placed
{
	ArtifactPosition slot;
	const CArtifactInstance * item;
};

/// All items of the bearer that an outfit can name: worn ones first, then the backpack.
std::vector<Placed> available(const CArtifactSet & bearer)
{
	std::vector<Placed> result;
	for(const auto & slot : ArtifactUtils::commonWornSlots())
		if(const auto * item = bearer.getArt(slot))
			result.push_back({slot, item});
	for(size_t i = 0; i < bearer.artifactsInBackpack.size(); ++i)
		if(const auto * item = bearer.artifactsInBackpack[i].getArt())
			result.push_back({ArtifactPosition(ArtifactPosition::BACKPACK_START + static_cast<int>(i)), item});
	return result;
}

/// The wanted place, or else any other worn place that accepts the item now.
ArtifactPosition freePlace(const CArtifactSet & fitting, const Placed & wanted)
{
	if(wanted.item->canBePutAt(&fitting, wanted.slot))
		return wanted.slot;
	for(const auto & slot : ArtifactUtils::commonWornSlots())
		if(wanted.item->canBePutAt(&fitting, slot))
			return slot;
	return ArtifactPosition::PRE_FIRST;
}

/// Every wanted item is one of the available ones, and none is wanted twice.
Plan planItems(const CArtifactSet & bearer, const std::vector<Placed> & now, const std::vector<Placed> & wanted)
{
	Plan result;
	std::map<const CArtifactInstance *, ArtifactPosition> from;
	for(const auto & [slot, item] : now)
		from.emplace(item, slot);

	std::set<const CArtifactInstance *> dressed;
	std::vector<Placed> assembled;
	std::vector<Placed> simple;
	for(const auto & entry : wanted)
	{
		const auto slot = from.at(entry.item);
		if(slot == entry.slot || (entry.item->isCombined() && ArtifactUtils::isSlotEquipment(slot)))
			dressed.insert(entry.item);
		else
			(entry.item->isCombined() ? assembled : simple).push_back(entry);
	}

	CArtifactFittingSet fitting(bearer);
	for(const auto & [slot, item] : now)
		if(ArtifactUtils::isSlotEquipment(slot) && !dressed.contains(item))
			fitting.removeArtifact(slot);

	size_t backpack = bearer.artifactsInBackpack.size();
	const auto dress = [&](const Placed & entry, ArtifactPosition slot)
	{
		fitting.putArtifact(slot, entry.item);
		dressed.insert(entry.item);
		result.moves.emplace_back(from.at(entry.item), slot);
		if(ArtifactUtils::isSlotBackpack(from.at(entry.item)))
			--backpack;
	};
	std::vector<Placed> displaced;
	for(const auto * group : {&assembled, &simple})
		for(const auto & entry : *group)
		{
			if(entry.item->canBePutAt(&fitting, entry.slot))
				dress(entry, entry.slot);
			else
				displaced.push_back(entry);
		}
	for(const auto & entry : displaced)
	{
		const auto slot = freePlace(fitting, entry);
		if(slot == ArtifactPosition::PRE_FIRST)
			++result.unplaced;
		else
			dress(entry, slot);
	}

	for(const auto & [slot, item] : now)
		if(ArtifactUtils::isSlotEquipment(slot) && !dressed.contains(item))
		{
			result.moves.emplace_back(slot, ArtifactPosition::BACKPACK_START);
			++backpack;
		}
	result.backpackSize = backpack;
	return result;
}
}

HeroOutfits::Items wornNow(const CArtifactSet & items)
{
	HeroOutfits::Items result;
	for(const auto & slot : ArtifactUtils::commonWornSlots())
		if(const auto * item = items.getArt(slot))
			result.emplace(slot, item->getId());
	return result;
}

Plan plan(const CArtifactSet & bearer, const HeroOutfits::Items & wanted)
{
	const auto now = available(bearer);
	std::vector<Placed> found;
	std::set<ArtifactInstanceID> used;
	for(const auto & [slot, id] : wanted)
	{
		const auto item = std::ranges::find_if(now, [&](const Placed & entry) { return entry.item->getId() == id; });
		if(item != now.end() && used.insert(id).second)
			found.push_back({slot, item->item});
	}
	auto result = planItems(bearer, now, found);
	result.missing = static_cast<int>(wanted.size() - found.size());
	return result;
}

Plan planKinds(const CArtifactSet & bearer, const std::map<ArtifactPosition, ArtifactID> & wanted)
{
	const auto now = available(bearer);
	std::map<ArtifactPosition, const CArtifactInstance *> found;
	std::set<const CArtifactInstance *> used;
	const auto choose = [&](const auto & accepts)
	{
		for(const auto & [slot, kind] : wanted)
		{
			if(found.contains(slot))
				continue;
			for(const auto & entry : now)
				if(entry.item->getTypeId() == kind && !used.contains(entry.item) && accepts(slot, entry.slot))
				{
					found.emplace(slot, entry.item);
					used.insert(entry.item);
					break;
				}
		}
	};
	choose([](ArtifactPosition place, ArtifactPosition current) { return place == current; });
	choose([](ArtifactPosition, ArtifactPosition) { return true; });

	std::vector<Placed> items;
	for(const auto & [slot, item] : found)
		items.push_back({slot, item});
	auto result = planItems(bearer, now, items);
	result.missing = static_cast<int>(wanted.size() - found.size());
	return result;
}
}
