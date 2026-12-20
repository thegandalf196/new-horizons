/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CaravanDelivery.h"

#include "../entities/hero/NewHorizonsCommandArmy.h"
#include "../entities/hero/NewHorizonsLeadership.h"
#include "../mapObjects/CGTownInstance.h"
#include <limits>

namespace caravans
{
bool requiresEmptySlot(const CStackInstance & stack)
{
	if(!stack.artifactsWorn.empty() || !stack.artifactsInBackpack.empty()) return true;
	return std::ranges::any_of(stack.getExportedBonusList(), [](const auto & bonus)
	{
		return bonus->source != BonusSource::SECONDARY_SKILL
			|| bonus->stacking != "new-horizons:fieldInstructor";
	});
}

namespace
{
using newHorizonsHeroes::RecruitmentSlot;

std::vector<CargoStack> describeCargo(const Caravan & caravan)
{
	std::vector<CargoStack> result;
	result.reserve(caravan.cargo.size());
	for(const auto & stack : caravan.cargo)
		result.push_back({stack->getCreatureID(), stack->getCount(),
			requiresEmptySlot(*stack)});
	return result;
}

SlotID firstEmptySlot(const std::vector<RecruitmentSlot> & projected)
{
	for(int index = 0; index < GameConstants::ARMY_SIZE; ++index)
	{
		const SlotID slot(index);
		if(std::ranges::find(projected, slot, &RecruitmentSlot::slot) == projected.end())
			return slot;
	}
	return {};
}

std::optional<std::vector<SlotID>> placeCargo(std::vector<RecruitmentSlot> & projected, std::span<const CargoStack> cargo)
{
	if(std::ranges::any_of(cargo, [](const auto & stack) { return !stack.creature.hasValue() || stack.count <= 0; }))
		return std::nullopt;

	std::vector<SlotID> placements(cargo.size());
	for(size_t index = 0; index < cargo.size(); ++index)
	{
		const auto & stack = cargo[index];
		if(!stack.equipped)
			continue;
		const auto slot = firstEmptySlot(projected);
		if(!slot.validSlot())
			return std::nullopt;
		placements[index] = slot;
		projected.push_back({slot, stack.creature, stack.count});
	}

	constexpr auto maxCount = std::numeric_limits<TQuantity>::max();
	for(size_t index = 0; index < cargo.size(); ++index)
	{
		const auto & stack = cargo[index];
		if(stack.equipped)
			continue;
		const auto slot = newHorizonsHeroes::recruitmentSlot(projected, stack.creature, stack.count, maxCount);
		if(!slot.validSlot())
			return std::nullopt;
		const auto existing = std::ranges::find(projected, slot, &RecruitmentSlot::slot);
		if(existing == projected.end())
			projected.push_back({slot, stack.creature, stack.count});
		else
		{
			if(existing->creature != stack.creature || existing->count + stack.count > maxCount)
				return std::nullopt;
			existing->count += stack.count;
		}
		placements[index] = slot;
	}
	return placements;
}
}

std::optional<std::vector<SlotID>> planDelivery(const Caravan & caravan, const CGTownInstance & destination)
{
	auto projected = newHorizonsHeroes::commandArmySlots(destination);
	const auto cargo = describeCargo(caravan);
	return placeCargo(projected, cargo);
}

bool canFitCargo(const CGTownInstance & destination, std::span<const Caravan * const> inbound,
	std::span<const CargoStack> additional)
{
	auto projected = newHorizonsHeroes::commandArmySlots(destination);
	for(const auto * journey : inbound)
	{
		const auto cargo = describeCargo(*journey);
		if(!placeCargo(projected, cargo))
			return false;
	}
	return placeCargo(projected, additional).has_value();
}
}
