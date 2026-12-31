/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "Artifacts.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/entities/artifact/ArtifactUtils.h"
#include "../../lib/entities/artifact/CArtifact.h"
#include "../../lib/entities/artifact/CArtifactFittingSet.h"
#include "../../lib/entities/artifact/CArtifactInstance.h"
#include "../../lib/entities/hero/LentPerks.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/networkPacks/ArtifactLocation.h"

namespace horizons
{
namespace
{
/// In gold. A combination is worth at least what its parts are.
double worth(const CArtifact & artifact)
{
	double parts = 0;
	if(artifact.isCombined())
		for(const auto * part : artifact.getConstituents())
			parts += part->getPrice();
	return std::max(parts, static_cast<double>(artifact.getPrice()));
}

/// The artifact in this slot when it can change hands: no lock, no spell book and no machine.
const CArtifactInstance * movable(const CGHeroInstance & hero, ArtifactPosition slot)
{
	const auto * artifact = hero.getArt(slot);
	return !artifact || artifact->getType()->isBig() ? nullptr : artifact;
}

struct Holding
{
	const CGHeroInstance * owner = nullptr;
	ArtifactPosition slot;
	const CArtifactInstance * artifact = nullptr;
	bool used = false;
};

/// Slots for the pieces of one artifact, and the worn artifacts that must make room.
struct Seat
{
	std::vector<ArtifactPosition> slots; ///< one for each piece
	std::set<ArtifactPosition> covered; ///< further slots that a piece fills
	std::map<ArtifactPosition, const CArtifactInstance *> pushed;
	double cost = 0;
};

class Dresser
{
	const CGHeroInstance & wearer;
	std::vector<Holding> holdings; ///< what the wearer has on, its backpack, then the other hero's backpack and body
	std::set<ArtifactPosition> settled;
	ArtifactPlan plan;

	void hold(const CGHeroInstance & hero, bool worn)
	{
		const auto add = [&](ArtifactPosition slot)
		{
			if(const auto * artifact = movable(hero, slot))
				holdings.push_back({&hero, slot, artifact});
		};
		if(worn)
			for(const auto slot : ArtifactUtils::commonWornSlots())
				add(slot);
		else
			for(size_t index = 0; index < hero.artifactsInBackpack.size(); ++index)
				add(ArtifactPosition(ArtifactPosition::BACKPACK_START + static_cast<int>(index)));
	}

	bool wears(const Holding & holding) const
	{
		return holding.owner == &wearer && ArtifactUtils::isSlotEquipment(holding.slot);
	}

	/// Where the artifact is worn that keeps this slot, which for a part of a combination is another slot.
	std::optional<ArtifactPosition> keeper(ArtifactPosition slot) const
	{
		const auto * place = wearer.getSlot(slot);
		if(!place || !place->getArt() || !place->locked)
			return slot;
		for(const auto & [position, worn] : wearer.artifactsWorn)
			if(!worn.locked && worn.getArt() && (worn.getArt() == place->getArt() || (worn.getArt()->isCombined() && worn.getArt()->isPart(place->getArt()))))
				return position;
		return {};
	}

	/// Adds a further slot that a piece fills. False when that slot cannot be cleared.
	bool cover(ArtifactPosition slot, const std::set<ArtifactPosition> & reserved, Seat & seat) const
	{
		const auto origin = keeper(slot);
		if(!origin || settled.contains(slot) || settled.contains(*origin) || reserved.contains(slot) || reserved.contains(*origin)
			|| vstd::contains(seat.slots, slot))
			return false;
		const auto * present = movable(wearer, *origin);
		if(!present && wearer.getArt(*origin))
			return false;
		if(present && seat.pushed.emplace(*origin, present).second)
			seat.cost += worth(*present->getType());
		seat.covered.insert(slot);
		return true;
	}

	/// The cheapest slots to clear for these pieces, none of them in `reserved`.
	std::optional<Seat> seatFor(const std::vector<const CArtifact *> & pieces, const std::set<ArtifactPosition> & reserved) const
	{
		Seat result;
		for(const auto * piece : pieces)
		{
			std::optional<ArtifactPosition> chosen;
			std::pair<ArtifactPosition, const CArtifactInstance *> displaced;
			double least = 0;
			const auto & possible = piece->getPossibleSlots().at(ArtBearer::HERO);
			for(const auto slot : ArtifactUtils::commonWornSlots())
			{
				if(!vstd::contains(possible, slot) || settled.contains(slot) || reserved.contains(slot) || vstd::contains(result.slots, slot) || result.covered.contains(slot))
					continue;
				const auto origin = keeper(slot);
				if(!origin || settled.contains(*origin) || reserved.contains(*origin))
					continue;
				const auto * present = movable(wearer, *origin);
				if(!present && wearer.getArt(*origin))
					continue;
				const double cost = present && !result.pushed.contains(*origin) ? worth(*present->getType()) : 0;
				if(!chosen || cost < least)
				{
					chosen = slot;
					least = cost;
					displaced = {*origin, present};
				}
			}
			if(!chosen)
				return {};
			result.slots.push_back(*chosen);
			result.cost += least;
			if(displaced.second)
				result.pushed.insert(displaced);
			for(const auto other : piece->getAlsoOccupied())
				if(!cover(other, reserved, result))
					return {};
		}
		return result;
	}

	bool roomToClear(size_t more) const
	{
		return ArtifactUtils::isBackpackFreeSlots(&wearer, plan.cleared.size() + more);
	}

	/// Whether the worn artifact and the one that replaces it can simply change places.
	bool changesPlaces(const Holding & source, ArtifactPosition slot, const CArtifactInstance & present) const
	{
		return !present.hasParts() && wearer.getArt(slot) == &present
			&& (!ArtifactUtils::isSlotEquipment(source.slot) || (!source.artifact->hasParts() && present.canBePutAt(source.owner, source.slot, true)));
	}

	/// The engine looks for the places of the other parts itself, once the first one is put down.
	bool accepted(const Holding & source, ArtifactPosition slot, const Seat & seat) const
	{
		CArtifactFittingSet after(wearer);
		for(const auto & [place, artifact] : seat.pushed)
			after.removeArtifact(place);
		for(const auto place : settled)
			after.artifactsWorn.insert_or_assign(place, ArtSlotInfo(source.artifact, true));
		return source.artifact->canBePutAt(&after, slot, true);
	}

	/// Notes the changes that put each source into its slot. False when the backpack has no room for what must go.
	bool carryOut(const std::vector<Holding *> & sources, const std::vector<ArtifactPosition> & slots, const Seat & seat, double gain)
	{
		auto pushed = seat.pushed;
		for(size_t index = 0; index < sources.size(); ++index)
			if(const auto present = pushed.find(slots[index]); present != pushed.end() && changesPlaces(*sources[index], slots[index], *present->second))
				pushed.erase(present);
		if(!pushed.empty() && !roomToClear(pushed.size()))
			return false;
		for(const auto & [slot, artifact] : pushed)
			plan.cleared.push_back(slot);
		for(size_t index = 0; index < sources.size(); ++index)
		{
			sources[index]->used = true;
			plan.swaps.push_back({sources[index]->owner->id, sources[index]->slot, slots[index], gain / sources.size()});
		}
		for(const auto & [slot, artifact] : seat.pushed)
			for(auto & holding : holdings)
				if(wears(holding) && holding.slot == slot)
					holding.used = true;
		settled.insert(seat.slots.begin(), seat.slots.end());
		settled.insert(seat.covered.begin(), seat.covered.end());
		plan.gain += gain;
		return true;
	}

	/// The holdings that make up this combination, those that are worn first. Empty when one is missing.
	std::vector<Holding *> partsOf(const CArtifact & combination)
	{
		std::vector<Holding *> result;
		for(const auto * part : combination.getConstituents())
		{
			const auto found = std::ranges::find_if(holdings, [&](Holding & holding)
			{
				return !holding.used && holding.artifact->getType() == part && !vstd::contains(result, &holding);
			});
			if(found == holdings.end())
				return {};
			result.push_back(&*found);
		}
		return result;
	}

	struct Proposal
	{
		const CArtifact * combination = nullptr;
		std::vector<Holding *> missing;
		std::vector<ArtifactPosition> kept;
		Seat seat;
		double gain = 0;
	};

	std::optional<Proposal> propose(const CArtifact & combination)
	{
		const auto parts = partsOf(combination);
		if(parts.empty())
			return {};
		Proposal result;
		result.combination = &combination;
		result.gain = worth(combination);
		std::vector<const CArtifact *> pieces;
		for(auto * part : parts)
			if(wears(*part))
			{
				result.kept.push_back(part->slot);
				result.gain -= worth(*part->artifact->getType());
			}
			else
			{
				result.missing.push_back(part);
				pieces.push_back(part->artifact->getType());
			}
		const auto seat = seatFor(pieces, std::set<ArtifactPosition>(result.kept.begin(), result.kept.end()));
		if(!seat)
			return {};
		result.seat = *seat;
		result.gain -= seat->cost;
		// Parts that are all worn lose nothing by it.
		if(!result.missing.empty() && result.gain <= 0)
			return {};
		return result;
	}

	void assemble()
	{
		const auto byIdentifier = [](const CArtifact * left, const CArtifact * right)
		{
			return left->getId() < right->getId();
		};
		std::set<const CArtifact *, decltype(byIdentifier)> open(byIdentifier);
		for(const auto & holding : holdings)
			open.insert(holding.artifact->getType()->getPartOf().begin(), holding.artifact->getType()->getPartOf().end());
		while(!open.empty())
		{
			std::optional<Proposal> best;
			for(const auto * combination : open)
				if(auto proposal = propose(*combination); proposal && (!best || proposal->gain > best->gain
					|| (proposal->gain == best->gain && combination->getId() < best->combination->getId())))
					best = std::move(proposal);
			if(!best)
				return;
			open.erase(best->combination);
			if(!best->missing.empty() && !carryOut(best->missing, best->seat.slots, best->seat, best->gain))
				continue;
			for(auto & holding : holdings)
				if(wears(holding) && vstd::contains(best->kept, holding.slot))
					holding.used = true;
			settled.insert(best->kept.begin(), best->kept.end());
			plan.assemblies.push_back({best->combination->getId(), best->kept.empty() ? best->seat.slots.front() : best->kept.front(), static_cast<int>(best->missing.size())});
		}
	}

	void putOn(Holding & offer)
	{
		const auto & type = *offer.artifact->getType();
		const auto seat = seatFor(type.hasParts() ? type.getConstituents() : std::vector<const CArtifact *>{&type}, {});
		if(!seat || worth(type) <= seat->cost)
			return;
		const auto & possible = type.getPossibleSlots().at(ArtBearer::HERO);
		const auto main = std::ranges::find_if(seat->slots, [&](ArtifactPosition slot) { return vstd::contains(possible, slot); });
		if(main != seat->slots.end() && accepted(offer, *main, *seat))
			carryOut({&offer}, {*main}, *seat, worth(type) - seat->cost);
	}

public:
	Dresser(const CGHeroInstance & hero, const CGHeroInstance * other)
		: wearer(hero)
	{
		hold(wearer, true);
		hold(wearer, false);
		if(other)
		{
			hold(*other, false);
			hold(*other, true);
		}
	}

	ArtifactPlan dress()
	{
		assemble();
		std::vector<Holding *> offers;
		for(auto & holding : holdings)
			if(!wears(holding) && !holding.used)
				offers.push_back(&holding);
		std::ranges::stable_sort(offers, std::ranges::greater{}, [](const Holding * offer) { return worth(*offer->artifact->getType()); });
		for(auto * offer : offers)
			putOn(*offer);
		// Taking one out of a backpack moves those behind it up.
		std::ranges::stable_sort(plan.swaps, [](const ArtifactSwap & left, const ArtifactSwap & right) { return left.from > right.from; });
		return std::move(plan);
	}
};
}

ArtifactPlan planArtifacts(const CGHeroInstance & wearer, const CGHeroInstance * other)
{
	return Dresser(wearer, other).dress();
}

bool equip(CCallback & cb, const CGHeroInstance & wearer, const CGHeroInstance * other)
{
	const auto plan = planArtifacts(wearer, other);
	const int hero = wearer.id.getNum();
	int end = ArtifactPosition::BACKPACK_START + static_cast<int>(wearer.artifactsInBackpack.size());
	for(const auto slot : plan.cleared)
	{
		logAi->debug("HorizonsAI hero %d takes off the artifact in slot %d", hero, slot.getNum());
		cb.swapArtifacts(ArtifactLocation(wearer.id, slot), ArtifactLocation(wearer.id, ArtifactPosition(end++)));
	}
	for(const auto & swap : plan.swaps)
	{
		logAi->debug("HorizonsAI hero %d puts on the artifact in slot %d of hero %d, worth %.0f more", hero, swap.from.getNum(), swap.owner.getNum(), swap.gain);
		cb.swapArtifacts(ArtifactLocation(swap.owner, swap.from), ArtifactLocation(wearer.id, swap.slot));
	}
	for(const auto & assembly : plan.assemblies)
	{
		logAi->debug("HorizonsAI hero %d assembles artifact %d in slot %d, %d parts put on for it", hero, assembly.combination.getNum(), assembly.slot.getNum(), assembly.added);
		cb.assembleArtifacts(wearer.id, assembly.slot, true, assembly.combination);
	}
	if(const auto choices = newHorizonsLentPerks::choices(wearer); !choices.empty())
	{
		logAi->debug("HorizonsAI hero %d is lent the perk %s", hero, choices.front().perkId);
		cb.chooseLentPerk(wearer.id, choices.front().perkId);
	}
	return !plan.empty();
}
}
