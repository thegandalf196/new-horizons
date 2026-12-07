/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HardLeadershipAdmission.h"

#include "NewHorizonsLeadership.h"
#include "../../CCreatureHandler.h"
#include "../../mapObjects/CGHeroInstance.h"
#include "../../callback/IGameInfoCallback.h"
#include "../../LeadershipMode.h"
#include "../../mapObjects/army/CStackInstance.h"
#include "../../nativeRules/CompiledLeadershipRules.h"

#include <algorithm>
#include <array>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <string>

namespace newHorizonsHeroes::hardLeadership
{
namespace
{
constexpr int64_t UNLIMITED = std::numeric_limits<TQuantity>::max();
using Projection = std::array<std::optional<RecruitmentSlot>, GameConstants::ARMY_SIZE>;

bool outsideStackAdmission(CreatureID creature)
{
	const auto * definition = creature.toCreature();
	return creature == CreatureID(CreatureID::ARROW_TOWERS) || definition->warMachine != ArtifactID::NONE
		|| definition->hasBonusOfType(BonusType::SIEGE_WEAPON);
}

Projection project(std::span<const RecruitmentSlot> army)
{
	Projection result;
	for(const auto & entry : army)
		if(entry.slot.validSlot() && entry.count > 0)
			result[entry.slot.getNum()] = entry;
	return result;
}

ArmySlots flatten(const Projection & projection)
{
	ArmySlots result;
	for(const auto & entry : projection)
		if(entry && entry->count > 0)
			result.push_back(*entry);
	return result;
}

std::string lineOf(const CGHeroInstance & hero, CreatureID creature)
{
	const auto * definition = creature.toCreature();
	const auto & lines = hero.getCapabilityRules()["leadership"]["resolvedCreatureLines"].Struct();
	const auto found = lines.find(definition->getJsonKey());
	return found != lines.end() ? found->second.String() : definition->getJsonKey();
}

struct MaximumCache
{
	const CGHeroInstance & hero;
	LeadershipComposition composition;
	std::map<CreatureID, int64_t> values;

	int64_t operator()(CreatureID creature)
	{
		const auto found = values.find(creature);
		if(found != values.end()) return found->second;
		return values[creature] = maximum(hero, creature, composition);
	}
};

/// One row placed against fixed maxima. Returns the count that did not fit.
int64_t placeRow(Projection & slots, std::vector<IntakePlacement> & placements, size_t row,
	CreatureID creature, int64_t count, int64_t maximumCount, Distribution distribution,
	const std::set<std::string> * forbiddenNewLines, const std::string & line, Verdict & shortfall)
{
	int64_t remaining = count;
	const auto put = [&](int index, int64_t amount)
	{
		if(amount <= 0) return;
		if(!slots[index]) slots[index] = RecruitmentSlot{SlotID(index), creature, 0};
		slots[index]->count += amount;
		placements.push_back({row, SlotID(index), amount});
		remaining -= amount;
	};
	const auto room = [&](int index)
	{
		const int64_t current = slots[index] ? slots[index]->count : 0;
		return std::max<int64_t>(0, std::min(maximumCount, UNLIMITED) - current);
	};
	bool matchingOverLimit = false;
	int best = -1;
	for(int i = 0; i < GameConstants::ARMY_SIZE; ++i)
	{
		if(!slots[i] || slots[i]->creature != creature) continue;
		matchingOverLimit |= slots[i]->count > maximumCount;
		if(best < 0 || room(i) > room(best)) best = i;
	}
	const bool newSlotAllowed = !forbiddenNewLines || !forbiddenNewLines->contains(line);
	int firstEmpty = -1;
	for(int i = 0; i < GameConstants::ARMY_SIZE && firstEmpty < 0; ++i)
		if(!slots[i]) firstEmpty = i;

	if(distribution == Distribution::SINGLE_SLOT)
	{
		int chosen = -1;
		for(int i = 0; i < GameConstants::ARMY_SIZE && chosen < 0; ++i)
			if(slots[i] && slots[i]->creature == creature && room(i) >= remaining) chosen = i;
		if(chosen < 0 && firstEmpty >= 0 && newSlotAllowed && maximumCount >= remaining) chosen = firstEmpty;
		if(chosen < 0)
		{
			chosen = best;
			if(firstEmpty >= 0 && newSlotAllowed && (chosen < 0 || maximumCount > room(chosen))) chosen = firstEmpty;
		}
		if(chosen >= 0) put(chosen, std::min(remaining, room(chosen)));
		best = chosen;
	}
	else
	{
		for(int i = 0; i < GameConstants::ARMY_SIZE && remaining > 0; ++i)
			if(slots[i] && slots[i]->creature == creature) put(i, std::min(remaining, room(i)));
		for(int i = 0; i < GameConstants::ARMY_SIZE && remaining > 0 && maximumCount > 0 && newSlotAllowed; ++i)
			if(!slots[i])
			{
				if(best < 0) best = i;
				put(i, std::min(remaining, maximumCount));
			}
		if(best < 0 && firstEmpty >= 0 && newSlotAllowed) best = firstEmpty;
	}
	if(remaining > 0 && shortfall.accepted())
	{
		const auto * destination = best >= 0 && slots[best] ? &*slots[best] : nullptr;
		if(maximumCount <= 0)
			shortfall.reason = Reason::CANNOT_COMMAND;
		else if(best < 0)
			shortfall.reason = matchingOverLimit ? Reason::OVER_LIMIT : Reason::NO_SLOT;
		else if(destination && destination->count > maximumCount)
			shortfall.reason = Reason::OVER_LIMIT;
		else
			shortfall.reason = Reason::STACK_LIMIT;
		shortfall.stack = {best >= 0 ? SlotID(best) : SlotID(), creature, destination ? destination->count : 0, maximumCount};
	}
	return remaining;
}

IntakePlan planWith(const CGHeroInstance & hero, std::span<const RecruitmentSlot> army,
	std::span<const IntakeRow> rows, IntakeMode mode, Distribution distribution,
	const LeadershipComposition & assumed, bool forbidRepeatedLines)
{
	IntakePlan plan;
	plan.accepted.assign(rows.size(), 0);
	auto slots = project(army);
	MaximumCache maxima{hero, assumed, {}};
	std::set<std::string> lines;
	if(forbidRepeatedLines)
		for(const auto & entry : slots)
			if(entry) lines.insert(lineOf(hero, entry->creature));
	for(size_t row = 0; row < rows.size(); ++row)
	{
		const auto & incoming = rows[row];
		if(incoming.count <= 0 || !incoming.creature.toCreature()) continue;
		const auto line = forbidRepeatedLines ? lineOf(hero, incoming.creature) : std::string();
		auto tentative = slots;
		std::vector<IntakePlacement> placed;
		const int64_t remaining = placeRow(tentative, placed, row, incoming.creature, incoming.count,
			maxima(incoming.creature), distribution, forbidRepeatedLines ? &lines : nullptr, line, plan.verdict);
		if(mode == IntakeMode::ATOMIC && remaining > 0) continue;
		slots = tentative;
		for(const auto & placement : placed)
			plan.accepted[row] += placement.count;
		plan.placements.insert(plan.placements.end(), placed.begin(), placed.end());
		if(forbidRepeatedLines && !placed.empty()) lines.insert(line);
	}
	plan.finalArmy = flatten(slots);
	if(mode == IntakeMode::ATOMIC && !plan.verdict.accepted())
	{
		plan.placements.clear();
		std::fill(plan.accepted.begin(), plan.accepted.end(), 0);
		plan.finalArmy = flatten(project(army));
	}
	return plan;
}
}

bool active(const CGHeroInstance & hero)
{
	const auto * rules = hero.compiledLeadership();
	return rules && rules->usesEfficiency() && hero.cb
		&& leadershipModes::capsStackAdmission(hero.cb->getLeadershipMode());
}

ArmySlots slotsOf(const CCreatureSet & army)
{
	ArmySlots result;
	for(const auto & [slot, stack] : army.Slots())
		if(stack && stack->getCount() > 0)
			result.push_back({slot, stack->getCreatureID(), stack->getCount()});
	return result;
}

LeadershipComposition composition(const CGHeroInstance & hero, std::span<const RecruitmentSlot> army)
{
	std::vector<CreatureID> creatures;
	for(const auto & entry : army)
		if(entry.count > 0)
			creatures.push_back(entry.creature);
	return captureLeadershipComposition(hero, creatures);
}

int64_t maximum(const CGHeroInstance & hero, CreatureID creature, const LeadershipComposition & composition)
{
	if(!creature.hasValue() || !creature.toCreature()) return 0;
	if(outsideStackAdmission(creature)) return UNLIMITED;
	const auto * rules = hero.compiledLeadership();
	if(!rules || !rules->usesEfficiency()) return UNLIMITED;
	// A missing captured Requirement is an explicit "cannot command", never a
	// silent zero-cost unlimited stack.
	if(rules->requirement(creature) <= 0) return 0;
	const auto readout = leadershipStackReadout(&hero, creature, 0, &composition);
	if(!readout.active || readout.requirement <= 0) return 0;
	return std::min<int64_t>(UNLIMITED, readout.effectiveLeadership / readout.requirement);
}

int64_t maximum(const CGHeroInstance & hero, CreatureID creature, std::span<const RecruitmentSlot> army)
{
	return maximum(hero, creature, composition(hero, army));
}

std::vector<StackLimit> limits(const CGHeroInstance & hero, std::span<const RecruitmentSlot> army)
{
	MaximumCache maxima{hero, composition(hero, army), {}};
	std::vector<StackLimit> result;
	for(const auto & entry : army)
		if(entry.count > 0)
			result.push_back({entry.slot, entry.creature, entry.count, maxima(entry.creature)});
	return result;
}

std::vector<StackLimit> overLimitStacks(const CGHeroInstance & hero)
{
	std::vector<StackLimit> result;
	if(!active(hero)) return result;
	for(const auto & limit : limits(hero, slotsOf(hero)))
		if(limit.overLimit())
			result.push_back(limit);
	return result;
}

Verdict evaluate(const CGHeroInstance & hero, std::span<const RecruitmentSlot> before,
	std::span<const RecruitmentSlot> after)
{
	MaximumCache beforeMaxima{hero, composition(hero, before), {}};
	MaximumCache afterMaxima{hero, composition(hero, after), {}};
	std::map<CreatureID, std::vector<const RecruitmentSlot *>> finalOver, previousOver;
	for(const auto & entry : after)
		if(entry.count > 0 && entry.count > afterMaxima(entry.creature))
			finalOver[entry.creature].push_back(&entry);
	if(finalOver.empty()) return {};
	for(const auto & entry : before)
		if(entry.count > 0 && entry.count > beforeMaxima(entry.creature))
			previousOver[entry.creature].push_back(&entry);

	const auto byCount = [](const RecruitmentSlot * left, const RecruitmentSlot * right)
	{
		return left->count != right->count ? left->count > right->count : left->slot < right->slot;
	};
	for(auto & [creature, stacks] : finalOver)
	{
		std::ranges::sort(stacks, byCount);
		auto & preserved = previousOver[creature];
		std::ranges::sort(preserved, byCount);
		const int64_t finalMaximum = afterMaxima(creature);
		const int64_t previousMaximum = beforeMaxima(creature);
		for(size_t index = 0; index < stacks.size(); ++index)
		{
			const auto & stack = *stacks[index];
			const bool keptOverflow = index < preserved.size() && stack.count <= preserved[index]->count
				&& stack.count - finalMaximum <= preserved[index]->count - previousMaximum;
			if(keptOverflow) continue;
			Verdict verdict;
			verdict.stack = {stack.slot, creature, stack.count, finalMaximum};
			if(finalMaximum <= 0)
				verdict.reason = Reason::CANNOT_COMMAND;
			else if(index < preserved.size())
			{
				// Name the existing over-limit stack as it is now, not the refused projection.
				verdict.reason = Reason::OVER_LIMIT;
				verdict.stack = {preserved[index]->slot, creature, preserved[index]->count, finalMaximum};
			}
			else if(stack.count <= previousMaximum && std::ranges::any_of(before, [&stack](const auto & entry)
				{
					return entry.slot == stack.slot && entry.creature == stack.creature && entry.count >= stack.count;
				}))
				verdict.reason = Reason::COMPOSITION;
			else
				verdict.reason = Reason::STACK_LIMIT;
			return verdict;
		}
	}
	return {};
}

int64_t IntakePlan::total() const
{
	int64_t result = 0;
	for(const auto count : accepted) result += count;
	return result;
}

IntakePlan planIntake(const CGHeroInstance & hero, std::span<const RecruitmentSlot> army,
	std::span<const IntakeRow> rows, IntakeMode mode, Distribution distribution)
{
	// Composition perks depend on the completed army. Try the composition the
	// complete intake would produce, then the conservative one without
	// composition perks (always within every final maximum), then the same
	// without new repeated lines so an existing Regimental Organization holds.
	std::vector<CreatureID> optimisticStacks;
	std::set<CreatureID> present;
	for(const auto & entry : army)
		if(entry.count > 0)
		{
			optimisticStacks.push_back(entry.creature);
			present.insert(entry.creature);
		}
	for(const auto & row : rows)
		if(row.count > 0 && row.creature.toCreature() && present.insert(row.creature).second)
			optimisticStacks.push_back(row.creature);
	LeadershipComposition conservative = captureLeadershipComposition(hero, std::span<const CreatureID>());
	conservative.regimentalOrganization = false;
	conservative.combinedArms = false;

	std::optional<IntakePlan> chosen;
	std::optional<Verdict> firstShortfall;
	const auto consider = [&](const LeadershipComposition & assumed, bool forbidRepeatedLines)
	{
		auto plan = planWith(hero, army, rows, mode, distribution, assumed, forbidRepeatedLines);
		if(!firstShortfall && !plan.verdict.accepted()) firstShortfall = plan.verdict;
		const auto verdict = evaluate(hero, army, plan.finalArmy);
		if(!verdict.accepted()) return;
		const bool better = !chosen || (plan.complete() && !chosen->complete())
			|| (plan.complete() == chosen->complete() && plan.total() > chosen->total());
		if(better) chosen = std::move(plan);
	};
	consider(captureLeadershipComposition(hero, optimisticStacks), false);
	if(!chosen || !chosen->complete())
	{
		consider(conservative, false);
		consider(conservative, true);
	}
	if(!chosen)
	{
		IntakePlan empty;
		empty.accepted.assign(rows.size(), 0);
		empty.finalArmy = flatten(project(army));
		empty.verdict = firstShortfall.value_or(Verdict{Reason::COMPOSITION, {}});
		return empty;
	}
	return *chosen;
}

int64_t admissibleRecruitment(const CGHeroInstance & hero, std::span<const RecruitmentSlot> army,
	CreatureID creature, int64_t count)
{
	if(count <= 0) return 0;
	const std::array<IntakeRow, 1> row{IntakeRow{creature, count}};
	return planIntake(hero, army, row, IntakeMode::PARTIAL, Distribution::SINGLE_SLOT).total();
}

StackLimit singleDestinationRoom(const CGHeroInstance & hero, std::span<const RecruitmentSlot> army,
	CreatureID creature)
{
	const std::array<IntakeRow, 1> row{IntakeRow{creature, UNLIMITED}};
	const auto plan = planIntake(hero, army, row, IntakeMode::PARTIAL, Distribution::SINGLE_SLOT);
	StackLimit result;
	result.creature = creature;
	if(plan.placements.empty())
	{
		result.slot = plan.verdict.stack.slot;
		result.count = plan.verdict.stack.count;
		result.maximum = plan.verdict.stack.maximum;
		return result;
	}
	const auto & placement = plan.placements.front();
	result.slot = placement.slot;
	for(const auto & entry : army)
		if(entry.slot == placement.slot && entry.count > 0)
			result.count = entry.count;
	result.maximum = result.count + placement.count;
	return result;
}
}
