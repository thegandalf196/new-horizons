/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "Caravans.h"
#include "AdventurePlanner.h"
#include "ArmyRefit.h"
#include "RewardRows.h"
#include "../HorizonsBattleAI/PlayLevels.h"
#include "Strategy.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/entities/hero/HardLeadershipAdmission.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/TownRecruitmentOffers.h"
#include "../../lib/mapObjects/army/CStackInstance.h"
#include "../../lib/pathfinder/CGPathNode.h"

namespace horizons
{
namespace
{
/// Keys of the attempts of a day; every place sends at most one caravan in it.
constexpr int dispatched = -8, redirected = -10000;

double daysTo(CCallback & cb, const Strategy & strategy, const CGHeroInstance & hero, const int3 & tile, double limit)
{
	return hero.visitablePos() == tile ? 0 : strategy.daysTo(cb, hero, tile, limit);
}

struct Shipment
{
	std::vector<caravans::TownOrder> garrison;
	std::vector<caravans::DwellingOrder> recruits;
	std::vector<caravans::CargoStack> cargo;
	double strength = 0;
};

/// The garrison troops the hero would take if it stood in the town.
Shipment garrisonFor(CCallback & cb, const CGTownInstance & town, const CGHeroInstance & hero)
{
	Shipment result;
	for(const auto & refit : planRefits(cb, town, hero, cb.getResourceAmount(GameResID::GOLD)))
		if(refit.garrison)
		{
			// One stack may fill two slots of the hero's army, but a caravan names it once.
			const auto same = std::ranges::find(result.garrison, *refit.garrison, &caravans::TownOrder::slot);
			if(same == result.garrison.end())
			{
				result.garrison.push_back({*refit.garrison, refit.creature, refit.count});
				result.cargo.push_back({refit.creature, refit.count});
			}
			else
			{
				same->count += refit.count;
				result.cargo[same - result.garrison.begin()].count += refit.count;
			}
			result.strength += refit.gain;
		}
	return result;
}

/// The whole garrison, for a town that is about to be attacked.
Shipment garrisonOf(const CGTownInstance & town)
{
	Shipment result;
	for(const auto & [slot, stack] : town.Slots())
	{
		result.garrison.push_back({slot, stack->getCreatureID(), stack->getCount()});
		result.cargo.push_back({stack->getCreatureID(), stack->getCount()});
		result.strength += static_cast<double>(stack->getPower());
	}
	return result;
}

/// What the dwelling sells that the hero has room for.
Shipment recruitsFor(CCallback & cb, const CGDwelling & dwelling, const CGHeroInstance & hero, int reserve)
{
	namespace hard = newHorizonsHeroes::hardLeadership;
	Shipment result;
	auto budget = cb.getResourceAmount();
	budget[GameResID::GOLD] = std::max(0, budget[GameResID::GOLD] - reserve);
	const auto army = hard::slotsOf(hero);
	for(size_t row = dwelling.creatures.size(); row > 0; --row)
	{
		const auto offer = townRecruitmentOffers::query(dwelling, row - 1, hero.getOwner());
		if(!offer || !offer->available)
			continue;
		caravans::DwellingOrder best;
		double strength = 0;
		for(const auto creature : offer->choices)
		{
			if(!creature.hasValue() || creature.toCreature()->warMachine != ArtifactID::NONE || !hero.getSlotFor(creature.toCreature()).validSlot())
				continue;
			int64_t count = dwelling.getRecruitmentAmount(creature, budget, static_cast<int>(std::min<uint32_t>(offer->available, std::numeric_limits<int>::max())));
			if(hard::active(hero))
				count = std::min(count, hard::admissibleRecruitment(hero, army, creature, count));
			if(const double power = static_cast<double>(count) * creature.toCreature()->getAIValue(); count > 0 && power > strength)
			{
				strength = power;
				best = {dwelling.id, static_cast<int32_t>(offer->row), creature, static_cast<int32_t>(count)};
			}
		}
		if(strength <= 0)
			continue;
		budget -= dwelling.getTotalRecruitmentCost(best.creature, best.count);
		result.recruits.push_back(best);
		result.cargo.push_back({best.creature, best.count});
		result.strength += strength;
	}
	return result;
}

bool dispatch(CCallback & cb, const CGObjectInstance & origin, const CGTownInstance & destination, const Shipment & shipment, int days, const char * purpose)
{
	logAi->debug("HorizonsAI caravan player %s day %d from %d to town %d, %d days, strength %.0f, %s", cb.getPlayerID()->toString(),
		cb.getCalendar().getCurrentDay(), origin.id.getNum(), destination.id.getNum(), days, shipment.strength, purpose);
	if(!shipment.garrison.empty())
		cb.dispatchTownCaravan(origin.id, destination.id, shipment.garrison);
	else
		cb.dispatchDwellingCaravans(destination.id, shipment.recruits);
	return true;
}

/// Troops of other towns for one that an enemy will take in two days, and that holds with them.
bool relieve(CCallback & cb, const Strategy & strategy, std::set<std::pair<ObjectInstanceID,int>> & attempts)
{
	const auto & threats = strategy.threats();
	const auto towns = cb.getTownsInfo();
	for(const auto * town : towns)
	{
		// What starts today arrives on the morning after tomorrow's enemy move at the earliest.
		const double enemy = threats.relief(town->visitablePos(), 2, ObjectInstanceID::NONE);
		if(!threats.exposes(*town, 2) || threats.exposes(*town, 1) || town->getGarrisonHero())
			continue;
		for(const auto * source : towns)
		{
			if(source == town || source->getGarrisonHero() || threats.exposes(*source, 2) || attempts.contains({source->id, dispatched}))
				continue;
			const auto shipment = garrisonOf(*source);
			if(shipment.cargo.empty() || Threats::heldPower(*town, shipment.strength) < enemy || !cb.canReceiveCaravanCargo(town, shipment.cargo))
				continue;
			attempts.emplace(source->id, dispatched);
			const auto travel = cb.estimateCaravanTravel(source->visitablePos(), town);
			if(travel && travel->days <= 1)
				return dispatch(cb, *source, *town, shipment, travel->days, "to hold it");
		}
	}
	return false;
}

/// Caravans whose town fell go on to the town the leading hero uses.
bool redirect(CCallback & cb, ObjectInstanceID muster, std::set<std::pair<ObjectInstanceID,int>> & attempts)
{
	const auto * town = cb.getTown(muster);
	for(const auto * caravan : cb.getActiveCaravans())
	{
		if(caravan->status != caravans::Status::AwaitingRedirection || !attempts.emplace(ObjectInstanceID::NONE, redirected - static_cast<int>(caravan->id)).second
			|| !cb.estimateCaravanTravel(caravan->id, town))
			continue;
		cb.redirectCaravan(caravan->id, muster);
		return true;
	}
	return false;
}
}

ObjectInstanceID musterTown(CCallback & cb, const Strategy & strategy)
{
	const auto * leader = cb.getHero(strategy.leader());
	if(!leader)
		return {};
	std::vector<const CGTownInstance *> havens;
	for(const auto * town : cb.getTownsInfo())
		if(!strategy.threats().exposes(*town, 2))
			havens.push_back(town);
	// A little further each time: mostly one is near, and the way to the others does not matter.
	for(const double reach : {1.0, 2.0, 3.0, RouteBook::unreachable})
	{
		ObjectInstanceID nearest;
		double best = reach;
		for(const auto * town : havens)
			if(const double days = daysTo(cb, strategy, *leader, town->visitablePos(), best); days < best)
			{
				best = days;
				nearest = town->id;
			}
		if(nearest.hasValue())
			return nearest;
	}
	return {};
}

bool sendCaravan(CCallback & cb, const Strategy & strategy, std::set<std::pair<ObjectInstanceID,int>> & attempts, int reserve)
{
	const auto & settings = adventureSettings().caravans;
	const int longest = playLevel(cb).caravanDays;
	if(!cb.caravansEnabled() || longest <= 0)
		return false;
	if(relieve(cb, strategy, attempts))
		return true;
	const auto * leader = cb.getHero(strategy.leader());
	if(!leader || leader->getArmyCommand())
		return false;
	std::vector<std::pair<const CGObjectInstance *,Shipment>> offers;
	for(const auto * origin : cb.getMyObjects())
	{
		const auto * source = dynamic_cast<const CGTownInstance *>(origin);
		const auto * dwelling = dynamic_cast<const CGDwelling *>(origin);
		if((!source && !caravans::isExternalDwelling(dwelling)) || attempts.contains({origin->id, dispatched}))
			continue;
		if(source && (source->getGarrisonHero() || source->getVisitingHero() == leader || strategy.threats().exposes(*source, 2)))
			continue;
		if(auto shipment = source ? garrisonFor(cb, *source, *leader) : recruitsFor(cb, *dwelling, *leader, reserve); shipment.strength >= settings.minimumStrength)
			offers.emplace_back(origin, std::move(shipment));
	}
	// The leading hero's routes are looked up only when something waits for them.
	const auto waits = [](const auto * caravan) { return caravan->status == caravans::Status::AwaitingRedirection; };
	if(offers.empty() && std::ranges::none_of(cb.getActiveCaravans(), waits))
		return false;
	const auto muster = musterTown(cb, strategy);
	const auto * town = muster.hasValue() ? cb.getTown(muster) : nullptr;
	if(!town)
		return false;
	if(redirect(cb, muster, attempts))
		return true;
	const double detour = daysTo(cb, strategy, *leader, town->visitablePos(), RouteBook::unreachable) + settings.detour;
	for(const auto & [origin, shipment] : offers)
	{
		// Where the leading hero comes by about as soon, it takes the troops itself.
		if(origin == town || daysTo(cb, strategy, *leader, origin->visitablePos(), detour) < detour || !cb.canReceiveCaravanCargo(town, shipment.cargo))
			continue;
		attempts.emplace(origin->id, dispatched);
		const auto travel = cb.estimateCaravanTravel(origin->visitablePos(), town);
		if(travel && travel->days <= longest)
			return dispatch(cb, *origin, *town, shipment, travel->days, "for the leading hero");
	}
	return false;
}
}
