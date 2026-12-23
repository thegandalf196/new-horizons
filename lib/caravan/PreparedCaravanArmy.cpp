/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include <set>
#include "PreparedCaravanArmy.h"
#include "CaravanDelivery.h"
#include "../bonuses/NativeBonusGraphAccess.h"
#include "../bonuses/PreparedBonusGraphFinalization.h"
#include "../bonuses/ProjectedBonusGraph.h"
#include "../mapObjects/CGTownInstance.h"
#include "../mapObjects/army/TroopMorale.h"
#include "../entities/faction/CTownHandler.h"
#include "../GameLibrary.h"
#include "../gameState/CGameState.h"
#include "../mapping/CMap.h"
#include "../mapObjects/CGHeroInstance.h"
#include "../entities/hero/NewHorizonsHoardedPower.h"
#include "../entities/hero/CHero.h"
#include "../spells/NewHorizonsMagic.h"
#include "../battle/BattleInfo.h"
#include "../battle/SideInBattle.h"

namespace caravans
{
struct PreparedCaravanArmy::Data
{
	struct Value
	{
		CStackInstance * stack;
		CArmedInstance * army;
		TQuantity count;
		TExpType experience;
		newHorizonsTraining::Receipt training;
		int32_t marchDay;
		uint16_t march;
	};
	struct HeroValue
	{
		CGHeroInstance * hero;
		newHorizonsHeroes::SpellPointState points;
		SideInBattle * side;
		int32_t temporaryBuffer;
	};
	std::vector<HeroValue> heroValues;
	NativeBonusGraphAccess access;
	// Retire owned nodes only after the projected graph and finalizer retire.
	std::vector<std::unique_ptr<CStackInstance>> retired;
	std::vector<std::unique_ptr<CStackInstance>> created;
	ProjectedBonusGraph graph;
	std::vector<Value> values;
	std::unique_ptr<PreparedBonusGraphFinalization> finalizer;
	CGTownInstance * town = nullptr;
	Caravan * caravan = nullptr;
	std::vector<TownOrder> transfers;
	std::map<SlotID, CStackInstance *> remaining;
	TSlots newSlots;
	std::vector<SlotID> deliverySlots;
	std::vector<bool> moved;
	bool delivery = false;
	bool committed = false;

	Value & value(CStackInstance & stack)
	{
		const auto found = std::ranges::find(values, &stack, &Value::stack);
		if(found != values.end()) return *found;
		values.push_back({&stack, stack.armyInstance, stack.getCount(), stack.totalExperience,
			stack.trainingReceipt, stack.marchLeftDay, stack.marchLeft});
		return values.back();
	}

	void prepareTraining(Value & entry)
	{
		entry.training.validate();
		graph.capture(*entry.stack);
		std::vector<std::shared_ptr<Bonus>> remove;
		for(const auto & bonus : graph.values(*entry.stack).exported)
			if(bonus->source == BonusSource::SECONDARY_SKILL && bonus->stacking == "new-horizons:fieldInstructor")
				remove.push_back(bonus);
		for(const auto & bonus : remove) graph.removeExported(*entry.stack, bonus);
		if(entry.training.fieldTrained)
		{
			auto bonus = std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::PRIMARY_SKILL,
				BonusSource::SECONDARY_SKILL, 1,
				BonusSourceID(SecondarySkill(SecondarySkill::decode(newHorizonsTraining::SKILL))),
				BonusSubtypeID(PrimarySkill::ATTACK));
			bonus->stacking = "new-horizons:fieldInstructor";
			bonus->description.appendRawString("Field Instructor: +1 Creature Attack (trained).");
			graph.addExported(*entry.stack, bonus);
		}
		graph.nodeHasChanged(*entry.stack);
	}

	void prepareMorale(CGTownInstance & town, const std::map<SlotID, CStackInstance *> & slots)
	{
		std::set<FactionID> factions;
		bool undead = false;
		for(const auto & [slot, stack] : slots)
		{
			factions.insert(stack->getCreatureID().toEntity(LIBRARY)->getFactionID());
			undead = undead || graph.view(*stack).hasBonusOfType(BonusType::UNDEAD);
		}
		size_t count = factions.size();
		const auto & townView = graph.view(town);
		if(townView.hasBonusOfType(BonusType::ALIGNMENT_MIX) || townView.hasBonusOfType(BonusType::NONEVIL_ALIGNMENT_MIX))
		{
			size_t mixable = 0;
			for(auto faction : factions)
			{
				const auto alignment = LIBRARY->factions()->getById(faction)->getAlignment();
				const bool compatible = (alignment == EAlignment::GOOD || alignment == EAlignment::NEUTRAL)
					&& townView.hasBonusOfType(BonusType::NONEVIL_ALIGNMENT_MIX);
				if(compatible || townView.hasBonusOfType(BonusType::ALIGNMENT_MIX, BonusCustomSubtype::alignment(alignment)))
					++mixable;
			}
			if(mixable) count -= mixable - 1;
		}
		std::shared_ptr<Bonus> oldMorale, oldUndead;
		const auto troopMorale = troopMoraleSelector();
		for(const auto & bonus : graph.values(town).exported)
		{
			if(bonus->source != BonusSource::ARMY) continue;
			if(bonus->sid == BonusSourceID(BonusCustomSource::undeadMoraleDebuff)) oldUndead = bonus;
			if(!oldMorale && troopMorale(bonus.get())) oldMorale = bonus;
		}
		auto morale = oldMorale ? std::make_shared<Bonus>(*oldMorale) :
			std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::MORALE, BonusSource::ARMY, 0, BonusSourceID());
		morale->description = MetaString();
		if(count == 1)
		{
			morale->val = 1;
			morale->description.appendTextID("core.arraytxt.115");
		}
		else if(!factions.empty())
		{
			morale->val = 2 - static_cast<int32_t>(count);
			morale->description.appendTextID("core.arraytxt.114");
			morale->description.replaceNumber(count);
		}
		if(oldMorale) graph.removeExported(town, oldMorale);
		graph.addExported(town, morale);
		graph.nodeHasChanged(town);
		if(undead && !oldUndead)
		{
			auto bonus = std::make_shared<Bonus>(BonusDuration::PERMANENT, BonusType::MORALE,
				BonusSource::ARMY, -1, BonusCustomSource::undeadMoraleDebuff);
			bonus->description.appendTextID("core.arraytxt.116");
			graph.addExported(town, bonus);
		}
		else if(!undead && oldUndead) graph.removeExported(town, oldUndead);
	}

	void prepareHeroCapacities(CGTownInstance & town)
	{
		auto & world = dynamic_cast<CGameState &>(*town.cb);
		if(!newHorizonsMagic::spellPointRulesActive(world.getMagicRules())) return;
		// An army change can propagate a primary bonus through a player. Only
		// heroes reached by the projected invalidations need a new mana budget.
		// Ordinary cargo must not rewrite every hero and tavern candidate.
		std::set<const CBonusSystemNode *> affected;
		for(const auto & event : graph.invalidationEvents())
			for(const auto * node : event.targets)
				if(node->getNodeType() == BonusNodeType::HERO)
					affected.insert(node);
		if(affected.empty())
			return;
		auto heroes = world.getMap().getObjects<CGHeroInstance>();
		for(const auto type : world.getMap().getHeroesInPool())
			if(auto * hero = world.getMap().tryGetFromHeroPool(type)) heroes.push_back(hero);
		for(auto * hero : heroes)
		{
			if(!affected.contains(hero) || !hero->areSpellPointsInitialized())
				continue;
			graph.capture(*hero);
			const auto primary = graph.query(*hero, Selector::type()(BonusType::PRIMARY_SKILL), false);
			const int knowledge = hero->getProjectedPrimSkillLevel(PrimarySkill::KNOWLEDGE, *primary);
			const int maximum = hero->manaLimitForKnowledge(knowledge, 0);
			HeroValue prepared{hero, hero->spellPointState, nullptr, 0};
			prepared.points.clampNormal(maximum);
			if(hero->getHeroType() && hero->getHeroType()->getJsonKey() == "core:nagash")
				if(const auto rules = newHorizonsHeroes::hoardedPowerRules(hero->getPrimaryGrowthRules()))
				{
					const int cap = newHorizonsHeroes::hoardedPowerCap(*rules, hero->level, maximum);
					const int lost = std::max(0, prepared.points.getBuffer() - cap);
					prepared.points.removeBuffer(lost);
					for(auto & battle : world.currentBattles)
						if(battle)
							for(const auto side : {BattleSide::ATTACKER, BattleSide::DEFENDER})
							{
								auto & candidate = battle->getSide(side);
								if(candidate.heroID == hero->id)
								{
									prepared.side = &candidate;
									prepared.temporaryBuffer = candidate.temporaryBufferRemaining
										- std::min(candidate.temporaryBufferRemaining, lost);
								}
							}
				}
			heroValues.push_back(std::move(prepared));
		}
	}

	void prepare(CGTownInstance & town, const std::map<SlotID, CStackInstance *> & slots)
	{
		graph.capture(town);
		for(auto & entry : values)
		{
			graph.capture(*entry.stack);
			if(entry.stack->getArmy() != entry.army)
			{
				if(entry.stack->getArmy()) graph.detachFrom(*entry.stack, *entry.stack->getArmy());
				if(entry.army) graph.attachTo(*entry.stack, *entry.army);
			}
			prepareTraining(entry);
		}
		prepareMorale(town, slots);
		prepareHeroCapacities(town);
		std::map<const CBonusSystemNode *, CBonusSystemNode *> authority;
		authority.emplace(&town, &town);
		for(auto & entry : values) authority.emplace(entry.stack, entry.stack);
		const auto captured = graph.capturedNodes();
		for(const auto * node : captured)
		{
			for(auto * writable : graph.values(*node).children) authority.emplace(writable, writable);
			for(auto * writable : graph.values(*node).propagatingParents) authority.emplace(writable, writable);
		}
		TNodesVector writable;
		TCNodesVector readOnly;
		for(const auto * node : captured)
		{
			const auto found = authority.find(node);
			if(found == authority.end()) readOnly.push_back(node);
			else writable.push_back(found->second);
		}
		finalizer = std::make_unique<PreparedBonusGraphFinalization>(graph, writable, readOnly);
	}

	bool commit() noexcept
	{
		static_assert(std::is_nothrow_swappable_v<newHorizonsTraining::Receipt>);
		if(committed || !finalizer->commit()) return false;
		for(auto & entry : values)
		{
			entry.stack->CStackBasicDescriptor::count = entry.count;
			entry.stack->totalExperience = entry.experience;
			std::swap(entry.stack->trainingReceipt, entry.training);
			entry.stack->marchLeftDay = entry.marchDay;
			entry.stack->marchLeft = entry.march;
			entry.stack->armyInstance = entry.army;
		}
		for(const auto & entry : heroValues)
		{
			entry.hero->spellPointState = entry.points;
			entry.hero->spellPointCapacityRevision.reset();
			if(entry.side) entry.side->temporaryBufferRemaining = entry.temporaryBuffer;
		}
		if(delivery)
		{
			for(size_t index = 0; index < caravan->cargo.size(); ++index)
				if(moved[index]) newSlots.find(deliverySlots[index])->second = std::move(caravan->cargo[index]);
				else retired.push_back(std::move(caravan->cargo[index]));
			town->stacks.merge(newSlots);
		}
		else
		{
			size_t index = 0;
			for(const auto & order : transfers)
			{
				const auto found = town->stacks.find(order.slot);
				if(!remaining.contains(order.slot))
				{
					caravan->cargo.push_back(std::move(found->second));
					town->stacks.erase(found);
				}
				else caravan->cargo.push_back(std::move(created[index++]));
			}
		}
		committed = true;
		return true;
	}
};

std::unique_ptr<PreparedCaravanArmy> PreparedCaravanArmy::prepareTransfer(
	CGTownInstance & origin, Caravan & caravan, std::span<const TownOrder> orders)
{
	auto owner = std::make_unique<Data>();
	auto & data = *owner;
	data.town = &origin;
	data.caravan = &caravan;
	data.transfers.assign(orders.begin(), orders.end());
	data.values.reserve(orders.size() * 2);
	data.created.reserve(orders.size());
	caravan.cargo.reserve(orders.size());
	auto & remaining = data.remaining;
	for(const auto & [slot, stack] : origin.Slots()) remaining.emplace(slot, stack.get());
	for(const auto & order : orders)
	{
		auto & source = *origin.getStackPtr(order.slot);
		if(order.count == source.getCount())
		{
			auto & after = data.value(source);
			after.army = nullptr;
			after.training.crossedArmyBoundary();
			remaining.erase(order.slot);
		}
		else
		{
			auto split = std::make_unique<CStackInstance>(source.cb);
			split->CStackBasicDescriptor::typeID = source.getCreatureID();
			split->CStackBasicDescriptor::count = order.count;
			data.graph.capture(*split);
			data.graph.attachToSource(*split, *source.getCreature());
			auto & after = data.value(source);
			after.count -= order.count;
			after.experience = source.getAverageExperience() * after.count;
			auto & incoming = data.value(*split);
			incoming.experience = source.getTotalExperience() - after.experience;
			incoming.training = source.getTrainingReceipt();
			incoming.training.crossedArmyBoundary();
			incoming.marchDay = source.marchLeftDay;
			incoming.march = source.marchLeft;
			data.created.push_back(std::move(split));
		}
	}
	data.prepare(origin, remaining);
	return std::unique_ptr<PreparedCaravanArmy>(new PreparedCaravanArmy(std::move(owner)));
}

std::unique_ptr<PreparedCaravanArmy> PreparedCaravanArmy::prepareDelivery(
	CGTownInstance & destination, Caravan & caravan, std::span<const SlotID> slots)
{
	auto owner = std::make_unique<Data>();
	auto & data = *owner;
	data.town = &destination;
	data.caravan = &caravan;
	data.delivery = true;
	data.deliverySlots.assign(slots.begin(), slots.end());
	data.retired.reserve(caravan.cargo.size());
	data.values.reserve(destination.stacks.size() + caravan.cargo.size());
	std::map<SlotID, CStackInstance *> projected;
	auto & newSlots = data.newSlots;
	for(const auto & [slot, stack] : destination.Slots()) projected.emplace(slot, stack.get());
	data.moved.assign(caravan.cargo.size(), false);
	auto & moved = data.moved;
	std::vector<size_t> order;
	order.reserve(caravan.cargo.size());
	for(bool equipped : {true, false})
		for(size_t index = 0; index < caravan.cargo.size(); ++index)
		{
			const auto & stack = *caravan.cargo[index];
			if(requiresEmptySlot(stack) == equipped)
				order.push_back(index);
		}
	for(size_t index : order)
	{
		auto & incoming = *caravan.cargo[index];
		auto [target, inserted] = projected.emplace(slots[index], &incoming);
		if(inserted)
		{
			newSlots.try_emplace(slots[index]);
			data.value(incoming).army = &destination;
			moved[index] = true;
		}
		else
		{
			auto & merged = data.value(*target->second);
			merged.count += incoming.getCount();
			if(target->second->canGainExperience())
			{
				const auto extra = incoming.getTotalExperience();
				if((extra > 0 && merged.experience > std::numeric_limits<TExpType>::max() - extra)
					|| (extra < 0 && merged.experience < std::numeric_limits<TExpType>::min() - extra))
					throw std::overflow_error("Caravan merged experience is not representable");
				merged.experience += extra;
			}
			merged.training.merge(incoming.getTrainingReceipt());
			if(incoming.marchLeftDay >= merged.marchDay && incoming.marchLeft < 10000)
			{
				if(incoming.marchLeftDay > merged.marchDay) merged.march = 10000;
				merged.marchDay = incoming.marchLeftDay;
				merged.march = std::min(merged.march, incoming.marchLeft);
			}
			data.value(incoming); // Retain explicit writable authority for the retiring detached node.
			data.graph.detachFromAll(incoming);
		}
	}
	data.prepare(destination, projected);
	return std::unique_ptr<PreparedCaravanArmy>(new PreparedCaravanArmy(std::move(owner)));
}

PreparedCaravanArmy::PreparedCaravanArmy(std::unique_ptr<Data> prepared) : data(std::move(prepared)) {}
PreparedCaravanArmy::~PreparedCaravanArmy() = default;

bool PreparedCaravanArmy::readyToCommit() const noexcept
{
	return !data->committed && data->finalizer->readyToCommit();
}

bool PreparedCaravanArmy::commit() noexcept { return data->commit(); }

void PreparedCaravanArmy::transfer(CGTownInstance & origin, Caravan & caravan, std::span<const TownOrder> orders)
{
	auto prepared = prepareTransfer(origin, caravan, orders);
	if(!prepared->commit()) throw std::runtime_error("Caravan army graph became stale");
}

void PreparedCaravanArmy::deliver(CGTownInstance & destination, Caravan & caravan, std::span<const SlotID> slots)
{
	auto prepared = prepareDelivery(destination, caravan, slots);
	if(!prepared->commit()) throw std::runtime_error("Caravan army graph became stale");
}
}
