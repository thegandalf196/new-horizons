/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CGameHandler.h"
#include "ServerNetPackVisitors.h"

#include "../lib/CPlayerState.h"
#include "../lib/caravan/GovernorCaravanProjects.h"
#include "../lib/gameState/CGameState.h"
#include "../lib/mapObjects/CGTownInstance.h"
#include "../lib/mapObjects/TownRecruitmentOffers.h"
#include "../lib/mapping/CMap.h"
#include "../lib/networkPacks/CaravanPacks.h"
#include "../lib/pathfinder/CaravanRouting.h"
#include "../lib/texts/CompositeTranslator.h"

#include <limits>
#include <tuple>

namespace
{
bool rejectCaravan(CGameHandler & handler, const char * reason)
{
	handler.complain(reason);
	return false;
}

std::optional<caravans::Journey> prepareJourney(const CGameState & state, PlayerColor owner,
	const CGObjectInstance & origin, const CGTownInstance & destination, uint32_t id,
	caravans::GovernorDispatchState & reservations)
{
	caravans::Journey journey;
	journey.id = id;
	journey.owner = owner;
	journey.origin = origin.id;
	CompositeTranslator translator;
	translator.install(state.getMap().texts);
	journey.originName = origin.getObjectName().toString(&translator);
	journey.destination = destination.id;
	journey.destinationOwner = destination.getOwner();
	journey.position = origin.visitablePos();
	caravans::reserveGovernorDispatch(state, journey, reservations);
	const int dailyMovement = caravans::governorDailyMovement(state, journey);
	const auto route = caravans::governorRoute(state, journey, state);
	if(!route)
		return std::nullopt;
	journey.remainingDays = std::max(1, estimateCaravanRouteDays(*route, dailyMovement));
	return journey;
}

struct DwellingStock
{
	const CGDwelling * dwelling = nullptr;
	std::map<int32_t, uint32_t> remainingByRow;
	std::set<CreatureID> cargoSpecies;
};

bool prepareRecruitment(CGameHandler & handler, const CaravanCommand & command,
	const CGTownInstance & destination, CaravanUpdate & update)
{
	if(command.purchases.empty() || !command.transfers.empty())
		return rejectCaravan(handler, "Select creatures to recruit for the caravan.");

	const auto & state = handler.gameState();
	const auto * player = state.getPlayerState(command.player, false);
	ResourceSet remaining = player->resources;
	std::map<ObjectInstanceID, DwellingStock> stock;
	std::set<std::tuple<ObjectInstanceID, int32_t, CreatureID>> requested;
	for(const auto & order : command.purchases)
	{
		const auto * dwelling = dynamic_cast<const CGDwelling *>(state.getObj(order.dwelling, false));
		if(!caravans::isExternalDwelling(dwelling) || dwelling->getOwner() != command.player
			|| order.row < 0 || order.count <= 0
			|| !requested.emplace(order.dwelling, order.row, order.creature).second)
			return rejectCaravan(handler, "The caravan contains an invalid dwelling recruitment selection.");

		const auto offer = townRecruitmentOffers::query(*dwelling, order.row, command.player);
		if(!offer || !vstd::contains(offer->choices, order.creature))
			return rejectCaravan(handler, "A selected creature is no longer offered at its dwelling.");
		const auto * creature = order.creature.toCreature();
		if(!creature || creature->warMachine != ArtifactID::NONE)
			return rejectCaravan(handler, "Caravans cannot recruit war machines.");

		auto & source = stock[order.dwelling];
		source.dwelling = dwelling;
		auto & available = source.remainingByRow.try_emplace(order.row, offer->available).first->second;
		if(static_cast<uint32_t>(order.count) > available)
			return rejectCaravan(handler, "A dwelling has insufficient creatures for this caravan.");
		if(dwelling->getRecruitmentAmount(order.creature, remaining, order.count) < order.count)
			return rejectCaravan(handler, "There are insufficient resources for these caravans.");
		const auto cost = dwelling->getTotalRecruitmentCost(order.creature, order.count);
		if(!remaining.canAfford(cost))
			return rejectCaravan(handler, "There are insufficient resources for these caravans.");

		available -= order.count;
		remaining -= cost;
		source.cargoSpecies.insert(order.creature);
		if(source.cargoSpecies.size() > GameConstants::ARMY_SIZE)
			return rejectCaravan(handler, "The selected creature types cannot fit in a town garrison.");
	}

	if(stock.size() > std::numeric_limits<uint32_t>::max() - state.nextCaravanId)
		return rejectCaravan(handler, "No more caravan identifiers are available.");

	uint32_t id = state.nextCaravanId;
	auto reservations = state.caravanGovernorDispatches;
	for(const auto & [object, source] : stock)
	{
		auto journey = prepareJourney(state, command.player, *source.dwelling, destination, id++, reservations);
		if(!journey)
			return rejectCaravan(handler, "A selected dwelling has no open route through explored land.");
		update.journeys.push_back(std::move(*journey));
	}
	update.type = caravans::Update::Recruit;
	update.cost = player->resources - remaining;
	update.purchases = command.purchases;
	return true;
}

bool prepareTransfer(CGameHandler & handler, const CaravanCommand & command,
	const CGTownInstance & destination, CaravanUpdate & update)
{
	const auto & state = handler.gameState();
	const auto * origin = state.getTown(command.origin);
	if(!origin || origin->getOwner() != command.player || origin == &destination
		|| command.transfers.empty() || !command.purchases.empty())
		return rejectCaravan(handler, "Select an owned origin town and its garrison creatures to transfer.");
	if(!caravans::isTownGarrisonAvailable(*origin))
		return rejectCaravan(handler, "The origin garrison is engaged in battle.");

	std::set<SlotID> selectedSlots;
	int emptiedSlots = 0;
	for(const auto & order : command.transfers)
	{
		const auto * stack = order.slot.validSlot() ? origin->getStackPtr(order.slot) : nullptr;
		if(!stack || stack->getCreatureID() != order.creature || order.count <= 0
			|| order.count > stack->getCount() || !selectedSlots.insert(order.slot).second)
			return rejectCaravan(handler, "The selected town garrison creatures are no longer available.");
		if(order.count == stack->getCount())
			++emptiedSlots;
	}
	if(origin->needsLastStack() && emptiedSlots == origin->stacksCount())
		return rejectCaravan(handler, "This town must retain at least one garrison creature.");
	if(state.nextCaravanId == std::numeric_limits<uint32_t>::max())
		return rejectCaravan(handler, "No more caravan identifiers are available.");

	auto reservations = state.caravanGovernorDispatches;
	auto journey = prepareJourney(state, command.player, *origin, destination, state.nextCaravanId, reservations);
	if(!journey)
		return rejectCaravan(handler, "The selected towns have no open route through explored land.");
	update.type = caravans::Update::Transfer;
	update.journeys.push_back(std::move(*journey));
	update.transfers = command.transfers;
	return true;
}
}

bool CGameHandler::handleCaravanCommand(const CaravanCommand & command)
{
	const auto & state = gameState();
	if(!state.getCaravanSettings().enabled)
		return rejectCaravan(*this, "Caravans are disabled for this game.");
	if(command.action == caravans::Action::Redirect)
		return redirectCaravan(command);

	const auto * player = state.getPlayerState(command.player, false);
	if(!player || player->status != EPlayerStatus::INGAME)
		return rejectCaravan(*this, "Only active players can dispatch caravans.");
	if(command.expectedNextId != state.nextCaravanId)
		return rejectCaravan(*this, "The caravan list changed. Review your order and try again.");
	const auto * destination = state.getTown(command.destination);
	if(!caravans::isFriendlyTown(state, command.player, destination))
		return rejectCaravan(*this, "Caravans require a friendly destination town.");

	CaravanUpdate update;
	switch(command.action)
	{
	case caravans::Action::Recruit:
		if(!prepareRecruitment(*this, command, *destination, update))
			return false;
		break;
	case caravans::Action::Transfer:
		if(!prepareTransfer(*this, command, *destination, update))
			return false;
		break;
	default:
		return rejectCaravan(*this, "Invalid caravan command.");
	}

	sendAndApply(update);
	if(command.action == caravans::Action::Recruit)
		statistics->getPlayerAccumulator(command.player).spentResourcesForArmy += update.cost;
	return true;
}

void ApplyGhNetPackVisitor::visitCaravanCommand(CaravanCommand & pack)
{
	gh.throwIfWrongPlayer(connection, &pack);
	gh.throwIfPlayerNotActive(connection, &pack);
	result = gh.handleCaravanCommand(pack);
	if(result && pack.action != caravans::Action::Redirect)
		gh.checkVictoryLossConditionsForAll();
}
