/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "Reinforcements.h"
#include "../../lib/entities/hero/HardLeadershipAdmission.h"
#include "../../lib/entities/hero/NewHorizonsCommandArmy.h"
#include "../../lib/entities/hero/NewHorizonsLeadership.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/army/CStackInstance.h"
#include "../../lib/pathfinder/NewHorizonsMarchLeft.h"

namespace horizons
{
int64_t commandCapacity(const CGHeroInstance & hero)
{
	return newHorizonsHeroes::hardLeadership::active(hero) ? newHorizonsHeroes::leadershipHeroReadout(hero).effectiveLeadership : 0;
}

bool poolsInto(const CGHeroInstance & donor, const CGHeroInstance & receiver)
{
	const auto smaller = commandCapacity(donor);
	const auto larger = commandCapacity(receiver);
	if(smaller != larger)
		return smaller < larger;
	const auto give = donor.getArmyStrength();
	const auto take = receiver.getArmyStrength();
	return give < take || (give == take && donor.id > receiver.id);
}

std::optional<Delivery> planDelivery(const CArmedInstance & donor, const CGHeroInstance & receiver,
	int day, std::optional<int> donorMovementOnArrival, Handover purpose)
{
	if(donor.getOwner() != receiver.getOwner() || donor.id == receiver.id || !donor.stacksCount()) return {};
	const auto * courier = dynamic_cast<const CGHeroInstance *>(&donor);
	const bool pooling = purpose == Handover::POOLING && courier;
	if(courier && (courier->isGarrisoned() || (pooling ? !poolsInto(*courier,receiver)
		: courier->getArmyStrength() * 1.5 >= receiver.getArmyStrength())))
		return {};
	auto incoming = newHorizonsHeroes::commandArmySlots(donor);
	if(incoming.empty()) return {};
	const auto keep = std::min_element(incoming.begin(),incoming.end(),[](const auto & a, const auto & b)
	{ return a.creature.toCreature()->getAIValue() < b.creature.toCreature()->getAIValue(); })->slot;
	const auto leaveOne = [&]
	{
		for(auto & row : incoming) if(row.slot == keep) --row.count;
		std::erase_if(incoming,[](const auto & row){return row.count == 0;});
	};
	double gain = 0;
	std::vector<newHorizonsMarchLeft::StackTransfer> transfers;
	const auto place = [&](SlotID source,SlotID target,int64_t count)
	{
		gain += static_cast<double>(count) * donor.getStack(source).getCreature()->getAIValue();
		transfers.push_back({&donor,source,&receiver,target,false});
	};
	if(receiver.getArmyCommand())
	{
		if(donor.needsLastStack()) leaveOne();
		const auto plan = newHorizonsHeroes::planCommandArmyAddition(receiver,newHorizonsHeroes::commandArmySlots(receiver),incoming);
		if(!plan) return {};
		for(const auto & move : plan->moves)
			if(!move.withinDestination) place(move.source,move.destination,move.count);
	}
	else if(newHorizonsHeroes::hardLeadership::active(receiver))
	{
		namespace hard = newHorizonsHeroes::hardLeadership;
		const auto project = [&]
		{
			std::vector<hard::IntakeRow> rows;
			for(const auto & row : incoming) rows.push_back({row.creature,row.count});
			return hard::planIntake(receiver,hard::slotsOf(receiver),rows,hard::IntakeMode::PARTIAL,hard::Distribution::SPREAD);
		};
		auto plan = project();
		if(donor.needsLastStack() && plan.complete())
		{
			leaveOne();
			plan = project();
		}
		for(const auto & part : plan.placements) place(incoming.at(part.row).slot,part.slot,part.count);
	}
	else
	{
		if(donor.needsLastStack()) leaveOne();
		auto free = receiver.getFreeSlots();
		for(const auto & row : incoming)
		{
			auto slot = receiver.getSlotFor(row.creature.toCreature());
			if(receiver.slotEmpty(slot))
			{
				if(free.empty()) continue;
				slot = free.front();
				free.erase(free.begin());
			}
			place(row.slot,slot,row.count);
		}
	}
	if(gain <= 0) return {};
	if(!pooling && newHorizonsMarchLeft::appliesTo(receiver))
	{
		int movement = receiver.movementPointsRemaining();
		const auto full = newHorizonsMarchLeft::fullDailyMovement(receiver);
		for(const auto & change : newHorizonsMarchLeft::projectTransfers(transfers,day))
			movement = std::min(movement,change.movementAfter);
		if(courier && donorMovementOnArrival)
			movement = newHorizonsMarchLeft::movementAfterReceiving(movement,full,
				newHorizonsMarchLeft::marchLeft(*donorMovementOnArrival,newHorizonsMarchLeft::fullDailyMovement(*courier)));
		const auto movementLost = static_cast<int>(receiver.movementPointsRemaining()) - movement;
		// Taking an exhausted courier's army can cost the main hero most of
		// a day. Price that against the reinforcement's fighting value.
		gain -= static_cast<double>(std::max(0,movementLost)) / std::max(1,full) * receiver.getArmyStrength();
	}
	if(gain <= 0) return {};
	return Delivery{keep,gain};
}

bool hasRoomForPaidJoiners(const CGHeroInstance & hero, CreatureID creature, int64_t count)
{
	namespace hard = newHorizonsHeroes::hardLeadership;
	if(!hard::active(hero))
		return true;
	const std::array rows{hard::IntakeRow{creature, count}};
	return hard::planIntake(hero, hard::slotsOf(hero), rows, hard::IntakeMode::ATOMIC, hard::Distribution::SPREAD).complete();
}
}
