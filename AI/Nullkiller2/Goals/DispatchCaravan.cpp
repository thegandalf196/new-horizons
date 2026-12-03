/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "DispatchCaravan.h"

#include "../AIGateway.h"
#include "../Behaviors/CaravanReinforcement.h"
#include "../Engine/Nullkiller.h"

namespace NK2AI::Goals
{

DispatchCaravan::DispatchCaravan(const CGTownInstance & target, ObjectInstanceID source, Order plannedOrder,
	int days, uint64_t strength, const HitMapInfo * defenceThreat)
	: ElementarGoal(DISPATCH_CARAVAN)
	, destination(target.id)
	, origin(source)
	, order(std::move(plannedOrder))
	, arrivalDays(days)
	, projectedStrength(strength)
	, threat(defenceThreat ? std::optional<HitMapInfo>(*defenceThreat) : std::nullopt)
{
	town = &target;
	if(defenceThreat && defenceThreat->heroPtr.getUnverified())
	{
		threatHero = defenceThreat->heroPtr.idOrNone();
		threatPosition = defenceThreat->heroPtr.getUnverified()->visitablePos();
		threat->heroPtr = HeroPtr(nullptr, nullptr);
	}
}

bool DispatchCaravan::operator==(const DispatchCaravan & other) const
{
	if(destination != other.destination || origin != other.origin || order.index() != other.order.index())
		return false;
	const auto * redirect = std::get_if<uint32_t>(&order);
	return !redirect || *redirect == std::get<uint32_t>(other.order);
}

std::string DispatchCaravan::toString() const
{
	const bool redirect = std::holds_alternative<uint32_t>(order);
	return std::string(redirect ? "Redirect caravan to town " : "Dispatch caravan to town ")
		+ std::to_string(destination.getNum());
}

bool DispatchCaravan::isObjectAffected(ObjectInstanceID id) const
{
	return id == destination || (id == origin && !std::holds_alternative<uint32_t>(order));
}

std::vector<ObjectInstanceID> DispatchCaravan::getAffectedObjects() const
{
	if(std::holds_alternative<uint32_t>(order))
		return {destination};
	return {origin, destination};
}

bool DispatchCaravan::refreshThreat(const Nullkiller & ai, const CGTownInstance & target)
{
	if(threatHero == ObjectInstanceID::NONE)
		return true;
	const auto * enemy = ai.cc->getHero(threatHero);
	if(!enemy || ai.cc->getPlayerRelations(ai.playerID, enemy->getOwner()) != PlayerRelations::ENEMIES)
		return false;
	if(!ai.dangerHitMap->isHitMapUpToDate())
		return enemy->visitablePos() == threatPosition;

	const HitMapInfo * current = nullptr;
	const auto consider = [&](const HitMapInfo & candidate)
	{
		if(candidate.danger && candidate.heroPtr.getUnverified() == enemy
			&& (!current || candidate.turn < current->turn || (candidate.turn == current->turn && candidate.danger > current->danger)))
			current = &candidate;
	};
	const auto & forecast = ai.dangerHitMap->getObjectThreat(&target);
	consider(forecast.fastestDanger);
	consider(forecast.maximumDanger);
	for(const auto & candidate : ai.dangerHitMap->getTownThreats(&target))
		consider(candidate);
	if(!current)
		return false;
	threat = *current;
	threat->heroPtr = HeroPtr(nullptr, nullptr);
	threatPosition = enemy->visitablePos();
	return true;
}

void DispatchCaravan::accept(AIGateway * aiGw)
{
	const auto & ai = *aiGw->nullkiller;
	auto & cb = *aiGw->cc;
	if(!cb.caravansEnabled())
		throw cannotFulfillGoalException("Caravans are disabled");

	const auto active = cb.getActiveCaravans();
	if(const auto * redirect = std::get_if<uint32_t>(&order))
	{
		const auto match = std::ranges::find(active, *redirect, &caravans::Caravan::id);
		if(match == active.end())
			throw cannotFulfillGoalException("Caravan is no longer active");
		const auto fresh = planCaravanRedirection(ai, **match);
		if(!fresh || fresh->getDestination() != destination)
			throw cannotFulfillGoalException("Caravan redirection target changed");

		cb.redirectCaravan(*redirect, destination);
		const auto updated = cb.getActiveCaravans();
		if(!std::ranges::any_of(updated, [&](const auto * caravan)
		{
			return caravan->id == *redirect && caravan->destination == destination
				&& caravan->status != caravans::Status::AwaitingRedirection;
		}))
			throw cannotFulfillGoalException("Caravan redirection was not applied");
		return;
	}

	const auto * target = cb.getTown(destination);
	if(!target)
		throw cannotFulfillGoalException("Caravan destination is no longer available");
	if(!refreshThreat(ai, *target))
		throw cannotFulfillGoalException("Caravan defense threat changed");
	const auto fresh = planCaravanReinforcement(ai, *target, threat ? &*threat : nullptr, origin);
	if(!fresh || fresh->getOrder().index() != order.index())
		throw cannotFulfillGoalException("Caravan reinforcement is no longer viable");

	uint32_t latestKnownId = 0;
	for(const auto * caravan : active)
		latestKnownId = std::max(latestKnownId, caravan->id);

	// AI command callbacks wait for replication. Resolve identities again after the request.
	if(const auto * purchases = std::get_if<std::vector<caravans::DwellingOrder>>(&fresh->getOrder()))
		cb.dispatchDwellingCaravans(destination, *purchases);
	else
		cb.dispatchTownCaravan(origin, destination, std::get<std::vector<caravans::TownOrder>>(fresh->getOrder()));

	if(!std::ranges::any_of(cb.getActiveCaravans(), [&](const auto * caravan)
	{
		return caravan->id > latestKnownId && caravan->origin == origin && caravan->destination == destination;
	}))
		throw cannotFulfillGoalException("Caravan dispatch was not applied");
}

}
