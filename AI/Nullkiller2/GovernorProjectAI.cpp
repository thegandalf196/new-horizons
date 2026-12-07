/* Part of VCMI / New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "GovernorProjectAI.h"
#include "GovernorAdministrationAI.h"
#include "GovernorExpansionAI.h"
#include "EstatesAdministration.h"
#include "Engine/Nullkiller.h"
#include "../../lib/CPlayerState.h"
#include "../../lib/CCreatureHandler.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/CGDwelling.h"
#include "../../lib/mapObjects/MiscObjects.h"
#include "../../lib/mapObjects/GovernorResearch.h"
#include "../../lib/mapObjects/GovernorLandUse.h"
#include "../../lib/mapObjects/GovernorTerrainEconomy.h"
#include "../../lib/spells/CSpell.h"

#include <map>
#include <tuple>

namespace NK2AI
{
namespace
{
using newHorizonsGovernors::ProjectType;
constexpr size_t MAX_HOLDING_QUOTES = 32;
constexpr size_t MAX_SPELL_QUOTES = 32;
bool ranksHigher(const GovernorProjectDecision & left, const GovernorProjectDecision & right)
{
	if(left.score != right.score)
		return left.score > right.score;
	return std::tie(left.type, left.target, left.spell) < std::tie(right.type, right.target, right.spell);
}

struct GovernorHoldings
{
	std::map<ObjectInstanceID, std::vector<const CGObjectInstance *>> claimed;
	std::vector<const CGObjectInstance *> unclaimed;
};

GovernorHoldings collectGovernorHoldings(const Nullkiller & ai, const PlayerState & owner, GovernorAdministrationStats & stats)
{
	GovernorHoldings holdings;
	auto objects = owner.getOwnedObjects();
	std::ranges::sort(objects, {}, &CGObjectInstance::id);
	for(const auto * object : objects)
	{
		if(!dynamic_cast<const CGMine *>(object)
			&& (!dynamic_cast<const CGDwelling *>(object) || dynamic_cast<const CGTownInstance *>(object)))
			continue;
		++stats.holdings;
		const auto town = ai.cc->getGovernorJurisdictionObject(object->id);
		if(town.hasValue())
			holdings.claimed[town].push_back(object);
		else if(holdings.unclaimed.size() < MAX_HOLDING_QUOTES)
			holdings.unclaimed.push_back(object);
	}
	return holdings;
}
}

std::vector<GovernorProjectDecision> planGovernorProjects(const Nullkiller & ai,
	ResourceSet budget, GovernorAdministrationStats & stats)
{
	std::vector<GovernorProjectDecision> result;
	if(!governorAdministrationEnabled(*ai.cc) || !newHorizonsGovernors::projectsEnabled(*ai.cc))
		return result;
	const auto * owner = ai.cc->getPlayerState(ai.playerID);
	if(!owner)
		return result;
	auto towns = ai.cc->getTownsInfo();
	stats.towns = towns.size();
	std::erase_if(towns, [&](const auto * town)
	{
		return !ai.cc->getGovernorProject(town->id).empty() || !newHorizonsGovernors::canWorkOnProject(*town);
	});
	if(towns.empty())
		return result;
	std::ranges::sort(towns, {}, &CGTownInstance::id);
	auto [holdings, unclaimed] = collectGovernorHoldings(ai, *owner, stats);
	std::vector<const CGHeroInstance *> learners;
	for(const auto * hero : ai.cc->getHeroesInfo())
		if(ai.heroManager->getHeroRoleOrDefaultInefficient(hero) == HeroRole::MAIN)
			learners.push_back(hero);
	for(const auto * town : towns)
	{
		const size_t expansionHoldings = std::ranges::count_if(unclaimed, [&](const auto * object)
			{ return ai.cc->canGovernorJurisdictionClaimNext(town->id, object->id); });
		std::optional<GovernorProjectDecision> best;
		const auto consider = [&](ProjectType type, ObjectInstanceID target, SpellID spell = SpellID::NONE,
			const std::vector<int3> & tiles = std::vector<int3>{})
		{
			++stats.quoted;
			const auto quote = newHorizonsGovernors::projectQuote(*town, type, target, spell, tiles);
			if(!quote || !budget.canAfford(quote->cost))
				return;
			GovernorProjectDecision candidate{town->id, type, target, spell, *quote};
			candidate.targetTiles = tiles;
			const auto cost = std::max<int64_t>(1, quote->cost.marketValue());
			const auto value = governorProjectValue(ai, *town, candidate, learners, expansionHoldings);
			if(value <= cost)
				return;
			candidate.score = (value - cost) * 1000 / cost;
			if(!best || ranksHigher(candidate, *best))
				best = candidate;
		};
		if(expansionHoldings != 0)
			consider(ProjectType::JURISDICTION, town->id);
		consider(ProjectType::FORTIFICATIONS, town->id);
		const auto & townHoldings = holdings[town->id];
		for(size_t index = 0; index < std::min(MAX_HOLDING_QUOTES, townHoldings.size()); ++index)
		{
			const auto * holding = townHoldings[index];
			const bool mine = dynamic_cast<const CGMine *>(holding) != nullptr;
			consider(mine ? ProjectType::MINE : ProjectType::DWELLING, holding->id);
			if(mine)
			{
				consider(ProjectType::MINE_GUARDS, holding->id);
				if(newHorizonsGovernors::projectTracksEnabled(*ai.cc))
					consider(ProjectType::GUARD_PROGRAM, holding->id);
			}
		}
		if(newHorizonsGovernors::projectTracksEnabled(*ai.cc))
		{
			for(const auto type : {ProjectType::RESEARCH_PROGRAM, ProjectType::PASTURES, ProjectType::FISHERY,
				ProjectType::CISTERNS, ProjectType::STONE_QUARRY, ProjectType::DESERT_WAYSTATIONS,
				ProjectType::SNOW_ROADS, ProjectType::RELAY_STABLES, ProjectType::LIBRARY_OBSERVATORY,
				ProjectType::MYSTIC_POND, ProjectType::DEEP_PORTAL, ProjectType::GATE_RELAY,
				ProjectType::VISITING_FELLOWS, ProjectType::ARCANE_RESERVOIR, ProjectType::STORMCLOUDS,
				ProjectType::MESS_HALL, ProjectType::CAPTAINS_QUARTERS,
				ProjectType::SALTING_PROGRAM, ProjectType::RECLAMATION_PROGRAM})
				consider(type, town->id);
			if(newHorizonsGovernors::terrainProvisioningEnabled(*ai.cc))
				consider(ProjectType::FOUNDRY, town->id);
			for(const auto type : {ProjectType::SALT_THE_EARTH, ProjectType::LAND_RECLAMATION})
			{
				auto tiles = newHorizonsGovernors::eligibleGovernorLandTiles(*town, type);
				const auto capacity = static_cast<size_t>(newHorizonsGovernors::maximumLandOrderTiles(*town, type));
				tiles.resize(std::min(tiles.size(), capacity));
				for(size_t count = 1; count <= tiles.size(); ++count)
				{
					std::vector<int3> batch(tiles.begin(), tiles.begin() + count);
					std::ranges::sort(batch);
					consider(type, town->id, SpellID::NONE, batch);
				}
			}
		}
		auto spells = newHorizonsGovernors::candidates(*town);
		std::ranges::sort(spells, [&](SpellID left, SpellID right)
		{
			const auto leftLevel = ai.cc->getSpellLevel(left);
			const auto rightLevel = ai.cc->getSpellLevel(right);
			return leftLevel != rightLevel ? leftLevel > rightLevel : left < right;
		});
		for(size_t index = 0; index < std::min(MAX_SPELL_QUOTES, spells.size()); ++index)
			consider(ProjectType::SPELL_RESEARCH, town->id, spells[index]);
		considerExpansionProjects(*ai.cc, *town, MAX_SPELL_QUOTES, consider);
		if(best)
		{
			budget -= best->quote.cost;
			result.push_back(*best);
		}
	}
	return result;
}

GovernorAdministrationStats commissionAffordableGovernorProjects(Nullkiller & ai)
{
	GovernorAdministrationStats stats;
	if(ai.buildAnalyzer->isGoldPressureOverMax())
		return stats;
	const auto plans = planGovernorProjects(ai, spareAdministrationBudget(ai), stats);
	for(const auto & project : plans)
	{
		ai.makingTurnInterruption.interruptionPoint();
		if(ai.cc->commissionGovernorProject(project.town, project.type, project.target, project.spell, project.targetTiles) < 0)
			continue;
		const auto accepted = ai.cc->getGovernorProject(project.town);
		if(accepted.type == project.type && accepted.target == project.target && accepted.spell == project.spell
			&& accepted.targetTiles == project.targetTiles)
			++stats.commissioned;
	}
	return stats;
}
}
