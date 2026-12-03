/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "CaravanReinforcement.h"

#include "DefenceBehaviorUtils.h"
#include "../Engine/Nullkiller.h"
#include "../Goals/Composition.h"
#include "../Helpers/LeadershipEvaluation.h"
#include "../Markers/DefendTown.h"
#include "../../../lib/callback/CCallback.h"
#include "../../../lib/CCreatureHandler.h"
#include "../../../lib/mapObjects/CGTownInstance.h"
#include "../../../lib/mapObjects/TownRecruitmentOffers.h"

#include <limits>
#include <tuple>

namespace NK2AI
{

bool isThreatUnderControl(const CGTownInstance * town, const HitMapInfo & threat, const Nullkiller * ai, const std::vector<AIPath> & paths);

namespace
{
constexpr int PEACETIME_TRAVEL_DAYS = 2;
constexpr float PEACETIME_PRIORITY = 0.5f;
constexpr float REDIRECTION_PRIORITY = 1.0f;

struct ReinforcementNeed
{
	const HitMapInfo * threat;
	int maximumDays;
	uint64_t garrisonPower;
	uint64_t committedDefenderPower;
	float safeAttackRatio;

	uint64_t projectedPower(uint64_t reinforcements) const
	{
		return std::max(committedDefenderPower, leadershipAI::addPower(garrisonPower, reinforcements));
	}

	bool coversThreat(uint64_t reinforcements) const
	{
		return threat && Goals::isTownDefenceSufficient(projectedPower(reinforcements), *threat, safeAttackRatio);
	}
};

struct Candidate
{
	ObjectInstanceID origin;
	Goals::DispatchCaravan::Order order;
	uint64_t reinforcement = 0;
	int days = 0;
};

uint64_t stackPower(const Nullkiller & ai, const caravans::CargoStack & stack)
{
	const auto * creature = stack.creature == CreatureID::NONE ? nullptr : stack.creature.toCreature();
	return ai.armyManager->evaluateStackPower(creature, stack.count);
}

bool ranksHigher(const Candidate & candidate, const Candidate & previous)
{
	if(candidate.days != previous.days)
		return candidate.days < previous.days;
	if(candidate.reinforcement != previous.reinforcement)
		return candidate.reinforcement > previous.reinforcement;
	return candidate.origin < previous.origin;
}

bool servesTown(const caravans::Caravan & caravan, const CGTownInstance & town)
{
	return caravan.destination == town.id && caravan.destinationOwner == town.getOwner()
		&& caravan.status != caravans::Status::AwaitingRedirection;
}

bool hasTownThreat(const Nullkiller & ai, const CGTownInstance & town)
{
	bool hasThreat = std::ranges::any_of(ai.dangerHitMap->getTownThreats(&town),
		[](const auto & threat) { return threat.danger != 0; });
	if(ai.dangerHitMap->isHitMapUpToDate())
	{
		const auto & forecast = ai.dangerHitMap->getObjectThreat(&town);
		hasThreat |= forecast.fastestDanger.danger != 0 || forecast.maximumDanger.danger != 0;
	}
	return hasThreat;
}

bool hasMainHero(const Nullkiller & ai, const CGTownInstance & town)
{
	for(const auto * hero : {town.getVisitingHero(), town.getGarrisonHero()})
		if(hero && hero->getOwner() == ai.playerID && ai.heroManager->getHeroRoleOrDefaultInefficient(hero) == HeroRole::MAIN)
			return true;
	return false;
}

ReinforcementNeed describeNeed(const Nullkiller & ai, const CGTownInstance & town, const HitMapInfo * threat)
{
	ReinforcementNeed need{threat, threat ? threat->turn : PEACETIME_TRAVEL_DAYS,
		Goals::estimateTownDefence(town, nullptr), 0, ai.settings->getSafeAttackRatio()};
	if(!threat)
		return need;

	for(const auto * hero : {town.getVisitingHero(), town.getGarrisonHero()})
		if(hero && ai.getHeroLockedReason(hero) == HeroLockedReason::DEFENCE)
			need.committedDefenderPower = std::max(need.committedDefenderPower, Goals::estimateTownDefence(town, hero));

	for(const auto * caravan : ai.cc->getActiveCaravans())
	{
		if(!servesTown(*caravan, town) || caravan->status != caravans::Status::Travelling
			|| caravan->remainingDays < 1 || caravan->remainingDays > need.maximumDays)
			continue;
		for(const auto & stack : caravan->cargo)
			need.garrisonPower = leadershipAI::addPower(need.garrisonPower, stackPower(ai, {stack->getCreatureID(), stack->getCount()}));
	}
	return need;
}

bool appendIfFits(const Nullkiller & ai, const CGTownInstance & destination,
	std::vector<caravans::CargoStack> & cargo, caravans::CargoStack stack)
{
	cargo.push_back(stack);
	if(ai.cc->canReceiveCaravanCargo(&destination, cargo))
		return true;
	cargo.pop_back();
	return false;
}

std::optional<Candidate> planDwelling(const Nullkiller & ai, const CGDwelling & source,
	const CGTownInstance & destination, const ReinforcementNeed & need)
{
	TResources remaining = ai.getFreeResources();
	std::vector<caravans::DwellingOrder> orders;
	std::vector<caravans::CargoStack> cargo;
	uint64_t power = 0;
	for(size_t row = source.creatures.size(); row > 0; --row)
	{
		const auto offer = townRecruitmentOffers::query(source, row - 1, ai.playerID);
		if(!offer || !offer->available)
			continue;
		const int available = static_cast<int>(std::min<uint32_t>(offer->available, std::numeric_limits<int>::max()));

		std::optional<caravans::CargoStack> preferred;
		for(const auto creature : offer->choices)
		{
			const auto * creatureType = creature == CreatureID::NONE ? nullptr : creature.toCreature();
			if(!creatureType || creatureType->warMachine != ArtifactID::NONE)
				continue;
			const int count = source.getRecruitmentAmount(creature, remaining, available);
			if(count <= 0)
				continue;
			const caravans::CargoStack stack{creature, count};
			if((preferred && stackPower(ai, *preferred) >= stackPower(ai, stack)) || !appendIfFits(ai, destination, cargo, stack))
				continue;
			cargo.pop_back();
			preferred = stack;
		}

		if(!preferred)
			continue;
		const auto price = source.getTotalRecruitmentCost(preferred->creature, preferred->count);
		if(!remaining.canAfford(price))
			continue;
		cargo.push_back(*preferred);
		orders.push_back({source.id, static_cast<int32_t>(offer->row), preferred->creature, preferred->count});
		remaining -= price;
		power = leadershipAI::addPower(power, stackPower(ai, *preferred));
		if(need.coversThreat(power))
			break;
	}
	if(orders.empty())
		return std::nullopt;
	return Candidate{source.id, std::move(orders), power};
}

std::optional<Candidate> planTown(const Nullkiller & ai, const CGTownInstance & source,
	const CGTownInstance & destination, const ReinforcementNeed & need)
{
	if(source.id == destination.id || !caravans::isTownGarrisonAvailable(source) || hasTownThreat(ai, source))
		return std::nullopt;

	std::vector<caravans::TownOrder> orders;
	std::vector<caravans::CargoStack> cargo;
	uint64_t power = 0;
	for(const auto & [slot, units] : source.Slots())
	{
		// Leave at least half of every stack and its equipped artifacts at the origin.
		const caravans::CargoStack stack{units->getCreatureID(), units->getCount() / 2};
		if(stack.count <= 0 || !appendIfFits(ai, destination, cargo, stack))
			continue;
		orders.push_back({slot, stack.creature, stack.count});
		power = leadershipAI::addPower(power, stackPower(ai, stack));
		if(need.coversThreat(power))
			break;
	}
	if(orders.empty())
		return std::nullopt;
	return Candidate{source.id, std::move(orders), power};
}

std::optional<Candidate> planSource(const Nullkiller & ai, const CGObjectInstance & source,
	const CGTownInstance & destination, const ReinforcementNeed & need)
{
	std::optional<Candidate> candidate;
	if(const auto * town = dynamic_cast<const CGTownInstance *>(&source))
		candidate = planTown(ai, *town, destination, need);
	else if(const auto * dwelling = dynamic_cast<const CGDwelling *>(&source); caravans::isExternalDwelling(dwelling))
		candidate = planDwelling(ai, *dwelling, destination, need);

	if(!candidate || candidate->reinforcement == 0 || (need.threat && !need.coversThreat(candidate->reinforcement)))
		return std::nullopt;
	const auto travel = ai.cc->estimateCaravanTravel(source.visitablePos(), &destination);
	if(!travel || travel->days > need.maximumDays)
		return std::nullopt;
	candidate->days = travel->days;
	return candidate;
}
}

std::optional<Goals::DispatchCaravan> planCaravanReinforcement(const Nullkiller & ai,
	const CGTownInstance & destination, const HitMapInfo * defenceThreat, ObjectInstanceID requiredOrigin)
{
	if(!ai.cc->caravansEnabled() || destination.getOwner() != ai.playerID || !caravans::isTownGarrisonAvailable(destination))
		return std::nullopt;
	// A garrisoned hero defends with their own army. Delivery only fills town stacks.
	if(defenceThreat && destination.getGarrisonHero())
		return std::nullopt;

	const auto active = ai.cc->getActiveCaravans();
	if(!defenceThreat && (!hasMainHero(ai, destination) || hasTownThreat(ai, destination)
		|| std::ranges::any_of(active, [&](const auto * caravan) { return servesTown(*caravan, destination); })))
		return std::nullopt;

	const auto need = describeNeed(ai, destination, defenceThreat);
	if(need.maximumDays < 1 || need.coversThreat(0))
		return std::nullopt;

	std::optional<Candidate> best;
	for(const auto * object : ai.cc->getMyObjects())
	{
		if(object->getOwner() != ai.playerID || (requiredOrigin != ObjectInstanceID::NONE && object->id != requiredOrigin)
			|| std::ranges::any_of(active, [object](const auto * caravan) { return caravan->origin == object->id; }))
			continue;
		auto candidate = planSource(ai, *object, destination, need);
		if(!candidate)
			continue;
		if(!best || ranksHigher(*candidate, *best))
			best = std::move(candidate);
	}
	if(!best)
		return std::nullopt;

	return Goals::DispatchCaravan(destination, best->origin, std::move(best->order), best->days,
		need.projectedPower(best->reinforcement), defenceThreat).setpriority(PEACETIME_PRIORITY);
}

std::optional<Goals::DispatchCaravan> planCaravanRedirection(const Nullkiller & ai, const caravans::Caravan & caravan)
{
	if(!ai.cc->caravansEnabled() || caravan.owner != ai.playerID || caravan.status != caravans::Status::AwaitingRedirection)
		return std::nullopt;

	std::vector<caravans::CargoStack> cargo;
	for(const auto & stack : caravan.cargo)
		cargo.push_back({stack->getCreatureID(), stack->getCount(), !stack->artifactsWorn.empty() || !stack->artifactsInBackpack.empty()});

	const CGTownInstance * best = nullptr;
	int bestDays = std::numeric_limits<int>::max();
	for(const auto * town : ai.cc->getTownsInfo())
	{
		if(town->getOwner() != ai.playerID || hasTownThreat(ai, *town) || !ai.cc->canReceiveCaravanCargo(town, cargo))
			continue;
		const auto travel = ai.cc->estimateCaravanTravel(caravan.position, town);
		if(travel && (!best || std::tie(travel->days, town->id) < std::tie(bestDays, best->id)))
		{
			best = town;
			bestDays = travel->days;
		}
	}
	if(!best)
		return std::nullopt;
	return Goals::DispatchCaravan(*best, caravan.origin, caravan.id, bestDays, 0).setpriority(REDIRECTION_PRIORITY);
}

void addCaravanDefenceGoal(Goals::TGoalVec & tasks, const Nullkiller & ai, const CGTownInstance & town,
	const std::vector<HitMapInfo> & threats, const HitMapInfo & maximumDanger, const std::vector<AIPath> & paths)
{
	if(!ai.cc->caravansEnabled())
		return;
	const HitMapInfo * earliest = nullptr;
	const auto consider = [&](const HitMapInfo & threat)
	{
		if(!threat.danger || !threat.heroPtr.isVerified() || isThreatUnderControl(&town, threat, &ai, paths)
			|| describeNeed(ai, town, &threat).coversThreat(0))
			return;
		if(!earliest || threat.turn < earliest->turn || (threat.turn == earliest->turn && threat.danger > earliest->danger))
			earliest = &threat;
	};
	for(const auto & threat : threats)
		consider(threat);
	consider(maximumDanger);
	if(!earliest)
		return;
	if(const auto goal = planCaravanReinforcement(ai, town, earliest))
	{
		Goals::Composition defence;
		defence.addNext(Goals::DefendTown(&town, *earliest, goal->getProjectedStrength(), static_cast<uint8_t>(goal->getArrivalDays())));
		defence.addNext(*goal);
		tasks.push_back(Goals::sptr(defence));
	}
}

}
