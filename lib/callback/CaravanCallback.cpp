/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CCallback.h"

#include "../caravan/CaravanDelivery.h"
#include "../caravan/GovernorCaravanProjects.h"
#include "../gameState/CGameState.h"
#include "../gameState/RememberedMap.h"
#include "../mapObjects/CGTownInstance.h"
#include "../mapping/CMap.h"
#include "../networkPacks/CaravanPacks.h"
#include "../pathfinder/CaravanRouting.h"

bool CCallback::caravansEnabled() const
{
	return areCaravansEnabled();
}

bool CCallback::isCaravanDestination(const CGTownInstance * town) const
{
	const auto player = getPlayerID();
	return player && player->isValidPlayer() && caravans::isFriendlyTown(gameState(), *player, town);
}

std::vector<const caravans::Caravan *> CCallback::getActiveCaravans() const
{
	std::vector<const caravans::Caravan *> result;
	const auto player = getPlayerID();
	if(!player || !player->isValidPlayer())
		return result;
	for(const auto & [id, caravan] : std::views::reverse(gameState().caravans))
		if(caravan.owner == *player)
			result.push_back(&caravan);
	return result;
}

namespace
{
std::optional<caravans::TravelEstimate> travelEstimate(
	const CGameState & state, const caravans::Journey & journey, const RememberedMap * known)
{
	const int dailyMovement = caravans::governorDailyMovement(state, journey);
	const auto route = known ? caravans::governorRoute(state, journey, *known) : caravans::governorRoute(state, journey, state);
	if(!route)
		return std::nullopt;
	uint64_t movement = 0;
	for(const auto & step : *route)
		movement += step.cost;
	return caravans::TravelEstimate{std::max(1, estimateCaravanRouteDays(*route, dailyMovement)), movement};
}
}

std::optional<caravans::TravelEstimate> CCallback::estimateCaravanTravel(uint32_t activeCaravan, const CGTownInstance * town) const
{
	if(!caravansEnabled() || !isCaravanDestination(town))
		return std::nullopt;
	const auto found = gameState().caravans.find(activeCaravan);
	if(found == gameState().caravans.end() || found->second.owner != *getPlayerID())
		return std::nullopt;
	caravans::Journey journey = found->second;
	journey.setDestination(town->id, town->getOwner());
	return travelEstimate(gameState(), journey, knownMap());
}

std::optional<caravans::TravelEstimate> CCallback::estimateCaravanTravel(int3 from, const CGTownInstance * town) const
{
	if(!caravansEnabled() || !isCaravanDestination(town))
		return std::nullopt;
	if(!gameState().isInTheMap(from))
		return std::nullopt;
	caravans::Journey journey;
	journey.owner = *getPlayerID();
	journey.destination = town->id;
	journey.destinationOwner = town->getOwner();
	journey.position = from;
	for(const auto id : gameState().getMap().getTile(from).visitableObjects)
	{
		const auto * origin = gameState().getObj(id, false);
		if(origin && origin->getOwner() == journey.owner
			&& (dynamic_cast<const CGTownInstance *>(origin)
				|| caravans::isExternalDwelling(dynamic_cast<const CGDwelling *>(origin))))
		{
			journey.origin = id;
			break;
		}
	}
	auto reservations = gameState().caravanGovernorDispatches;
	caravans::reserveGovernorDispatch(gameState(), journey, reservations);
	return travelEstimate(gameState(), journey, knownMap());
}

int CCallback::dispatchDwellingCaravans(ObjectInstanceID destination, const std::vector<caravans::DwellingOrder> & selections)
{
	CaravanCommand command;
	command.action = caravans::Action::Recruit;
	command.destination = destination;
	command.expectedNextId = gameState().nextCaravanId;
	command.purchases = selections;
	return sendRequest(command);
}

bool CCallback::canReceiveCaravanCargo(const CGTownInstance * town, const std::vector<caravans::CargoStack> & cargo) const
{
	const auto player = getPlayerID();
	if(!caravansEnabled() || !player || !player->isValidPlayer() || !town || town->getOwner() != *player
		|| cargo.empty() || !caravans::isTownGarrisonAvailable(*town))
		return false;

	std::vector<const caravans::Caravan *> inbound;
	for(const auto & [id, caravan] : gameState().caravans)
		if(caravan.owner == *player && caravan.destination == town->id && caravan.destinationOwner == *player
			&& caravan.status != caravans::Status::AwaitingRedirection)
			inbound.push_back(&caravan);
	return caravans::canFitCargo(*town, inbound, cargo);
}

int CCallback::dispatchTownCaravan(ObjectInstanceID origin, ObjectInstanceID destination, const std::vector<caravans::TownOrder> & selections)
{
	CaravanCommand command;
	command.action = caravans::Action::Transfer;
	command.origin = origin;
	command.destination = destination;
	command.expectedNextId = gameState().nextCaravanId;
	command.transfers = selections;
	return sendRequest(command);
}

int CCallback::redirectCaravan(uint32_t id, ObjectInstanceID destination)
{
	CaravanCommand command;
	const auto found = gameState().caravans.find(id);
	if(found == gameState().caravans.end())
		return -1;
	command.expectedJourney = found->second;
	command.action = caravans::Action::Redirect;
	command.id = id;
	command.destination = destination;
	return sendRequest(command);
}
