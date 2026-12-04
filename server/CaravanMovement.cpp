/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CGameHandler.h"

#include "../lib/CPlayerState.h"
#include "../lib/caravan/CaravanDelivery.h"
#include "../lib/caravan/GovernorCaravanProjects.h"
#include "../lib/gameState/CGameState.h"
#include "../lib/mapObjects/CGTownInstance.h"
#include "../lib/networkPacks/CaravanPacks.h"
#include "../lib/pathfinder/CaravanRouting.h"

#include <limits>

namespace
{
using namespace caravans;

void moveAlongRoute(Journey & journey, const std::vector<CaravanRouteStep> & route, int dailyMovement)
{
	int allowance = dailyMovement;
	auto next = route.begin();
	for(; next != route.end() && next->cost <= allowance; ++next)
	{
		allowance -= next->cost;
		journey.position = next->position;
	}
	const auto travelled = uint64_t(journey.travelled) + dailyMovement - allowance;
	journey.travelled = static_cast<uint32_t>(std::min<uint64_t>(travelled, std::numeric_limits<uint32_t>::max()));
	journey.remainingDays = estimateCaravanRouteDays(std::span(next, route.end()), dailyMovement);
}

void sendMovement(CGameHandler & handler, const Journey & previous, const Journey & journey)
{
	CaravanUpdate update;
	update.type = Update::Move;
	update.journeys.push_back(journey);
	++update.journeys.back().revision;
	update.previousJourneys.push_back(previous);
	handler.sendAndApply(update);
}

void advanceCaravan(CGameHandler & handler, const Caravan & caravan)
{
	if(caravan.status == Status::AwaitingRedirection
		|| caravan.revision >= std::numeric_limits<uint64_t>::max() - 1)
		return;

	const auto & state = handler.gameState();
	const int dailyMovement = governorDailyMovement(state, caravan);
	const auto * target = state.getTown(caravan.destination);
	Journey next = caravan;
	if(!isFriendlyTown(state, caravan.owner, target) || target->getOwner() != caravan.destinationOwner)
	{
		next.status = Status::AwaitingRedirection;
		next.remainingDays = -1;
	}
	else if(const auto route = governorRoute(state, caravan))
	{
		next.status = Status::Travelling;
		moveAlongRoute(next, *route, dailyMovement);
		if(next.position == target->visitablePos())
		{
			if(auto placements = planDelivery(caravan, *target))
			{
				CaravanUpdate update;
				update.type = Update::Deliver;
				update.journeys.push_back(next);
				++update.journeys.back().revision;
				update.previousJourneys.push_back(caravan);
				update.deliverySlots = std::move(*placements);
				handler.sendAndApply(update);
				return;
			}
			next.status = Status::AwaitingGarrisonSpace;
		}
	}
	else
	{
		next.status = Status::Blocked;
		next.remainingDays = -1;
	}

	if(next.status != caravan.status || next.position != caravan.position
		|| next.remainingDays != caravan.remainingDays || next.travelled != caravan.travelled)
		sendMovement(handler, caravan, next);
}
}

bool CGameHandler::redirectCaravan(const CaravanCommand & command)
{
	const auto & state = gameState();
	const auto at = state.caravans.find(command.id);
	const auto * player = state.getPlayerState(command.player, false);
	const auto * target = state.getTown(command.destination);
	if(!player || player->status != EPlayerStatus::INGAME || at == state.caravans.end()
		|| at->second.owner != command.player || !isFriendlyTown(state, command.player, target)
		|| !command.expectedJourney || *command.expectedJourney != static_cast<const Journey &>(at->second)
		|| at->second.revision >= std::numeric_limits<uint64_t>::max() - 1)
	{
		complain("Select an owned caravan and a friendly destination town.");
		return false;
	}

	Journey journey = at->second;
	journey.destination = target->id;
	journey.destinationOwner = target->getOwner();
	if(journey.destination != at->second.destination)
		journey.governorGateRelay = false;
	const int dailyMovement = governorDailyMovement(state, journey);
	const auto route = governorRoute(state, journey);
	journey.status = route ? Status::Travelling : Status::Blocked;
	journey.remainingDays = route ? std::max(1, estimateCaravanRouteDays(*route, dailyMovement)) : -1;
	if(journey == static_cast<const Journey &>(at->second))
	{
		complain("The caravan already follows this route.");
		return false;
	}
	sendMovement(*this, at->second, journey);
	return true;
}

void CGameHandler::advanceCaravans(PlayerColor player)
{
	const auto & active = gameState().caravans;
	for(auto current = active.begin(); current != active.end(); )
	{
		// A completed delivery erases its caravan. Advance the iterator first.
		const auto & caravan = (current++)->second;
		if(caravan.owner == player)
			advanceCaravan(*this, caravan);
	}
}
