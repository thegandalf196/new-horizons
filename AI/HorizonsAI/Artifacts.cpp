/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "Artifacts.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/entities/artifact/ArtifactUtils.h"
#include "../../lib/entities/artifact/CArtifact.h"
#include "../../lib/entities/artifact/CArtifactInstance.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/networkPacks/ArtifactLocation.h"

namespace horizons
{
namespace
{
double price(const CArtifactInstance & artifact)
{
	return artifact.getType()->getPrice();
}

/// The artifact in this slot when it can change hands: no lock, no spell book, no machine, and nothing
/// assembled, whose parts hold further slots.
const CArtifactInstance * movable(const CGHeroInstance & hero, ArtifactPosition slot)
{
	const auto * place = hero.getSlot(slot);
	const auto * artifact = place && !place->locked ? place->getArt() : nullptr;
	return !artifact || artifact->getType()->isBig() || artifact->isCombined() ? nullptr : artifact;
}

std::vector<ArtifactSwap> holdings(const CGHeroInstance & hero, bool worn)
{
	std::vector<ArtifactSwap> result;
	const auto offer = [&](ArtifactPosition slot)
	{
		if(const auto * artifact = movable(hero, slot))
			result.push_back({hero.id, slot, ArtifactPosition(), price(*artifact)});
	};
	if(worn)
		for(const auto slot : ArtifactUtils::commonWornSlots())
			offer(slot);
	for(size_t index = 0; index < hero.artifactsInBackpack.size(); ++index)
		offer(ArtifactPosition(ArtifactPosition::BACKPACK_START + static_cast<int>(index)));
	return result;
}
}

std::vector<ArtifactSwap> planArtifacts(const CGHeroInstance & wearer, const CGHeroInstance * other)
{
	auto offers = holdings(wearer, false);
	if(other)
	{
		const auto more = holdings(*other, true);
		offers.insert(offers.end(), more.begin(), more.end());
	}
	std::ranges::stable_sort(offers, std::ranges::greater{}, &ArtifactSwap::gain); // Their price, until a slot is found.
	std::set<ArtifactPosition> settled;
	std::vector<ArtifactSwap> plan;
	for(auto offer : offers)
	{
		const auto & owner = offer.owner == wearer.id ? wearer : *other;
		const auto * artifact = movable(owner, offer.from);
		double best = 0;
		for(const auto slot : ArtifactUtils::commonWornSlots())
		{
			const auto * place = wearer.getSlot(slot);
			const auto * present = movable(wearer, slot);
			if(settled.contains(slot) || (place && place->getArt() && !present) || !artifact->canBePutAt(&wearer, slot, true)
				|| (present && ArtifactUtils::isSlotEquipment(offer.from) && !present->canBePutAt(&owner, offer.from, true)))
				continue;
			if(const double gain = offer.gain - (present ? price(*present) : 0); gain > best)
			{
				best = gain;
				offer.slot = slot;
			}
		}
		if(best <= 0)
			continue;
		offer.gain = best;
		settled.insert(offer.slot);
		plan.push_back(offer);
	}
	// Taking one out of a backpack moves those behind it up.
	std::ranges::stable_sort(plan, [](const ArtifactSwap & left, const ArtifactSwap & right) { return left.from > right.from; });
	return plan;
}

double artifactGain(const CGHeroInstance & wearer, const CGHeroInstance * other)
{
	double gain = 0;
	for(const auto & swap : planArtifacts(wearer, other))
		gain += swap.gain;
	return gain;
}

bool equip(CCallback & cb, const CGHeroInstance & wearer, const CGHeroInstance * other)
{
	const auto plan = planArtifacts(wearer, other);
	for(const auto & swap : plan)
	{
		logAi->debug("HorizonsAI hero %d puts on the artifact in slot %d of hero %d, worth %.0f more", wearer.id.getNum(), swap.from.getNum(), swap.owner.getNum(), swap.gain);
		cb.swapArtifacts(ArtifactLocation(swap.owner, swap.from), ArtifactLocation(wearer.id, swap.slot));
	}
	return !plan.empty();
}
}
