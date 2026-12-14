/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#pragma once

#include "../lib/mapObjects/army/CArmedInstance.h"
#include "../lib/networkPacks/PacksForClient.h"

#include <array>
#include <vector>

/// Ordered projections only. The caller owns all admission checks and publication.
namespace armySlotPlans
{
inline void chooseBulkTargets(const CArmedInstance * armySrc, const CArmedInstance * armyDest,
	std::vector<SlotID> & freeSlots, bool & allTroopsMoved, BulkRebalanceStacks & bulkRS)
{
	for (const auto & slot : armySrc->Slots())
	{
		auto targetSlot = armyDest->getSlotFor(slot.second->getCreature());

		if (armyDest->slotEmpty(targetSlot))
		{
			if (freeSlots.empty())
			{
				allTroopsMoved = false;
				continue; // no more free slots, but we might still have units that are present in both armies
			}

			targetSlot = freeSlots.front();
			freeSlots.erase(freeSlots.begin());
		}

		RebalanceStacks rs;
		rs.srcArmy = armySrc->id;
		rs.dstArmy = armyDest->id;
		rs.srcSlot = slot.first;
		rs.dstSlot = targetSlot;
		rs.count = slot.second->getCount();
		bulkRS.moves.push_back(rs);
	}
}

inline void retainLastUnit(const CArmedInstance * armySrc, SlotID srcSlot,
	bool allTroopsMoved, BulkRebalanceStacks & bulkRS)
{
	// all troops were moved, but we can't leave source hero without troops - undo movement of 1 unit from srcSlot
	if (allTroopsMoved)
	{
		if (armySrc->getStack(srcSlot).getCount() == 1)
		{
			// slot only had 1 unit - remove this move completely
			vstd::erase_if(bulkRS.moves, [srcSlot](const RebalanceStacks & move)
			{
				return move.srcSlot == srcSlot;
			});
		}
		else
		{
			// slot has multiple units - move all but one
			for (auto & move : bulkRS.moves)
			{
				if (move.srcSlot == srcSlot)
					move.count -= 1;
			}
		}
	}
}

inline void gatherForSplit(const CArmedInstance * army, const CCreatureSet & creatureSet,
	SlotID slotSrc, SlotID freeSlot, std::vector<SlotID> & creatureSlots, BulkRebalanceStacks & bulkSRS)
{
	// 1) merge all but one creatures back into source slot
	// single creature needs to be kept, to avoid stack artifact dropping to hero backpack
	for(auto slot : creatureSlots)
	{
		RebalanceStacks rs;
		rs.srcArmy = army->id;
		rs.dstArmy = army->id;
		rs.srcSlot = slot;
		rs.dstSlot = slotSrc;
		rs.count = creatureSet.getStackCount(slot) - 1;

		if (rs.count > 0)
			bulkSRS.moves.push_back(rs);
	}

	// 2) split off single creature into new slot, if any
	// strictly speaking, not needed, but more convenient
	if(freeSlot != SlotID())
	{
		RebalanceStacks rs;
		rs.srcArmy = army->id;
		rs.dstArmy = army->id;
		rs.srcSlot = slotSrc;
		rs.dstSlot = freeSlot;
		rs.count = 1;
		bulkSRS.moves.push_back(rs);

		creatureSlots.push_back(freeSlot);
	}
}

inline void distributeBalance(const CArmedInstance * army, SlotID slotSrc,
	const std::vector<SlotID> & creatureSlots, int slotsLeft, TQuantity unitsToMove, BulkRebalanceStacks & bulkSRS)
{
	// 3) re-split creatures in a balanced way
	for(auto slot : creatureSlots)
	{
		RebalanceStacks rs;

		rs.srcArmy = army->id;
		rs.dstArmy = army->id;
		rs.srcSlot = slotSrc;
		rs.dstSlot = slot;
		rs.count = vstd::divideAndCeil(unitsToMove, slotsLeft);
		bulkSRS.moves.push_back(rs);

		unitsToMove -= rs.count;
		slotsLeft -= 1;
	}
}

struct ProjectedSlot
{
	CreatureID creature;
	TQuantity count = 0;
	bool occupied = false;
};

using Projection = std::array<ProjectedSlot, GameConstants::ARMY_SIZE>;

inline void chooseTransferTarget(const Projection & projected, const CStackInstance * sourceStack, int & target)
{
	for(int i = 0; i < GameConstants::ARMY_SIZE; ++i)
		if(projected[i].occupied && projected[i].creature == sourceStack->getCreatureID())
		{
			target = i;
			break;
		}
	if(target < 0)
		for(int i = 0; i < GameConstants::ARMY_SIZE; ++i)
			if(!projected[i].occupied)
			{
				target = i;
				break;
			}
}

inline void chooseMerge(const Projection & projected, SlotID sourceSlot, int & mergeSource, int & mergeDestination)
{
	const int preferred = sourceSlot.getNum();
	if(sourceSlot.validSlot() && projected[preferred].occupied)
		for(int j = 0; j < GameConstants::ARMY_SIZE; ++j)
			if(j != preferred && projected[j].occupied
				&& projected[j].creature == projected[preferred].creature)
			{
				mergeSource = preferred;
				mergeDestination = j;
				break;
			}
	for(int i = 0; i < GameConstants::ARMY_SIZE && mergeSource < 0; ++i)
		for(int j = 0; j < GameConstants::ARMY_SIZE; ++j)
			if(i != j && projected[i].occupied && projected[j].occupied
				&& projected[i].creature == projected[j].creature)
			{
				mergeSource = i;
				mergeDestination = j;
				break;
			}
}
}
