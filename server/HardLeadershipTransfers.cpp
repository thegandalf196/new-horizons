/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "HardLeadershipGate.h"

#include "CGameHandler.h"
#include "../lib/mapObjects/CGHeroInstance.h"
#include "../lib/mapObjects/army/CStackInstance.h"
#include "../lib/networkPacks/PacksForClient.h"
#include "../lib/networkPacks/StackLocation.h"

namespace hardLeadershipGate
{
namespace
{
namespace hard = newHorizonsHeroes::hardLeadership;

struct SourceRows
{
	std::vector<SlotID> slots;
	std::vector<hard::IntakeRow> rows;
	int64_t total = 0;
};

SourceRows sourceRows(const CCreatureSet & source)
{
	SourceRows result;
	for(const auto & [slot, stack] : source.Slots())
	{
		if(!stack || stack->getCount() <= 0) continue;
		result.slots.push_back(slot);
		result.rows.push_back({stack->getCreatureID(), stack->getCount()});
		result.total += stack->getCount();
	}
	return result;
}

/// Publishes a plan as one atomic pack; both armies are judged on their final state.
bool send(CGameHandler & handler, const CArmedInstance & source, const CGHeroInstance & hero,
	const SourceRows & rows, const hard::IntakePlan & plan)
{
	BulkRebalanceStacks bulk;
	for(const auto & placement : plan.placements)
	{
		RebalanceStacks move;
		move.srcArmy = source.id;
		move.dstArmy = hero.id;
		move.srcSlot = rows.slots.at(placement.row);
		move.dstSlot = placement.slot;
		move.count = static_cast<TQuantity>(placement.count);
		bulk.moves.push_back(move);
	}
	if(bulk.moves.empty() || !admit(handler, bulk)) return false;
	handler.sendAndApply(bulk);
	return true;
}
}

TransferResult transferPartial(CGameHandler & handler, const CArmedInstance & source, const CGHeroInstance & hero)
{
	auto rows = sourceRows(source);
	TransferResult result;
	result.offered = rows.total;
	auto plan = hard::planIntake(hero, hard::slotsOf(hero), rows.rows,
		hard::IntakeMode::PARTIAL, hard::Distribution::SPREAD);
	if(source.needsLastStack() && rows.total > 0 && plan.total() == rows.total)
	{
		--rows.rows.back().count;
		plan = hard::planIntake(hero, hard::slotsOf(hero), rows.rows,
			hard::IntakeMode::PARTIAL, hard::Distribution::SPREAD);
	}
	result.verdict = plan.verdict;
	if(send(handler, source, hero, rows, plan))
		result.accepted = plan.total();
	return result;
}

bool transferAll(CGameHandler & handler, const CArmedInstance & source, const CGHeroInstance & hero)
{
	const auto rows = sourceRows(source);
	if(rows.rows.empty()) return true;
	const auto plan = hard::planIntake(hero, hard::slotsOf(hero), rows.rows,
		hard::IntakeMode::ATOMIC, hard::Distribution::SPREAD);
	if(!plan.complete())
	{
		reject(handler, hero, plan.verdict);
		return false;
	}
	return send(handler, source, hero, rows, plan);
}

bool bulkMoveArmy(CGameHandler & handler, const CArmedInstance & source, const CGHeroInstance & hero, SlotID keepSlot)
{
	auto rows = sourceRows(source);
	auto plan = hard::planIntake(hero, hard::slotsOf(hero), rows.rows,
		hard::IntakeMode::PARTIAL, hard::Distribution::SPREAD);
	if(source.needsLastStack() && plan.total() == rows.total)
	{
		// Keep one creature of the selected stack, as the ordinary bulk move does.
		for(size_t index = 0; index < rows.slots.size(); ++index)
			if(rows.slots[index] == keepSlot)
				--rows.rows[index].count;
		plan = hard::planIntake(hero, hard::slotsOf(hero), rows.rows,
			hard::IntakeMode::PARTIAL, hard::Distribution::SPREAD);
	}
	if(plan.total() <= 0)
	{
		if(!plan.verdict.accepted())
			reject(handler, hero, plan.verdict);
		return false;
	}
	return send(handler, source, hero, rows, plan);
}

void grant(CGameHandler & handler, const CGHeroInstance & hero, const CCreatureSet & creatures)
{
	const auto rows = sourceRows(creatures);
	const auto plan = hard::planIntake(hero, hard::slotsOf(hero), rows.rows,
		hard::IntakeMode::PARTIAL, hard::Distribution::SPREAD);
	{
		// The plan was judged on the final army; its intermediate packs are not.
		PrevalidatedScope scope;
		for(const auto & placement : plan.placements)
		{
			const auto * creature = rows.rows.at(placement.row).creature.toCreature();
			if(!handler.addToSlot(StackLocation(hero.id, placement.slot), creature, static_cast<TQuantity>(placement.count)))
				throw std::runtime_error("Planned Hard Leadership grant was rejected");
		}
	}
	for(size_t row = 0; row < rows.rows.size(); ++row)
	{
		if(plan.accepted.at(row) == rows.rows[row].count) continue;
		InfoWindow notice;
		notice.player = hero.getOwner();
		notice.text = hard::forfeitMessage(hero, rows.rows[row].creature, rows.rows[row].count, plan.accepted.at(row));
		if(notice.player.isValidPlayer()) handler.sendAndApply(notice);
	}
}

bool limitBulkMerge(CGameHandler & handler, const CArmedInstance & army, SlotID target, SlotID firstSource,
	int64_t & remainingCapacity)
{
	const auto * hero = dynamic_cast<const CGHeroInstance *>(&army);
	if(!hero || !hard::active(*hero)) return true;
	const auto creature = army.getStack(target).getCreatureID();
	const auto room = hard::maximum(*hero, creature, hard::slotsOf(*hero)) - army.getStackCount(target);
	if(room > 0)
	{
		remainingCapacity = std::min(remainingCapacity, room);
		return true;
	}
	RebalanceStacks probe; // one more creature reports the exact reason
	probe.srcArmy = probe.dstArmy = army.id;
	probe.srcSlot = firstSource;
	probe.dstSlot = target;
	probe.count = 1;
	admit(handler, probe);
	return false;
}

bool admitConversion(CGameHandler & handler, const CGHeroInstance & hero,
	const newHorizonsSkeletonTransformer::Plan & plan)
{
	hard::ArmySlots after;
	for(const auto & stack : plan.projectedArmy)
		after.push_back({stack.slot, stack.creature, stack.count});
	return admitFinal(handler, hero, after);
}
}
