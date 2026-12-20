/*
 * StackPrimitives.cpp, part of VCMI engine
 * Authors: listed in AUTHORS in the main folder
 * License: GNU General Public License v2.0 or later; see license.txt
 */
#include "StdInc.h"
#include "CGameHandler.h"
#include "CommandArmyAdmission.h"
#include "HardLeadershipGate.h"
#include "../lib/CCreatureHandler.h"
#include "../lib/callback/IGameInfoCallback.h"
#include "../lib/entities/hero/NewHorizonsCommandArmy.h"
#include "../lib/entities/hero/NewHorizonsLeadership.h"
#include "../lib/mapObjects/CGHeroInstance.h"
#include "../lib/mapObjects/MiscObjects.h"
#include "../lib/mapObjects/army/CStackInstance.h"
#include "../lib/networkPacks/PacksForClient.h"
#include "../lib/networkPacks/StackLocation.h"

#include <limits>

#define COMPLAIN_RET(txt) {complain(txt); return false;}

// Garrison stack primitives: every authoritative stack mutation publishes
// through these, after ordinary and Hard Leadership admission.

bool CGameHandler::insertNewStack(const StackLocation &sl, const CCreature *c, TQuantity count)
{
	const auto * army = dynamic_cast<const CArmedInstance*>(gameInfo().getObj(sl.army));
	if(!army || !c || count <= 0)
		COMPLAIN_RET("Cannot insert an invalid creature stack.");
	if (army->hasStackAtSlot(sl.slot))
		COMPLAIN_RET("Slot is already taken!");

	if (!sl.slot.validSlot())
		COMPLAIN_RET("Cannot insert stack to that slot!");
	if(!commandArmyAdmission::validateSlot(*this, army, sl.slot, c->getId(), count, "armyaddition"))
		return false;

	InsertNewStack ins;
	ins.army = army->id;
	ins.slot = sl.slot;
	ins.type = c->getId();
	ins.count = count;
	if(!hardLeadershipGate::admit(*this, ins))
		return false;
	sendAndApply(ins);
	return true;
}

bool CGameHandler::eraseStack(const StackLocation &sl, bool forceRemoval)
{
	const auto * army = dynamic_cast<const CArmedInstance*>(gameInfo().getObj(sl.army));

	if (!army->hasStackAtSlot(sl.slot))
		COMPLAIN_RET("Cannot find a stack to erase");

	if (army->stacksCount() == 1 //from the last stack
		&& army->needsLastStack() //that must be left
		&& !forceRemoval) //ignore above conditions if we are forcing removal
	{
		COMPLAIN_RET("Cannot erase the last stack!");
	}

	EraseStack es;
	es.army = army->id;
	es.slot = sl.slot;
	sendAndApply(es);
	if(const auto * mine = dynamic_cast<const CGMine *>(army))
	{
		mine->deliverPendingMercenaries(*this);
	}
	return true;
}

bool CGameHandler::changeStackCount(const StackLocation &sl, TQuantity count, ChangeValueMode mode)
{
	const auto * army = dynamic_cast<const CArmedInstance*>(gameInfo().getObj(sl.army));

	TQuantity currentCount = army->getStackCount(sl.slot);
	const int64_t resultingCount = mode == ChangeValueMode::ABSOLUTE ? count : int64_t(currentCount) + count;
	if(resultingCount > currentCount && !commandArmyAdmission::validateSlot(*this,
		army, sl.slot, army->getCreature(sl.slot)->getId(), resultingCount, "armyaddition"))
		return false;
	if ((mode == ChangeValueMode::ABSOLUTE && count < 0)
		|| (mode == ChangeValueMode::RELATIVE && -count > currentCount))
	{
		COMPLAIN_RET("Cannot take more stacks than present!");
	}

	if ((currentCount == -count  &&  mode == ChangeValueMode::RELATIVE)
	   || (count == 0 && mode == ChangeValueMode::ABSOLUTE))
	{
		eraseStack(sl);
	}
	else
	{
		ChangeStackCount csc;
		csc.army = army->id;
		csc.slot = sl.slot;
		csc.count = count;
		csc.mode = mode;
		if(!hardLeadershipGate::admit(*this, csc))
			return false;
		sendAndApply(csc);
	}
	return true;
}

bool CGameHandler::addToSlot(const StackLocation &sl, const CCreature *c, TQuantity count)
{
	const auto * army = dynamic_cast<const CArmedInstance*>(gameInfo().getObj(sl.army));

	const CCreature *slotC = army->getCreature(sl.slot);
	if (!slotC) //slot is empty
		return insertNewStack(sl, c, count);
	else if (c == slotC)
		return changeStackCount(sl, count, ChangeValueMode::RELATIVE);
	else
	{
		COMPLAIN_RET("Cannot add " + c->getNamePluralTranslated() + " to slot " + std::to_string(sl.slot.getNum()) + "!");
	}
	return true;
}

bool CGameHandler::moveStack(const StackLocation &src, const StackLocation &dst, TQuantity count)
{
	const auto * srcArmy = dynamic_cast<const CArmedInstance*>(gameInfo().getObj(src.army));
	const auto * dstArmy = dynamic_cast<const CArmedInstance*>(gameInfo().getObj(dst.army));
	if(!srcArmy || !dstArmy)
		COMPLAIN_RET("Cannot move stacks between non-existing armies!");
	const auto * sourceMine = dynamic_cast<const CGMine *>(srcArmy);
	const auto * destinationMine = dynamic_cast<const CGMine *>(dstArmy);
	if((sourceMine && sourceMine->isCompanySlot(src.slot)) || (destinationMine && destinationMine->isCompanySlot(dst.slot)))
		COMPLAIN_RET("Mercenary Company defenders cannot be transferred");

	if(src.army == dst.army && src.slot == dst.slot)
		COMPLAIN_RET("Cannot move a stack to itself!");

	if (!srcArmy->hasStackAtSlot(src.slot))
		COMPLAIN_RET("No stack to move!");

	if (dstArmy->hasStackAtSlot(dst.slot) && dstArmy->getCreature(dst.slot) != srcArmy->getCreature(src.slot))
		COMPLAIN_RET("Cannot move: stack of different type at destination pos!");

	if (!dst.slot.validSlot())
		COMPLAIN_RET("Cannot move stack to that slot!");

	if (count == -1)
	{
		count = srcArmy->getStackCount(src.slot);
	}
	if(count < 1 || count > srcArmy->getStackCount(src.slot))
		COMPLAIN_RET("Invalid stack transfer amount!");

	const int64_t destinationCurrentCount = dstArmy->hasStackAtSlot(dst.slot)
		? dstArmy->getStackCount(dst.slot) : 0;
	const int64_t destinationCount = destinationCurrentCount + count;
	if(destinationCount > std::numeric_limits<TQuantity>::max())
		COMPLAIN_RET("Cannot exceed the maximum stack size!");
	if(srcArmy != dstArmy
		&& count == srcArmy->getStackCount(src.slot)
		&& srcArmy->stacksCount() == 1
		&& srcArmy->needsLastStack())
	{
		notifyCannotMoveLastCreature(srcArmy->tempOwner);
		return false;
	}
	if((srcArmy != dstArmy || src.slot != dst.slot)
		&& !commandArmyAdmission::validateSlot(*this, dstArmy, dst.slot, srcArmy->getCreature(src.slot)->getId(), destinationCount, "move"))
	{
		logGlobal->debug("Leadership move rejected: sourceObjectId=%d sourceSlot=%d sourceCurrentCount=%d destinationObjectId=%d destinationSlot=%d destinationCurrentCount=%lld transfer=%d",
			srcArmy->id.getNum(), src.slot.getNum(), srcArmy->getStackCount(src.slot), dstArmy->id.getNum(), dst.slot.getNum(),
			static_cast<long long>(destinationCurrentCount), count);
		return false;
	}

	RebalanceStacks rs;
	rs.srcArmy = srcArmy->id;
	rs.dstArmy = dstArmy->id;
	rs.srcSlot = src.slot;
	rs.dstSlot = dst.slot;
	rs.count = count;
	if(!hardLeadershipGate::admit(*this, rs))
		return false;
	sendAndApply(rs);
	if(const auto * mine = dynamic_cast<const CGMine *>(srcArmy))
	{
		mine->deliverPendingMercenaries(*this);
	}
	if(dstArmy != srcArmy)
	{
		if(const auto * mine = dynamic_cast<const CGMine *>(dstArmy))
		{
			mine->deliverPendingMercenaries(*this);
		}
	}
	return true;
}

bool CGameHandler::swapStacks(const StackLocation & sl1, const StackLocation & sl2)
{
	const auto * army1 = dynamic_cast<const CArmedInstance*>(gameInfo().getObj(sl1.army));
	const auto * army2 = dynamic_cast<const CArmedInstance*>(gameInfo().getObj(sl2.army));
	if(!army1 || !army2)
		COMPLAIN_RET("Cannot swap stacks between non-existing armies!");
	auto moveIntoEmptySlot = [this](const CArmedInstance * source, const CArmedInstance * destination,
		const StackLocation & sourceLocation, const StackLocation & destinationLocation)
	{
		if(!source->hasStackAtSlot(sourceLocation.slot))
			return moveStack(sourceLocation, destinationLocation);
		const int64_t sourceCount = source->getStackCount(sourceLocation.slot);
		const bool mustKeepLastSourceCreature = source->id != destination->id
			&& source->needsLastStack() && source->stacksCount() == 1;
		// Whole-stack drags are move intents: reserve a required last creature,
		// then clamp the transfer to the destination hero's current capacity.
		int64_t transferCount = sourceCount - (mustKeepLastSourceCreature ? 1 : 0);
		if(transferCount <= 0 && mustKeepLastSourceCreature && sourceCount == 1)
		{
			notifyCannotMoveLastCreature(source->tempOwner);
			return false;
		}
		if(transferCount <= 0 && mustKeepLastSourceCreature && sourceCount > 0)
		{
			notifyCannotMoveLastCreature(source->tempOwner);
			return false;
		}
		// Hard Leadership fills the destination to its maximum and leaves the rest.
		if(const auto legal = hardLeadershipGate::largestAdmissible(*this, sourceLocation, destinationLocation, transferCount);
			legal > 0)
			transferCount = legal;
		return moveStack(sourceLocation, destinationLocation, static_cast<TQuantity>(transferCount));
	};

	if(!army1->hasStackAtSlot(sl1.slot))
	{
		return moveIntoEmptySlot(army2, army1, sl2, sl1);
	}
	else if(!army2->hasStackAtSlot(sl2.slot))
	{
		return moveIntoEmptySlot(army1, army2, sl1, sl2);
	}
	else
	{
		if(!commandArmyAdmission::validateSlot(*this, army1, sl1.slot, army2->getCreature(sl2.slot)->getId(), army2->getStackCount(sl2.slot), "swap")
			|| !commandArmyAdmission::validateSlot(*this, army2, sl2.slot, army1->getCreature(sl1.slot)->getId(), army1->getStackCount(sl1.slot), "swap"))
			return false;
		SwapStacks ss;
		ss.srcArmy = army1->id;
		ss.dstArmy = army2->id;
		ss.srcSlot = sl1.slot;
		ss.dstSlot = sl2.slot;
		if(!hardLeadershipGate::admit(*this, ss))
			return false;
		sendAndApply(ss);
		if(const auto * mine = dynamic_cast<const CGMine *>(army1))
		{
			mine->deliverPendingMercenaries(*this);
		}
		if(army2 != army1)
		{
			if(const auto * mine = dynamic_cast<const CGMine *>(army2))
			{
				mine->deliverPendingMercenaries(*this);
			}
		}
		return true;
	}
}
