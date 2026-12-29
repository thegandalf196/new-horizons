/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "AdventurePlanner.h"
#include "ArmyRefit.h"
#include "Reinforcements.h"
#include "Marketplace.h"
#include "MatchPlan.h"
#include "RewardRows.h"
#include "../HorizonsBattleAI/PlayLevels.h"
#include "Strategy.h"
#include "TownPlan.h"
#include "TownVisits.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/IGameSettings.h"
#include "../../lib/entities/ResourceTypeHandler.h"
#include "../../lib/entities/faction/CTown.h"
#include "../../lib/GameLibrary.h"
#include "../../lib/entities/building/CBuilding.h"
#include "../../lib/entities/artifact/CArtifact.h"
#include "../../lib/battle/NewHorizonsElementalAttunement.h"
#include "../../lib/battle/ShooterRule.h"
#include "../../lib/entities/hero/FightingTroops.h"
#include "../../lib/entities/hero/NewHorizonsQuartermaster.h"
#include "../../lib/entities/hero/HardLeadershipAdmission.h"
#include "../../lib/entities/hero/NewHorizonsCommandArmy.h"
#include "../../lib/entities/hero/NewHorizonsLeadership.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/army/CStackInstance.h"
#include "../../lib/mapObjects/EstatesStewardship.h"
#include "../../lib/mapObjects/EstatesArtifactQuote.h"
#include "../../lib/mapObjects/TownRecruitmentOffers.h"
#include "../../lib/mapObjects/NewHorizonsRecruitersContacts.h"
#include "../../lib/entities/creature/NewHorizonsMusterRules.h"

namespace horizons
{
namespace
{
using Attempts = std::set<std::pair<ObjectInstanceID,int>>;

bool buySupportMachine(CCallback & cb, const CGTownInstance & town, const CGHeroInstance & hero, Attempts & attempts,
	int reserve)
{
	ArtifactID best = ArtifactID::NONE;
	double bestValue = 0;
	for(const auto & offer : town.getWarMachineShopOffers())
	{
		const auto * item = offer.artifact.toArtifact();
		const auto machine = item->getWarMachine();
		const bool cart = machine == CreatureID::AMMO_CART;
		if(!cart && machine != CreatureID::FIRST_AID_TENT)
			continue;
		const auto slot = cart ? ArtifactPosition::MACH2 : ArtifactPosition::MACH3;
		if(hero.getArt(slot) || !hero.isPositionFree(slot) || hero.hasArt(offer.artifact)
			|| attempts.contains({hero.id, -1000 - offer.artifact.getNum()}))
			continue;
		ResourceSet base;
		base[EGameResID::GOLD] = static_cast<int>(newHorizonsQuartermaster::machinePrice(&hero, offer.artifact, offer.price));
		const auto cost = newHorizonsEstates::artifactPurchaseQuote(base, &hero).cost[EGameResID::GOLD];
		if(cost > cb.getResourceAmount(GameResID::GOLD) - reserve)
			continue;
		const auto faction = item->manufacturingFaction();
		// These Carts have an army-wide benefit even for an army without shooters.
		const bool armyWide = faction == FactionID::CASTLE || faction == FactionID::STRONGHOLD || faction == FactionID::NECROPOLIS;
		double supported = 0;
		for(const auto & [place, count] : newHorizonsHeroes::fightingTroops(hero))
		{
			const auto * stack = hero.getStackPtr(place);
			if(!cart || armyWide || battle::shoots(*stack)
				|| (faction == FactionID::CONFLUX && newHorizonsElementalAttunement::creatureFamilyMask(stack->getCreatureID())))
				supported += static_cast<double>(CCreatureSet::strengthOf(*stack, count, 0));
		}
		const double value = supported / std::max(1, cost);
		if(supported > 0 && supported >= cost && value > bestValue)
		{
			bestValue = value;
			best = offer.artifact;
		}
	}
	if(!best.hasValue())
		return false;
	attempts.emplace(hero.id, -1000 - best.getNum());
	cb.buyArtifact(&hero, best);
	return true;
}

bool hire(CCallback & cb, const CGTownInstance & town, Attempts & attempts, int reserve)
{
	if(!town.hasBuilt(BuildingID::TAVERN)) return false;
	const auto * visitor = town.getVisitingHero();
	if(visitor && (newHorizonsEstates::stewardedTown(*visitor) != &town || town.getGarrisonHero())) return false;
	const auto heroes = cb.getHeroesInfo().size();
	const auto towns = cb.getTownsInfo();
	const auto & settings = adventureSettings().heroes;
	const auto cost = cb.getHeroRecruitmentGoldCost(town.getOwner(), &town);
	// The second hero doubles what one turn can collect and scout, so it does not wait for a hall.
	if(heroes >= static_cast<size_t>(playLevel(cb).heroTarget(cb.getCalendar().getCurrentDay(), static_cast<int>(towns.size())))
		|| cb.getResourceAmount(GameResID::GOLD) - (heroes < 2 ? 0 : reserve) < cost
		|| cb.howManyHeroes(false) >= cb.getSettings().getInteger(EGameSettings::HEROES_PER_PLAYER_ON_MAP_CAP)
		|| cb.howManyHeroes(true) >= cb.getSettings().getInteger(EGameSettings::HEROES_PER_PLAYER_TOTAL_CAP))
		return false;
	const auto offers = cb.getAvailableHeroes(&town);
	if(offers.empty()) return false;
	// Troops now, and what the hero may command later: the first counts once, the second for the whole game.
	int64_t command = 0;
	for(const auto * own : cb.getHeroesInfo())
		command = std::max(command, commandCapacity(*own));
	const auto worth = [&](const CGHeroInstance * hero)
	{
		return static_cast<double>(hero->getArmyStrength()) + settings.commandWorth * static_cast<double>(std::max<int64_t>(0, commandCapacity(*hero) - command));
	};
	const auto best = std::ranges::max_element(offers, {}, worth);
	const bool freeSeat = std::ranges::any_of(towns, [](const auto * each) { return !newHorizonsEstates::townSteward(*each); });
	if(hireWorth(worth(*best), heroes, freeSeat) < settings.goldWorth * cost) return false;
	if(visitor)
	{
		if(!canSwapGarrisonHero(cb,town) || !attempts.emplace(town.id,-5).second) return false;
		cb.swapGarrisonHero(&town);
		return true;
	}
	if(!attempts.emplace(town.id,-1).second) return false;
	cb.recruitHero(&town,*best);
	return true;
}

struct RecruitChoice
{
	CreatureID creature = CreatureID::NONE;
	int amount = 0;
	double power = 0;
	size_t row = 0;
};

RecruitChoice bestRecruit(CCallback & cb, const CGDwelling & dwelling, const CArmedInstance & army,
	size_t row, const std::optional<newHorizonsRecruitment::ContactsAward> & onArrival, int reserve)
{
	auto budget = cb.getResourceAmount();
	budget[GameResID::GOLD] = std::max(0, budget[GameResID::GOLD] - reserve);
	const auto * hero = dynamic_cast<const CGHeroInstance *>(&army);
	auto offer = townRecruitmentOffers::query(dwelling, row, army.getOwner());
	RecruitChoice best;
	if(offer && onArrival && onArrival->row == row)
		offer->available = onArrival->amount;
	if(!offer || !offer->available)
		return best;
	const int stock = static_cast<int>(std::min<uint32_t>(offer->available, std::numeric_limits<int>::max()));
	for(const CreatureID creature : offer->choices)
	{
		int count = dwelling.getRecruitmentAmount(creature, budget, stock, hero);
		if(hero && newHorizonsHeroes::hardLeadership::active(*hero))
			count = static_cast<int>(newHorizonsHeroes::hardLeadership::admissibleRecruitment(*hero,
				newHorizonsHeroes::hardLeadership::slotsOf(*hero), creature, count));
		if(count <= 0)
			continue;
		if(hero && hero->getArmyCommand())
		{
			const auto slots = newHorizonsHeroes::commandArmySlots(*hero);
			if(!newHorizonsHeroes::planCommandRecruitment(*hero, slots, creature, count))
				continue;
		}
		else if(!newHorizonsHeroes::recruitmentSlot(&army, creature, count).validSlot())
			continue;

		const double power = static_cast<double>(count) * creature.toCreature()->getAIValue();
		if(power > best.power)
			best = {creature, count, power, row};
	}
	return best;
}
// Keep the purchase policy and the estimate in sync. The first legal high-tier
// purchase may consume the only empty slot or the last of the player's gold.
RecruitChoice nextRecruit(CCallback & cb, const CGDwelling & dwelling, const CArmedInstance & army,
	const Attempts & attempts, int selectedRow, const std::optional<newHorizonsRecruitment::ContactsAward> & onArrival,
	int reserve = 0)
{
	for(size_t i = dwelling.creatures.size(); i > 0; --i)
	{
		const int row = static_cast<int>(i - 1);
		if((selectedRow >= 0 && row != selectedRow) || attempts.contains({dwelling.id, 1000 + row}))
			continue;
		const auto choice = bestRecruit(cb, dwelling, army, i - 1, onArrival, reserve);
		if(choice.amount > 0)
			return choice;
	}
	return {};
}
}

double reinforcementValue(CCallback & cb, const CGDwelling & dwelling, const CGHeroInstance & hero, const Strategy & strategy)
{
	const auto * town = dynamic_cast<const CGTownInstance *>(&dwelling);
	const double room = town ? strategy.troopRoom(cb, hero) : 0;
	if(room < 0)
		return 0;
	if(town && !town->getGarrisonHero())
	{
		double gain = strategy.refitGain(cb, *town, hero);
		if(const auto delivery = planDelivery(*town, hero, cb.getCalendar().getCurrentDay()))
			gain = std::max(gain, delivery->value);
		if(gain > 0)
			return std::min({strategy.troopLimit(), room, gain});
	}
	// A visit may refill an empty external dwelling. Never create stock here.
	// The server grant must arrive before recruitAt can spend real resources.
	const auto & calendar = cb.getCalendar();
	const auto week = newHorizonsMuster::absoluteWeek(calendar.getCurrentDay(), calendar.getDaysInWeek());
	const auto award = newHorizonsRecruitment::recruitersContactsAward(hero, dwelling, week);
	return std::min(strategy.troopLimit(), nextRecruit(cb, dwelling, hero, {}, -1, award).power);
}

bool recruitAt(CCallback & cb, const CGDwelling & dwelling, const CArmedInstance & army,
	std::set<std::pair<ObjectInstanceID,int>> & attempts, int selectedRow, int reserve)
{
	const auto best = nextRecruit(cb, dwelling, army, attempts, selectedRow, std::nullopt, reserve);
	if(!best.amount)
		return false;
	const int row = static_cast<int>(best.row);
	attempts.emplace(dwelling.id, 1000 + row);
	cb.recruitCreatures(&dwelling, &army, best.creature, best.amount, row);
	return true;
}

namespace
{
/// The next Town Hall, City Hall or Capitol this town can still gain.
BuildingID nextHall(CCallback & cb, const CGTownInstance & town)
{
	for(const BuildingID hall : {BuildingID::TOWN_HALL, BuildingID::CITY_HALL, BuildingID::CAPITOL})
	{
		if(town.hasBuilt(hall)) continue;
		const auto state = cb.canBuildStructure(&town,hall);
		const bool reachable = state == EBuildingState::ALLOWED || state == EBuildingState::NO_RESOURCES
			|| state == EBuildingState::PREREQUIRES || state == EBuildingState::CANT_BUILD_TODAY;
		return reachable ? hall : BuildingID(BuildingID::NONE);
	}
	return BuildingID::NONE;
}

std::vector<BuildingID> missingFor(const CGTownInstance & town, BuildingID goal)
{
	if(goal == BuildingID::NONE) return {};
	return town.genBuildingRequirements(goal,true).getFulfillmentCandidates(
		[&](const BuildingID & id){ return town.hasBuilt(id); });
}

/// The dwellings the town may still get, unless something they require is forbidden to it.
std::vector<BuildOrder::Dwelling> readDwellings(const CGTownInstance & town, const BuildOrder & order)
{
	std::vector<BuildOrder::Dwelling> dwellings;
	for(BuildingID id = BuildingID::DWELL_LVL_1; id <= BuildingID::DWELL_LVL_7; id.advance(1))
	{
		if(town.hasBuilt(id) || !town.getTown()->buildings.contains(id))
			continue;
		BuildOrder::Dwelling way{id, missingFor(town, id), {}, false};
		if(!vstd::contains(way.steps, id))
			way.steps.push_back(id);
		const bool possible = std::ranges::all_of(way.steps, [&](const BuildingID & step)
		{
			const auto entry = std::ranges::find_if(order.entries, [&](const auto & each) { return each.wish.id == step; });
			if(entry == order.entries.end() || (entry->state != EBuildingState::ALLOWED && entry->state != EBuildingState::PREREQUIRES
				&& entry->state != EBuildingState::CANT_BUILD_TODAY))
				return false;
			way.price += entry->cost;
			way.builtToday = way.builtToday || entry->state == EBuildingState::CANT_BUILD_TODAY;
			return true;
		});
		if(possible)
			dwellings.push_back(std::move(way));
	}
	return dwellings;
}

BuildOrder readBuildOrder(CCallback & cb, const CGTownInstance & town)
{
	BuildOrder order;
	order.income = town.dailyIncome()[GameResID::GOLD];
	const auto match = MatchPlan::read(cb);
	order.hall = !match || match->hallPays() ? nextHall(cb,town) : BuildingID(BuildingID::NONE);
	auto steps = missingFor(town,order.hall);
	for(const auto & [id, building] : town.getTown()->buildings)
	{
		if(building->mode != CBuilding::BUILD_NORMAL && building->mode != CBuilding::BUILD_GRAIL) continue;
		auto state = cb.canBuildStructure(&town,id);
		if(state == EBuildingState::NO_RESOURCES)
			state = EBuildingState::ALLOWED;
		const bool towardsHall = id == order.hall || vstd::contains(steps,id);
		const int usual = buildingPriority(id, towardsHall);
		order.entries.push_back({{id, match ? match->buildingPriority(id, towardsHall, usual) : usual, towardsHall}, town.getBuildingCost(id), state,
			building->mode == CBuilding::BUILD_GRAIL});
	}
	if(match)
		order.dwellings = readDwellings(town, order);
	if(order.hall == BuildingID::NONE)
		return order;
	if(steps.empty()) steps.push_back(order.hall);
	for(const auto & entry : order.entries)
	{
		if(entry.wish.towardsHall) order.hallTotal += entry.cost[GameResID::GOLD];
		if(!vstd::contains(steps,entry.wish.id) || (entry.state != EBuildingState::ALLOWED && entry.state != EBuildingState::CANT_BUILD_TODAY))
			continue;
		const int gold = entry.cost[GameResID::GOLD];
		if(!order.hallGold || gold < order.hallGold) order.hallGold = gold;
	}
	return order;
}

/// Ranks of what a dwelling that is saved for requires: behind the steps towards a hall, and before them once it cannot wait.
constexpr int dwellingStep = 115;
constexpr int urgentStep = 140;

/// Whether paying `cost` leaves the stock that is held for a dwelling, and the gold for a hall.
bool leaves(const ResourceSet & cost, const ResourceSet & treasury, const ResourceSet & held, int reserve)
{
	auto kept = held;
	kept[GameResID::GOLD] += reserve;
	return std::ranges::all_of(LIBRARY->resourceTypeHandler->getAllObjects(), [&](const GameResID & resource)
	{
		return cost[resource] <= 0 || cost[resource] <= treasury[resource] - kept[resource];
	});
}

/// Every structure of the build order the town may consider today, with its rank and state.
template<typename Visitor>
void forEachWish(CCallback & cb, const CGTownInstance & town, int reserve, TownLedger & ledger, Visitor && visit)
{
	const auto treasury = cb.getResourceAmount();
	const int spare = treasury[GameResID::GOLD] - reserve;
	for(const auto & entry : ledger.of(cb,town).entries)
	{
		if(entry.grail && (!town.getVisitingHero() || !town.getVisitingHero()->hasArt(ArtifactID::GRAIL))) continue;
		// While the next step towards a hall is being saved for, nothing else may spend its gold.
		if(!entry.wish.towardsHall && reserve > 0 && entry.cost[GameResID::GOLD] > spare) continue;
		auto wish = entry.wish;
		if(const auto & goal = ledger.goal; goal && goal->includes(town, wish.id))
			wish.priority = std::max(wish.priority, goal->urgent ? urgentStep : dwellingStep);
		else if(goal && (!wish.towardsHall || goal->urgent) && !leaves(entry.cost, treasury, goal->held, wish.towardsHall ? 0 : reserve))
			continue;
		visit(wish, entry.state == EBuildingState::ALLOWED && !entry.cost.canBeAfforded(treasury)
			? EBuildingState::NO_RESOURCES : entry.state);
	}
}

/// The highest-ranked structure of the build order that can be paid today.
BuildingWish bestBuilding(CCallback & cb, const CGTownInstance & town, int reserve, TownLedger & ledger)
{
	BuildingWish best;
	forEachWish(cb, town, reserve, ledger, [&](const BuildingWish & wish, EBuildingState state)
	{
		if(wish.priority > best.priority && state == EBuildingState::ALLOWED)
			best = wish;
	});
	return best;
}

bool build(CCallback & cb, const CGTownInstance & town, Attempts & attempts, int reserve, TownLedger & ledger, bool harbour)
{
	if(attempts.contains({town.id,-3})) return false;
	auto best = bestBuilding(cb, town, reserve, ledger);
	if(harbour && !best.towardsHall)
		forEachWish(cb, town, reserve, ledger, [&](const BuildingWish & wish, EBuildingState state)
		{
			if(wish.id == BuildingID::SHIPYARD && state == EBuildingState::ALLOWED)
				best = wish;
		});
	if(best.priority == 0) return false;
	logAi->debug("HorizonsAI town %d builds %d towards hall %d with %d gold, %d reserved", town.id.getNum(), best.id.getNum(),
		ledger.of(cb,town).hall.getNum(), cb.getResourceAmount(GameResID::GOLD), reserve);
	attempts.emplace(town.id,-3);
	return cb.buildBuilding(&town,best.id);
}

}

int hallReserve(CCallback & cb, TownLedger & ledger)
{
	int reserve = 0;
	const int gold = cb.getResourceAmount(GameResID::GOLD);
	int income = 0;
	for(const auto * town : cb.getTownsInfo())
		income += ledger.of(cb,*town).income;
	for(const auto * town : cb.getTownsInfo())
		reserve = std::max(reserve, treasuryReserve(ledger.of(cb,*town).hallGold, ledger.of(cb,*town).hallTotal, gold, income, playLevel(cb).hallDays));
	return reserve;
}

const BuildOrder & TownLedger::of(CCallback & cb, const CGTownInstance & town)
{
	// The number of Capitols is limited for the player, so every town's structures count.
	std::vector<int64_t> key{town.built, static_cast<int64_t>(town.getBuildings().size())};
	for(const auto * other : cb.getTownsInfo())
		key.push_back(other->hasBuilt(BuildingID::CAPITOL));
	auto & page = pages[town.id];
	if(page.key != key)
		page = {std::move(key), readBuildOrder(cb,town)};
	return page.order;
}

std::vector<BuildingWish> blockedBuildings(CCallback & cb, const CGTownInstance & town, int reserve, TownLedger & ledger)
{
	int payable = 0;
	std::vector<BuildingWish> blocked;
	forEachWish(cb, town, reserve, ledger, [&](const BuildingWish & wish, EBuildingState state)
	{
		if(state == EBuildingState::ALLOWED)
			payable = std::max(payable, wish.priority);
		else if(state == EBuildingState::NO_RESOURCES)
			blocked.push_back(wish);
	});
	std::erase_if(blocked, [payable](const BuildingWish & wish) { return wish.priority <= payable; });
	std::ranges::stable_sort(blocked, std::ranges::greater{}, &BuildingWish::priority);
	return blocked;
}

int buildingPriority(BuildingID id, bool towardsHall)
{
	// Income first: a hall upgrade, and whatever it still requires, outranks everything else.
	if(towardsHall) return id == BuildingID::TOWN_HALL || id == BuildingID::CITY_HALL || id == BuildingID::CAPITOL ? 130 : 120;
	if(id == BuildingID::TAVERN) return 110;
	if(id == BuildingID::TOWN_HALL || id == BuildingID::CITY_HALL || id == BuildingID::CAPITOL) return 100;
	if(id >= BuildingID::DWELL_LVL_1 && id <= BuildingID::DWELL_LVL_7) return 85 + id.getNum() - BuildingID::DWELL_LVL_1;
	if(id == BuildingID::CITADEL || id == BuildingID::CASTLE || id == BuildingID::FORT) return 82;
	if(id == BuildingID::MAGES_GUILD_1 || id == BuildingID::MARKETPLACE) return 78;
	if(id >= BuildingID::DWELL_LVL_1_UP && id <= BuildingID::DWELL_LVL_7_UP) return 70;
	return 50;
}

double hireWorth(double troops, size_t heroes, bool freeSeat)
{
	const auto & settings = adventureSettings();
	return troops + settings.goals.horizonDays * settings.heroes.dayWorth / static_cast<double>(std::max<size_t>(1, heroes))
		+ (freeSeat ? settings.heroes.seatWorth : 0);
}

int treasuryReserve(int stepCost, int hallTotal, int gold, int dailyIncome, double hallDays)
{
	// Hold the price of the next step back only while the hall, with all it still requires, is near:
	// a Capitol weeks away would leave the dwellings unbuilt until then.
	return stepCost > 0 && hallTotal - gold <= hallDays * std::max(0,dailyIncome) ? stepCost : 0;
}

bool canSwapGarrisonHero(CCallback & cb, const CGTownInstance & town)
{
	const auto * visitor = town.getVisitingHero();
	const auto * resident = town.getGarrisonHero();
	if(visitor && !resident)
		return newHorizonsHeroes::canMergeArmies(&town, visitor); // All of the town's troops join the hero's army, or none.
	if(resident && !visitor)
		return cb.howManyHeroes(false) < cb.getSettings().getInteger(EGameSettings::HEROES_PER_PLAYER_ON_MAP_CAP);
	return visitor && resident;
}

bool developTowns(CCallback & cb, std::set<std::pair<ObjectInstanceID,int>> & attempts, Spending spending)
{
	TownLedger ledger;
	return developTowns(cb, attempts, spending, {}, ledger);
}

bool developTowns(CCallback & cb, std::set<std::pair<ObjectInstanceID,int>> & attempts, Spending spending,
	const TownNeeds & needs, TownLedger & ledger)
{
	const int savings = spending == Spending::POWER_FIRST ? 0 : hallReserve(cb,ledger);
	// Troops that open the way to more land pay sooner than the hall does.
	const int kept = (spending == Spending::POWER ? static_cast<int>(savings * adventureSettings().goals.shortHallShare) : savings)
		+ (ledger.goal ? ledger.goal->held[GameResID::GOLD] : 0);
	for(const auto * town : cb.getTownsInfo())
	{
		// Troops hired today still stand on the walls when the enemy comes; a new building does not.
		const bool threatened = needs.besieged.contains(town->id);
		const int reserve = threatened ? 0 : savings;
		const int troopReserve = threatened ? 0 : kept;
		if(threatened && recruitAt(cb,*town,*town->getUpperArmy(),attempts,-1,0)) return true;
		if(!needs.exposed.contains(town->id) && hire(cb,*town,attempts,troopReserve)) return true;
		const auto * guest = town->getVisitingHero();
		const auto escort = guest ? needs.escorts.find(guest->id) : needs.escorts.end();
		const bool supplied = escort == needs.escorts.end();
		if(!supplied && escort->second < 0 && !needs.exposed.contains(town->id) && !threatened && stationTroops(cb,*town,attempts,-escort->second)) return true;
		if(const auto * visitor = guest; visitor && supplied && !town->getGarrisonHero() && town->stacksCount()
			&& attempts.emplace(town->id,-2).second)
		{
			if(const auto delivery = planDelivery(*town,*visitor,cb.getCalendar().getCurrentDay()))
			{
				cb.bulkMoveArmy(town->id,visitor->id,delivery->keep);
				return true;
			}
		}
		const auto construct = [&]
		{
			// A structure held up only by resources is traded for first, then built in the same turn.
			return (!attempts.contains({town->id,-3}) && (tradeForBuilding(cb,*town,reserve,attempts,ledger) || tradeForDwelling(cb,*town,savings,attempts,ledger)))
				|| build(cb,*town,attempts,reserve,ledger,needs.harbours.contains(town->id));
		};
		// Build before recruiting: recruitment would otherwise spend the gold of every hall upgrade.
		if(!needs.troopsFirst && construct()) return true;
		const CArmedInstance * destination = supplied ? guest : nullptr;
		if(!destination) destination = town->getUpperArmy();
		if(destination && recruitAt(cb,*town,*destination,attempts,-1,troopReserve)) return true;
		if(supplied || escort->second > 0)
			if(refitVisitor(cb,*town,attempts,troopReserve,supplied ? std::numeric_limits<double>::max() : escort->second)) return true;
		if(supplied && upgradeVisitor(cb,*town,attempts,troopReserve)) return true;
		if(needs.troopsFirst && construct()) return true;
		if(useBuilding(cb,*town,attempts)) return true;
		if(const auto * visitor = town->getVisitingHero(); visitor && visitor->getOwner() == town->getOwner()
			&& buySupportMachine(cb, *town, *visitor, attempts, reserve)) return true;
	}
	return false;
}
}
