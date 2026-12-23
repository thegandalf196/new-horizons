/* Part of New Horizons. GPL-2.0-or-later; see license.txt. */
#include "StdInc.h"
#include "TownVisits.h"
#include "RewardRows.h"
#include "Strategy.h"
#include "../../lib/bonuses/Bonus.h"
#include "../../lib/callback/CCallback.h"
#include "../../lib/entities/building/CBuilding.h"
#include "../../lib/entities/faction/CTown.h"
#include "../../lib/mapObjects/CGHeroInstance.h"
#include "../../lib/mapObjects/CGTownInstance.h"
#include "../../lib/mapObjects/TownBuildingInstance.h"
#include "../../lib/spells/CSpell.h"
#include "../../lib/spells/NewHorizonsMagic.h"

namespace horizons
{
namespace
{
constexpr int asked = -900; ///< with the building's number, the key of a day's attempts

/// The best of the rewards the building offers this hero.
double trainingWorth(const TownRewardableBuildingInstance & building, const CGHeroInstance & hero, double experiencePoint)
{
	const auto & settings = adventureSettings().visits;
	double best = 0;
	for(const auto & offer : building.configuration.info)
	{
		if(!offer.limiter.heroAllowed(&hero))
			continue;
		const auto & reward = offer.reward;
		double worth = experiencePoint * std::max(0, reward.heroExperience);
		for(const int points : reward.primary)
			worth += settings.primaryPoint * points;
		for(const auto & bonus : reward.heroBonuses)
			worth += bonus->duration & BonusDuration::PERMANENT ? settings.training : settings.blessing;
		// Spell points matter as far as the hero lacks them.
		const int missing = hero.manaLimit() > 0 ? std::max(0, hero.manaLimit() - static_cast<int>(hero.getManaAvailable())) : 0;
		if(reward.manaPercentage > 0)
			worth += settings.spellPoint * missing;
		worth += settings.spellPoint * std::max(0, reward.manaBuffer);
		best = std::max(best, worth);
	}
	return best;
}

double lessonsWorth(const CGTownInstance & town, const CGHeroInstance & hero)
{
	if(!hero.hasSpellbook())
		return 0;
	double worth = 0;
	for(int level = 0; level < town.mageGuildLevel() && level < static_cast<int>(town.spells.size()); ++level)
		for(int index = 0; index < town.spellsAtLevel(level + 1, true) && index < static_cast<int>(town.spells[level].size()); ++index)
			if(const auto spell = town.spells[level][index]; !newHorizonsMagic::isAdventureSpell(hero.getMagicRules(), spell) && hero.canLearnSpell(spell.toSpell()))
				worth += adventureSettings().visits.spellLevel * (level + 1);
	return worth;
}
}

double visitWorth(const CGTownInstance & town, const CGHeroInstance & hero, const Strategy & strategy)
{
	const double experience = strategy.experienceWorth(hero);
	double worth = lessonsWorth(town, hero);
	for(const auto & [id, building] : town.rewardableBuildings)
		if(town.hasBuilt(id) && !building->wasVisited(&hero))
			worth += trainingWorth(*building, hero, adventureSettings().experiencePoint);
	// A courier fights little: what trains it is worth the share its experience is.
	return worth * experience / std::max(1e-9, adventureSettings().experiencePoint);
}

bool useBuilding(CCallback & cb, const CGTownInstance & town, std::set<std::pair<ObjectInstanceID,int>> & attempts)
{
	const auto * hero = town.getVisitingHero();
	if(!hero || hero->getOwner() != town.getOwner())
		return false;
	for(const auto & [id, building] : town.rewardableBuildings)
	{
		if(!town.hasBuilt(id) || !town.getTown()->buildings.at(id)->manualHeroVisit || building->wasVisited(hero)
			|| trainingWorth(*building, *hero, 0) <= 0 || !attempts.emplace(town.id, asked - id.getNum()).second)
			continue;
		logAi->debug("HorizonsAI hero %d enters building %d of town %d", hero->id.getNum(), id.getNum(), town.id.getNum());
		cb.visitTownBuilding(&town, id);
		return true;
	}
	return false;
}
}
