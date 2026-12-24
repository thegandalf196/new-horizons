/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "ArmyRefit.h"
#include "RewardRows.h"
#include <map>
#include "../../lib/CCreatureHandler.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/entities/hero/FightingTroops.h"
#include "../../lib/entities/hero/HardLeadershipAdmission.h"
#include "../../lib/gameState/UpgradeInfo.h"
#include "../../lib/entities/hero/NewHorizonsLeadership.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/TownRecruitmentOffers.h"
#include "../../lib/mapObjects/army/CStackInstance.h"
#include <cmath>

namespace horizons
{
namespace
{
namespace hard = newHorizonsHeroes::hardLeadership;

/// An exchange must improve the slot by this share, or troops would change hands for nothing.
constexpr double worthwhile = 1.1;
/// Two commands for each of seven slots, and a few that the server refuses.
constexpr int maximumRefitCommands = 20;

struct Supply
{
	CreatureID creature;
	int count = 0;
	std::optional<SlotID> garrison;
	int row = -1;
};

double stackStrength(const CGHeroInstance & hero, CreatureID creature, int64_t count)
{
	const auto efficiency = newHorizonsHeroes::stackLeadershipEfficiency(&hero, creature, static_cast<int>(count), &hero);
	return static_cast<double>(count) * creature.toCreature()->getAIValue() * std::sqrt(efficiency);
}

std::vector<Supply> suppliesOf(const CGTownInstance & town)
{
	std::vector<Supply> result;
	for(const auto & [slot, stack] : town.Slots())
		result.push_back({stack->getCreatureID(), stack->getCount(), slot});
	for(size_t row = 0; row < town.creatures.size(); ++row)
	{
		const auto offer = townRecruitmentOffers::query(town, row, town.getOwner());
		if(!offer || !offer->available)
			continue;
		const int stock = static_cast<int>(std::min<uint32_t>(offer->available, std::numeric_limits<int>::max()));
		for(const auto creature : offer->choices)
			result.push_back({creature, stock, std::nullopt, static_cast<int>(row)});
	}
	return result;
}
}

std::vector<Refit> planRefits(CCallback & cb, const CGTownInstance & town, const CGHeroInstance & hero, int reserve, double room)
{
	std::vector<Refit> plan;
	// Slots of a Command army are assigned by their own planner, and a resident hero owns the garrison.
	if(hero.getArmyCommand() || town.getGarrisonHero())
		return plan;
	const bool capped = hard::active(hero);
	auto army = hard::slotsOf(hero);
	// What a slot holds over the hero's limit adds nothing in battle. A slot is looked at once, so these stay right.
	const auto fighting = newHorizonsHeroes::fightingTroops(hero);
	auto supplies = suppliesOf(town);
	auto budget = cb.getResourceAmount();
	budget[GameResID::GOLD] = std::max(0, budget[GameResID::GOLD] - reserve);
	std::set<SlotID> settled;
	// The slots are filled one after another, and most supplies are asked about for each of them again.
	std::map<std::pair<CreatureID,int64_t>,double> strengths;
	const auto strengthOf = [&](CreatureID creature, int64_t count)
	{
		const auto [known, added] = strengths.try_emplace({creature, count}, 0);
		if(added)
			known->second = stackStrength(hero, creature, count);
		return known->second;
	};
	std::map<std::pair<CreatureID,int>,int> affordable; // until the budget changes
	while(settled.size() < GameConstants::ARMY_SIZE)
	{
		// An empty slot is filled first; without one the weakest stack makes room.
		SlotID target;
		double present = std::numeric_limits<double>::max();
		for(int index = 0; index < GameConstants::ARMY_SIZE; ++index)
		{
			const SlotID slot(index);
			if(settled.contains(slot))
				continue;
			const auto stack = std::ranges::find(army, slot, &newHorizonsHeroes::RecruitmentSlot::slot);
			const double strength = stack == army.end() ? 0 : strengthOf(stack->creature, fighting.contains(slot) ? fighting.at(slot) : 0);
			if(strength < present)
			{
				present = strength;
				target = slot;
			}
		}
		if(!target.validSlot())
			break;
		auto others = army;
		std::erase_if(others, [target](const auto & stack) { return stack.slot == target; });
		Refit best;
		Supply * source = nullptr;
		for(auto & supply : supplies)
		{
			int64_t count = supply.count;
			if(!supply.garrison)
			{
				const auto [known, added] = affordable.try_emplace({supply.creature, supply.count}, 0);
				if(added)
					known->second = town.getRecruitmentAmount(supply.creature, budget, supply.count, &hero);
				count = known->second;
			}
			if(capped)
				count = std::min(count, hard::maximum(hero, supply.creature, others));
			if(const auto most = (room + present) / std::max(1, supply.creature.toCreature()->getAIValue()); most < static_cast<double>(count))
				count = static_cast<int64_t>(most);
			if(count <= 0)
				continue;
			const double strength = strengthOf(supply.creature, count);
			if(strength > worthwhile * present && strength - present > best.gain)
			{
				best = {target, others.size() < army.size(), supply.creature, static_cast<int>(count), supply.garrison, supply.row, strength - present};
				source = &supply;
			}
		}
		if(!source)
			break; // The remaining slots hold more than this one.
		if(!best.garrison)
			for(auto & supply : supplies)
				supply.count -= supply.row == best.row ? best.count : 0;
		else
			source->count -= best.count;
		if(!best.garrison)
		{
			budget -= town.getRecruitmentCost(best.creature) * best.count;
			affordable.clear();
		}
		army = others;
		army.push_back({target, best.creature, best.count});
		settled.insert(target);
		room -= best.gain;
		plan.push_back(best);
	}
	return plan;
}

double RefitLedger::gain(CCallback & cb, const CGTownInstance & town, const CGHeroInstance & hero)
{
	std::vector<int64_t> key{cb.getCalendar().getCurrentDay(), hero.level, town.getGarrisonHero() ? 1 : 0};
	for(const auto & amount : cb.getResourceAmount())
		key.push_back(amount);
	for(const auto * army : {static_cast<const CCreatureSet *>(&town), static_cast<const CCreatureSet *>(&hero)})
	{
		key.push_back(-1);
		for(const auto & [slot, stack] : army->Slots())
			key.insert(key.end(), {slot.getNum(), stack->getCreatureID().getNum(), stack->getCount()});
	}
	for(const auto & [stock, choices] : town.creatures)
		key.insert(key.end(), {static_cast<int64_t>(stock), static_cast<int64_t>(choices.size())});
	auto & entry = entries[{town.id, hero.id}];
	if(entry.key == key)
		return entry.gain;
	entry = {std::move(key), 0};
	for(const auto & refit : planRefits(cb, town, hero, 0))
		entry.gain += refit.gain;
	return entry.gain;
}

bool refitVisitor(CCallback & cb, const CGTownInstance & town, std::set<std::pair<ObjectInstanceID,int>> & attempts, int reserve, double room)
{
	const auto * hero = town.getVisitingHero();
	if(!hero || hero->getOwner() != town.getOwner())
		return false;
	int step = 0;
	while(step < maximumRefitCommands && attempts.contains({hero->id, -7000 - step}))
		++step;
	const auto plan = step < maximumRefitCommands ? planRefits(cb, town, *hero, reserve, room) : std::vector<Refit>{};
	if(plan.empty())
		return false;
	const auto & next = plan.front();
	attempts.emplace(hero->id, -7000 - step);
	attempts.emplace(town.id, -2); // The stack left behind must not be handed straight back today.
	if(next.replaces)
	{
		const auto left = town.getSlotFor(hero->getStack(next.slot).getCreature());
		if(left.validSlot())
		{
			logAi->debug("HorizonsAI hero %d leaves %d of creature %d in town %d for %d of creature %d", hero->id.getNum(),
				hero->getStackCount(next.slot), hero->getStack(next.slot).getCreatureID().getNum(), town.id.getNum(),
				next.count, next.creature.getNum());
			cb.mergeOrSwapStacks(hero, &town, next.slot, left);
			return true;
		}
		// A full garrison can only trade places with a whole stack.
		if(!next.garrison || town.getStackCount(*next.garrison) != next.count)
			return false;
		cb.swapCreatures(&town, hero, *next.garrison, next.slot);
		return true;
	}
	if(!next.garrison)
		cb.recruitCreatures(&town, hero, next.creature, next.count, next.row);
	else if(town.getStackCount(*next.garrison) == next.count)
		cb.swapCreatures(&town, hero, *next.garrison, next.slot);
	else
		cb.splitStack(&town, hero, *next.garrison, next.slot, next.count);
	return true;
}

bool stationTroops(CCallback & cb, const CGTownInstance & town, std::set<std::pair<ObjectInstanceID,int>> & attempts, double surplus)
{
	const auto * hero = town.getVisitingHero();
	if(!hero || hero->getOwner() != town.getOwner() || hero->getArmyCommand() || town.getGarrisonHero())
		return false;
	SlotID strongest;
	uint64_t power = 0;
	for(const auto & [slot, stack] : hero->Slots())
		if(town.getSlotFor(stack->getCreature()).validSlot() && stack->getPower() > power
			&& (hero->stacksCount() > 1 || stack->getCount() > 1) && !attempts.contains({hero->id, -7500 - slot.getNum()}))
		{
			strongest = slot;
			power = stack->getPower();
		}
	if(!strongest.validSlot())
		return false;
	attempts.emplace(hero->id, -7500 - strongest.getNum());
	attempts.emplace(town.id, -2); // What it leaves must not be handed straight back today.
	logAi->debug("HorizonsAI hero %d stations %d of creature %d in town %d, %.0f above what it carries about", hero->id.getNum(),
		hero->getStackCount(strongest), hero->getStack(strongest).getCreatureID().getNum(), town.id.getNum(), surplus);
	if(hero->stacksCount() > 1)
		cb.mergeOrSwapStacks(hero, &town, strongest, town.getSlotFor(hero->getStack(strongest).getCreature()));
	else
		cb.bulkMoveArmy(hero->id, town.id, strongest);
	return true;
}

std::optional<Upgrade> planUpgrade(CCallback & cb, const CGTownInstance & town, int reserve)
{
	const auto * hero = town.getVisitingHero();
	// The slots of a Command army are assigned by their own planner.
	if(!hero || hero->getOwner() != town.getOwner() || hero->getArmyCommand())
		return std::nullopt;
	auto budget = cb.getResourceAmount();
	budget[GameResID::GOLD] = std::max(0, budget[GameResID::GOLD] - reserve);
	const double goldWorth = adventureSettings().heroes.goldWorth;
	std::optional<Upgrade> best;
	for(const auto & [slot, stack] : hero->Slots())
	{
		const int count = stack->getCount();
		UpgradeInfo offer(stack->getCreatureID());
		cb.fillUpgradeInfo(hero, slot, offer);
		for(const auto creature : offer.getAvailableUpgrades())
		{
			const auto price = offer.getUpgradeCostsFor(creature) * count;
			const double gain = stackStrength(*hero, creature, count) - stackStrength(*hero, stack->getCreatureID(), count) - goldWorth * price[GameResID::GOLD];
			if(gain <= (best ? best->gain : 0) || !budget.canAfford(price))
				continue;
			if(hard::active(*hero))
			{
				auto others = hard::slotsOf(*hero);
				std::erase_if(others, [target = slot](const auto & other) { return other.slot == target; });
				if(hard::maximum(*hero, creature, others) < count)
					continue;
			}
			best = Upgrade{slot, creature, gain};
		}
	}
	return best;
}

bool upgradeVisitor(CCallback & cb, const CGTownInstance & town, std::set<std::pair<ObjectInstanceID,int>> & attempts, int reserve)
{
	const auto upgrade = planUpgrade(cb, town, reserve);
	if(!upgrade || !attempts.emplace(town.getVisitingHero()->id, -5000 - upgrade->slot.getNum()).second)
		return false;
	const auto * hero = town.getVisitingHero();
	logAi->debug("HorizonsAI hero %d upgrades %d of creature %d to %d, worth %.0f", hero->id.getNum(), hero->getStackCount(upgrade->slot),
		hero->getStack(upgrade->slot).getCreatureID().getNum(), upgrade->creature.getNum(), upgrade->gain);
	cb.upgradeCreature(hero, upgrade->slot, upgrade->creature); // Its answer says nothing: wait for the server like any other command.
	return true;
}
}
