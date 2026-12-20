/* Part of VCMI engine; GNU General Public License v2.0 or later. */
#include "StdInc.h"
#include "EstatesAdministration.h"
#include "ElementalNexusAI.h"
#include "Engine/Nullkiller.h"
#include "../../lib/CPlayerState.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/entities/hero/NewHorizonsRevisedSpecialties.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/EstatesStewardship.h"
#include "../../lib/mapObjects/GovernorProjects.h"
#include "../../lib/mapObjects/GovernorResearch.h"
#include "../../lib/mapObjects/NewHorizonsEstatesPolicy.h"
#include "../../lib/spells/CSpell.h"

#include <algorithm>
#include <set>

namespace NK2AI
{
namespace
{
/// Cheap greedy preference: a specialty that uses this stewardship, then the
/// Stewardship perk, then any other eligible hero.
int stewardPreference(const CGHeroInstance & hero, const CGTownInstance & town)
{
	if(newHorizonsHeroes::benefitsFromStewardship(hero, town))
		return 2;
	return hero.hasActivePerk("new-horizons:estates", "new-horizons:estates.stewardship") ? 1 : 0;
}

}

ResourceSet spareAdministrationBudget(const Nullkiller & ai)
{
	auto budget = ai.getFreeResources();
	for(const auto & development : ai.buildAnalyzer->getDevelopmentInfo())
	{
		budget -= development.requiredResources;
		budget -= development.armyCost;
	}
	// Preserve a cash reserve for recruitment and an emergency defensive hero.
	budget[EGameResID::GOLD] -= ai.cc->getHeroRecruitmentGoldCost(ai.playerID) + GameConstants::HERO_GOLD_COST;
	budget.positive();
	return budget;
}

namespace
{
int researchLearners(const Nullkiller & ai, SpellID spellID)
{
	const auto * spell = spellID.toSpell();
	int learners = 0;
	for(const auto * hero : ai.cc->getHeroesInfo())
		if(ai.heroManager->getHeroRoleOrDefaultInefficient(hero) == HeroRole::MAIN
			&& hero->canLearnSpell(spell))
			++learners;
	return learners;
}
}

void appointAvailableStewards(CCallback & callback, PlayerColor owner)
{
	const auto * state = callback.getPlayerState(owner);
	// Governor-only stewards (Estates policy 3) do not exist in a match without Governors.
	if(!state || !newHorizonsEstates::stewardsAvailable(callback))
		return;
	auto heroes = state->getHeroes();
	auto towns = state->getTowns();
	const bool governors = newHorizonsGovernors::enabled(callback);
	std::ranges::sort(heroes, {}, &CGHeroInstance::id);
	std::set<ObjectInstanceID> appointed;
	for(const auto & [town, hero] : state->estates.stewards)
		appointed.insert(hero);
	std::erase_if(towns, [](const auto * town) { return newHorizonsEstates::townSteward(*town) != nullptr; });
	// Richest towns first; one income evaluation per town keeps the pass flat.
	std::vector<std::pair<int, const CGTownInstance *>> ranked;
	for(const auto * town : towns)
		ranked.emplace_back(town->dailyIncome()[EGameResID::GOLD], town);
	std::ranges::sort(ranked, [](const auto & left, const auto & right)
	{
		return left.first != right.first ? left.first > right.first : left.second->id < right.second->id;
	});
	// Place specialty matches before general income assignments can consume
	// them in a richer town of another faction. Income still orders each pass.
	std::set<ObjectInstanceID> filled;
	for(const int preference : {2, 1, 0})
	{
		for(const auto & [income, town] : ranked)
		{
			if(filled.contains(town->id))
				continue;
			const CGHeroInstance * best = nullptr;
			for(const auto * hero : heroes)
			{
				if(appointed.contains(hero->id) || !newHorizonsEstates::eligibleSteward(hero))
					continue;
				if(governors && !newHorizonsGovernors::canAppoint(*town, *hero))
					continue;
				if(stewardPreference(*hero, *town) == preference)
				{
					best = hero;
					break;
				}
			}
			if(!best)
				continue;
			if(callback.assignTownSteward(town->id, best->id) >= 0)
			{
				appointed.insert(best->id);
				filled.insert(town->id);
			}
		}
	}
}

void commissionAffordableGovernorResearch(CCallback & callback, const Nullkiller & ai)
{
	if(!newHorizonsGovernors::enabled(callback) || ai.buildAnalyzer->isGoldPressureOverMax())
		return;
	auto budget = spareAdministrationBudget(ai);
	auto towns = callback.getTownsInfo();
	std::ranges::sort(towns, {}, &CGTownInstance::id);
	for(const auto * town : towns)
	{
		if(town->governorResearch.activeSpell.hasValue() || !newHorizonsGovernors::isServing(*town))
			continue;
		SpellID best = SpellID::NONE;
		int bestLearners = 0;
		int bestLevel = 0;
		auto candidates = newHorizonsGovernors::candidates(*town);
		std::ranges::sort(candidates);
		for(const auto spellID : candidates)
		{
			const int level = callback.getSpellLevel(spellID);
			if(!budget.canAfford(newHorizonsGovernors::quote(level).cost))
				continue;
			const int learners = researchLearners(ai, spellID);
			if(learners > bestLearners || (learners > 0 && learners == bestLearners && level > bestLevel))
			{
				best = spellID;
				bestLearners = learners;
				bestLevel = level;
			}
		}
		if(best.hasValue() && callback.commissionGovernorResearch(town->id, best) >= 0)
			budget -= newHorizonsGovernors::quote(bestLevel).cost;
	}
}

void administerTownsBeforePlanning(CCallback & callback, PlayerColor owner)
{
	if(!newHorizonsGovernors::enabled(callback) && !newHorizonsGovernors::projectsEnabled(callback))
		appointAvailableStewards(callback, owner);
	focusElementalNexuses(callback, owner);
}
}
