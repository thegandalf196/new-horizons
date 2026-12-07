/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GovernorProjectAI.h"
#include "Engine/Nullkiller.h"
#include "../../lib/CCreatureHandler.h"
#include "../../lib/caravan/Caravan.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/entities/artifact/CArtifact.h"
#include "../../lib/entities/artifact/CArtifactInstance.h"
#include "../../lib/entities/artifact/CartStores.h"
#include "../../lib/entities/hero/NewHorizonsHoardedPower.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/GovernorResearch.h"
#include "../../lib/mapObjects/GovernorLandUse.h"
#include "../../lib/mapObjects/GovernorTerrainEconomy.h"
#include "../../lib/mapping/TerrainTile.h"
#include "../../lib/mapObjects/MiscObjects.h"
#include "../../lib/spells/CSpell.h"

namespace NK2AI
{
namespace
{
using newHorizonsGovernors::ProjectType;
constexpr int ECONOMIC_HORIZON_DAYS = 28;
constexpr int INFRASTRUCTURE_HORIZON_DAYS = 56;

int planningHorizon(ProjectType type)
{
	return type >= ProjectType::RESEARCH_PROGRAM ? INFRASTRUCTURE_HORIZON_DAYS : ECONOMIC_HORIZON_DAYS;
}

int64_t guardValue(const Nullkiller & ai, const GovernorProjectDecision & candidate, int64_t days, int64_t remaining)
{
	const auto * mine = dynamic_cast<const CGMine *>(ai.cc->getObj(candidate.target, false));
	if(!mine || !ai.dangerHitMap->isHitMapUpToDate())
		return 0;
	const auto & threat = ai.dangerHitMap->getObjectThreat(mine).fastestDanger;
	if(!threat.danger || threat.turn <= days || threat.turn > ECONOMIC_HORIZON_DAYS)
		return 0;
	const auto rogue = CreatureID(CreatureID::decode("core:rogue"));
	return candidate.quote.mineGuardsIncrease * rogue.toCreature()->getFullRecruitCost().marketValue()
		+ mine->dailyIncome().marketValue() * remaining / 2;
}

int64_t manaServiceValue(const Nullkiller & ai, const CGTownInstance & town, ProjectType type, int64_t remaining)
{
	int64_t result = 0;
	for(const auto * hero : ai.cc->getHeroesInfo())
	{
		const int missing = std::max(0, hero->manaLimit() - hero->getNormalSpellPoints());
		if(!missing)
			continue;
		if(type == ProjectType::ARCANE_RESERVOIR)
		{
			if(hero->getVisitedTown() == &town)
				result += 100 * std::min<int64_t>(10 * (remaining / ai.cc->getCalendar().getDaysInWeek()), missing);
			continue;
		}
		const auto position = hero->visitablePos();
		const auto * tile = ai.cc->getTile(position, false);
		if(tile && tile->getTerrainID() == ETerrainId::SAND && ai.cc->getGovernorJurisdictionTown(position) == town.id)
			result += 100 * std::min<int64_t>(2 * remaining, missing);
	}
	return result;
}

int64_t cisternBufferValue(const Nullkiller & ai, const CGTownInstance & town,
	const newHorizonsGovernors::ProjectQuote & quote, int64_t remaining)
{
	if(quote.manaRecoveryIncrease <= 0 || remaining <= 0)
		return 0;

	const int currentCapacity = quote.nextCapacity - quote.manaRecoveryIncrease;
	int extraBuffer = 0;
	for(const auto * hero : ai.cc->getHeroesInfo())
	{
		const auto position = hero->visitablePos();
		const auto * tile = ai.cc->getTile(position, false);
		if(!tile || tile->getTerrainID() != ETerrainId::SAND || ai.cc->getGovernorJurisdictionTown(position) != town.id)
			continue;

		const int personalCap = newHorizonsHeroes::hoardedPowerCap(*hero).value_or(quote.nextCapacity);
		const int before = std::max(hero->getBufferSpellPoints(), std::min(personalCap, currentCapacity));
		const int after = std::min(personalCap, quote.nextCapacity);
		extraBuffer += std::max(0, after - before);
	}
	const auto refillCycles = std::max<int64_t>(1, remaining / ai.cc->getCalendar().getDaysInWeek());
	return 100LL * extraBuffer * refillCycles;
}

int64_t foundryValue(const Nullkiller & ai, const CGTownInstance & town,
	const newHorizonsGovernors::ProjectQuote & quote, int64_t remaining)
{
	if(quote.cartStoresPerWeekIncrease <= 0 || remaining <= 0)
		return 0;

	int after = quote.nextCapacity;
	int before = after - quote.cartStoresPerWeekIncrease;
	int64_t savings = 0;
	for(const auto * hero : {town.getVisitingHero(), town.getGarrisonHero()})
	{
		if(!hero || hero->getOwner() != town.getOwner() || hero->Slots().empty())
			continue;

		const auto * cart = newHorizonsCartStores::equippedCart(hero);
		if(!cart || !cart->getType()->manufacturingFaction().hasValue())
			continue;

		const auto refill = newHorizonsCartStores::refillQuote(hero, std::numeric_limits<int64_t>::max());
		const auto previousRefill = std::min(before, refill.stores);
		const auto projectedRefill = std::min(after, refill.stores);
		before -= previousRefill;
		after -= projectedRefill;
		savings += (projectedRefill - previousRefill) * newHorizonsCartStores::refillGoldPerStore(hero);
	}
	return savings * std::max<int64_t>(1, remaining / ai.cc->getCalendar().getDaysInWeek());
}

int64_t researchServiceValue(const Nullkiller & ai, const CGTownInstance & town, ProjectType type,
	const std::vector<const CGHeroInstance *> & learners, int64_t remaining)
{
	if(learners.empty())
		return 0;
	const int bonusPercent = type == ProjectType::LIBRARY_OBSERVATORY ? 10 : 5;
	int64_t useful = 0;
	int count = 0;
	for(const auto spell : newHorizonsGovernors::candidates(town))
	{
		if(std::ranges::any_of(learners, [spell](const auto * hero)
			{ return !hero->spellbookContainsSpell(spell) && hero->canLearnSpell(spell.toSpell()); }))
		{
			useful += 2500LL * ai.cc->getSpellLevel(spell);
			if(++count == 8)
				break;
		}
	}
	return useful * bonusPercent * remaining / (100 * ECONOMIC_HORIZON_DAYS);
}

int64_t constructionSavings(const Nullkiller & ai, const CGTownInstance & town, int discount,
	GameResID resource = GameResID::ORE)
{
	int64_t result = 0;
	for(const auto & development : ai.buildAnalyzer->getDevelopmentInfo())
		if(development.town == &town)
			for(const auto & building : development.toBuild)
			{
				ResourceSet saving;
				saving[resource] = std::min<TResource>(discount, building.buildCost[resource]);
				result += saving.marketValue();
			}
	return result;
}

size_t remainingConstruction(const Nullkiller & ai, const CGTownInstance & town)
{
	size_t result = 0;
	for(const auto & development : ai.buildAnalyzer->getDevelopmentInfo())
		if(development.town == &town)
			result += development.toBuild.size();
	return result;
}


int64_t logisticsValue(const Nullkiller & ai, const CGTownInstance & town, int64_t remaining)
{
	int64_t result = 0;
	for(const auto * caravan : ai.cc->getActiveCaravans())
	{
		const auto district = ai.cc->getGovernorJurisdictionTown(caravan->position);
		if(caravan->origin != town.id && caravan->destination != town.id && district != town.id)
			continue;
		int64_t cargo = 0;
		for(const auto & stack : caravan->cargo)
			cargo += static_cast<int64_t>(stack->getCount()) * stack->getCreature()->getFullRecruitCost().marketValue();
		result += std::min<int64_t>(cargo / 5, 500);
	}
	// A route investment earns value through active traffic, within the same horizon.
	return result * std::min<int64_t>(4, remaining / ai.cc->getCalendar().getDaysInWeek());
}

int64_t landProgramValue(const Nullkiller & ai, const CGTownInstance & town,
	const GovernorProjectDecision & candidate, int64_t remaining)
{
	const bool salting = candidate.type == ProjectType::SALTING_PROGRAM;
	const auto type = salting ? ProjectType::SALT_THE_EARTH : ProjectType::LAND_RECLAMATION;
	auto eligible = newHorizonsGovernors::eligibleGovernorLandTiles(town, type);
	const auto batchSize = std::min(eligible.size(), static_cast<size_t>(candidate.quote.targetLevel));
	if(batchSize == 0)
		return 0;
	eligible.resize(batchSize);
	std::ranges::sort(eligible);
	const auto future = newHorizonsGovernors::futureLandOrderQuote(town, type, eligible, candidate.quote.targetLevel);
	const auto rate = newHorizonsGovernors::workPerDawn(town, type);
	if(!future || rate <= 0)
		return 0;
	const auto orderDays = (future->requiredWork + rate - 1) / rate;
	const auto productiveDays = std::max<int64_t>(0, remaining - orderDays);
	int64_t value = future->dailyIncomeIncrease.marketValue() * productiveDays;
	for(const auto & [creature, growth] : future->weeklyGrowthIncrease)
		value += static_cast<int64_t>(growth) * creature.toCreature()->getFullRecruitCost().marketValue()
			* (productiveDays / ai.cc->getCalendar().getDaysInWeek());
	return value - future->cost.marketValue();
}

/// Expansion services: provisional gold equivalents per remaining week of the horizon.
int64_t expansionServiceValue(const Nullkiller & ai, const CGTownInstance & town,
	const GovernorProjectDecision & candidate, const std::vector<const CGHeroInstance *> & learners, int64_t remaining)
{
	const int64_t weeks = remaining / ai.cc->getCalendar().getDaysInWeek();
	const auto & quote = candidate.quote;
	switch(candidate.type)
	{
		case ProjectType::FORESTRY:
			return constructionSavings(ai, town, quote.constructionWoodDiscountIncrease, GameResID::WOOD);
		case ProjectType::PUBLIC_WORKS:
			// Reaching one queued building a day sooner each week, while the queue lasts.
			return 1000 * std::min<int64_t>(weeks, remainingConstruction(ai, town));
		case ProjectType::COMMODITY_EXCHANGE:
			// No trade-volume model: a small saving on an occasional exchange.
			return 300 * weeks;
		case ProjectType::ARMORY_DRILLS:
			return learners.empty() ? 0 : 400LL * weeks * std::max(1, quote.nextCapacity / std::max(1, quote.targetLevel));
		case ProjectType::OSSUARY_RITES:
		{
			// Half the added hit points become Skeletons, and the Transformer is used about half the weeks.
			const auto skeleton = CreatureID(CreatureID::SKELETON).toCreature();
			const int64_t perRank = quote.nextCapacity / std::max(1, quote.targetLevel);
			return skeleton ? weeks * perRank / 2 / std::max<int64_t>(1, skeleton->getMaxHealth())
				* skeleton->getFullRecruitCost().marketValue() / 2 : 0;
		}
		default:
			return 0;
	}
}

int64_t serviceValue(const Nullkiller & ai, const CGTownInstance & town, const GovernorProjectDecision & candidate,
	const std::vector<const CGHeroInstance *> & learners, int64_t remaining)
{
	switch(candidate.type)
	{
		case ProjectType::SALTING_PROGRAM:
		case ProjectType::RECLAMATION_PROGRAM:
			return landProgramValue(ai, town, candidate, remaining);
		case ProjectType::CISTERNS:
			if(newHorizonsGovernors::terrainProvisioningEnabled(*ai.cc))
				return cisternBufferValue(ai, town, candidate.quote, remaining);
			[[fallthrough]];
		case ProjectType::ARCANE_RESERVOIR:
			return manaServiceValue(ai, town, candidate.type, remaining);
		case ProjectType::FOUNDRY:
			return foundryValue(ai, town, candidate.quote, remaining);
		case ProjectType::STONE_QUARRY:
			return constructionSavings(ai, town, candidate.quote.constructionOreDiscountIncrease);
		case ProjectType::RESEARCH_PROGRAM:
		case ProjectType::LIBRARY_OBSERVATORY:
			return researchServiceValue(ai, town, candidate.type, learners, remaining);
		case ProjectType::MYSTIC_POND:
		{
			ResourceSet rare;
			rare[GameResID::GEMS] = static_cast<int>(remaining / ai.cc->getCalendar().getDaysInWeek());
			return rare.marketValue();
		}
		case ProjectType::VISITING_FELLOWS:
			return learners.empty() ? 0 : 2000;
		case ProjectType::FORESTRY:
		case ProjectType::PUBLIC_WORKS:
		case ProjectType::COMMODITY_EXCHANGE:
		case ProjectType::ARMORY_DRILLS:
		case ProjectType::OSSUARY_RITES:
			return expansionServiceValue(ai, town, candidate, learners, remaining);
		case ProjectType::DEEP_PORTAL:
		case ProjectType::GATE_RELAY:
		case ProjectType::RELAY_STABLES:
		case ProjectType::DESERT_WAYSTATIONS:
		case ProjectType::SNOW_ROADS:
			return logisticsValue(ai, town, remaining);
		default:
			return 0;
	}
}
}

int64_t governorProjectValue(const Nullkiller & ai, const CGTownInstance & town,
	const GovernorProjectDecision & candidate, const std::vector<const CGHeroInstance *> & learners,
	size_t expansionHoldings)
{
	const auto rate = newHorizonsGovernors::workPerDawn(town, candidate.type, candidate.spell);
	if(rate <= 0)
		return 0;
	const auto days = (candidate.quote.requiredWork + rate - 1) / rate;
	const auto horizon = planningHorizon(candidate.type);
	if(horizon == INFRASTRUCTURE_HORIZON_DAYS && candidate.type != ProjectType::GUARD_PROGRAM)
	{
		if(!ai.dangerHitMap->isHitMapUpToDate())
			return 0;
		const auto & threat = ai.dangerHitMap->getObjectThreat(&town).fastestDanger;
		if(threat.danger != 0 && threat.turn <= ai.cc->getCalendar().getDaysInWeek())
			return 0;
	}
	const auto remainingDays = std::max<int64_t>(0, horizon - days);
	int64_t value = static_cast<int64_t>(candidate.quote.dailyIncomeIncrease.marketValue()) * remainingDays;
	for(const auto & [creatureId, growth] : candidate.quote.weeklyGrowthIncrease)
		value += static_cast<int64_t>(growth) * creatureId.toCreature()->getFullRecruitCost().marketValue()
			* (remainingDays / ai.cc->getCalendar().getDaysInWeek());
	if(newHorizonsGovernors::spellProjectType(candidate.type))
	{
		const auto count = std::ranges::count_if(learners, [&](const auto * hero)
			{ return !hero->spellbookContainsSpell(candidate.spell) && hero->canLearnSpell(candidate.spell.toSpell()); });
		value += 2500LL * ai.cc->getSpellLevel(candidate.spell) * std::min<int64_t>(3, count);
	}
	if(candidate.type == ProjectType::JURISDICTION)
		value += 4000 * std::min<size_t>(3, expansionHoldings);
	if(candidate.type == ProjectType::FORTIFICATIONS && ai.dangerHitMap->isHitMapUpToDate())
	{
		const auto & threat = ai.dangerHitMap->getObjectThreat(&town).fastestDanger;
		if(threat.danger != 0 && threat.turn > days && threat.turn <= ECONOMIC_HORIZON_DAYS)
			value += 100LL * candidate.quote.fortificationHpIncrease;
	}
	if(candidate.type == ProjectType::MINE_GUARDS || candidate.type == ProjectType::GUARD_PROGRAM)
		value += guardValue(ai, candidate, days, remainingDays);
	return value + serviceValue(ai, town, candidate, learners, remainingDays);
}
}
