/*
 * SkeletonTransformer.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "../entities/hero/NewHorizonsLeadership.h"
#include "../entities/hero/HardLeadershipAdmission.h"
#include "SkeletonTransformer.h"

#include "CGHeroInstance.h"
#include "army/CArmedInstance.h"
#include "../entities/hero/NewHorizonsCapabilityRules.h"
#include "../nativeRules/CompiledCapabilityRules.h"
#include "../callback/IGameInfoCallback.h"

#include <algorithm>
#include <array>
#include <limits>

namespace newHorizonsSkeletonTransformer
{
namespace
{
namespace hard = newHorizonsHeroes::hardLeadership;

hard::ArmySlots transformerSlots(std::span<const ProjectedStack> stacks)
{
	hard::ArmySlots result;
	for(const auto & stack : stacks)
		result.push_back({stack.slot, stack.creature, stack.count});
	return result;
}

/// Skeleton maximum of the army after the sacrifice: Hard on the remaining
/// army, the historical slot capacity otherwise, unlimited without a hero.
int64_t transformerSkeletonMaximum(const CArmedInstance & army, std::span<const ProjectedStack> armyStacks,
	const std::array<bool, GameConstants::ARMY_SIZE> & selected)
{
	const auto * hero = dynamic_cast<const CGHeroInstance *>(&army);
	if(hero && hard::active(*hero))
	{
		hard::ArmySlots remaining;
		for(const auto & stack : armyStacks)
			if(!selected[stack.slot.getNum()])
				remaining.push_back({stack.slot, stack.creature, stack.count});
		if(std::ranges::none_of(remaining, [](const auto & stack) { return stack.creature == CreatureID::SKELETON; }))
			remaining.push_back({SlotID(), CreatureID::SKELETON, 1});
		return std::min<int64_t>(std::numeric_limits<int>::max(), hard::maximum(*hero, CreatureID::SKELETON, remaining));
	}
	if(hero)
		if(const auto capacity = hero->getLeadershipSlotCapacity(CreatureID::SKELETON))
			return std::min<int64_t>(std::numeric_limits<int>::max(), capacity->maximum);
	return std::numeric_limits<int>::max();
}

/// Hard Leadership: the conversion must not push another stack over its final maximum.
bool transformerBreaksHardLimit(const CArmedInstance & army, std::span<const ProjectedStack> before,
	std::span<const ProjectedStack> after)
{
	const auto * hero = dynamic_cast<const CGHeroInstance *>(&army);
	return hero && hard::active(*hero)
		&& !hard::evaluate(*hero, transformerSlots(before), transformerSlots(after)).accepted();
}

/// Ordinary hit points convert at the percentage; an Ossuary Rites allowance converts at full value.
int64_t convertedHitPoints(int64_t sacrificed, int64_t lossless, int percent)
{
	// Divide before multiplying to keep even large valid aggregate HP safe.
	const int64_t ordinary = sacrificed - lossless;
	return (ordinary / 100) * percent + ((ordinary % 100) * percent) / 100 + lossless;
}

Plan planWithPercent(const CArmedInstance & army, std::span<const SlotID> selectedSlots,
	std::optional<int> percent, int64_t losslessAllowance = 0)
{
	Plan result;
	for(const auto & [slot, stack] : army.Slots())
	{
		if(stack)
			result.projectedArmy.push_back({slot, stack->getCreatureID(), stack->getCount()});
	}
	if(!percent)
	{
		result.status = PlanStatus::LEGACY_RULES;
		return result;
	}
	if(selectedSlots.empty())
		return result;

	std::array<bool, GameConstants::ARMY_SIZE> selected{};
	for(const auto slot : selectedSlots)
	{
		if(!slot.validSlot() || !army.hasStackAtSlot(slot) || !army.getStackPtr(slot))
		{
			result.status = PlanStatus::INVALID_SLOT;
			return result;
		}
		if(selected[slot.getNum()])
		{
			result.status = PlanStatus::DUPLICATE_SLOT;
			return result;
		}
		selected[slot.getNum()] = true;
	}
	for(const auto & [slot, stack] : army.Slots())
	{
		if(!slot.validSlot() || !stack || !stack->getCreature() || stack->getCount() <= 0)
		{
			result.status = PlanStatus::INVALID_COUNT;
			return result;
		}
		if(!selected[slot.getNum()])
			continue;

		// Sacrificed adventure HP includes the live stack's attached bonuses.
		// There is no battle wound state in an adventure army.
		const int64_t health = stack->getMaxHealth();
		const int64_t count = stack->getCount();
		if(health <= 0)
		{
			result.status = PlanStatus::INVALID_COUNT;
			return result;
		}
		if(count > (std::numeric_limits<int64_t>::max() - result.sacrificedHitPoints) / health)
		{
			result.status = PlanStatus::HP_OVERFLOW;
			return result;
		}
		result.sacrificedHitPoints += count * health;
	}
	result.losslessHitPoints = std::clamp<int64_t>(losslessAllowance, 0, result.sacrificedHitPoints);
	result.convertedHitPoints = convertedHitPoints(result.sacrificedHitPoints, result.losslessHitPoints, *percent);
	// Output HP comes from the live creature definition, without attaching a
	// hypothetical Skeleton stack to the hero's bonus graph.
	const auto * skeleton = CreatureID(CreatureID::SKELETON).toCreature();
	if(!skeleton || skeleton->getMaxHealth() == 0)
	{
		result.status = PlanStatus::INVALID_COUNT;
		return result;
	}
	result.skeletonCount = result.convertedHitPoints / skeleton->getMaxHealth();
	if(result.skeletonCount == 0)
	{
		result.status = PlanStatus::ZERO_OUTPUT;
		return result;
	}

	const int64_t maximum = transformerSkeletonMaximum(army, result.projectedArmy, selected);
	if(maximum <= 0)
	{
		result.status = PlanStatus::LEADERSHIP_LIMIT;
		return result;
	}

	std::vector<ProjectedStack> projected;
	for(const auto & stack : result.projectedArmy)
		if(!selected[stack.slot.getNum()])
			projected.push_back(stack);
	std::vector<OutputStack> outputs;
	int64_t remaining = result.skeletonCount;
	for(auto & stack : projected)
	{
		if(stack.creature != CreatureID::SKELETON || stack.count >= maximum
			|| !newHorizonsHeroes::armySlotAccepts(&army, stack.slot, CreatureID::SKELETON, stack.count))
			continue;
		const int64_t added = std::min(remaining, maximum - stack.count);
		if(added > 0)
		{
			stack.count += added;
			outputs.push_back({stack.slot, stack.count});
			remaining -= added;
		}
	}
	// Stable ascending slots make preview and server output independent of the
	// order in which source icons were selected.
	for(int index = 0; index < GameConstants::ARMY_SIZE && remaining > 0; ++index)
	{
		if(!selected[index])
			continue;
		const int64_t count = std::min(remaining, maximum);
		const SlotID slot(index);
		if(!newHorizonsHeroes::armySlotAccepts(&army, slot, CreatureID::SKELETON, count))
			continue;
		projected.push_back({slot, CreatureID::SKELETON, count});
		outputs.push_back({slot, count});
		remaining -= count;
	}
	if(remaining > 0)
	{
		result.status = PlanStatus::OUTPUT_CAPACITY;
		return result;
	}
	if(projected.empty() && army.needsLastStack())
	{
		result.status = PlanStatus::LAST_STACK;
		return result;
	}
	std::sort(projected.begin(), projected.end(), [](const auto & lhs, const auto & rhs)
	{
		return lhs.slot < rhs.slot;
	});
	if(transformerBreaksHardLimit(army, result.projectedArmy, projected))
	{
		result.status = PlanStatus::LEADERSHIP_LIMIT;
		return result;
	}
	result.outputs = std::move(outputs);
	result.projectedArmy = std::move(projected);
	result.status = PlanStatus::READY;
	return result;
}
}

Plan plan(const CArmedInstance & army, std::span<const SlotID> selectedSlots, const JsonNode & rules)
{
	return planWithPercent(army, selectedSlots, newHorizonsHeroes::capabilitySkeletonTransformerHealthPercent(rules));
}

Plan plan(const CArmedInstance & army, std::span<const SlotID> selectedSlots, const IGameInfoCallback & world,
	int64_t losslessAllowance)
{
	const auto * compiled = world.getCompiledHeroCapabilityRules();
	const auto percent = compiled ? compiled->skeletonTransformerHealthPercent()
		: newHorizonsHeroes::capabilitySkeletonTransformerHealthPercent(world.getHeroCapabilityRules());
	return planWithPercent(army, selectedSlots, percent, losslessAllowance);
}

}
