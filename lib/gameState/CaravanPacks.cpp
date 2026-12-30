/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GameStatePackVisitor.h"
#include "CGameState.h"
#include "PreparedCaravanUpdate.h"
#include "PreparedReplayAppend.h"
#include "PreparedReplaySnapshot.h"

#include "../CCreatureHandler.h"
#include "../caravan/PreparedCaravanArmy.h"
#include "../caravan/CaravanDelivery.h"
#include "../caravan/GovernorCaravanProjects.h"
#include "../CPlayerState.h"
#include "../mapObjects/CGTownInstance.h"
#include "../mapObjects/TownRecruitmentOffers.h"

struct PreparedCaravanUpdate::Data
{
	CGameState & gs;
	CaravanUpdate pack;
	std::map<uint32_t, caravans::Caravan> staged;
	caravans::GovernorDispatchState governorDispatches;
	ResourceSet resources;
	std::map<std::pair<CGDwelling *, int32_t>, uint32_t> stock;
	std::vector<caravans::Journey> movement;
	std::unique_ptr<caravans::PreparedCaravanArmy> army;
	std::unique_ptr<PreparedReplayAppend> replay;
	bool committed = false;
	Data(CGameState & state, const CaravanUpdate & packet)
		: gs(state), pack(packet), governorDispatches(state.caravanGovernorDispatches) {}
};

namespace
{
void requireCaravan(bool condition, const char * message)
{
	if(!condition)
		throw std::runtime_error(message);
}

CGTownInstance * townAt(CGameState & gs, ObjectInstanceID id)
{
	return dynamic_cast<CGTownInstance *>(gs.getObjInstance(id));
}

CGTownInstance * destination(CGameState & gs, const caravans::Journey & journey)
{
	auto * town = townAt(gs, journey.destination);
	requireCaravan(caravans::isFriendlyTown(gs, journey.owner, town) && town->getOwner() == journey.destinationOwner,
		"Ineligible caravan destination");
	return town;
}

void validateJourney(const CGameState & gs, const caravans::Journey & journey)
{
	requireCaravan(journey.id != 0 && gs.players.contains(journey.owner) && journey.owner.isValidPlayer()
		&& journey.destinationOwner.isValidPlayer() && gs.isInTheMap(journey.position)
		&& journey.origin != ObjectInstanceID::NONE && journey.destination != ObjectInstanceID::NONE
		&& journey.status <= caravans::Status::AwaitingGarrisonSpace && journey.remainingDays >= -1
		&& journey.revision > 0 && journey.revision < std::numeric_limits<uint64_t>::max()
		&& caravans::validGovernorJourney(journey),
		"Invalid caravan journey");
}

std::map<uint32_t, caravans::Caravan> stageDispatch(CGameState & gs, const CaravanUpdate & pack,
	caravans::GovernorDispatchState & reservations)
{
	std::map<uint32_t, caravans::Caravan> staged;
	const auto & first = pack.journeys.front();
	uint32_t next = gs.nextCaravanId;
	for(const auto & journey : pack.journeys)
	{
		const auto * origin = gs.getObjInstance(journey.origin);
		requireCaravan(journey.owner == first.owner && journey.destination == first.destination
			&& journey.id == next && next != std::numeric_limits<uint32_t>::max()
			&& !gs.caravans.contains(next) && origin && origin->getOwner() == journey.owner
			&& journey.position == origin->visitablePos() && journey.travelled == 0
			&& journey.status == caravans::Status::Travelling && journey.remainingDays >= 0 && journey.revision == 1,
			"Stale or invalid caravan dispatch");
		destination(gs, journey);
		auto expected = journey;
		caravans::reserveGovernorDispatch(gs, expected, reservations);
		requireCaravan(expected == journey, "Caravan Governor support disagrees with its dispatch reservation");
		static_cast<caravans::Journey &>(staged.try_emplace(next++).first->second) = journey;
	}
	return staged;
}

void prepareRecruit(CGameState & gs, CaravanUpdate & pack, PreparedCaravanUpdate::Data & data)
{
	auto staged = stageDispatch(gs, pack, data.governorDispatches);
	std::map<ObjectInstanceID, caravans::Caravan *> origins;
	for(auto & [id, caravan] : staged)
		requireCaravan(origins.emplace(caravan.origin, &caravan).second, "Duplicate caravan dwelling");

	auto & player = gs.players.at(pack.journeys.front().owner);
	auto resources = player.resources;
	std::map<std::pair<CGDwelling *, int32_t>, uint32_t> updatedStock;
	std::set<std::tuple<ObjectInstanceID, int32_t, CreatureID>> seen;
	for(const auto & order : pack.purchases)
	{
		auto * dwelling = dynamic_cast<CGDwelling *>(gs.getObjInstance(order.dwelling));
		const auto * creature = order.creature.toCreature();
		requireCaravan(caravans::isExternalDwelling(dwelling) && origins.contains(order.dwelling)
			&& order.count > 0 && order.row >= 0 && creature && creature->warMachine == ArtifactID::NONE
			&& seen.emplace(order.dwelling, order.row, order.creature).second,
			"Invalid caravan dwelling purchase");
		const auto offer = townRecruitmentOffers::query(*dwelling, order.row, pack.journeys.front().owner);
		requireCaravan(offer && vstd::contains(offer->choices, order.creature), "Invalid caravan dwelling offer");
		auto & stock = updatedStock.try_emplace({dwelling, order.row}, offer->available).first->second;
		requireCaravan(static_cast<uint32_t>(order.count) <= stock
			&& dwelling->getRecruitmentAmount(order.creature, resources, order.count) >= order.count,
			"Unaffordable caravan dwelling purchase or insufficient stock");
		const auto cost = dwelling->getTotalRecruitmentCost(order.creature, order.count);
		requireCaravan(std::none_of(cost.begin(), cost.end(), [](auto value) { return value < 0; }) && resources.canAfford(cost),
			"Invalid caravan purchase cost");
		resources -= cost;
		stock -= order.count;
		origins.at(order.dwelling)->cargo.push_back(std::make_unique<CStackInstance>(&gs, order.creature, order.count));
	}
	requireCaravan(player.resources - resources == pack.cost, "Caravan purchase payment disagrees with its orders");
	for(const auto & [id, caravan] : staged)
		requireCaravan(!caravan.cargo.empty(), "Empty dwelling caravan");

	data.stock = std::move(updatedStock);
	data.resources = std::move(resources);
	data.staged = std::move(staged);
}

void prepareTransfer(CGameState & gs, CaravanUpdate & pack, PreparedCaravanUpdate::Data & data)
{
	requireCaravan(pack.journeys.size() == 1 && !pack.transfers.empty(), "Invalid town caravan transfer");
	auto staged = stageDispatch(gs, pack, data.governorDispatches);
	auto & caravan = staged.begin()->second;
	auto * origin = townAt(gs, caravan.origin);
	requireCaravan(origin && caravan.origin != caravan.destination && caravans::isTownGarrisonAvailable(*origin), "Invalid town caravan origin");
	std::set<SlotID> seen;
	int emptied = 0;
	for(const auto & order : pack.transfers)
	{
		const auto * stack = origin->getStackPtr(order.slot);
		requireCaravan(order.slot.validSlot() && seen.insert(order.slot).second && stack
			&& stack->getCreatureID() == order.creature && order.count > 0 && order.count <= stack->getCount(),
			"Invalid caravan garrison selection");
		emptied += (order.count == stack->getCount());
	}
	requireCaravan(!origin->needsLastStack() || emptied < origin->stacksCount(), "Town must keep its last stack");
	data.staged = std::move(staged);
	data.army = caravans::PreparedCaravanArmy::prepareTransfer(*origin, data.staged.begin()->second, pack.transfers);
}

caravans::Caravan & existing(CGameState & gs, const caravans::Journey & journey)
{
	const auto found = gs.caravans.find(journey.id);
	requireCaravan(found != gs.caravans.end() && found->second.owner == journey.owner
		&& found->second.origin == journey.origin && found->second.originName == journey.originName
		&& found->second.travelled <= journey.travelled
		&& found->second.governorSponsor == journey.governorSponsor
		&& found->second.governorSupportWeek == journey.governorSupportWeek
		&& (found->second.governorGateRelay == journey.governorGateRelay
			|| (!journey.governorGateRelay && found->second.destination != journey.destination)),
		"Unknown or stale caravan update");
	return found->second;
}

void prepareMovement(CGameState & gs, CaravanUpdate & pack, PreparedCaravanUpdate::Data & data)
{
	auto staged = pack.journeys;
	std::set<uint32_t> seen;
	for(const auto & journey : staged)
	{
		const auto & caravan = existing(gs, journey);
		requireCaravan(seen.insert(journey.id).second, "Duplicate caravan update");
		if(journey.destination != caravan.destination || journey.destinationOwner != caravan.destinationOwner)
			requireCaravan(journey.position == caravan.position && journey.travelled == caravan.travelled,
				"Caravan redirection may not change position");
		if(journey.status != caravans::Status::AwaitingRedirection)
			destination(gs, journey);
	}
	data.movement = std::move(staged);
}

void prepareDelivery(CGameState & gs, CaravanUpdate & pack, PreparedCaravanUpdate::Data & data)
{
	requireCaravan(pack.journeys.size() == 1, "Invalid caravan delivery");
	const auto & journey = pack.journeys.front();
	auto & caravan = existing(gs, journey);
	auto * town = destination(gs, journey);
	requireCaravan(caravan.status != caravans::Status::AwaitingRedirection && caravan.destination == journey.destination
		&& caravan.destinationOwner == journey.destinationOwner && journey.position == town->visitablePos()
		&& caravans::isTownGarrisonAvailable(*town) && pack.deliverySlots.size() == caravan.cargo.size(), "Invalid caravan arrival");

	struct ProjectedStack
	{
		CreatureID creature;
		int64_t count;
		newHorizonsTraining::Receipt training;
	};
	std::map<SlotID, ProjectedStack> projected;
	for(const auto & [slot, stack] : town->Slots())
		projected.emplace(slot, ProjectedStack{stack->getCreatureID(), stack->getCount(), stack->getTrainingReceipt()});
	std::vector<size_t> order;
	for(bool equippedFirst : {true, false})
		for(size_t i = 0; i < caravan.cargo.size(); ++i)
			if(caravans::requiresEmptySlot(*caravan.cargo[i]) == equippedFirst)
				order.push_back(i);
	for(size_t i : order)
	{
		const auto slot = pack.deliverySlots[i];
		const auto & stack = *caravan.cargo[i];
		requireCaravan(slot.validSlot(), "Invalid caravan delivery slot");
		auto [entry, inserted] = projected.try_emplace(slot,
			ProjectedStack{stack.getCreatureID(), stack.getCount(), stack.getTrainingReceipt()});
		if(!inserted)
		{
			auto & target = entry->second;
			requireCaravan(!caravans::requiresEmptySlot(stack) && target.creature == stack.getCreatureID()
				&& target.count + stack.getCount() <= std::numeric_limits<int32_t>::max(),
				"Caravan delivery cannot fit the destination garrison");
			target.count += stack.getCount();
			target.training.merge(stack.getTrainingReceipt());
		}
	}
	data.army = caravans::PreparedCaravanArmy::prepareDelivery(*town, caravan, pack.deliverySlots);
}
}

PreparedCaravanUpdate::PreparedCaravanUpdate(CGameState & state, const CaravanUpdate & packet, bool recordReplay)
	: data(std::make_unique<Data>(state, packet))
{
	auto & gs = data->gs;
	auto & pack = data->pack;
	requireCaravan(gs.getCaravanSettings().enabled && !pack.journeys.empty(), "Invalid or disabled caravan transaction");
	for(const auto & journey : pack.journeys)
		validateJourney(gs, journey);
	const bool dispatch = pack.type == caravans::Update::Recruit || pack.type == caravans::Update::Transfer;
	requireCaravan(dispatch ? pack.previousJourneys.empty() : pack.previousJourneys.size() == pack.journeys.size(),
		"Missing caravan predecessor state");
	if(!dispatch)
		for(size_t index = 0; index < pack.journeys.size(); ++index)
		{
			const auto & before = pack.previousJourneys[index];
			const auto & after = pack.journeys[index];
			const auto found = gs.caravans.find(after.id);
			requireCaravan(found != gs.caravans.end()
				&& before == static_cast<const caravans::Journey &>(found->second)
				&& after.revision == before.revision + 1,
				"Stale caravan predecessor state");
			requireCaravan(pack.type != caravans::Update::Move || before != after, "Empty caravan movement update");
		}
	if(recordReplay)
	{
		auto snapshot = capturePreparedReplaySnapshot(gs, gs.replayLog.isRecordingPacks());
		PreparedReplayAppend::Records records;
		if(gs.replayLog.isRecordingPacks()) records.push_back(ReplayPackSerializer::write(pack));
		data->replay = std::make_unique<PreparedReplayAppend>(gs.replayLog, std::move(records), gs.day,
			[&snapshot]() { return std::move(snapshot); }, PreparedReplayAppend::RecordingMode::WHEN_CONFIGURED);
	}
	switch(pack.type)
	{
		case caravans::Update::Recruit: prepareRecruit(gs, pack, *data); break;
		case caravans::Update::Transfer: prepareTransfer(gs, pack, *data); break;
		case caravans::Update::Move: prepareMovement(gs, pack, *data); break;
		case caravans::Update::Deliver: prepareDelivery(gs, pack, *data); break;
		default: throw std::runtime_error("Unknown caravan transaction");
	}
}

PreparedCaravanUpdate::~PreparedCaravanUpdate() = default;

bool PreparedCaravanUpdate::readyToCommit() const noexcept
{
	return !data->committed && (!data->army || data->army->readyToCommit())
		&& (!data->replay || data->replay->readyToCommit());
}

bool PreparedCaravanUpdate::commit() noexcept
{
	static_assert(std::is_nothrow_move_assignable_v<caravans::Journey>);
	if(!readyToCommit()) return false;
	if(data->army && !data->army->commit()) return false;
	auto & gs = data->gs;
	switch(data->pack.type)
	{
		case caravans::Update::Recruit:
			for(const auto & [source, stock] : data->stock) source.first->creatures[source.second].first = stock;
			gs.players.find(data->pack.journeys.front().owner)->second.resources.swap(data->resources);
			[[fallthrough]];
		case caravans::Update::Transfer:
			gs.caravanGovernorDispatches.swap(data->governorDispatches);
			gs.nextCaravanId += static_cast<uint32_t>(data->staged.size());
			gs.caravans.merge(data->staged);
			break;
		case caravans::Update::Move:
			for(auto & journey : data->movement)
				static_cast<caravans::Journey &>(gs.caravans.find(journey.id)->second) = std::move(journey);
			break;
		case caravans::Update::Deliver:
			gs.caravans.erase(data->pack.journeys.front().id);
			break;
	}
	if(data->replay && !data->replay->commit()) std::terminate();
	data->committed = true;
	return true;
}

void GameStatePackVisitor::visitCaravanUpdate(CaravanUpdate & pack)
{
	PreparedCaravanUpdate prepared(gs, pack, false);
	if(!prepared.commit()) throw std::runtime_error("Caravan update became stale");
}
