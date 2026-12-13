/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "AdventurePlanner.h"
#include "Reinforcements.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/IGameSettings.h"
#include "../../lib/entities/faction/CTown.h"
#include "../../lib/entities/building/CBuilding.h"
#include "../../lib/entities/artifact/CArtifact.h"
#include "../../lib/battle/NewHorizonsElementalAttunement.h"
#include "../../lib/entities/hero/NewHorizonsQuartermaster.h"
#include "../../lib/entities/hero/HardLeadershipAdmission.h"
#include "../../lib/entities/hero/NewHorizonsCommandArmy.h"
#include "../../lib/entities/hero/NewHorizonsLeadership.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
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

bool buySupportMachine(CCallback & cb, const CGTownInstance & town, const CGHeroInstance & hero, Attempts & attempts)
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
		if(cost > cb.getResourceAmount(GameResID::GOLD))
			continue;
		const auto faction = item->manufacturingFaction();
		// These Carts have an army-wide benefit even for an army without shooters.
		const bool armyWide = faction == FactionID::CASTLE || faction == FactionID::STRONGHOLD || faction == FactionID::NECROPOLIS;
		double supported = 0;
		for(const auto & [id, stack] : hero.Slots())
			if(!cart || armyWide || stack->hasBonusOfType(BonusType::SHOOTER)
				|| (faction == FactionID::CONFLUX && newHorizonsElementalAttunement::creatureFamilyMask(stack->getCreatureID())))
				supported += stack->getPower();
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

bool hire(CCallback & cb, const CGTownInstance & town, Attempts & attempts)
{
	if(!town.hasBuilt(BuildingID::TAVERN)) return false;
	const auto * visitor = town.getVisitingHero();
	if(visitor && (newHorizonsEstates::stewardedTown(*visitor) != &town || town.getGarrisonHero())) return false;
	const auto heroes = cb.getHeroesInfo();
	const auto cost = cb.getHeroRecruitmentGoldCost(town.getOwner(), &town);
	if(heroes.size() >= cb.getTownsInfo().size() + 1
		|| cb.howManyHeroes(false) >= cb.getSettings().getInteger(EGameSettings::HEROES_PER_PLAYER_ON_MAP_CAP)
		|| cb.howManyHeroes(true) >= cb.getSettings().getInteger(EGameSettings::HEROES_PER_PLAYER_TOTAL_CAP)
		|| cb.getResourceAmount(GameResID::GOLD) < cost + (heroes.empty() ? 0 : 4000))
		return false;
	const auto offers = cb.getAvailableHeroes(&town);
	if(offers.empty()) return false;
	if(visitor)
	{
		if(!canSwapGarrisonHero(cb,town) || !attempts.emplace(town.id,-5).second) return false;
		cb.swapGarrisonHero(&town);
		return true;
	}
	if(!attempts.emplace(town.id,-1).second) return false;
	const auto best = std::max_element(offers.begin(), offers.end(), [](auto * left, auto * right)
	{ return left->getArmyStrength() < right->getArmyStrength(); });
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
	size_t row, const std::optional<newHorizonsRecruitment::ContactsAward> & onArrival)
{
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
		int count = dwelling.getRecruitmentAmount(creature, cb.getResourceAmount(), stock, hero);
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
	const Attempts & attempts, int selectedRow, const std::optional<newHorizonsRecruitment::ContactsAward> & onArrival)
{
	for(size_t i = dwelling.creatures.size(); i > 0; --i)
	{
		const int row = static_cast<int>(i - 1);
		if((selectedRow >= 0 && row != selectedRow) || attempts.contains({dwelling.id, 1000 + row}))
			continue;
		const auto choice = bestRecruit(cb, dwelling, army, i - 1, onArrival);
		if(choice.amount > 0)
			return choice;
	}
	return {};
}
}

double reinforcementValue(CCallback & cb, const CGDwelling & dwelling, const CGHeroInstance & hero)
{
	if(const auto * town = dynamic_cast<const CGTownInstance *>(&dwelling); town && !town->getGarrisonHero())
	{
		if(const auto delivery = planDelivery(*town, hero, cb.getCalendar().getCurrentDay()))
			return std::min(6000.0, delivery->value);
	}
	// A visit may refill an empty external dwelling. Never create stock here.
	// The server grant must arrive before recruitAt can spend real resources.
	const auto & calendar = cb.getCalendar();
	const auto week = newHorizonsMuster::absoluteWeek(calendar.getCurrentDay(), calendar.getDaysInWeek());
	const auto award = newHorizonsRecruitment::recruitersContactsAward(hero, dwelling, week);
	return std::min(6000.0, nextRecruit(cb, dwelling, hero, {}, -1, award).power);
}

bool recruitAt(CCallback & cb, const CGDwelling & dwelling, const CArmedInstance & army,
	std::set<std::pair<ObjectInstanceID,int>> & attempts, int selectedRow)
{
	const auto best = nextRecruit(cb, dwelling, army, attempts, selectedRow, std::nullopt);
	if(!best.amount)
		return false;
	const int row = static_cast<int>(best.row);
	attempts.emplace(dwelling.id, 1000 + row);
	cb.recruitCreatures(&dwelling, &army, best.creature, best.amount, row);
	return true;
}

namespace
{
int buildingScore(BuildingID id)
{
	if(id == BuildingID::TAVERN) return 110;
	if(id == BuildingID::TOWN_HALL || id == BuildingID::CITY_HALL || id == BuildingID::CAPITOL) return 100;
	if(id >= BuildingID::DWELL_LVL_1 && id <= BuildingID::DWELL_LVL_7) return 85 + id.getNum() - BuildingID::DWELL_LVL_1;
	if(id == BuildingID::CITADEL || id == BuildingID::CASTLE || id == BuildingID::FORT) return 82;
	if(id == BuildingID::MAGES_GUILD_1 || id == BuildingID::MARKETPLACE) return 78;
	if(id >= BuildingID::DWELL_LVL_1_UP && id <= BuildingID::DWELL_LVL_7_UP) return 70;
	return 50;
}

bool build(CCallback & cb, const CGTownInstance & town, Attempts & attempts)
{
	if(attempts.contains({town.id,-3})) return false;
	BuildingID best = BuildingID::NONE;
	int score = 0;
	for(const auto & [id, building] : town.getTown()->buildings)
	{
		if(building->mode != CBuilding::BUILD_NORMAL && (building->mode != CBuilding::BUILD_GRAIL
			|| !town.getVisitingHero() || !town.getVisitingHero()->hasArt(ArtifactID::GRAIL))) continue;
		if(buildingScore(id) > score && cb.canBuildStructure(&town,id) == EBuildingState::ALLOWED)
		{
			best = id;
			score = buildingScore(id);
		}
	}
	if(score == 0) return false;
	attempts.emplace(town.id,-3);
	return cb.buildBuilding(&town,best);
}
}

bool canSwapGarrisonHero(CCallback & cb, const CGTownInstance & town)
{
	const auto * visitor = town.getVisitingHero();
	const auto * resident = town.getGarrisonHero();
	if(visitor && !resident)
		return visitor->canBeMergedWith(town); // The town's troops join the hero's army.
	if(resident && !visitor)
		return cb.howManyHeroes(false) < cb.getSettings().getInteger(EGameSettings::HEROES_PER_PLAYER_ON_MAP_CAP);
	return visitor && resident;
}

bool developTowns(CCallback & cb, std::set<std::pair<ObjectInstanceID,int>> & attempts)
{
	for(const auto * town : cb.getTownsInfo())
	{
		if(hire(cb,*town,attempts)) return true;
		if(const auto * visitor = town->getVisitingHero(); visitor && !town->getGarrisonHero() && town->stacksCount()
			&& attempts.emplace(town->id,-2).second)
		{
			if(const auto delivery = planDelivery(*town,*visitor,cb.getCalendar().getCurrentDay()))
			{
				cb.bulkMoveArmy(town->id,visitor->id,delivery->keep);
				return true;
			}
		}
		const CArmedInstance * destination = town->getVisitingHero();
		if(!destination) destination = town->getUpperArmy();
		if(destination && recruitAt(cb,*town,*destination,attempts)) return true;
		if(const auto * visitor = town->getVisitingHero(); visitor && visitor->getOwner() == town->getOwner()
			&& buySupportMachine(cb, *town, *visitor, attempts)) return true;
		if(build(cb,*town,attempts)) return true;
	}
	return false;
}
}
