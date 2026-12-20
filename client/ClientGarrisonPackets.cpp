/*
 * ClientGarrisonPackets.cpp, part of VCMI engine
 *
 * Authors: listed in file AUTHORS in main folder
 *
 * License: GNU General Public License v2.0 or later
 * Full text of license available in license.txt file, in main folder
 *
 */
#include "StdInc.h"
#include "ClientNetPackVisitors.h"
#include "ClientInterfaceEvents.h"
#include "windows/CaravanWindow.h"

#include "../lib/callback/IGameInfoCallback.h"
#include "../lib/mapObjects/CGObjectInstance.h"
#include "../lib/networkPacks/CaravanPacks.h"

static void dispatchGarrisonChange(CClient & cl, ObjectInstanceID army1, ObjectInstanceID army2)
{
	auto obj1 = cl.gameInfo().getObj(army1);
	if(!obj1)
	{
		logNetwork->error("Cannot find army with pack.id %d", army1.getNum());
		return;
	}

	callInterfaceIfPresent(cl, obj1->tempOwner, &IGameEventsReceiver::garrisonsChanged, army1, army2);

	if(army2 != ObjectInstanceID() && army2 != army1)
	{
		auto obj2 = cl.gameInfo().getObj(army2);
		if(!obj2)
		{
			logNetwork->error("Cannot find army with pack.id %d", army2.getNum());
			return;
		}

		if(obj1->tempOwner != obj2->tempOwner)
			callInterfaceIfPresent(cl, obj2->tempOwner, &IGameEventsReceiver::garrisonsChanged, army1, army2);
	}
}

void ApplyClientNetPackVisitor::visitRecruitTrainedStack(RecruitTrainedStack & pack)
{
	dispatchGarrisonChange(cl, pack.change.army, ObjectInstanceID::NONE);
}

void ApplyClientNetPackVisitor::visitCaravanUpdate(CaravanUpdate & pack)
{
	if(pack.journeys.empty())
		return;

	const auto & journey = pack.journeys.front();
	switch(pack.type)
	{
	case caravans::Update::Recruit:
		callInterfaceIfPresent(cl, journey.owner, &IGameEventsReceiver::receivedResource);
		break;
	case caravans::Update::Transfer:
		dispatchGarrisonChange(cl, journey.origin, ObjectInstanceID::NONE);
		break;
	case caravans::Update::Deliver:
		dispatchGarrisonChange(cl, journey.destination, ObjectInstanceID::NONE);
		break;
	case caravans::Update::Move:
		break;
	}
	CaravanWindow::stateChanged(journey.owner);
}

void ApplyClientNetPackVisitor::visitChangeStackCount(ChangeStackCount & pack)
{
	dispatchGarrisonChange(cl, pack.army, ObjectInstanceID());
}

void ApplyClientNetPackVisitor::visitSetStackType(SetStackType & pack)
{
	dispatchGarrisonChange(cl, pack.army, ObjectInstanceID());
}

void ApplyClientNetPackVisitor::visitEraseStack(EraseStack & pack)
{
	dispatchGarrisonChange(cl, pack.army, ObjectInstanceID());
}

void ApplyClientNetPackVisitor::visitSwapStacks(SwapStacks & pack)
{
	dispatchGarrisonChange(cl, pack.srcArmy, pack.dstArmy);
}

void ApplyClientNetPackVisitor::visitInsertNewStack(InsertNewStack & pack)
{
	dispatchGarrisonChange(cl, pack.army, ObjectInstanceID());
}

void ApplyClientNetPackVisitor::visitRebalanceStacks(RebalanceStacks & pack)
{
	dispatchGarrisonChange(cl, pack.srcArmy, pack.dstArmy);
}

void ApplyClientNetPackVisitor::visitBulkRebalanceStacks(BulkRebalanceStacks & pack)
{
	if(!pack.moves.empty())
	{
		auto destArmy = pack.moves[0].srcArmy == pack.moves[0].dstArmy
			? ObjectInstanceID()
			: pack.moves[0].dstArmy;
		dispatchGarrisonChange(cl, pack.moves[0].srcArmy, destArmy);
	}
}
